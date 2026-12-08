#include "File/PackChunks.h"
#include "Memory/GlobalAllocator.h"
#include "Server/ServerMonitorHost.h"
#if defined(BT_CLIENT)
#include "Ui/GameSettings.h"
#include "Ui/GraphicsSettings.h"
#include "Ui/GraphicsSettingsWrappersBase.h"
#include "Ui/SoundSettings.h"
#include "Ui/SoundSettingsWrappersBase.h"
#endif
#include "CrashReport.h"

#include "Frame/TerrainUtils.h"
#include "Graphics/Camera.h"
#include "Ui/Screens/TweaksScreen/Tweaks.h"
#include "Game.h"

namespace engine
{

#if defined(BT_SERVER)
static std::atomic<bool> sbFinalAutosaveDone = false;

static BOOL WINAPI ConsoleControlHandler(DWORD uiControlType)
{
	if (uiControlType != CTRL_C_EVENT && uiControlType != CTRL_BREAK_EVENT && uiControlType != CTRL_CLOSE_EVENT)
	{
		return FALSE;
	}
	gbQuit.store(true, std::memory_order_relaxed);
	sbFinalAutosaveDone.wait(false, std::memory_order_acquire);
	return TRUE;
}
#endif

#if defined(BT_CLIENT)
static HCURSOR sHcursorArrow = nullptr;
static HCURSOR sHcursorCrosshair = nullptr;
#endif

static HWND sHwnd = nullptr;
#if defined(BT_CLIENT)
static HMONITOR sHmonitor = nullptr;
static MONITORINFO sMonitorInfo {};
#endif

static bool sbHasFocus = false;

#if defined(BT_CLIENT)
static int64_t siWindowStyle = 0;
static RECT sWindowRectangle {};

#endif

static LRESULT CALLBACK WindowProcedure(HWND hwnd, UINT uiMessage, WPARAM uiWordParameter, LPARAM iLongParameter);

#if defined(BT_CLIENT)
static void FindMonitor(bool bUseCurrentRectangle);
static VkExtent2D SetupWindow(bool bFullscreen, int64_t& riWindowStyle, RECT& rWindowRectangle);

// Effective fullscreen precedence: the agent fullscreen override (runtime, in-memory) wins first; else false when
// --windowed WxH is set (reproducible agent capture geometry); else the saved gFullscreen preference. Override only
// at the read sites — never gFullscreen.Set() (it is persisted to GraphicsSettings.bin, so mutating it would silently
// rewrite the user's saved fullscreen preference).
static bool WantedFullscreen()
{
	if (gOptionalAgentFullscreenOverride.has_value())
	{
		return *gOptionalAgentFullscreenOverride;
	}
	if (gLaunchOptions.vkWindowedExtent.width != 0 && gLaunchOptions.vkWindowedExtent.height != 0)
	{
		return false;
	}
	return gFullscreen.Get<bool>();
}

#endif
static bool ProcessMessages();

static int64_t HandleEagerLoadCompletion()
{
	try
	{
		std::ignore = gpFileManager->mpPackChunks->GetEagerChunkMap();
	}
	catch (const std::system_error&)
	{
		throw;
	}
	catch ([[maybe_unused]] const std::runtime_error& rException)
	{
#if defined(BT_CLIENT)
		ShowStartupError(rException.what());
#endif
		return 1;
	}

	return 0;
}

void HandleExceptionAndSend(std::optional<const std::exception*> optionalException)
{
	if (HandleException(optionalException))
	{
#if defined(BT_CLIENT)
		TryUploadCrashReport();
#else
		TryPostCrashReport();
#endif
		common::FlushLogSink();
	}
}

static int64_t MainThread(HINSTANCE hinstance)
{
	common::SetupExceptionHandling();

	LOG(kDefault, kInfo, "\nGame name: {}", game::kGameName);
	LOG(kDefault, kInfo, "Game version: {}", game::kiGameVersion);
	LOG(kDefault, kInfo, "Compiled with Windows 10 SDK version: {}.{}", VER_PRODUCTBUILD, VER_PRODUCTBUILD_QFE);
#if defined(BT_CLIENT)
	LOG(kDefault, kInfo, "Compiled with Vulkan SDK version: {}\n", VK_HEADER_VERSION);
	static_assert(VK_HEADER_VERSION >= 341, "Update the Vulkan SDK");
#endif

	if (!XMVerifyCPUSupport()) [[unlikely]]
	{
		throw std::runtime_error("Your CPU does not support SSE4.1 instructions");
	}

	// Disable CRT FMA3 auto-detection for deterministic math across CPUs
	if (_set_FMA3_enable(0) != 0) [[unlikely]]
	{
		throw std::runtime_error("Unable to disable FMA3");
	}

	if (SetProcessDPIAware() == 0) [[unlikely]]
	{
		throw std::runtime_error("SetProcessDPIAware failed");
	}

#if defined(BT_CLIENT)
	sHcursorArrow = LoadCursor(nullptr, IDC_ARROW);
	sHcursorCrosshair = LoadCursor(nullptr, IDC_CROSS);
	common::ScopedLambda destroyCursor([]()
	{
		DestroyCursor(sHcursorArrow);
		DestroyCursor(sHcursorCrosshair);
	});
#endif // BT_CLIENT

#if defined(BT_CLIENT)
	// Save one core for the main thread, and one core for the render thread
	int64_t iBackgroundThreadCount = std::max(1i64, common::HardwareCoreCount() - 1 - 1);
#else
	// Server has no render thread
	int64_t iBackgroundThreadCount = std::max(1i64, common::HardwareCoreCount() - 1);
#endif
	auto pMultithreading = std::make_unique<common::Multithreading>(iBackgroundThreadCount);

	auto pProfileManager = std::make_unique<ProfileManager>();

	std::future<void> readDxDiag;
	if constexpr (kbDxDiag)
	{
		if (IsDebuggerPresent() == 0) [[likely]]
		{
			readDxDiag = std::async(std::launch::async, common::ThreadLocal::Entry(ReadDxDiag, common::kiMinWorkbufferSize, common::kThreadDxDiag));
		}
	}

#if defined(BT_CLIENT)
	auto pRawInputManager = std::make_unique<RawInputManager>();

	auto pAudioManager = std::make_unique<AudioManager>();
#endif

	auto pNetworkManager = std::make_unique<NetworkManager>();

	// Agent command channel (loopback JSON control, drained on the main thread). Constructed after NetworkManager
	// so WSAStartup (via ENet init) is done. Dormant unless --agent-port is passed; RAII teardown in reverse order.
	std::unique_ptr<AgentCommandServer> pAgentCommandServer;
#if defined(BT_CLIENT)
	// Client-only synthetic-input + UI-registry layer, active alongside the agent channel. Ctors set their gp*
	// globals; RAII teardown (reverse order) nulls them before the command server tears down.
	std::unique_ptr<AgentUiRegistry> pAgentUiRegistry;
	std::unique_ptr<AgentInput> pAgentInput;
#endif
	if constexpr (kbAgent)
	{
		if (gLaunchOptions.iAgentPort != 0)
		{
			try
			{
				pAgentCommandServer = std::make_unique<AgentCommandServer>(gLaunchOptions.iAgentPort);
			}
			catch (const std::system_error&)
			{
				throw;
			}
			catch (const std::runtime_error&)
			{
				// Ctor already logged the concrete error. Drain eager startup work while managers are still alive so a
				// pending required-asset failure is handled before normal cleanup.
				std::ignore = HandleEagerLoadCompletion();
				return 1;
			}
#if defined(BT_CLIENT)
			pAgentUiRegistry = std::make_unique<AgentUiRegistry>();
			pAgentInput = std::make_unique<AgentInput>();
#endif
		}
	}

#if defined(BT_SERVER)
	// Before the game, so its startup list holds no report stored in this run and it outlives Server, which posts through it.
	auto pCrashReportPoster = std::make_unique<CrashReportPoster>();

	if (HandleEagerLoadCompletion() != 0)
	{
		return 1;
	}

	// Construct the game before the window, so the window is destroyed while the game object the server WindowProcedure reads still exists.
	auto pIslandTerrain = std::make_unique<IslandTerrain>();
	gpIslandTerrain->WaitForElevationMaps(game::kNavigationGraphSpecs);

	auto pGame = std::make_unique<game::Game>();
	auto pServerMonitorHost = std::make_unique<ServerMonitorHost>();
#endif

	WNDCLASSEX windowClassExtended
	{
		.cbSize = sizeof(windowClassExtended),
		.style = CS_HREDRAW | CS_VREDRAW,
		.lpfnWndProc = WindowProcedure,
		.cbClsExtra = 0,
		.cbWndExtra = 0,
		.hInstance = hinstance,
		.hIcon = LoadIcon(nullptr, IDI_APPLICATION),
		.hCursor = nullptr,
		.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)),
		.lpszMenuName = nullptr,
		.lpszClassName = game::kGameName.data(),
		.hIconSm = LoadIcon(nullptr, IDI_APPLICATION),
	};
	int64_t iAtom = RegisterClassEx(&windowClassExtended);
	if (iAtom == 0)
	{
		throw std::runtime_error("RegisterClassEx failed");
	}
	common::ScopedLambda unregisterClass([&hinstance]()
	{
		LOG(kDefault, kDebug, "Unregister class");
		UnregisterClass(game::kGameName.data(), hinstance);
	});

