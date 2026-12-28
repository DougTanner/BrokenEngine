#include "File/PackChunks.h"
#include "Graphics/Screenshot.h"
#include "Memory/GlobalAllocator.h"
#include "Ui/Screens/TweaksScreen/TweaksScreen.h"
#include "Ui/GraphicsQualityWrappersBase.h"
#include "CrashReport.h"

#include "Graphics/Camera.h"
#include "Game.h"
#include "ModelViewerApplication.h"

namespace game
{

static bool sbComparisonHeld = false;
static bool sbScreenshotRequested = false;
static int64_t siScreenshotToken = 0;
static int64_t siScreenshotSequence = 0;

// RunModelViewer's result when the main loop left for a pending pick.
constexpr int kiDataSetSwitch = -1;
constexpr std::string_view kDataSetPickFile = "ModelViewerDataDirectory.txt";

static bool IsControlFirstPress(LPARAM iLongParameter)
{
	return (GetKeyState(VK_CONTROL) & 0x8000) != 0 && (GetKeyState(VK_MENU) & 0x8000) == 0 && (iLongParameter & (1i64 << 30)) == 0;
}

static LRESULT CALLBACK WindowProcedure(HWND hwnd, UINT uiMessage, WPARAM uiWordParameter, LPARAM iLongParameter)
{
	if (uiMessage == WM_APP + 1)
	{
		if (ImGui::GetCurrentContext() != nullptr)
		{
			ImGuiIO& rInputOutput = ImGui::GetIO();
			rInputOutput.AddMouseSourceEvent(ImGuiMouseSource_Mouse);
			rInputOutput.AddMousePosEvent(static_cast<float>(static_cast<int16_t>(LOWORD(iLongParameter))), static_cast<float>(static_cast<int16_t>(HIWORD(iLongParameter))));
		}
		return 0;
	}
	if (uiMessage == WM_APP + 2)
	{
		if (ImGui::GetCurrentContext() != nullptr && (iLongParameter == 0 || iLongParameter == 1))
		{
			ImGuiIO& rInputOutput = ImGui::GetIO();
			rInputOutput.AddMouseSourceEvent(ImGuiMouseSource_Mouse);
			rInputOutput.AddMouseButtonEvent(static_cast<int>(iLongParameter), std::cmp_not_equal(uiWordParameter, 0));
		}
		return 0;
	}
	// Tab never reaches ImGui outside text editing, where ImGui tabbing would otherwise start a slider's text entry.
	if (uiMessage == WM_KEYDOWN && uiWordParameter == VK_TAB && (ImGui::GetCurrentContext() == nullptr || !ImGui::GetIO().WantTextInput))
	{
		if ((iLongParameter & (1i64 << 30)) == 0 && gpModelViewerApplication != nullptr)
		{
			gpModelViewerApplication->ToggleFlight();
		}
		return 0;
	}
	if (uiMessage == WM_KEYDOWN && (uiWordParameter == VK_LEFT || uiWordParameter == VK_RIGHT) && (ImGui::GetCurrentContext() == nullptr || !ImGui::GetIO().WantTextInput))
	{
		if ((iLongParameter & (1i64 << 30)) == 0 && gpModelViewerApplication != nullptr)
		{
			gpModelViewerApplication->SelectModel(uiWordParameter == VK_LEFT ? -1 : 1);
		}
		return 0;
	}
	if (ImGui::GetCurrentContext() != nullptr && ImGui_ImplWin32_WndProcHandler(hwnd, uiMessage, uiWordParameter, iLongParameter) != 0)
	{
		return TRUE;
	}
	switch (uiMessage)
	{
		case WM_KEYDOWN:
			if (uiWordParameter == VK_F4 && IsControlFirstPress(iLongParameter) && (GetKeyState(VK_SHIFT) & 0x8000) == 0 && (GetKeyState(VK_LWIN) & 0x8000) == 0 && (GetKeyState(VK_RWIN) & 0x8000) == 0)
			{
				engine::gbQuit.store(true, std::memory_order_relaxed);
				return 0;
			}
			if (!engine::PhysicalInputSuppressed() && uiWordParameter == VK_F9 && IsControlFirstPress(iLongParameter))
			{
				if (sbScreenshotRequested || siScreenshotToken != 0)
				{
					LOG(kGraphics, kInfo, "ModelViewer screenshot busy token={}", siScreenshotToken);
				}
				else
				{
					sbScreenshotRequested = true;
				}
				return 0;
			}
			// The keys below act only outside text editing. A dragged slider also sets io.WantCaptureKeyboard, and
			// io.WantTextInput is one frame older than PlatformImeData.WantTextInput.
			if (ImGui::GetCurrentContext() != nullptr && ImGui::GetCurrentContext()->PlatformImeData.WantTextInput)
			{
				break;
			}
			if (uiWordParameter == VK_SPACE && (iLongParameter & (1i64 << 30)) == 0 && gpModelViewerApplication != nullptr)
			{
				gpModelViewerApplication->TogglePause();
				return 0;
			}
			if constexpr (kbDebugInput)
			{
				if (uiWordParameter == VK_F3 && IsControlFirstPress(iLongParameter))
				{
					engine::gbShowImGui = !engine::gbShowImGui;
					return 0;
				}
			}
			if (uiWordParameter == 'Q')
			{
				sbComparisonHeld = true;
			}
			if ((uiWordParameter == 'W' || uiWordParameter == 'E' || uiWordParameter == 'R' || uiWordParameter == VK_BACK) && (iLongParameter & (1i64 << 30)) == 0 && gpModelViewerApplication != nullptr)
			{
				UpdateDefaultComparison(*gpModelViewerApplication, sbComparisonHeld);
				if (uiWordParameter == VK_BACK)
				{
					ResetLightingPreset(*gpModelViewerApplication);
				}
				else
				{
					SelectLightingPreset(*gpModelViewerApplication, uiWordParameter == 'W' ? 0 : uiWordParameter == 'E' ? 1 : 2);
				}
				return 0;
			}
			break;
		case WM_KEYUP:
			if (uiWordParameter == 'Q')
			{
				sbComparisonHeld = false;
			}
			break;
		case WM_KILLFOCUS:
			sbComparisonHeld = false;
			break;
		case WM_SIZE:
			engine::gVkWantedFramebufferExtent2D = {.width = LOWORD(iLongParameter), .height = HIWORD(iLongParameter)};
			break;
		case WM_CLOSE:
			engine::gbQuit.store(true, std::memory_order_relaxed);
			return 0;
		case WM_DESTROY:
			engine::gbQuit.store(true, std::memory_order_relaxed);
			break;
		case WM_SYSCOMMAND:
			if ((uiWordParameter & 0xFFF0) == SC_KEYMENU)
			{
				return 0;
			}
			break;
		default:
			break;
	}
	return DefWindowProc(hwnd, uiMessage, uiWordParameter, iLongParameter);
}

// Valid only after a Render that returned true: that call requested every initial texture and counted every placement.
// The template elevation texture has no texture-map entry, so bGpuResident covers it.
static bool IsInitialStreamingDone()
{
	for ([[maybe_unused]] const auto& [rCrc, rTexture] : engine::gpTextureManager->mTextureMap)
	{
		engine::ChunkState eState = engine::gpFileManager->mpPackChunks->mLazyChunkMap.at(rCrc).eState.value.load(std::memory_order_relaxed);
		if (eState != engine::ChunkState::kNotLoaded && eState != engine::ChunkState::kReady)
		{
			return false;
		}
	}
	for ([[maybe_unused]] const auto& [rCrc, rTemplate] : engine::gpIslandTerrain->mIslands)
	{
		if (rTemplate.iReferenceCount != 0 && (!rTemplate.bGpuResident || rTemplate.eMeshResidency != engine::IslandMeshResidency::kResident))
		{
			return false;
		}
	}
	return true;
}

int RunModelViewer(HINSTANCE hinstance, HWND hwnd, bool bSwitched)
{
	auto pProfileManager = std::make_unique<engine::ProfileManager>();
	auto pTerrain = std::make_unique<engine::IslandTerrain>();
	auto pResidency = std::make_unique<engine::IslandTerrainResidency>();
	try
	{
		std::ignore = engine::gpFileManager->mpPackChunks->GetEagerChunkMap();
	}
	catch (const std::system_error&)
	{
		throw;
	}
	catch (const std::runtime_error& rException)
	{
		LOG(kDefault, kError, "ModelViewer failed: {}", rException.what());
		engine::ShowStartupError(rException.what());
		return 1;
	}
	engine::gpIslandTerrain->WaitForElevationMaps();
	// The viewer runs on compiled graphics defaults and never reads or writes a settings file.
	engine::ApplyAllGraphicsQualityLevels();

	auto pApplication = std::make_unique<ModelViewerApplication>();
	// A fresh Graphics has no zero-extent deferral, and Windows may minimize the window without this thread
	// dispatching a message.
	if (bSwitched && IsIconic(hwnd) != 0)
	{
		std::ignore = ShowWindow(hwnd, SW_RESTORE);
	}
	auto pGraphics = std::make_unique<engine::Graphics>(hinstance, hwnd);
	auto pCamera = std::make_unique<Camera>();
	// These frames come before the window is first shown. A switch skips the first show, so its first frame waits for
	// the main loop, which handles queued input and held Q before drawing.
	if (!bSwitched)
	{
		for (int64_t i = 0, iCount = std::ssize(engine::gpCommandBufferManager->mPerFramebufferCommandBuffers); i < iCount; ++i)
		{
			pApplication->Render();
		}
	}
	// Destroy pAgentCommandServer (joining its listener thread and closing sockets) before WSACleanup and before
	// viewer globals tear down.
	std::optional<common::ScopedLambda> optionalCleanupWsa;
	std::unique_ptr<engine::AgentCommandServer> pAgentCommandServer;
	if constexpr (kbAgent)
	{
		if (engine::gLaunchOptions.iAgentPort != 0)
		{
			WSADATA wsaData {};
			int64_t iWsaResult = WSAStartup(MAKEWORD(2, 2), &wsaData);
			if (iWsaResult != 0)
			{
				LOG(kNetwork, kError, "ModelViewer WSAStartup failed: {}", iWsaResult);
				return 1;
			}
			optionalCleanupWsa.emplace([]()
			{
				WSACleanup();
			});
			try
			{
				pAgentCommandServer = std::make_unique<engine::AgentCommandServer>(engine::gLaunchOptions.iAgentPort);
			}
			catch (const std::system_error&)
			{
				throw;
			}
			catch (const std::runtime_error& rException)
			{
				LOG(kNetwork, kError, "ModelViewer AgentCommandServer failed: {}", rException.what());
				return 1;
			}
		}
	}
	if (engine::gLaunchOptions.iAgentPort == 0 && !bSwitched)
	{
		std::ignore = ShowWindow(hwnd, engine::gLaunchOptions.vkWindowedExtent.width != 0 ? SW_SHOWNORMAL : SW_SHOWMAXIMIZED);
		std::ignore = SetForegroundWindow(hwnd);
		std::ignore = BringWindowToTop(hwnd);
		std::ignore = SetFocus(hwnd);
	}
	pProfileManager->BootLog();
	common::ScopedLambda disableTracking([]()
	{
		gbAllocationTrackingReady.store(false, std::memory_order_relaxed);
	});
	gbAllocationTrackingReady.store(true, std::memory_order_relaxed);
	bool bSwitchPending = false;
	while (!engine::gbQuit.load(std::memory_order_relaxed) && !bSwitchPending)
	{
		MSG message {};
		while (PeekMessage(&message, nullptr, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&message);
			DispatchMessage(&message);
		}
		if (engine::gbQuit.load(std::memory_order_relaxed))
		{
			break;
		}
		UpdateDefaultComparison(*pApplication, sbComparisonHeld);
		if (pAgentCommandServer != nullptr)
		{
			pAgentCommandServer->Drain();
			if (engine::gbQuit.load(std::memory_order_relaxed))
			{
				break;
			}
		}
		try
		{
			if (sbScreenshotRequested)
			{
				sbScreenshotRequested = false;
				if (pGraphics->mOptionalScreenshotRequest.has_value())
				{
					LOG(kGraphics, kInfo, "ModelViewer screenshot busy token={}", siScreenshotToken);
				}
				else
				{
					// Heap: the screenshot path escapes to the asynchronous encoder.
					ScopedSuppressAllocationTracking suppress;
					std::filesystem::path directory = engine::gpFileManager->mAppDataDirectory / "Screenshots";
					std::filesystem::create_directories(directory);
					engine::ScreenshotRequest request
					{
						.path = directory / std::format("viewer_{}.png", ++siScreenshotSequence),
						.iMaxWidth = 0,
						.bPng = true,
						.iCaptureToken = engine::ResetCaptureResult(),
					};
					siScreenshotToken = request.iCaptureToken;
					pGraphics->mOptionalScreenshotRequest = std::move(request);
					LOG(kGraphics, kInfo, "ModelViewer screenshot queued sequence={} token={}", siScreenshotSequence, siScreenshotToken);
				}
			}
			engine::gpTextureUploadManager->RethrowException();
			if (!pApplication->Render())
			{
				if (MsgWaitForMultipleObjectsEx(0, nullptr, 32, QS_ALLINPUT, MWMO_INPUTAVAILABLE) == WAIT_FAILED)
				{
					throw std::runtime_error("ModelViewer message wait failed");
				}
			}
			else
			{
				if (!(pApplication->mFlags & ModelViewerApplication::ViewerFlags::kInitialStreamingDone) && IsInitialStreamingDone())
				{
					pApplication->mFlags.Set(ModelViewerApplication::ViewerFlags::kInitialStreamingDone);
					LOG(kGraphics, kInfo, "ModelViewer initial streaming done");
					// Only a switched set that has finished loading and is not already superseded is remembered, so a
					// failed switch never is.
					if (bSwitched && gDataSets.pPending == nullptr)
					{
						// Heap: the pick file write allocates its path, stream and UTF-8 text.
						[[maybe_unused]] ScopedSuppressAllocationTracking suppress;
						std::string directory = common::ToString(gDataSets.pActive->directory.native());
						bool bWritten = engine::gpFileManager->WriteFileAtomically({engine::FileFlags::kWrite}, kDataSetPickFile, [&](std::fstream& rStream)
						{
							rStream.write(directory.data(), std::ssize(directory));
						});
						if (bWritten)
						{
							gDataSets.saveError.clear();
						}
						else
						{
							gDataSets.saveError = std::format("Not remembered for the next launch: writing {} failed", kDataSetPickFile);
						}
					}
				}
				// A completed render leaves no screenshot requested or queued. The next Graphics needs a drawable window,
				// which a deferred swapchain recreation says this one is not.
				bSwitchPending = gDataSets.pPending != nullptr && !pGraphics->mbSwapchainRecreateDeferred;
			}
		}
		catch (const std::system_error& rException)
		{
			if (rException.code() != engine::VkErrorCode(VK_ERROR_DEVICE_LOST) && rException.code() != engine::VkErrorCode(VK_ERROR_SURFACE_LOST_KHR))
			{
				throw;
			}
			LOG(kGraphics, kInfo, "ModelViewer recreating Graphics after device or surface loss: {}", rException.what());
			// Heap: device- or surface-loss recovery replaces the Graphics owner and all its GPU managers.
			ScopedSuppressAllocationTracking suppress;
			std::optional<engine::ScreenshotRequest> optionalScreenshotRequest = std::move(pGraphics->mOptionalScreenshotRequest);
			pGraphics.reset();
			pGraphics = std::make_unique<engine::Graphics>(hinstance, hwnd);
			pGraphics->mOptionalScreenshotRequest = std::move(optionalScreenshotRequest);
			pApplication->ResetDisplayTime();
		}
		if (siScreenshotToken != 0)
		{
			// Heap: serializing the asynchronous capture result creates the completion log payload.
			ScopedSuppressAllocationTracking suppress;
			if (std::optional<nlohmann::json> optionalResult = engine::TakeCaptureResult(siScreenshotToken))
			{
				LOG(kGraphics, kInfo, "ModelViewer screenshot complete sequence={} token={} result={}", siScreenshotSequence, siScreenshotToken, optionalResult->dump());
				siScreenshotToken = 0;
			}
		}
	}
	gbAllocationTrackingReady.store(false, std::memory_order_relaxed);
	UpdateDefaultComparison(*pApplication, false);
	return bSwitchPending ? kiDataSetSwitch : 0;
}

// Lists the set only with every pack present and its manifests passing, so a remembered set whose data went missing
// falls back to the compiled default instead of failing every launch.
static void AddDataSet(const std::filesystem::path& rProjectName, const std::filesystem::path& rDirectory, std::vector<std::filesystem::path>& rCanonicalDirectories)
{
	std::error_code errorCode;
	std::filesystem::path canonicalDirectory = std::filesystem::canonical(rDirectory, errorCode);
	if (errorCode)
	{
		LOG(kLoading, kWarning, "ModelViewer data set \"{}\" not listed: {}", rDirectory, common::ErrorMessage(errorCode));
		return;
	}
	for (const char* pcDataTypeName : data::kpcDataTypeNames)
	{
		std::filesystem::path packPath = rDirectory / std::format("{}.pack", pcDataTypeName);
		if (!std::filesystem::is_regular_file(packPath, errorCode))
		{
			if (errorCode)
			{
				LOG(kLoading, kWarning, "ModelViewer data set \"{}\" not listed: \"{}\": {}", rDirectory, packPath, common::ErrorMessage(errorCode));
			}
			else
			{
				LOG(kLoading, kWarning, "ModelViewer data set \"{}\" not listed: \"{}\" is not a file", rDirectory, packPath);
			}
			return;
		}
	}
	std::string error;
	if (!engine::PackChunks::VerifyManifests(rDirectory, error))
	{
		LOG(kLoading, kWarning, "ModelViewer data set \"{}\" not listed: {}", rDirectory, error);
		return;
	}
	if (std::ranges::contains(rCanonicalDirectories, canonicalDirectory))
	{
		return;
	}
	rCanonicalDirectories.push_back(std::move(canonicalDirectory));
	gDataSets.entries.push_back({.projectName = common::ToString(rProjectName.native()), .directory = rDirectory});
}

// Returns the canonical directories, parallel to the entries.
static std::vector<std::filesystem::path> FindDataSets()
{
	std::vector<std::filesystem::path> canonicalDirectories;
	AddDataSet(std::filesystem::path(kDefaultDataProject), kpcDefaultDataDirectory, canonicalDirectories);
	try
	{
		std::filesystem::path checkoutPath = FindExecutableCheckout();
		for (const std::filesystem::directory_entry& rProject : std::filesystem::directory_iterator(checkoutPath / "Projects"))
		{
			std::filesystem::path directory = rProject.path() / "Platforms/VisualStudio2026/Output/Data";
			std::error_code errorCode;
			// An absent directory is silent: status reports it as not_found, and any other failure as none.
			std::filesystem::file_status status = std::filesystem::status(directory, errorCode);
			if (std::filesystem::is_directory(status))
			{
				AddDataSet(rProject.path().filename(), directory, canonicalDirectories);
			}
			else if (status.type() == std::filesystem::file_type::none)
			{
				LOG(kLoading, kWarning, "ModelViewer data set \"{}\" not listed: {}", directory, common::ErrorMessage(errorCode));
			}
		}
	}
	catch (const std::runtime_error& rException)
	{
		LOG(kLoading, kWarning, "ModelViewer data set scan of the executable checkout failed: {}", rException.what());
	}
	return canonicalDirectories;
}

// Returns the remembered entry, or the compiled default's (null when it is not listed).
static const DataSet* ReadRememberedDataSet()
{
	const DataSet* pDefault = gDataSets.entries.front().directory == std::filesystem::path(kpcDefaultDataDirectory) ? &gDataSets.entries.front() : nullptr;
	std::filesystem::path pickPath = engine::FileManager::ResolveAppDataDirectory() / kDataSetPickFile;
	std::error_code errorCode;
	if (!std::filesystem::exists(pickPath, errorCode) && !errorCode)
	{
		return pDefault;
	}
	std::vector<std::string> directories;
	directories.reserve(static_cast<size_t>(std::ssize(gDataSets.entries)));
	int64_t iMaximumSize = 0;
	for (const DataSet& rDataSet : gDataSets.entries)
	{
		iMaximumSize = std::max(iMaximumSize, std::ssize(directories.emplace_back(common::ToString(rDataSet.directory.native()))));
	}
	std::string content(static_cast<size_t>(iMaximumSize + 1), '\0');
	std::ifstream stream(pickPath, std::ios::binary);
	stream.read(content.data(), std::ssize(content));
	if (!stream.is_open() || stream.bad())
	{
		LOG(kLoading, kWarning, "ModelViewer remembered data directory not used: \"{}\" is unreadable", pickPath);
		return pDefault;
	}
	content.resize(static_cast<size_t>(stream.gcount()));
	if (std::ssize(content) > iMaximumSize)
	{
		LOG(kLoading, kWarning, "ModelViewer remembered data directory not used: \"{}\" is longer than every listed directory", pickPath);
		return pDefault;
	}
	if (auto it = std::ranges::find(directories, content); it != directories.end())
	{
		return &gDataSets.entries.at(static_cast<size_t>(std::distance(directories.begin(), it)));
	}
	LOG(kLoading, kWarning, "ModelViewer remembered data directory not used: \"{}\" names no listed data set", pickPath);
	return pDefault;
}

static int ProcessMain(HINSTANCE hinstance)
{
	common::SetupExceptionHandling();
	if (!engine::ParseLaunchOptions())
	{
		return 1;
	}
	if (!engine::gLaunchOptions.logFile.empty())
	{
		common::EnableLogFile(engine::gLaunchOptions.logFile);
	}
	engine::ResolveCrashReportPaths();
	HANDLE handleMutex = CreateMutex(nullptr, TRUE, engine::kpcInstanceMutexName);
	DWORD uiMutexError = GetLastError();
	common::ScopedHandle pMutex(handleMutex);
	if (handleMutex == nullptr)
	{
		LOG(kDefault, kError, "ModelViewer CreateMutex failed: {}", uiMutexError);
		return 1;
	}
	if (uiMutexError == ERROR_ALREADY_EXISTS)
	{
		LOG(kDefault, kError, "Another instance is already running");
		engine::ShowStartupError("Another instance is already running");
		return 1;
	}
	common::ScopedAsyncLogSink asyncLogSink;
	std::unique_ptr<engine::TextureUploadManager> pUploads;
	std::unique_ptr<engine::FileManager> pFiles;
	try
	{
		std::vector<std::filesystem::path> canonicalDirectories = FindDataSets();
		if (!engine::gLaunchOptions.dataDirectory.empty())
		{
			// The parser canonicalized the explicit directory.
			auto it = std::ranges::find(canonicalDirectories, engine::gLaunchOptions.dataDirectory);
			gDataSets.pActive = it == canonicalDirectories.end() ? nullptr : &gDataSets.entries.at(static_cast<size_t>(std::distance(canonicalDirectories.begin(), it)));
		}
		else
		{
			gDataSets.pActive = gDataSets.entries.empty() ? nullptr : ReadRememberedDataSet();
			engine::gLaunchOptions.dataDirectory = gDataSets.pActive == nullptr ? std::filesystem::path(kpcDefaultDataDirectory) : gDataSets.pActive->directory;
		}
		const std::filesystem::path& rDataDirectory = engine::gLaunchOptions.dataDirectory;
		std::filesystem::path launchName = rDataDirectory;
		// A Projects component followed by at least two others is a Projects\<Name>\ prefix.
		for (auto it = rDataDirectory.begin(); std::distance(it, rDataDirectory.end()) > 2; ++it)
		{
			if (*it == "Projects")
			{
				launchName = *std::next(it);
			}
		}
		gDataSets.launchName = common::ToString(launchName.native());
		if (!XMVerifyCPUSupport())
		{
			throw std::runtime_error("ModelViewer requires SSE4.1 and disabled FMA3");
		}
		if (_set_FMA3_enable(0) != 0)
		{
			throw std::runtime_error("ModelViewer requires SSE4.1 and disabled FMA3");
		}
		if (SetProcessDPIAware() == 0)
		{
			throw std::runtime_error("ModelViewer SetProcessDPIAware failed");
		}
		[[maybe_unused]] auto pMultithreading = std::make_unique<common::Multithreading>(std::max(1i64, common::HardwareCoreCount() - 2));
		WNDCLASSEX windowClass
		{
			.cbSize = sizeof(WNDCLASSEX),
			.style = CS_HREDRAW | CS_VREDRAW,
			.lpfnWndProc = WindowProcedure,
			.hInstance = hinstance,
			.hIcon = LoadIcon(nullptr, IDI_APPLICATION),
			.hCursor = LoadCursor(nullptr, IDC_ARROW),
			.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)),
			.lpszClassName = kGameName.data(),
		};
		if (RegisterClassEx(&windowClass) == 0)
		{
			throw std::runtime_error("ModelViewer RegisterClassEx failed");
		}
		[[maybe_unused]] common::ScopedLambda unregisterWindow([&]()
		{
			UnregisterClass(kGameName.data(), hinstance);
		});
		VkExtent2D vkExtent = engine::gLaunchOptions.vkWindowedExtent;
		if (vkExtent.width == 0)
		{
			vkExtent = {.width = 1'280, .height = 800};
		}
		engine::gVkWantedFramebufferExtent2D = vkExtent;
		RECT rectangle
		{
			.left = 0,
			.top = 0,
			.right = static_cast<LONG>(vkExtent.width),
			.bottom = static_cast<LONG>(vkExtent.height),
		};
		if (AdjustWindowRect(&rectangle, WS_OVERLAPPEDWINDOW, FALSE) == 0)
		{
			throw std::runtime_error("ModelViewer AdjustWindowRect failed");
		}
		HWND hwnd = CreateWindow(kGameName.data(), kGameName.data(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, rectangle.right - rectangle.left, rectangle.bottom - rectangle.top, nullptr, nullptr, hinstance, nullptr);
		if (hwnd == nullptr)
		{
			throw std::runtime_error("ModelViewer CreateWindow failed");
		}
		[[maybe_unused]] common::ScopedLambda destroyWindow([&]()
		{
			DestroyWindow(hwnd);
		});
		[[maybe_unused]] common::ScopedLambda hideWindow([&]()
		{
			if (engine::gLaunchOptions.iAgentPort == 0)
			{
				std::ignore = ShowWindow(hwnd, SW_HIDE);
			}
		});
		// Register once, before the first Graphics constructor builds ImGuiManager, which creates the Tweaks screen and
		// loads its settings.
		engine::RegisterEngineTweakSections();
		for (bool bSwitched = false;; bSwitched = true)
		{
			pUploads = std::make_unique<engine::TextureUploadManager>();
			try
			{
				pFiles = std::make_unique<engine::FileManager>();
			}
			catch (const std::system_error&)
			{
				throw;
			}
			catch (const std::runtime_error& rException)
			{
				LOG(kDefault, kError, "ModelViewer failed: {}", rException.what());
				engine::ShowStartupError(rException.what());
				return 1;
			}
			int iResult = RunModelViewer(hinstance, hwnd, bSwitched);
			if (iResult != kiDataSetSwitch)
			{
				return iResult;
			}
			// The map aliases eager pack memory, and LoadAnimationDataFromEagerChunks keeps a nonempty map.
			engine::gAnimationDataMap.clear();
			pFiles.reset();
			pUploads.reset();
			engine::gLaunchOptions.scenePath.clear();
			gDataSets.pActive = std::exchange(gDataSets.pPending, nullptr);
			engine::gLaunchOptions.dataDirectory = gDataSets.pActive->directory;
		}
	}
	catch (const std::exception& rException)
	{
		engine::HandleProcessMainException(&rException);
	}
	catch (...)
	{
		engine::HandleProcessMainException();
	}
	return 1;
}

} // namespace game

int WINAPI wWinMain(_In_ HINSTANCE hinstance, [[maybe_unused]] _In_opt_ HINSTANCE hinstancePrevious, [[maybe_unused]] _In_ LPWSTR pcCommandLine, [[maybe_unused]] _In_ int iShowCommand)
{
	return common::ThreadLocal::Entry(game::ProcessMain, 10 * 1'024 * 1'024, std::nullopt, false)(hinstance);
}
