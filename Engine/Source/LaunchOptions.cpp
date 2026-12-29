#include "Pch.h"

#include "LaunchOptions.h"

#include "Game.h"

#pragma comment(lib, "Shell32.lib") // CommandLineToArgvW

namespace engine
{

static bool ParseDirectoryOption(std::wstring_view value, std::string_view optionName, std::filesystem::path& rDirectory)
{
	std::filesystem::path requestedDirectory = value;
	if (!requestedDirectory.is_absolute())
	{
		LOG(kDefault, kError, "Launch option {} must be absolute: \"{}\"", optionName, requestedDirectory);
		return false;
	}

	std::error_code canonicalError;
	std::filesystem::path canonicalDirectory = std::filesystem::canonical(requestedDirectory, canonicalError);
	if (canonicalError)
	{
		LOG(kDefault, kError, "Launch option {} is missing or unusable: \"{}\" (error {})", optionName, requestedDirectory, canonicalError.value());
		return false;
	}

	std::error_code typeError;
	bool bIsDirectory = std::filesystem::is_directory(canonicalDirectory, typeError);
	if (typeError || !bIsDirectory)
	{
		LOG(kDefault, kError, "Launch option {} is not a usable directory: \"{}\" (error {})", optionName, canonicalDirectory, typeError.value());
		return false;
	}

	rDirectory = std::move(canonicalDirectory);
	return true;
}

bool ParseLaunchOptions()
{
	// Runs in ProcessMain before allocation tracking, so any allocation is untracked. CommandLineToArgvW allocates via
	// LocalAlloc; LocalFree it.
	int iApiArgumentCount = 0;
	LPWSTR* pArgumentValues = CommandLineToArgvW(GetCommandLineW(), &iApiArgumentCount);
	if (pArgumentValues == nullptr)
	{
		LOG(kDefault, kError, "ParseLaunchOptions CommandLineToArgvW failed: {}", GetLastError());
		return false;
	}

	int64_t iArgumentCount = static_cast<int64_t>(iApiArgumentCount);
	bool bSuccess = true;
	for (int64_t i = 1; i < iArgumentCount; ++i)
	{
		if (std::wcscmp(pArgumentValues[i], L"--loopback-only") == 0)
		{
			gLaunchOptions.flags.Set(LaunchOptionFlags::kLoopbackOnly);
		}
		else if (std::wcscmp(pArgumentValues[i], L"--verify-data") == 0)
		{
			gLaunchOptions.flags.Set(LaunchOptionFlags::kVerifyData);
		}
#if defined(BT_CLIENT)
		else if (std::wcscmp(pArgumentValues[i], L"--renderdoc") == 0)
		{
			gLaunchOptions.flags.Set(LaunchOptionFlags::kRenderDoc);
		}
#endif
		else if (std::wcscmp(pArgumentValues[i], L"--agent-port") == 0)
		{
			if (i + 1 < iArgumentCount)
			{
				int64_t iPort = static_cast<int64_t>(std::wcstoll(pArgumentValues[++i], nullptr, 10));
				// Reject out-of-range ports: htons truncates to uint16_t, so the listener would bind a port the
				// agent was never told about (65636 -> 100, -1 -> 65535). Fail fast — do not run with a mangled port.
				if (iPort < 1 || iPort > 65'535)
				{
					LOG(kDefault, kError, "Launch option --agent-port out of range [1, 65535]: {}", iPort);
					gLaunchOptions.iAgentPort = 0;
					bSuccess = false;
				}
				else
				{
					gLaunchOptions.iAgentPort = iPort;
				}
			}
			else
			{
				LOG(kDefault, kWarning, "Launch option --agent-port missing value");
			}
		}
		else if (std::wcscmp(pArgumentValues[i], L"--log-file") == 0)
		{
			if (i + 1 < iArgumentCount)
			{
				gLaunchOptions.logFile = pArgumentValues[++i];
			}
			else
			{
				LOG(kDefault, kWarning, "Launch option --log-file missing value");
			}
		}
		else if (std::wcscmp(pArgumentValues[i], L"--scene-path") == 0)
		{
			if (i + 1 >= iArgumentCount || pArgumentValues[i + 1][0] == L'\0')
			{
				LOG(kDefault, kError, "Launch option --scene-path requires a nonempty packed scene path");
				bSuccess = false;
				continue;
			}
			gLaunchOptions.scenePath = common::ToString(pArgumentValues[++i]);
		}
		else if (std::wcscmp(pArgumentValues[i], L"--data-directory") == 0)
		{
			gLaunchOptions.dataDirectory.clear();
			if (i + 1 >= iArgumentCount)
			{
				LOG(kDefault, kError, "Launch option --data-directory missing value");
				bSuccess = false;
				continue;
			}

			if (!ParseDirectoryOption(pArgumentValues[++i], "--data-directory", gLaunchOptions.dataDirectory))
			{
				bSuccess = false;
			}
		}
		else if (std::wcscmp(pArgumentValues[i], L"--app-data-directory") == 0)
		{
			gLaunchOptions.appDataDirectory.clear();
			if (i + 1 >= iArgumentCount)
			{
				LOG(kDefault, kError, "Launch option --app-data-directory missing value");
				bSuccess = false;
				continue;
			}

			if (!ParseDirectoryOption(pArgumentValues[++i], "--app-data-directory", gLaunchOptions.appDataDirectory))
			{
				bSuccess = false;
			}
		}
#if defined(BT_CLIENT)
		else if (std::wcscmp(pArgumentValues[i], L"--windowed") == 0)
		{
			if (i + 1 < iArgumentCount)
			{
				// Parse "WxH" (case-insensitive separator). Reject malformed or out-of-range dimensions — a zero
				// extent would size a degenerate window / swapchain, and an oversized value wraps negative at Main's
				// LONG window cast or truncates at the uint32 extent cast below. Bound to [1, kiMaxDimension].
				static constexpr int64_t kiMaxDimension = 16'384;
				const wchar_t* pcValue = pArgumentValues[++i];
				wchar_t* pcEnd = nullptr;
				int64_t iWidth = static_cast<int64_t>(std::wcstoll(pcValue, &pcEnd, 10));
				int64_t iHeight = 0;
				if (pcEnd != pcValue && (*pcEnd == L'x' || *pcEnd == L'X'))
				{
					iHeight = static_cast<int64_t>(std::wcstoll(pcEnd + 1, &pcEnd, 10));
				}
				if (iWidth < 1 || iWidth > kiMaxDimension || iHeight < 1 || iHeight > kiMaxDimension || *pcEnd != L'\0')
				{
					LOG(kDefault, kError, "Launch option --windowed expects WxH with dimensions in [1, 16384]: {}", std::wstring(pcValue));
					gLaunchOptions.vkWindowedExtent = VkExtent2D {.width = 0, .height = 0};
					bSuccess = false;
				}
				else
				{
					gLaunchOptions.vkWindowedExtent = VkExtent2D {.width = static_cast<uint32_t>(iWidth), .height = static_cast<uint32_t>(iHeight)};
				}
			}
			else
			{
				LOG(kDefault, kWarning, "Launch option --windowed missing value");
			}
		}
#endif
		else
		{
			LOG(kDefault, kWarning, "Unknown launch option: {}", std::wstring(pArgumentValues[i]));
		}
	}

	LocalFree(pArgumentValues);
	return bSuccess;
}

#if defined(BT_CLIENT)
void ShowStartupError(const char* pcText)
{
	if (gLaunchOptions.iAgentPort != 0)
	{
		return;
	}
	std::wstring text = common::Utf8ToWide(pcText);
	std::wstring caption = common::Utf8ToWide(game::kGameName);
	MessageBoxW(nullptr, text.c_str(), caption.c_str(), MB_OK | MB_ICONERROR | MB_SYSTEMMODAL);
}
#endif

common::ScopedHandle AcquireInstanceMutex()
{
	HANDLE handleMutex = CreateMutex(nullptr, TRUE, kpcInstanceMutexName);
	int64_t iError = GetLastError();
	common::ScopedHandle pMutex(handleMutex);
	if (pMutex != nullptr && iError != ERROR_ALREADY_EXISTS)
	{
		return pMutex;
	}

	std::string message = pMutex == nullptr ? std::format("CreateMutex failed: {}", iError) : "Another instance is already running";
	LOG(kDefault, kError, "{}", message);
	// The server shows no dialog and fails fast, so a supervisor or AgentHarness sees the exit.
#if defined(BT_CLIENT)
	ShowStartupError(message.c_str());
#endif
	return nullptr;
}

} // namespace engine