#if defined(BT_CLIENT)
	LoadGraphicsSettings();
	gVkWantedFramebufferExtent2D = SetupWindow(WantedFullscreen(), siWindowStyle, sWindowRectangle);
#endif // BT_CLIENT

#if defined(BT_CLIENT)
	sHwnd = CreateWindow(game::kGameName.data(), game::kGameName.data(), static_cast<DWORD>(siWindowStyle), sWindowRectangle.left, sWindowRectangle.top, sWindowRectangle.right - sWindowRectangle.left, sWindowRectangle.bottom - sWindowRectangle.top, nullptr, nullptr, hinstance, nullptr);
#else
	// This window is never shown; it receives WM_ENDSESSION for the final autosave.
	sHwnd = CreateWindow(game::kGameName.data(), game::kGameName.data(), WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, hinstance, nullptr);
#endif
	if (sHwnd == nullptr)
	{
		throw std::runtime_error("CreateWindow failed");
	}
	common::ScopedLambda destroyWindow([]()
	{
		// No client pump here: on a fully started client, Game, Graphics/ImGui, and Input are destroyed before the window.

		if (sHwnd != nullptr)
		{
			LOG(kDefault, kDebug, "Destroy window");
			DestroyWindow(sHwnd);
			sHwnd = nullptr;
		}
	});

