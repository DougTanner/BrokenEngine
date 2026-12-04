#include "SelfTestRunner.h"

#include "GitTestFixture.h"
#include "ToolCliCommon.h"
// ProcessPriority.h includes no headers; ToolCliCommon.h supplies its standard and Win32 prerequisites.
#include "../../Common/ProcessPriority.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <iostream>
#include <limits>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

namespace toolcli
{

using namespace std::chrono_literals;

enum class SelfTestKind
{
	kPure,
	kGitIntegration,
};

struct SelfTestCase
{
	std::string_view name;
	SelfTestKind eKind = SelfTestKind::kPure;
	bool bRequiresNormalParentPriority = false;
	SelfTestCaseOutcome (*Run)(GitTestFixture* pFixture, bool bWorkerBackgroundActive, SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage) = nullptr;
};

struct SelfTestFailure
{
	int64_t iCaseIndex = 0;
	std::string name;
	std::string message;
};

std::string TrimWhitespace(std::string value)
{
	while (!value.empty() && (value.back() == '\r' || value.back() == '\n' || value.back() == ' ' || value.back() == '\t'))
	{
		value.pop_back();
	}
	int64_t iStart = 0;
	while (iStart < std::ssize(value) && (value.at(static_cast<size_t>(iStart)) == ' ' || value.at(static_cast<size_t>(iStart)) == '\t'))
	{
		++iStart;
	}
	if (iStart > 0)
	{
		value.erase(0, static_cast<size_t>(iStart));
	}
	return value;
}

static SelfTestCaseOutcome TestPurePhysicalCoreCountAndLowPriority([[maybe_unused]] GitTestFixture* pFixture, bool bWorkerBackgroundActive, [[maybe_unused]] SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage)
{
	std::optional<int64_t> optionalCores = common::TryPhysicalCoreCount();
	if (!optionalCores || *optionalCores < 1)
	{
		rFailureMessage = "TryPhysicalCoreCount returned no positive physical core count";
		return SelfTestCaseOutcome::kFailed;
	}

	DWORD uiPriorityClass = ::GetPriorityClass(::GetCurrentProcess());
	if (uiPriorityClass != BELOW_NORMAL_PRIORITY_CLASS)
	{
		rFailureMessage = "expected BELOW_NORMAL_PRIORITY_CLASS on self-test process";
		return SelfTestCaseOutcome::kFailed;
	}

	if (!bWorkerBackgroundActive)
	{
		rFailureMessage = "worker ScopedBackgroundThreadPriority was not active";
		return SelfTestCaseOutcome::kFailed;
	}

	bool bProbeActive = false;
	try
	{
		std::thread probeThread([&bProbeActive]()
		{
			common::ScopedBackgroundThreadPriority backgroundScope;
			bProbeActive = backgroundScope.mbActive;
		});
		probeThread.join();
	}
	catch (const std::system_error& rError)
	{
		rFailureMessage = std::string("failed to launch priority probe thread: ") + rError.what();
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (!bProbeActive)
	{
		rFailureMessage = "ScopedBackgroundThreadPriority failed to activate on probe thread";
		return SelfTestCaseOutcome::kFailed;
	}
	return SelfTestCaseOutcome::kPassed;
}

static SelfTestCaseOutcome TestPureExtendedLengthPathAndQuoting([[maybe_unused]] GitTestFixture* pFixture, [[maybe_unused]] bool bWorkerBackgroundActive, [[maybe_unused]] SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage)
{
	std::filesystem::path normalizedDrive = ExtendedLengthPath(std::filesystem::path(LR"(C:\alpha\beta\..\gamma)"));
	if (normalizedDrive.native() != LR"(\\?\C:\alpha\gamma)")
	{
		rFailureMessage = "ExtendedLengthPath failed to normalize and prefix drive path";
		return SelfTestCaseOutcome::kFailed;
	}

	std::filesystem::path alreadyPrefixed = ExtendedLengthPath(std::filesystem::path(LR"(\\?\C:\already)"));
	if (alreadyPrefixed.native() != LR"(\\?\C:\already)")
	{
		rFailureMessage = "ExtendedLengthPath altered already-prefixed path";
		return SelfTestCaseOutcome::kFailed;
	}

	std::filesystem::path relativePath = ExtendedLengthPath(std::filesystem::path(LR"(relative\path)"));
	if (relativePath.native() != LR"(relative\path)")
	{
		rFailureMessage = "ExtendedLengthPath altered relative path";
		return SelfTestCaseOutcome::kFailed;
	}

	std::filesystem::path networkSharePath = ExtendedLengthPath(std::filesystem::path(LR"(\\server\share\file)"));
	if (networkSharePath.native() != LR"(\\server\share\file)")
	{
		rFailureMessage = "ExtendedLengthPath altered UNC path";
		return SelfTestCaseOutcome::kFailed;
	}

	if (GitTestFixture::StripExtendedPrefix(LR"(\\?\UNC\server\share\path)") != LR"(\\server\share\path)" || GitTestFixture::StripExtendedPrefix(LR"(\\?\unc\server\share\path)") != LR"(\\server\share\path)" || GitTestFixture::StripExtendedPrefix(LR"(\\?\C:\alpha)") != LR"(C:\alpha)")
	{
		rFailureMessage = "StripExtendedPrefix mangled extended drive or UNC prefix";
		return SelfTestCaseOutcome::kFailed;
	}

	std::wstring commandLine = BuildCommandLine({L"tool.exe", L"plain", L"with space", L"quote\"arg"});
	if (commandLine != LR"(tool.exe plain "with space" "quote\"arg")")
	{
		rFailureMessage = "BuildCommandLine produced unexpected quoting";
		return SelfTestCaseOutcome::kFailed;
	}
	return SelfTestCaseOutcome::kPassed;
}

static SelfTestCaseOutcome TestChildLowPriorityFromNormalLauncher([[maybe_unused]] GitTestFixture* pFixture, [[maybe_unused]] bool bWorkerBackgroundActive, [[maybe_unused]] SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage)
{
	if (::GetPriorityClass(::GetCurrentProcess()) != NORMAL_PRIORITY_CLASS)
	{
		rFailureMessage = "normal-priority launcher precondition was not met";
		return SelfTestCaseOutcome::kFailed;
	}

	std::vector<std::wstring> queryArguments
	{
		L"powershell.exe",
		L"-NoProfile",
		L"-NonInteractive",
		L"-Command",
		L"(Get-Process -Id $PID).PriorityClass",
	};

	std::string normalLaunchError;
	RunProcessOptions normalOptions;
	normalOptions.uiFlags = kuiRunProcessKillOnJobClose | kuiRunProcessNoWindow;
	normalOptions.FailureSink = [&normalLaunchError](std::string_view message)
	{
		normalLaunchError = std::string(message);
	};
	std::optional<ProcessResult> optionalNormal = RunProcess(nullptr, queryArguments, normalOptions);
	if (!optionalNormal)
	{
		rFailureMessage = normalLaunchError.empty() ? "failed to launch control normal-priority child" : "failed to launch control normal-priority child: " + normalLaunchError;
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalNormal->uiExitCode != 0)
	{
		rFailureMessage = "control normal-priority child failed to run";
		return SelfTestCaseOutcome::kFailed;
	}
	std::string normalPriority = TrimWhitespace(optionalNormal->output);
	if (normalPriority != "Normal")
	{
		rFailureMessage = "expected Normal priority for control child, got: " + normalPriority;
		return SelfTestCaseOutcome::kFailed;
	}

	std::string lowLaunchError;
	RunProcessOptions lowOptions;
	lowOptions.uiFlags = kuiRunProcessKillOnJobClose | kuiRunProcessNoWindow | kuiRunProcessLowPriority;
	lowOptions.FailureSink = [&lowLaunchError](std::string_view message)
	{
		lowLaunchError = std::string(message);
	};
	std::optional<ProcessResult> optionalLow = RunProcess(nullptr, queryArguments, lowOptions);
	if (!optionalLow)
	{
		rFailureMessage = lowLaunchError.empty() ? "failed to launch low-priority child" : "failed to launch low-priority child: " + lowLaunchError;
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalLow->uiExitCode != 0)
	{
		rFailureMessage = "low-priority child failed to run";
		return SelfTestCaseOutcome::kFailed;
	}
	std::string lowPriority = TrimWhitespace(optionalLow->output);
	if (lowPriority != "BelowNormal")
	{
		rFailureMessage = "expected BelowNormal priority for kuiRunProcessLowPriority child, got: " + lowPriority;
		return SelfTestCaseOutcome::kFailed;
	}
	return SelfTestCaseOutcome::kPassed;
}

static SelfTestCaseOutcome TestConcurrentRunProcessPipeIsolation(GitTestFixture* pFixture, [[maybe_unused]] bool bWorkerBackgroundActive, [[maybe_unused]] SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage)
{
	SECURITY_ATTRIBUTES pipeAttributes
	{
		.nLength = sizeof(SECURITY_ATTRIBUTES),
		.lpSecurityDescriptor = nullptr,
		.bInheritHandle = TRUE,
	};
	HANDLE handleRawPeerRead = INVALID_HANDLE_VALUE;
	HANDLE handleRawPeerWrite = INVALID_HANDLE_VALUE;
	if (::CreatePipe(&handleRawPeerRead, &handleRawPeerWrite, &pipeAttributes, 0) == FALSE)
	{
		rFailureMessage = "CreatePipe failed for peer pipe probe (Windows error " + std::to_string(::GetLastError()) + ")";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	Handle handlePeerRead(handleRawPeerRead);
	Handle handlePeerWrite(handleRawPeerWrite);
	if (::SetHandleInformation(handlePeerRead.Get(), HANDLE_FLAG_INHERIT, 0) == FALSE)
	{
		rFailureMessage = "SetHandleInformation failed for peer pipe read end (Windows error " + std::to_string(::GetLastError()) + ")";
		return SelfTestCaseOutcome::kInfrastructureError;
	}

	std::filesystem::path releasePath = pFixture->mWorkerRoot / L"pipe-isolation-release.flag";
	std::error_code errorCode;
	std::filesystem::remove(ExtendedLengthPath(releasePath), errorCode);

	std::wstring escapedReleasePath;
	for (wchar_t cCharacter : releasePath.wstring())
	{
		escapedReleasePath.push_back(cCharacter);
		if (cCharacter == L'\'')
		{
			escapedReleasePath.push_back(L'\'');
		}
	}
	// Require the child to observe the explicit release file before exiting 0 so a leaked handle
	// that stalls ReadFile until the child's timeout cannot produce a false pass.
	std::wstring slowScript = L"Write-Output 'ready'; [Console]::Out.Flush(); $deadline = [DateTime]::UtcNow.AddSeconds(10); while (-not (Test-Path -LiteralPath '" + escapedReleasePath + L"') -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }; if (-not (Test-Path -LiteralPath '" + escapedReleasePath + L"')) { Write-Output 'timeout'; exit 1 }; Write-Output 'slow'";

	std::atomic<bool> bSlowReady = false;
	std::atomic<bool> bSlowFinished = false;
	bool bSlowSucceeded = false;
	bool bSlowLaunchFailed = false;
	std::string slowError;

	// Launch the slow child while handlePeerWrite is open and inheritable in this process so an
	// unrestricted CreateProcessW would inherit it and stall ReadFile EOF until the slow child exits.
	std::thread slowThread;
	try
	{
		slowThread = std::thread([&]()
		{
			std::string slowLaunchError;
			RunProcessOptions slowOptions;
			slowOptions.uiFlags = kuiRunProcessKillOnJobClose | kuiRunProcessNoWindow | kuiRunProcessLowPriority;
			std::string captured;
			slowOptions.OutputSink = [&](std::span<const char> chunk)
			{
				captured.append(chunk.data(), chunk.size());
				if (captured.contains("ready"))
				{
					bSlowReady.store(true, std::memory_order_release);
				}
			};
			slowOptions.FailureSink = [&slowLaunchError](std::string_view message)
			{
				slowLaunchError = std::string(message);
			};
			std::optional<ProcessResult> optionalSlow = RunProcess(nullptr, {L"powershell.exe", L"-NoProfile", L"-NonInteractive", L"-Command", slowScript}, slowOptions);
			bSlowFinished.store(true, std::memory_order_release);
			if (!optionalSlow)
			{
				bSlowLaunchFailed = true;
				slowError = slowLaunchError.empty() ? "failed to launch slow child process" : "failed to launch slow child process: " + slowLaunchError;
				return;
			}
			if (optionalSlow->uiExitCode != 0 || !captured.contains("slow"))
			{
				slowError = "slow child did not observe release signal before timeout";
				return;
			}
			bSlowSucceeded = true;
		});
	}
	catch (const std::system_error& rError)
	{
		rFailureMessage = std::string("failed to launch pipe isolation probe thread: ") + rError.what();
		return SelfTestCaseOutcome::kInfrastructureError;
	}

	std::chrono::steady_clock::time_point waitDeadline = std::chrono::steady_clock::now() + 10s;
	while (!bSlowReady.load(std::memory_order_acquire) && !bSlowFinished.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < waitDeadline)
	{
		std::this_thread::sleep_for(10ms);
	}

	std::string fastError;
	bool bFastInfrastructureError = false;
	if (!bSlowReady.load(std::memory_order_acquire))
	{
		bFastInfrastructureError = true;
		fastError = bSlowFinished.load(std::memory_order_acquire) ? "slow child exited before signaling readiness" : "timed out waiting for slow child readiness";
	}
	else
	{
		static constexpr char kpcPayload[] = "fast";
		DWORD uiWritten = 0;
		if (::WriteFile(handlePeerWrite.Get(), kpcPayload, static_cast<DWORD>(sizeof(kpcPayload) - 1), &uiWritten, nullptr) == FALSE || uiWritten != static_cast<DWORD>(sizeof(kpcPayload) - 1))
		{
			bFastInfrastructureError = true;
			fastError = "WriteFile failed on peer pipe (Windows error " + std::to_string(::GetLastError()) + ")";
		}
		bool bSlowFinishedBeforeClose = bSlowFinished.load(std::memory_order_acquire);
		handlePeerWrite.Reset();

		if (fastError.empty())
		{
			if (bSlowFinishedBeforeClose)
			{
				bFastInfrastructureError = true;
				fastError = "slow child exited before peer pipe EOF probe could overlap";
			}
			else
			{
				static constexpr int64_t kiExpectedPayloadSize = static_cast<int64_t>(sizeof(kpcPayload) - 1);
				std::string peerOutput;
				char pBuffer[64] {};
				while (std::ssize(peerOutput) < kiExpectedPayloadSize)
				{
					DWORD uiRead = 0;
					DWORD uiToRead = static_cast<DWORD>(kiExpectedPayloadSize - std::ssize(peerOutput));
					if (::ReadFile(handlePeerRead.Get(), pBuffer, uiToRead, &uiRead, nullptr) == FALSE)
					{
						DWORD uiReadError = ::GetLastError();
						if (uiReadError == ERROR_BROKEN_PIPE)
						{
							break;
						}
						bFastInfrastructureError = true;
						fastError = "peer pipe ReadFile ended with Windows error " + std::to_string(uiReadError);
						break;
					}
					if (uiRead > 0)
					{
						peerOutput.append(pBuffer, uiRead);
					}
				}

				if (fastError.empty())
				{
					// Peek the empty pipe directly so an open leaked writer fails immediately without waiting for child timeout.
					DWORD uiBytesAvailable = 0;
					if (::PeekNamedPipe(handlePeerRead.Get(), nullptr, 0, nullptr, &uiBytesAvailable, nullptr) == FALSE)
					{
						DWORD uiPeekError = ::GetLastError();
						if (uiPeekError != ERROR_BROKEN_PIPE)
						{
							bFastInfrastructureError = true;
							fastError = "peer pipe PeekNamedPipe failed with Windows error " + std::to_string(uiPeekError);
						}
						else if (peerOutput != kpcPayload)
						{
							fastError = "peer pipe returned unexpected payload: " + peerOutput;
						}
					}
					else if (uiBytesAvailable == 0)
					{
						fastError = "peer pipe writer handle remained open after parent close";
					}
					else
					{
						DWORD uiExtraToRead = (std::min)(uiBytesAvailable, static_cast<DWORD>(sizeof(pBuffer)));
						DWORD uiExtraRead = 0;
						if (::ReadFile(handlePeerRead.Get(), pBuffer, uiExtraToRead, &uiExtraRead, nullptr) == FALSE)
						{
							DWORD uiExtraError = ::GetLastError();
							if (uiExtraError != ERROR_BROKEN_PIPE)
							{
								bFastInfrastructureError = true;
								fastError = "peer pipe ReadFile ended with Windows error " + std::to_string(uiExtraError);
							}
						}
						else if (uiExtraRead > 0)
						{
							peerOutput.append(pBuffer, uiExtraRead);
						}
						if (fastError.empty())
						{
							fastError = "peer pipe returned unexpected payload: " + peerOutput;
						}
					}
				}
			}
		}
	}

	FileIoResult releaseWriteResult = WriteBinaryFile(releasePath, "release");
	if (!releaseWriteResult.Succeeded() && fastError.empty())
	{
		bFastInfrastructureError = true;
		fastError = "failed to write pipe release signal (Windows error " + std::to_string(releaseWriteResult.uiWindowsError) + ")";
	}
	slowThread.join();
	std::filesystem::remove(ExtendedLengthPath(releasePath), errorCode);

	if (bSlowLaunchFailed)
	{
		rFailureMessage = slowError;
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (!fastError.empty())
	{
		rFailureMessage = fastError;
		return bFastInfrastructureError ? SelfTestCaseOutcome::kInfrastructureError : SelfTestCaseOutcome::kFailed;
	}
	if (!bSlowSucceeded)
	{
		// Peer EOF already completed while the slow child was open, so a later release-wait timeout is scheduling jitter.
		rFailureMessage = slowError;
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	return SelfTestCaseOutcome::kPassed;
}

static bool IsPathLengthWindowsError(int64_t iWindowsError)
{
	return iWindowsError == ERROR_PATH_NOT_FOUND || iWindowsError == ERROR_FILENAME_EXCED_RANGE || iWindowsError == ERROR_INVALID_NAME;
}

static SelfTestCaseOutcome TestExtendedLengthPathDeepDirectory(GitTestFixture* pFixture, [[maybe_unused]] bool bWorkerBackgroundActive, [[maybe_unused]] SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage)
{
	std::filesystem::path topNested = pFixture->mRepositoryPath / L"deep_root";
	std::filesystem::path deepDirectory = topNested;
	for (int64_t i = 0; i < 7; ++i)
	{
		deepDirectory /= L"segment_0123456789_0123456789_0123456789_" + std::to_wstring(i);
	}
	std::filesystem::path deepFile = deepDirectory / L"payload.txt";
	if (std::ssize(deepFile.native()) <= MAX_PATH)
	{
		rFailureMessage = "constructed deep path did not exceed MAX_PATH";
		return SelfTestCaseOutcome::kFailed;
	}

	std::error_code errorCode;
	std::filesystem::create_directories(ExtendedLengthPath(deepDirectory), errorCode);
	if (errorCode)
	{
		rFailureMessage = "failed to create >MAX_PATH directory: " + errorCode.message();
		return IsPathLengthWindowsError(errorCode.value()) ? SelfTestCaseOutcome::kFailed : SelfTestCaseOutcome::kInfrastructureError;
	}

	static constexpr std::string_view kPayload = "deep-path-payload";
	FileIoResult writeResult = WriteBinaryFile(deepFile, kPayload);
	if (!writeResult.Succeeded())
	{
		if (writeResult.eErrorPhase == FileIoErrorPhase::kOpen)
		{
			rFailureMessage = "failed to create >MAX_PATH file (Windows error " + std::to_string(writeResult.uiWindowsError) + ")";
			return IsPathLengthWindowsError(writeResult.uiWindowsError) ? SelfTestCaseOutcome::kFailed : SelfTestCaseOutcome::kInfrastructureError;
		}
		rFailureMessage = "failed to write >MAX_PATH file content (Windows error " + std::to_string(writeResult.uiWindowsError) + ")";
		return SelfTestCaseOutcome::kInfrastructureError;
	}

	std::string content;
	FileIoResult readResult = ReadBinaryFile(deepFile, content);
	if (!readResult.Succeeded())
	{
		if (readResult.eErrorPhase == FileIoErrorPhase::kOpen)
		{
			rFailureMessage = "failed to open >MAX_PATH file for read (Windows error " + std::to_string(readResult.uiWindowsError) + ")";
			return IsPathLengthWindowsError(readResult.uiWindowsError) ? SelfTestCaseOutcome::kFailed : SelfTestCaseOutcome::kInfrastructureError;
		}
		rFailureMessage = "failed to read >MAX_PATH file content (Windows error " + std::to_string(readResult.uiWindowsError) + ")";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (content != kPayload)
	{
		rFailureMessage = "read back unexpected content from >MAX_PATH file";
		return SelfTestCaseOutcome::kFailed;
	}

	std::filesystem::remove_all(ExtendedLengthPath(topNested), errorCode);
	if (errorCode)
	{
		rFailureMessage = "failed to remove >MAX_PATH tree: " + errorCode.message();
		return IsPathLengthWindowsError(errorCode.value()) ? SelfTestCaseOutcome::kFailed : SelfTestCaseOutcome::kInfrastructureError;
	}
	bool bStillExists = std::filesystem::exists(ExtendedLengthPath(topNested), errorCode);
	if (errorCode)
	{
		rFailureMessage = "failed to inspect >MAX_PATH tree after removal: " + errorCode.message();
		return IsPathLengthWindowsError(errorCode.value()) ? SelfTestCaseOutcome::kFailed : SelfTestCaseOutcome::kInfrastructureError;
	}
	if (bStillExists)
	{
		rFailureMessage = ">MAX_PATH tree still existed after removal";
		return SelfTestCaseOutcome::kFailed;
	}
	return SelfTestCaseOutcome::kPassed;
}

static bool ParsePositiveInteger(std::wstring_view text, int64_t& riValue)
{
	if (text.empty())
	{
		return false;
	}
	int64_t iParsed = 0;
	for (wchar_t cDigit : text)
	{
		if (cDigit < L'0' || cDigit > L'9')
		{
			return false;
		}
		int64_t iDigit = static_cast<int64_t>(cDigit - L'0');
		if (iParsed > ((std::numeric_limits<int64_t>::max)() - iDigit) / 10)
		{
			return false;
		}
		iParsed = iParsed * 10 + iDigit;
	}
	if (iParsed < 1)
	{
		return false;
	}
	riValue = iParsed;
	return true;
}

static std::filesystem::path BuildDefaultScratchRoot()
{
	int64_t iLength = ::GetTempPathW(0, nullptr);
	std::wstring tempDirectory(static_cast<size_t>(iLength), L'\0');
	int64_t iWritten = iLength > 0 ? ::GetTempPathW(static_cast<DWORD>(iLength), tempDirectory.data()) : 0;
	if (iWritten == 0)
	{
		return {};
	}
	if (iWritten >= iLength)
	{
		return {};
	}
	tempDirectory.resize(static_cast<size_t>(iWritten));
	uint64_t uiTick = ::GetTickCount64();
	int64_t iProcessId = ::GetCurrentProcessId();
	return std::filesystem::path(tempDirectory) / (L"BrokenEngineSelfTest-" + std::to_wstring(iProcessId) + L"-" + std::to_wstring(uiTick));
}

int64_t RunSelfTestCommand(std::span<const wchar_t* const> argumentValues)
{
	std::optional<std::string> optionalFilter;
	std::optional<int64_t> optionalRequestedWorkers;
	std::optional<std::filesystem::path> optionalScratchRoot;

	for (int64_t i = 2; i < std::ssize(argumentValues); ++i)
	{
		std::wstring_view argument = argumentValues[static_cast<size_t>(i)];
		if (argument == L"--filter")
		{
			if (i + 1 >= std::ssize(argumentValues))
			{
				Fail("--filter requires a value");
				return kiExitFailure;
			}
			optionalFilter = WideToUtf8(argumentValues[static_cast<size_t>(++i)]);
			continue;
		}
		if (argument == L"--workers")
		{
			if (i + 1 >= std::ssize(argumentValues))
			{
				Fail("--workers requires a value");
				return kiExitFailure;
			}
			int64_t iParsedWorkers = 0;
			if (!ParsePositiveInteger(argumentValues[static_cast<size_t>(++i)], iParsedWorkers))
			{
				Fail("--workers must be an integer >= 1");
				return kiExitFailure;
			}
			optionalRequestedWorkers = iParsedWorkers;
			continue;
		}
		if (argument == L"--scratch-root")
		{
			if (i + 1 >= std::ssize(argumentValues))
			{
				Fail("--scratch-root requires a value");
				return kiExitFailure;
			}
			std::wstring_view rawPath = argumentValues[static_cast<size_t>(++i)];
			if (rawPath.empty())
			{
				Fail("--scratch-root must not be empty");
				return kiExitFailure;
			}
			std::error_code errorCode;
			std::filesystem::path resolvedPath = std::filesystem::absolute(ExtendedLengthPath(std::filesystem::path(rawPath)), errorCode);
			if (errorCode)
			{
				Fail("failed to resolve --scratch-root: " + errorCode.message());
				return kiExitFailure;
			}
			optionalScratchRoot = std::filesystem::path(GitTestFixture::StripExtendedPrefix(resolvedPath.native()));
			continue;
		}
		Fail("unknown self-test option: " + WideToUtf8(argument));
		return kiExitFailure;
	}

	static constexpr SelfTestCase kpAllCases[] =
	{
		{.name = "Pure_PhysicalCoreCountAndLowPriority", .eKind = SelfTestKind::kPure, .bRequiresNormalParentPriority = false, .Run = &TestPurePhysicalCoreCountAndLowPriority},
		{.name = "Pure_ExtendedLengthPathAndQuoting", .eKind = SelfTestKind::kPure, .bRequiresNormalParentPriority = false, .Run = &TestPureExtendedLengthPathAndQuoting},
		{.name = "Process_ChildLowPriorityFromNormalLauncher", .eKind = SelfTestKind::kGitIntegration, .bRequiresNormalParentPriority = true, .Run = &TestChildLowPriorityFromNormalLauncher},
		{.name = "Process_ConcurrentPipeIsolation", .eKind = SelfTestKind::kGitIntegration, .bRequiresNormalParentPriority = false, .Run = &TestConcurrentRunProcessPipeIsolation},
		{.name = "Git_RoutingEnvStrippingAndIdentity", .eKind = SelfTestKind::kGitIntegration, .bRequiresNormalParentPriority = false, .Run = &TestGitRoutingEnvironmentStrippingAndIdentity},
		{.name = "Fs_ExtendedLengthPathDeepDirectory", .eKind = SelfTestKind::kGitIntegration, .bRequiresNormalParentPriority = false, .Run = &TestExtendedLengthPathDeepDirectory},
		{.name = "Git_FixtureMutateState", .eKind = SelfTestKind::kGitIntegration, .bRequiresNormalParentPriority = false, .Run = &TestGitFixtureMutateState},
		{.name = "Git_FixtureVerifyResetState", .eKind = SelfTestKind::kGitIntegration, .bRequiresNormalParentPriority = false, .Run = &TestGitFixtureVerifyResetState},
	};

	std::vector<const SelfTestCase*> selectedCases;
	selectedCases.reserve(std::size(kpAllCases));
	for (const SelfTestCase& rCase : kpAllCases)
	{
		if (optionalFilter.has_value() && !rCase.name.contains(*optionalFilter))
		{
			continue;
		}
		selectedCases.push_back(&rCase);
	}

	std::chrono::steady_clock::time_point startTime = std::chrono::steady_clock::now();

	std::vector<SelfTestFailure> failures;
	std::vector<std::string> infrastructureErrors;
	std::mutex failureMutex;
	SelfTestResetProbeState resetProbe;

	// Run any normal-priority launcher check single-threaded before ApplyLowResourcePriorityToCurrentProcess()
	// lowers this process to BELOW_NORMAL_PRIORITY_CLASS.
	std::vector<int64_t> poolCaseIndices;
	poolCaseIndices.reserve(selectedCases.size());
	for (int64_t i = 0; i < std::ssize(selectedCases); ++i)
	{
		const SelfTestCase* pCase = selectedCases.at(static_cast<size_t>(i));
		if (pCase->bRequiresNormalParentPriority)
		{
			if (::GetPriorityClass(::GetCurrentProcess()) != NORMAL_PRIORITY_CLASS && ::SetPriorityClass(::GetCurrentProcess(), NORMAL_PRIORITY_CLASS) == FALSE)
			{
				FailWindows("set normal process priority");
				return kiExitFailure;
			}
			std::string failureMessage;
			SelfTestCaseOutcome eOutcome = pCase->Run(nullptr, false, resetProbe, failureMessage);
			if (eOutcome == SelfTestCaseOutcome::kInfrastructureError)
			{
				Fail(failureMessage);
				return kiExitFailure;
			}
			if (eOutcome == SelfTestCaseOutcome::kFailed)
			{
				failures.push_back(SelfTestFailure {.iCaseIndex = i, .name = std::string(pCase->name), .message = std::move(failureMessage)});
			}
		}
		else
		{
			poolCaseIndices.push_back(i);
		}
	}

	if (!common::ApplyLowResourcePriorityToCurrentProcess())
	{
		Fail("failed to apply low-resource priority to self-test process");
		return kiExitFailure;
	}

	bool bAnyGitIntegration = std::ranges::any_of(poolCaseIndices, [&selectedCases](int64_t iIndex)
	{
		return selectedCases.at(static_cast<size_t>(iIndex))->eKind == SelfTestKind::kGitIntegration;
	});

	bool bCreatedOwnedScratchRoot = false;
	std::filesystem::path effectiveScratchRoot;
	if (bAnyGitIntegration)
	{
		if (optionalScratchRoot.has_value())
		{
			effectiveScratchRoot = *optionalScratchRoot;
			std::filesystem::path extendedScratch = ExtendedLengthPath(effectiveScratchRoot);
			std::error_code errorCode;
			bool bExists = std::filesystem::exists(extendedScratch, errorCode);
			if (errorCode)
			{
				Fail("failed to inspect --scratch-root: " + errorCode.message());
				return kiExitFailure;
			}
			if (bExists)
			{
				bool bIsDirectory = std::filesystem::is_directory(extendedScratch, errorCode);
				if (errorCode || !bIsDirectory)
				{
					Fail("--scratch-root is not a directory");
					return kiExitFailure;
				}
			}
			else
			{
				std::filesystem::create_directories(extendedScratch, errorCode);
				if (errorCode)
				{
					Fail("failed to create --scratch-root: " + errorCode.message());
					return kiExitFailure;
				}
			}
		}
		else
		{
			effectiveScratchRoot = BuildDefaultScratchRoot();
			if (effectiveScratchRoot.empty())
			{
				Fail("failed to resolve temporary scratch directory");
				return kiExitFailure;
			}
			std::error_code errorCode;
			bool bCreated = std::filesystem::create_directory(ExtendedLengthPath(effectiveScratchRoot), errorCode);
			if (errorCode || !bCreated)
			{
				Fail("failed to create temporary scratch directory" + (errorCode ? ": " + errorCode.message() : std::string(" (already exists)")));
				return kiExitFailure;
			}
			bCreatedOwnedScratchRoot = true;
		}
	}

	int64_t iDefaultWorkers = common::TryPhysicalCoreCount().value_or(1i64);
	int64_t iPoolWorkers = poolCaseIndices.empty() ? 0i64 : (std::min)(optionalRequestedWorkers.value_or(iDefaultWorkers), std::ssize(poolCaseIndices));
	std::atomic<int64_t> iNextQueueIndex = 0;
	std::vector<std::thread> workers;
	workers.reserve(static_cast<size_t>(iPoolWorkers));

	for (int64_t iWorker = 0; iWorker < iPoolWorkers; ++iWorker)
	{
		try
		{
			workers.emplace_back([&, iWorker]()
			{
				common::ScopedBackgroundThreadPriority backgroundScope;
				std::optional<GitTestFixture> optionalFixture;
				bool bFixtureUsed = false;

				while (true)
				{
					int64_t iQueueSlot = iNextQueueIndex.fetch_add(1, std::memory_order_relaxed);
					if (iQueueSlot >= std::ssize(poolCaseIndices))
					{
						break;
					}

					int64_t iCaseIndex = poolCaseIndices.at(static_cast<size_t>(iQueueSlot));
					const SelfTestCase* pCase = selectedCases.at(static_cast<size_t>(iCaseIndex));
					std::string failureMessage;
					SelfTestCaseOutcome eOutcome = SelfTestCaseOutcome::kFailed;

					if (pCase->eKind == SelfTestKind::kPure)
					{
						eOutcome = pCase->Run(nullptr, backgroundScope.mbActive, resetProbe, failureMessage);
					}
					else
					{
						if (!optionalFixture.has_value())
						{
							optionalFixture.emplace(effectiveScratchRoot, iWorker);
						}
						std::string fixtureError;
						bool bFixtureReady = bFixtureUsed ? (optionalFixture->Reset(fixtureError) == FixtureOperationResult::kOk) : optionalFixture->EnsureInitialized(fixtureError);
						bFixtureUsed = true;
						if (!bFixtureReady)
						{
							std::scoped_lock lock(failureMutex);
							infrastructureErrors.push_back("fixture setup failed: " + fixtureError);
							break;
						}
						eOutcome = pCase->Run(&(*optionalFixture), backgroundScope.mbActive, resetProbe, failureMessage);
					}

					if (eOutcome == SelfTestCaseOutcome::kInfrastructureError)
					{
						std::scoped_lock lock(failureMutex);
						infrastructureErrors.push_back(std::move(failureMessage));
					}
					else if (eOutcome == SelfTestCaseOutcome::kFailed)
					{
						std::scoped_lock lock(failureMutex);
						failures.push_back(SelfTestFailure {.iCaseIndex = iCaseIndex, .name = std::string(pCase->name), .message = std::move(failureMessage)});
					}
				}

				if (optionalFixture.has_value())
				{
					std::string cleanupError;
					if (!optionalFixture->Cleanup(cleanupError))
					{
						std::scoped_lock lock(failureMutex);
						infrastructureErrors.push_back(std::move(cleanupError));
					}
				}
			});
		}
		catch (const std::system_error& rError)
		{
			iNextQueueIndex.store(std::ssize(poolCaseIndices), std::memory_order_relaxed);
			{
				std::scoped_lock lock(failureMutex);
				infrastructureErrors.push_back(std::string("failed to launch self-test worker thread: ") + rError.what());
			}
			break;
		}
	}

	for (std::thread& rWorker : workers)
	{
		rWorker.join();
	}

	if (bCreatedOwnedScratchRoot)
	{
		std::string cleanupError;
		if (!GitTestFixture::RemoveDirectoryTree(effectiveScratchRoot, cleanupError))
		{
			infrastructureErrors.push_back(std::move(cleanupError));
		}
	}

	if (!infrastructureErrors.empty())
	{
		for (const std::string& rError : infrastructureErrors)
		{
			Fail(rError);
		}
		return kiExitFailure;
	}

	std::ranges::sort(failures, [](const SelfTestFailure& rLeft, const SelfTestFailure& rRight)
	{
		return rLeft.iCaseIndex < rRight.iCaseIndex;
	});

	int64_t iDurationMilliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startTime).count();
	int64_t iCaseCount = std::ssize(selectedCases);
	int64_t iFailCount = std::ssize(failures);
	int64_t iPassCount = iCaseCount - iFailCount;

	nlohmann::json failuresJson = nlohmann::json::array();
	for (const SelfTestFailure& rFailure : failures)
	{
		failuresJson.push_back({{"name", rFailure.name}, {"message", rFailure.message}});
	}

	nlohmann::json outputJson =
	{
		{"schemaVersion", "broken-engine-self-test/v1"},
		{"status", iFailCount == 0 ? "pass" : "fail"},
		{"caseCount", iCaseCount},
		{"passCount", iPassCount},
		{"failCount", iFailCount},
		{"durationMs", iDurationMilliseconds},
		{"workers", iPoolWorkers},
		{"failures", std::move(failuresJson)},
	};
	std::cout << outputJson.dump() << '\n';
	return iFailCount == 0 ? kiExitOk : kiExitStateConflict;
}

} // namespace toolcli