#if defined(BT_CLIENT)
	LoadSoundSettings();
	LoadGameSettings();
	if (gMuteInBackground.Get<bool>() || gLaunchOptions.iAgentPort != 0)
	{
		gpAudioManager->Suspend();
	}

	// Checked before any lazy chunk is queued, so a failed eager load leaves the loader queue empty and teardown's
	// loader drain returns at once.
	gpProfileManager->BootStart(kBootTimerWaitForIslands);
	if (HandleEagerLoadCompletion() != 0)
	{
		return 1;
	}

	// Create terrain collision data (before Graphics, which creates Islands that reads beach elevation)
	auto pIslandTerrain = std::make_unique<IslandTerrain>();
	auto pIslandTerrainResidency = std::make_unique<IslandTerrainResidency>();

	// Wait for islands to load and initialize heightmaps before Graphics ctor. Graphics records its
	// stable empty arena at boot.
	gpIslandTerrain->WaitForElevationMaps();
	gpProfileManager->BootStop(kBootTimerWaitForIslands);

	// Register tweaks sections before the Graphics ctor builds ImGuiManager
	RegisterEngineTweakSections();
	game::RegisterGameTweakSections();

	gpProfileManager->BootStart(kBootTimerVulkan);
	auto pGraphics = std::make_unique<Graphics>(hinstance, sHwnd);

	auto pCamera = std::make_unique<game::Camera>();
	auto pGame = std::make_unique<game::Game>();

	auto pInput = std::make_unique<Input>();
	gpInput->LoadAllKeybinds();

	// Load persistent client state (the game's camera focus + zoom). Requires engine::gpCamera and gpGame; both exist by here.
	game::LoadClientState();

	gpProfileManager->BootStop(kBootTimerVulkan);

	{
		// Heap: emplace_back allocates the boot origin entry.
		ScopedSuppressAllocationTracking suppress;
		game::FrameInterpolate& rOrigin = pGame->mRenderInterpolation.mRenderInterpolates.emplace_back();
		game::FrameInterpolate::AllocateAndCopy(rOrigin, pGame->RenderFrame(pGame->mClientGridCoordinate).interpolate);
		rOrigin.renderBasis = MakeRenderBasis(kOriginCoordinate, kOriginCoordinate);
	}
	pGame->mRenderInterpolation.UpdateCamera(*pGame, pGame->mRenderInterpolation.mRenderInterpolates.front(), 0.0f);

	// Render and present once per framebuffer, then show window. An iteration whose head check recreates or defers the
	// swapchain is skipped, not retried; the count is captured first because a swapchain-tier Destroy() resets the
	// command buffer manager.
	gpProfileManager->BootStart(kBootTimerRenderPresent);
	std::vector<GridCoord> bootActiveCoordinates = {kOriginCoordinate};
	int64_t iBootFramebufferCount = std::ssize(gpCommandBufferManager->mPerFramebufferCommandBuffers);
	for (int64_t i = 0; i < iBootFramebufferCount; ++i)
	{
		if (pGame->HandleDeferredSwapchain())
		{
			continue;
		}
		std::chrono::duration<double> elapsedTime(common::NanosecondsToFloatSeconds<double>(TickToSimulationTime(pGame->RenderFrame(pGame->mClientGridCoordinate).interpolate.iTick).time_since_epoch()));
		gpGraphics->RenderGlobal({}, elapsedTime);
		gpGraphics->RenderMainPresentAcquire(gpSwapchainManager->miFramebufferIndex, pGame->mRenderInterpolation.mRenderInterpolates, bootActiveCoordinates, kOriginCoordinate, elapsedTime);
	}
	gpProfileManager->BootStop(kBootTimerRenderPresent);

	// Agent-mode launch stays minimized and must not steal focus from the user's active app
	ShowWindow(sHwnd, gLaunchOptions.iAgentPort != 0 ? SW_SHOWMINNOACTIVE : SW_SHOWDEFAULT);

	common::ScopedLambda hideWindow([]()
	{
		LOG(kDefault, kDebug, "Hide window");
		ShowWindow(sHwnd, SW_HIDE);
	});
	// Agent-mode launch must not steal focus from the user's active app
	if (gLaunchOptions.iAgentPort == 0)
	{
		SetForegroundWindow(sHwnd);
		BringWindowToTop(sHwnd);
		SetFocus(sHwnd);
	}
#endif
	ProcessMessages();

#if defined(BT_CLIENT)
	pGame->mTimeStep.SetDiagnosticFocus(sbHasFocus);
	gpProfileManager->SetDiagnosticFocus(sbHasFocus);
#endif // BT_CLIENT

	gpProfileManager->BootLog();

	common::ScopedLambda disableAllocationTracking([]()
	{
		gbAllocationTrackingReady.store(false, std::memory_order_relaxed);
	});
	gbAllocationTrackingReady.store(true, std::memory_order_relaxed);
	pGame->mTimeStep.mRealTime.Reset();

#if defined(BT_SERVER)
	if (SetConsoleCtrlHandler(ConsoleControlHandler, TRUE) == 0)
	{
		throw std::runtime_error("SetConsoleCtrlHandler failed");
	}
	// Agent-mode console stays minimized without stealing focus; shown after the handler so closing it runs the final autosave
	if (gLaunchOptions.iAgentPort != 0)
	{
		ShowWindow(GetConsoleWindow(), SW_SHOWMINNOACTIVE);
	}
#endif
	LOG(kDefault, kInfo, "\nEnter main loop");
	LogIndent(1);
	// Write and send while the client connection (upload) or the server's crash report poster (post) is still alive; unwinding destroys it before ProcessMain's catch.
	try
	{
		while (true)
		{
			gpProfileManager->CpuStart(kCpuTimerMessagesAndInput);

			[[maybe_unused]] bool bLostFocus = ProcessMessages();
			if (gbQuit.load(std::memory_order_relaxed)) [[unlikely]]
			{
				break;
			}

#if defined(BT_CLIENT)
			// Reconcile a pending fullscreen toggle here, in the main loop only — never from the teardown / boot
			// ProcessMessages() calls, so a mid-shutdown mismatch can't SetWindowPos a dying window. Read through
			// WantedFullscreen() so the --windowed / agent overrides fold in and gFullscreen is never mutated.
			bool bWantedFullscreen = WantedFullscreen();
			bool bIsFullscreen = (siWindowStyle & WS_POPUP) != 0;
			if (bIsFullscreen != bWantedFullscreen)
			{
				SetupWindow(bWantedFullscreen, siWindowStyle, sWindowRectangle);
				SetWindowLongPtr(sHwnd, GWL_STYLE, static_cast<LONG_PTR>(static_cast<LONG>(siWindowStyle)));
				// SWP_NOZORDER | SWP_NOACTIVATE: the agent fullscreen command reaches this path, and the harness must never steal foreground focus.
				SetWindowPos(sHwnd, nullptr, sWindowRectangle.left, sWindowRectangle.top, sWindowRectangle.right - sWindowRectangle.left, sWindowRectangle.bottom - sWindowRectangle.top, SWP_NOZORDER | SWP_NOACTIVATE);
			}

			// Drain agent commands before input so injected input scripts act on the same frame.
			// The server drains in GameBase::ServerUpdate instead, matching the debug-control packet ordering.
			if (gpAgentCommandServer != nullptr) [[unlikely]]
			{
				gpAgentCommandServer->Drain();

				// Advance the active synthetic-input script one step before input/ImGui so its ImGui IO events and
				// RawInput-overlay state land in this frame (RawInputManager::Update runs later via ProcessInput).
				if (gpAgentInput != nullptr) [[unlikely]]
				{
					gpAgentInput->AdvanceFrame();
				}
			}
#endif

#if defined(BT_CLIENT)
			pGame->ProcessInput(bLostFocus);
			if (pGame->mGameFlags & engine::GameFlags::kQuit) [[unlikely]]
			{
				break;
			}
#endif

			gpProfileManager->CpuStop(kCpuTimerMessagesAndInput);

#if defined(BT_CLIENT)
			pGame->ClientUpdate();
#else
			pGame->ServerUpdate();
#endif // BT_CLIENT

#if defined(BT_CLIENT)
			{
				common::LogTickScope logTickScope(pGame->miTickCounter);
				try
				{
					gpTextureUploadManager->RethrowException();
					pGame->Render();
				}
				catch (const std::system_error& rException)
				{
					if (rException.code() != VkErrorCode(VK_ERROR_DEVICE_LOST) && rException.code() != VkErrorCode(VK_ERROR_SURFACE_LOST_KHR))
					{
						throw;
					}
					LOG(kDefault, kDebug, "Caught Vulkan device or surface loss: {}", rException.what());
					// Heap: device- or surface-loss recovery replaces the Graphics owner and all its GPU managers.
					ScopedSuppressAllocationTracking suppress;
					pGraphics.reset();
					pGraphics = std::make_unique<Graphics>(hinstance, sHwnd);
				}
			}

			GridCoord audioCoordinate = gpCamera->mBasisCoordinate;
			const game::Frame* pAudioFrame = nullptr;
			for (const auto& [rCoordinate, rCell] : pGame->mCells)
			{
				if (rCell.iSnapshotCount == 0)
				{
					continue;
				}
				if (IsInsideCell(XMVectorSubtract(gpCamera->mVecPosition, CellCenterOffset(gpCamera->mBasisCoordinate, rCoordinate))))
				{
					audioCoordinate = rCoordinate;
					pAudioFrame = &pGame->RenderFrame(rCoordinate);
					break;
				}
			}
			if (pAudioFrame == nullptr)
			{
				auto it = pGame->mCells.find(audioCoordinate);
				if (it != pGame->mCells.end() && it->second.iSnapshotCount > 0)
				{
					pAudioFrame = &pGame->RenderFrame(audioCoordinate);
				}
			}
			pAudioManager->Update(pAudioFrame, audioCoordinate);
#else
			pServerMonitorHost->Update();
#endif // BT_CLIENT
		}
	}
	catch (const std::exception& rException)
	{
		if (IsDebuggerPresent() == 0) [[likely]]
		{
			HandleExceptionAndSend(&rException);
		}
		throw;
	}
	catch (...)
	{
		if (IsDebuggerPresent() == 0) [[likely]]
		{
			HandleExceptionAndSend();
		}
		throw;
	}
	LogIndent(-1);
	LOG(kDefault, kInfo, "Exit main loop\n\n");

	gbAllocationTrackingReady.store(false, std::memory_order_relaxed);

#if defined(BT_SERVER)
	pGame->mServerSaveLoad.FinalAutosave();
	pServerMonitorHost.reset();
	common::FlushLogSink();
	sbFinalAutosaveDone.store(true, std::memory_order_release);
	sbFinalAutosaveDone.notify_all();
#endif

#if defined(BT_CLIENT)
	if (pGame->meUiState == UiState::kKeybinds)
	{
		pGame->LeaveSettingsScreen();
	}
	SaveSoundSettings();
	SaveGraphicsSettings();
	SaveGameSettings();
	game::SaveClientState();
#endif

	PostQuitMessage(0);
	ProcessMessages();
	return 0;
}

#if defined(BT_CLIENT)
static int64_t siMonitorCount = 0;
static bool sbUseCurrentRectangle = false;

static void FindMonitor(bool bUseCurrentRectangle)
{
	sHmonitor = nullptr;
	sbUseCurrentRectangle = bUseCurrentRectangle;

	if (sbUseCurrentRectangle)
	{
		GetWindowRect(sHwnd, &sWindowRectangle);
		LOG(kDefault, kDebug, "Window left top: {}, {}", sWindowRectangle.left, sWindowRectangle.top);
	}

	LOG(kDefault, kDebug, "Monitors:");
	siMonitorCount = 0;
	EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hmonitor, [[maybe_unused]] HDC hdc, [[maybe_unused]] LPRECT pRectangle, [[maybe_unused]] LPARAM iLongParameter) -> BOOL
	{
		MONITORINFO monitorInfo;
		monitorInfo.cbSize = sizeof(monitorInfo);
		GetMonitorInfo(hmonitor, &monitorInfo);
		bool bPrimary = (monitorInfo.dwFlags & MONITORINFOF_PRIMARY) != 0;
		bool bRectangleIsInMonitor = sWindowRectangle.left >= monitorInfo.rcMonitor.left && sWindowRectangle.left <= monitorInfo.rcMonitor.right && sWindowRectangle.top >= monitorInfo.rcMonitor.top && sWindowRectangle.top <= monitorInfo.rcMonitor.bottom;

		[[maybe_unused]] int64_t iWidth = monitorInfo.rcMonitor.right - monitorInfo.rcMonitor.left;
		[[maybe_unused]] int64_t iHeight = monitorInfo.rcMonitor.bottom - monitorInfo.rcMonitor.top;
		LOG(kDefault, kDebug, "  {}: {} x {}{}{}", siMonitorCount++, iWidth, iHeight, bPrimary ? " (Primary)" : "", bRectangleIsInMonitor ? " (Monitor)" : "");

		if (sHmonitor == nullptr || (sbUseCurrentRectangle && bRectangleIsInMonitor) || (!sbUseCurrentRectangle && bPrimary))
		{
			sHmonitor = hmonitor;
			sMonitorInfo = monitorInfo;
		}

		return TRUE;
	}, 0);
	LOG(kDefault, kDebug, "");
}

static VkExtent2D SetupWindow(bool bFullscreen, int64_t& riWindowStyle, RECT& rWindowRectangle)
{
	if (sHwnd == nullptr)
	{
		riWindowStyle = 0;
	}
	else
	{
		riWindowStyle = GetWindowLong(sHwnd, GWL_STYLE) & ~(WS_OVERLAPPEDWINDOW | WS_POPUP);
	}

	FindMonitor(sHwnd != nullptr);

	if (bFullscreen)
	{
		riWindowStyle |= WS_POPUP;
		rWindowRectangle = sMonitorInfo.rcMonitor;
	}
	else
	{
		riWindowStyle |= WS_OVERLAPPEDWINDOW;

		int64_t iX = common::RoundUp<int64_t, 8>(static_cast<int64_t>(0.05f * static_cast<float>(sMonitorInfo.rcMonitor.right)));
		int64_t iY = common::RoundUp<int64_t, 8>(static_cast<int64_t>(0.05f * static_cast<float>(sMonitorInfo.rcMonitor.bottom)));

		if (gLaunchOptions.vkWindowedExtent.width != 0 && gLaunchOptions.vkWindowedExtent.height != 0)
		{
			// Reproducible agent capture geometry: use the requested client size (multiple-of-8 rounded, matching
			// the default inset path), anchored at the monitor's top-left inset.
			int64_t iClientWidth = common::RoundUp<int64_t, 8>(static_cast<int64_t>(gLaunchOptions.vkWindowedExtent.width));
			int64_t iClientHeight = common::RoundUp<int64_t, 8>(static_cast<int64_t>(gLaunchOptions.vkWindowedExtent.height));
			rWindowRectangle.left = static_cast<LONG>(sMonitorInfo.rcMonitor.left + iX);
			rWindowRectangle.top = static_cast<LONG>(sMonitorInfo.rcMonitor.top + iY);
			rWindowRectangle.right = static_cast<LONG>(rWindowRectangle.left + iClientWidth);
			rWindowRectangle.bottom = static_cast<LONG>(rWindowRectangle.top + iClientHeight);
		}
		else
		{
			rWindowRectangle.left = static_cast<LONG>(sMonitorInfo.rcMonitor.left + iX);
			rWindowRectangle.right = static_cast<LONG>(sMonitorInfo.rcMonitor.right - iX);
			rWindowRectangle.top = static_cast<LONG>(sMonitorInfo.rcMonitor.top + iY);
			rWindowRectangle.bottom = static_cast<LONG>(sMonitorInfo.rcMonitor.bottom - iY);
		}
	}

	int64_t iFramebufferWidth = rWindowRectangle.right - rWindowRectangle.left;
	int64_t iFramebufferHeight = rWindowRectangle.bottom - rWindowRectangle.top;
	LOG(kDefault, kDebug, "Set {} window {} x {} at ({}, {})", (riWindowStyle & WS_OVERLAPPEDWINDOW) != 0 ? "WS_OVERLAPPEDWINDOW" : "WS_POPUP", iFramebufferWidth, iFramebufferHeight, rWindowRectangle.left, rWindowRectangle.top);

	if ((riWindowStyle & WS_OVERLAPPEDWINDOW) != 0)
	{
		AdjustWindowRect(&rWindowRectangle, static_cast<DWORD>(riWindowStyle), FALSE);
	}

	return {.width = static_cast<uint32_t>(iFramebufferWidth), .height = static_cast<uint32_t>(iFramebufferHeight)};
}
#endif // BT_CLIENT

static bool ProcessMessages()
{
	// Process messages with PeekMessage() which doesn't block
	MSG message {};
	bool bHasMessage = PeekMessage(&message, nullptr, 0, 0, PM_REMOVE) == TRUE;
	while (bHasMessage)
	{
#if defined(BT_CLIENT)
		bool bIsKeyDown = std::cmp_equal(message.message, WM_KEYDOWN) || std::cmp_equal(message.message, WM_SYSKEYDOWN);
		if (bIsKeyDown && !game::gpGame->mChatLog.IsAnyEditorOpen()
		 && !(game::gpGame->mGameFlags & GameFlags::kMainMenu) && game::gpGame->meUiState == UiState::kNone && !gbShowImGui
		 && !gpInput->IsCapturingKeybind())
		{
			ActionBindings chatOpenBindings = KeybindsFor(KeyAction::kOpenChat);
			for (int64_t i = 0; i < kiKeyboardSlotsPerAction; ++i)
			{
				VirtualKey chatOpenKey = chatOpenBindings.pKeys[i];
				if (chatOpenKey.IsBound() && message.wParam == chatOpenKey.uiCode)
				{
					gpInput->mpSuppressedChatOpenKeys[i] = chatOpenKey;
					break;
				}
			}
		}

		bool bSuppressChatOpenKey = false;
		if (bIsKeyDown)
		{
			bSuppressChatOpenKey = std::ranges::any_of(gpInput->mpSuppressedChatOpenKeys, [&](VirtualKey suppressedKey)
			{
				return suppressedKey.IsBound() && message.wParam == suppressedKey.uiCode;
			});
		}
		if (!bSuppressChatOpenKey)
		{
			TranslateMessage(&message);
		}
#else
		TranslateMessage(&message);
#endif
		DispatchMessage(&message);
		bHasMessage = PeekMessage(&message, nullptr, 0, 0, PM_REMOVE) == TRUE;
	}

	return !sbHasFocus;
}

static LRESULT CALLBACK WindowProcedure(HWND hwnd, UINT uiMessage, WPARAM uiWordParameter, LPARAM iLongParameter)
{
#if defined(BT_CLIENT)
	// Game handles cursor when ImGui doesn't want the mouse. Guard GetIO(): this window receives messages while no ImGui
	// context exists — before Graphics constructs ImGuiManager, after Graphics is destroyed, and during device- or
	// surface-loss recreation.
	if (uiMessage == WM_SETCURSOR && LOWORD(iLongParameter) == HTCLIENT && ImGui::GetCurrentContext() != nullptr && !ImGui::GetIO().WantCaptureMouse)
	{
		SetCursor(game::gpGame->ShouldUseCrosshair() ? sHcursorCrosshair : sHcursorArrow);
		return TRUE;
	}

	bool bSuppressChatOpenKey = false;
	if (gpInput != nullptr)
	{
		if (std::cmp_equal(uiMessage, WM_KILLFOCUS))
		{
			for (VirtualKey& rSuppressedKey : gpInput->mpSuppressedChatOpenKeys)
			{
				rSuppressedKey = VirtualKey::Unbound();
			}
		}
		else if (std::cmp_equal(uiMessage, WM_KEYUP) || std::cmp_equal(uiMessage, WM_SYSKEYUP))
		{
			for (VirtualKey& rSuppressedKey : gpInput->mpSuppressedChatOpenKeys)
			{
				if (rSuppressedKey.IsBound() && uiWordParameter == rSuppressedKey.uiCode)
				{
					rSuppressedKey = VirtualKey::Unbound();
				}
			}
		}
		else if (std::cmp_equal(uiMessage, WM_KEYDOWN) || std::cmp_equal(uiMessage, WM_SYSKEYDOWN))
		{
			bSuppressChatOpenKey = std::ranges::any_of(gpInput->mpSuppressedChatOpenKeys, [uiWordParameter](VirtualKey suppressedKey)
			{
				return suppressedKey.IsBound() && uiWordParameter == suppressedKey.uiCode;
			});
		}
	}

	bool bInputSuppressed = PhysicalInputSuppressed();

	// When suppressed, keep the ImGui Win32 backend running for lifecycle bookkeeping (focus, tracking) but starve it
	// of physical input messages (mouse/keyboard/char/wheel ranges) so real human activity never becomes ImGui IO.
	// Non-client mouse messages (WM_NCMOUSEMOVE etc.) are deliberately NOT added to the bypass ranges: the backend may
	// queue a physical pos from them, but ImGuiManager::Prepare's sentinel is always the last mouse-pos event before
	// NewFrame.
	bool bInputMessage = (uiMessage >= WM_MOUSEFIRST && uiMessage <= WM_MOUSELAST) || (uiMessage >= WM_KEYFIRST && uiMessage <= WM_KEYLAST);
	bool bTabMessage = ((uiMessage == WM_KEYDOWN || uiMessage == WM_KEYUP || uiMessage == WM_SYSKEYDOWN || uiMessage == WM_SYSKEYUP) && uiWordParameter == VK_TAB)
	                || ((uiMessage == WM_CHAR || uiMessage == WM_SYSCHAR || uiMessage == WM_UNICHAR) && uiWordParameter == '\t');
	if (!bTabMessage && !bSuppressChatOpenKey && !(bInputSuppressed && bInputMessage))
	{
		if (ImGui_ImplWin32_WndProcHandler(hwnd, uiMessage, uiWordParameter, iLongParameter) != 0)
		{
			return TRUE;
		}
	}

	switch (uiMessage)
	{
		// WM_ACTIVATEAPP stays ungated even when suppressed — DirectXTK Mouse focus bookkeeping, not a physical input feed.
		case WM_ACTIVATEAPP:
			Mouse::ProcessMessage(uiMessage, uiWordParameter, iLongParameter);
			break;

		case WM_MOUSEMOVE:
		case WM_LBUTTONDOWN:
		case WM_LBUTTONUP:
		case WM_RBUTTONDOWN:
		case WM_RBUTTONUP:
		case WM_MBUTTONDOWN:
		case WM_MBUTTONUP:
		case WM_MOUSEWHEEL:
		case WM_XBUTTONDOWN:
		case WM_XBUTTONUP:
		case WM_MOUSEHOVER:
			if (!bInputSuppressed)
			{
				Mouse::ProcessMessage(uiMessage, uiWordParameter, iLongParameter);
			}
			break;

		default:
			break;
	}
#endif // BT_CLIENT

	switch (uiMessage)
	{
#if defined(BT_SERVER)
		case WM_ENDSESSION:
		{
			// The session may end when this returns, so the final autosave and its logs must finish here.
			if (uiWordParameter != 0)
			{
				LOG(kDefault, kInfo, "WM_ENDSESSION: final autosave");
				gbQuit.store(true, std::memory_order_relaxed);
				game::gpGame->mServerSaveLoad.FinalAutosave();
				common::FlushLogSink();
			}
			return 0;
		}
#endif // BT_SERVER

		case WM_SYSCOMMAND:
		{
			// Suppress system commands that enter modal loops and block the main thread
			WORD uiSystemCommand = uiWordParameter & 0xFFF0;
			if (uiSystemCommand == SC_KEYMENU)
			{
				return 0;
			}
			break;
		}

		case WM_SETFOCUS:
		{
			LOG(kDefault, kInfo, "WM_SETFOCUS");

			if (!sbHasFocus)
			{
				sbHasFocus = true;

#if defined(BT_CLIENT)
				if (game::gpGame != nullptr)
				{
					game::gpGame->mTimeStep.SetDiagnosticFocus(true);
					SetCursor(game::gpGame->ShouldUseCrosshair() ? sHcursorCrosshair : sHcursorArrow);
				}
				gpProfileManager->SetDiagnosticFocus(true);

				gpAudioManager->Resume();

				gpRawInputManager->UpdateFocus(true, sHwnd);
#endif // BT_CLIENT
			}

			break;
		}

		case WM_KILLFOCUS:
		{
			LOG(kDefault, kInfo, "WM_KILLFOCUS");

			if (sbHasFocus)
			{
				sbHasFocus = false;

#if defined(BT_CLIENT)
				if (game::gpGame != nullptr)
				{
					game::gpGame->mTimeStep.SetDiagnosticFocus(false);
				}
				gpProfileManager->SetDiagnosticFocus(false);

				if (gMuteInBackground.Get<bool>())
				{
					gpAudioManager->Suspend();
				}

				gpRawInputManager->UpdateFocus(false, sHwnd);
#endif // BT_CLIENT
			}

			break;
		}

		case WM_INPUT:
		{
#if defined(BT_CLIENT)
			gpRawInputManager->HandleRawInput(iLongParameter);
#endif
			break; // WM_INPUT must reach DefWindowProc so the system can free the RAWINPUT handle
		}

		case WM_SIZE:
		{
#if defined(BT_CLIENT)
			gVkWantedFramebufferExtent2D = {.width = static_cast<uint32_t>(iLongParameter) & 0xFFFF, .height = static_cast<uint32_t>(iLongParameter) >> 16};
			LOG(kDefault, kDebug, "WM_SIZE: {} x {}", gVkWantedFramebufferExtent2D.width, gVkWantedFramebufferExtent2D.height);
#endif
			break;
		}

		case WM_CLOSE:
		{
			LOG(kDefault, kDebug, "WM_CLOSE");
			gbQuit.store(true, std::memory_order_relaxed);
			return 0;
		}

		case WM_DESTROY:
		{
			LOG(kDefault, kDebug, "WM_DESTROY");
			gbQuit.store(true, std::memory_order_relaxed);
			sHwnd = nullptr;
			break;
		}

		default:
		{
			break;
		}
	}

	return DefWindowProc(hwnd, uiMessage, uiWordParameter, iLongParameter);
}

} // namespace engine

static void WriteStderrLine(std::string_view text)
{
	HANDLE handleStderr = GetStdHandle(STD_ERROR_HANDLE);
	if (handleStderr == nullptr || handleStderr == INVALID_HANDLE_VALUE)
	{
		return;
	}
	std::string line(text);
	line.push_back('\n');
	DWORD uiWritten = 0;
	WriteFile(handleStderr, line.data(), static_cast<DWORD>(line.size()), &uiWritten, nullptr);
}

static int64_t ProcessMain(HINSTANCE hinstance)
{
#if defined(BT_SERVER)
	DWORD uiConsoleMode = 0;
	HANDLE handleInput = GetStdHandle(STD_INPUT_HANDLE);
	if (GetConsoleMode(handleInput, &uiConsoleMode) != 0)
	{
		std::ignore = SetConsoleMode(handleInput, (uiConsoleMode | ENABLE_EXTENDED_FLAGS) & ~ENABLE_QUICK_EDIT_MODE);
	}
#endif
	if (!engine::ParseLaunchOptions())
	{
		if (engine::gLaunchOptions.flags & engine::LaunchOptionFlags::kVerifyData)
		{
			WriteStderrLine("Launch option parsing failed for --verify-data.");
			return 1;
		}
		return 0; // Fatal launch-option error (e.g. --agent-port out of range); already logged kError.
	}

	if (!engine::gLaunchOptions.logFile.empty())
	{
		common::EnableLogFile(engine::gLaunchOptions.logFile);
	}

	if (engine::gLaunchOptions.flags & engine::LaunchOptionFlags::kVerifyData)
	{
		std::string error;
		if (!engine::PackChunks::VerifyManifests(engine::FileManager::ResolveDataDirectory(), error))
		{
			LOG(kLoading, kError, "{}", error);
			WriteStderrLine(error);
			return 1;
		}
		return 0;
	}

	// Must follow launch-option parsing: the crash handler only selects between the buffers this fills, so it runs as
	// early as the launch options allow.
	engine::ResolveCrashReportPaths();

	common::ScopedHandle pMutex(nullptr);
	HANDLE handleMutex = CreateMutex(nullptr, TRUE, game::kGameName.data());
	pMutex.reset(handleMutex);
	if (GetLastError() == ERROR_ALREADY_EXISTS)
	{
		LOG(kDefault, kError, "Another instance is already running");
		// The server shows no dialog and fails fast, so a supervisor or AgentHarness sees the exit.
#if defined(BT_CLIENT)
		engine::ShowStartupError("Another instance is already running");
#endif
		return 0;
	}

	// After the single-instance check, so a refused second client or server never moves the running instance's report,
	// and before any other thread starts, so no crash writer or report reader can touch either file during the rename.
	engine::RenamePreviousCrashReport();

	common::ScopedAsyncLogSink asynchronousLogSink;

	SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

#if defined(BT_CLIENT)
	// Windows::Foundation::Initialize is required for XAudio2
	int64_t iFoundationResult = Windows::Foundation::Initialize(RO_INIT_MULTITHREADED);
	if (iFoundationResult != S_OK) [[unlikely]]
	{
		LOG(kDefault, kError, "Windows::Foundation::Initialize failed: {:#x}", static_cast<uint32_t>(iFoundationResult));
		std::string errorMessage = "Windows::Foundation::Initialize failed: ";
		errorMessage += common::HresultToString(static_cast<HRESULT>(iFoundationResult));
		engine::ShowStartupError(errorMessage.c_str());
		return 0;
	}
#endif

#if defined(BT_CLIENT)
	auto pTextureUploadManager = std::make_unique<engine::TextureUploadManager>();
#endif
	std::unique_ptr<engine::FileManager> pFileManager;
	int64_t iResult = 0;
	try
	{
		try
		{
			pFileManager = std::make_unique<engine::FileManager>();
		}
		catch (const std::system_error&)
		{
			throw;
		}
		catch ([[maybe_unused]] const std::runtime_error& rException)
		{
#if defined(BT_CLIENT)
			engine::ShowStartupError(rException.what());
#endif
			iResult = 1;
		}

		if (pFileManager != nullptr)
		{
			iResult = engine::MainThread(hinstance);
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

#if defined(BT_CLIENT)
	LOG(kDefault, kDebug, "Windows foundation uninitialize");
	Windows::Foundation::Uninitialize();
#endif

	return iResult;
}

int WINAPI wWinMain(_In_ HINSTANCE hinstance, [[maybe_unused]] _In_opt_ HINSTANCE hinstancePrevious, [[maybe_unused]] _In_ LPWSTR pcCommandLine, [[maybe_unused]] _In_ int iShowCommand)
{
	// No exception handling here: MainThread installs it as its first statement.
	return static_cast<int>(common::ThreadLocal::Entry(ProcessMain, 10 * 1'024 * 1'024, std::nullopt, false)(hinstance));
}
