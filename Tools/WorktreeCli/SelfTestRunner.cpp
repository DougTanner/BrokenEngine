#include "SelfTestRunner.h"

#include "GitTestFixture.h"
#include "ToolCliCommon.h"
// ProcessPriority.h includes no headers; ToolCliCommon.h supplies its standard and Win32 prerequisites.
#include "../../Common/ProcessPriority.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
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

enum class SelfTestCaseOutcome
{
	kPassed,
	kFailed,
	kInfrastructureError,
};

struct SelfTestDirectoryIdentity
{
	DWORD uiVolumeSerial = 0;
	DWORD uiFileIndexHigh = 0;
	DWORD uiFileIndexLow = 0;
};

struct SelfTestResetProbeState
{
	std::mutex mutex;
	bool bRecorded = false;
	int64_t iWorkerIndex = -1;
	SelfTestDirectoryIdentity gitDirectoryIdentity {};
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

static std::string TrimWhitespace(std::string value)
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

static bool QueryDirectoryIdentity(const std::filesystem::path& rDirectory, SelfTestDirectoryIdentity& rIdentity, std::string& rError)
{
	std::filesystem::path extendedPath = ExtendedLengthPath(rDirectory);
	Handle handleDirectory(::CreateFileW(extendedPath.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
	if (!handleDirectory.IsValid())
	{
		rError = "CreateFileW failed for directory identity check (Windows error " + std::to_string(::GetLastError()) + ")";
		return false;
	}
	BY_HANDLE_FILE_INFORMATION fileInfo {};
	if (::GetFileInformationByHandle(handleDirectory.Get(), &fileInfo) == FALSE)
	{
		rError = "GetFileInformationByHandle failed (Windows error " + std::to_string(::GetLastError()) + ")";
		return false;
	}
	rIdentity.uiVolumeSerial = fileInfo.dwVolumeSerialNumber;
	rIdentity.uiFileIndexHigh = fileInfo.nFileIndexHigh;
	rIdentity.uiFileIndexLow = fileInfo.nFileIndexLow;
	return true;
}

static bool SameDirectoryIdentity(const SelfTestDirectoryIdentity& rLeft, const SelfTestDirectoryIdentity& rRight)
{
	return rLeft.uiVolumeSerial == rRight.uiVolumeSerial && rLeft.uiFileIndexHigh == rRight.uiFileIndexHigh && rLeft.uiFileIndexLow == rRight.uiFileIndexLow;
}

static bool WriteTextFile(const std::filesystem::path& rPath, std::string_view content, std::string& rError)
{
	std::error_code errorCode;
	std::filesystem::create_directories(ExtendedLengthPath(rPath.parent_path()), errorCode);
	if (errorCode)
	{
		rError = "failed to create parent directories: " + errorCode.message();
		return false;
	}
	std::ofstream stream(ExtendedLengthPath(rPath), std::ios::binary | std::ios::trunc);
	if (!stream.is_open())
	{
		rError = "failed to open file for write";
		return false;
	}
	stream.write(content.data(), static_cast<std::streamsize>(content.size()));
	stream.close();
	if (!stream)
	{
		rError = "failed to write file content";
		return false;
	}
	return true;
}

static SelfTestCaseOutcome VerifyFixtureCleanState(const GitTestFixture& rFixture, std::string& rFailureMessage)
{
	std::optional<ProcessResult> optionalHooksPath = rFixture.RunGit({L"config", L"--get", L"core.hooksPath"});
	if (!optionalHooksPath)
	{
		rFailureMessage = "failed to launch git config --get core.hooksPath";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalHooksPath->uiExitCode == 0)
	{
		rFailureMessage = "core.hooksPath leaked across reset";
		return SelfTestCaseOutcome::kFailed;
	}

	std::optional<ProcessResult> optionalLeakedConfig = rFixture.RunGit({L"config", L"--get", L"selftest.leaked"});
	if (!optionalLeakedConfig)
	{
		rFailureMessage = "failed to launch git config --get selftest.leaked";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalLeakedConfig->uiExitCode == 0)
	{
		rFailureMessage = "selftest.leaked config leaked across reset";
		return SelfTestCaseOutcome::kFailed;
	}

	std::error_code errorCode;
	if (std::filesystem::exists(ExtendedLengthPath(rFixture.mRepositoryPath / L"Temp" / L"hooks"), errorCode))
	{
		rFailureMessage = "Temp/hooks leaked across reset";
		return SelfTestCaseOutcome::kFailed;
	}
	if (errorCode)
	{
		rFailureMessage = "failed to inspect Temp/hooks: " + errorCode.message();
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (std::filesystem::exists(ExtendedLengthPath(rFixture.mRepositoryPath / L"untracked.txt"), errorCode))
	{
		rFailureMessage = "untracked.txt leaked across reset";
		return SelfTestCaseOutcome::kFailed;
	}
	if (errorCode)
	{
		rFailureMessage = "failed to inspect untracked.txt: " + errorCode.message();
		return SelfTestCaseOutcome::kInfrastructureError;
	}

	std::optional<ProcessResult> optionalBranch = rFixture.RunGit({L"branch", L"--show-current"});
	if (!optionalBranch)
	{
		rFailureMessage = "failed to launch git branch --show-current";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalBranch->uiExitCode != 0 || TrimWhitespace(optionalBranch->output) != "main")
	{
		rFailureMessage = "expected branch main after reset";
		return SelfTestCaseOutcome::kFailed;
	}

	std::optional<ProcessResult> optionalHead = rFixture.RunGit({L"rev-parse", L"HEAD"});
	if (!optionalHead)
	{
		rFailureMessage = "failed to launch git rev-parse HEAD";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalHead->uiExitCode != 0 || TrimWhitespace(optionalHead->output) != rFixture.mSeedCommit)
	{
		rFailureMessage = "HEAD did not match seed commit after reset";
		return SelfTestCaseOutcome::kFailed;
	}

	std::optional<ProcessResult> optionalRefs = rFixture.RunGit({L"for-each-ref", L"--include-root-refs", L"--format=%(refname)"});
	if (!optionalRefs)
	{
		rFailureMessage = "failed to launch git for-each-ref";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalRefs->uiExitCode != 0)
	{
		rFailureMessage = "git for-each-ref failed after reset";
		return SelfTestCaseOutcome::kFailed;
	}
	std::vector<std::string> refs;
	std::istringstream refStream(optionalRefs->output);
	std::string line;
	while (std::getline(refStream, line))
	{
		line = TrimWhitespace(std::move(line));
		if (!line.empty())
		{
			refs.push_back(std::move(line));
		}
	}
	std::ranges::sort(refs);
	if (std::ssize(refs) != 2 || refs.at(0) != "HEAD" || refs.at(1) != "refs/heads/main")
	{
		rFailureMessage = "non-seed refs remained after reset";
		return SelfTestCaseOutcome::kFailed;
	}

	std::optional<ProcessResult> optionalWorktrees = rFixture.RunGit({L"worktree", L"list", L"--porcelain"});
	if (!optionalWorktrees)
	{
		rFailureMessage = "failed to launch git worktree list --porcelain";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalWorktrees->uiExitCode != 0)
	{
		rFailureMessage = "git worktree list --porcelain failed after reset";
		return SelfTestCaseOutcome::kFailed;
	}
	int64_t iWorktreeCount = 0;
	std::istringstream worktreeStream(optionalWorktrees->output);
	while (std::getline(worktreeStream, line))
	{
		if (line.starts_with("worktree "))
		{
			++iWorktreeCount;
		}
	}
	if (iWorktreeCount != 1)
	{
		rFailureMessage = "linked worktree remained after reset";
		return SelfTestCaseOutcome::kFailed;
	}

	static constexpr std::wstring_view kpReflogTargets[] = {L"HEAD", L"refs/heads/main"};
	for (std::wstring_view target : kpReflogTargets)
	{
		std::optional<ProcessResult> optionalReflog = rFixture.RunGit({L"log", L"-g", L"--format=%gs", std::wstring(target)});
		if (!optionalReflog)
		{
			rFailureMessage = "failed to launch git log -g for " + WideToUtf8(target);
			return SelfTestCaseOutcome::kInfrastructureError;
		}
		if (optionalReflog->uiExitCode != 0)
		{
			rFailureMessage = "git log -g failed after reset for " + WideToUtf8(target);
			return SelfTestCaseOutcome::kFailed;
		}
		std::vector<std::string> reflogEntries;
		std::istringstream reflogStream(optionalReflog->output);
		while (std::getline(reflogStream, line))
		{
			line = TrimWhitespace(std::move(line));
			if (!line.empty())
			{
				reflogEntries.push_back(std::move(line));
			}
		}
		if (std::ssize(reflogEntries) != 1 || reflogEntries.at(0) != "commit (initial): seed")
		{
			rFailureMessage = "reflog leaked across reset for " + WideToUtf8(target);
			return SelfTestCaseOutcome::kFailed;
		}
	}
	return SelfTestCaseOutcome::kPassed;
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
				std::string peerOutput;
				char pBuffer[64] {};
				DWORD uiRead = 0;
				while (::ReadFile(handlePeerRead.Get(), pBuffer, sizeof(pBuffer), &uiRead, nullptr) != FALSE)
				{
					if (uiRead > 0)
					{
						peerOutput.append(pBuffer, uiRead);
					}
				}
				int64_t iReadError = ::GetLastError();
				bool bSlowDoneNow = bSlowFinished.load(std::memory_order_acquire);
				if (iReadError != ERROR_BROKEN_PIPE)
				{
					bFastInfrastructureError = true;
					fastError = "peer pipe ReadFile ended with Windows error " + std::to_string(iReadError);
				}
				else if (peerOutput != "fast")
				{
					fastError = "peer pipe returned unexpected payload: " + peerOutput;
				}
				else if (bSlowDoneNow)
				{
					fastError = "peer pipe ReadFile stalled until slow child exited";
				}
			}
		}
	}

	std::string releaseError;
	if (!WriteTextFile(releasePath, "release", releaseError) && fastError.empty())
	{
		bFastInfrastructureError = true;
		fastError = "failed to write pipe release signal: " + releaseError;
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

static std::filesystem::path GetCurrentExecutablePath(std::string& rError)
{
	std::wstring buffer(32'768, L'\0');
	int64_t iLength = ::GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
	if (iLength == 0 || iLength >= std::ssize(buffer))
	{
		rError = "GetModuleFileNameW failed (Windows error " + std::to_string(::GetLastError()) + ")";
		return {};
	}
	buffer.resize(static_cast<size_t>(iLength));
	return std::filesystem::path(std::move(buffer));
}

static SelfTestCaseOutcome TestGitRoutingEnvironmentStrippingAndIdentity(GitTestFixture* pFixture, [[maybe_unused]] bool bWorkerBackgroundActive, [[maybe_unused]] SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage)
{
	RunProcessOptions gitOptions = GitTestFixture::BuildGitRunOptions();
	static constexpr std::wstring_view kpStrippedVariables[] =
	{
		L"GIT_DIR",
		L"GIT_WORK_TREE",
		L"GIT_COMMON_DIR",
		L"GIT_INDEX_FILE",
		L"GIT_OBJECT_DIRECTORY",
		L"GIT_ALTERNATE_OBJECT_DIRECTORIES",
		L"GIT_NAMESPACE",
		L"GIT_CONFIG",
		L"GIT_CONFIG_PARAMETERS",
		L"GIT_CONFIG_COUNT",
		L"GIT_TEMPLATE_DIR",
		L"GIT_QUARANTINE_PATH",
		L"GIT_SHALLOW_FILE",
		L"GIT_GRAFT_FILE",
		L"GIT_DEFAULT_REF_FORMAT",
	};
	for (std::wstring_view variableName : kpStrippedVariables)
	{
		bool bStripped = std::ranges::any_of(gitOptions.environmentOverrides, [variableName](const std::pair<std::wstring, std::optional<std::wstring>>& rEntry)
		{
			return rEntry.first == variableName && !rEntry.second.has_value();
		});
		if (!bStripped)
		{
			rFailureMessage = "BuildGitRunOptions missing strip entry for " + WideToUtf8(variableName);
			return SelfTestCaseOutcome::kFailed;
		}
	}

	std::string environmentLaunchError;
	RunProcessOptions environmentOptions;
	environmentOptions.uiFlags = kuiRunProcessKillOnJobClose | kuiRunProcessNoWindow | kuiRunProcessLowPriority;
	environmentOptions.environmentOverrides =
	{
		{L"TEMP", std::nullopt},
		{L"BROKEN_ENGINE_SELFTEST_ENV", std::wstring(L"override_ok")},
	};
	environmentOptions.FailureSink = [&environmentLaunchError](std::string_view message)
	{
		environmentLaunchError = std::string(message);
	};
	std::optional<ProcessResult> optionalEnvironment = RunProcess(nullptr, {L"cmd.exe", L"/d", L"/c", L"if defined TEMP (echo TEMP_LEAKED) else (echo TEMP_STRIPPED)& echo %BROKEN_ENGINE_SELFTEST_ENV%"}, environmentOptions);
	if (!optionalEnvironment)
	{
		rFailureMessage = environmentLaunchError.empty() ? "failed to launch environment override probe process" : "failed to launch environment override probe process: " + environmentLaunchError;
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalEnvironment->uiExitCode != 0)
	{
		rFailureMessage = "environment override probe process failed";
		return SelfTestCaseOutcome::kFailed;
	}
	if (!optionalEnvironment->output.contains("TEMP_STRIPPED") || !optionalEnvironment->output.contains("override_ok"))
	{
		rFailureMessage = "environment override/removal did not take effect: " + TrimWhitespace(optionalEnvironment->output);
		return SelfTestCaseOutcome::kFailed;
	}

	std::string executableError;
	std::filesystem::path executablePath = GetCurrentExecutablePath(executableError);
	if (executablePath.empty())
	{
		rFailureMessage = executableError;
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	std::filesystem::path poisonConfigPath = pFixture->mWorkerRoot / L"poison-gitconfig";
	std::string writeError;
	if (!WriteTextFile(poisonConfigPath, "[core]\n\thooksPath = poisoned-hooks\n", writeError))
	{
		rFailureMessage = "failed to write poison gitconfig: " + writeError;
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	std::filesystem::path nestedScratchPath = pFixture->mWorkerRoot / L"ns";

	std::string childLaunchError;
	RunProcessOptions poisonedOptions;
	poisonedOptions.uiFlags = kuiRunProcessKillOnJobClose | kuiRunProcessNoWindow | kuiRunProcessLowPriority;
	poisonedOptions.environmentOverrides =
	{
		{L"GIT_DIR", (pFixture->mWorkerRoot / L"bogus-git-dir").wstring()},
		{L"GIT_WORK_TREE", (pFixture->mWorkerRoot / L"bogus-work-tree").wstring()},
		{L"GIT_CONFIG", poisonConfigPath.wstring()},
		{L"GIT_CONFIG_GLOBAL", poisonConfigPath.wstring()},
		{L"GIT_QUARANTINE_PATH", (pFixture->mWorkerRoot / L"bogus-quarantine").wstring()},
	};
	poisonedOptions.FailureSink = [&childLaunchError](std::string_view message)
	{
		childLaunchError = std::string(message);
	};
	std::vector<std::wstring> childArguments
	{
		executablePath.wstring(),
		L"self-test",
		L"--filter",
		L"Git_FixtureVerifyResetState",
		L"--workers",
		L"1",
		L"--scratch-root",
		nestedScratchPath.wstring(),
	};
	std::optional<ProcessResult> optionalChild = RunProcess(&executablePath, childArguments, poisonedOptions);

	std::string cleanupError;
	GitTestFixture::RemoveDirectoryTree(nestedScratchPath, cleanupError);
	std::error_code removeCode;
	std::filesystem::remove(ExtendedLengthPath(poisonConfigPath), removeCode);

	if (!optionalChild)
	{
		rFailureMessage = childLaunchError.empty() ? "failed to launch nested fixture self-test" : "failed to launch nested fixture self-test: " + childLaunchError;
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalChild->uiExitCode == static_cast<DWORD>(kiExitFailure))
	{
		std::string trimmedChildOutput = TrimWhitespace(optionalChild->output);
		rFailureMessage = "nested fixture self-test exited with infrastructure error" + (trimmedChildOutput.empty() ? std::string() : ": " + trimmedChildOutput);
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalChild->uiExitCode != 0)
	{
		rFailureMessage = "fixture self-test failed under inherited GIT_DIR/GIT_WORK_TREE/GIT_CONFIG: " + TrimWhitespace(optionalChild->output);
		return SelfTestCaseOutcome::kFailed;
	}
	nlohmann::json childJson = nlohmann::json::parse(optionalChild->output, nullptr, false);
	if (childJson.is_discarded() || childJson.value("status", std::string()) != "pass" || childJson.value("caseCount", 0) != 1)
	{
		rFailureMessage = "unexpected JSON from poisoned-env fixture self-test: " + TrimWhitespace(optionalChild->output);
		return SelfTestCaseOutcome::kFailed;
	}

	std::string identityError;
	FixtureOperationResult eIdentityResult = pFixture->VerifyIdentity(identityError);
	if (eIdentityResult != FixtureOperationResult::kOk)
	{
		rFailureMessage = "fixture identity verification failed: " + identityError;
		return eIdentityResult == FixtureOperationResult::kInfrastructureError ? SelfTestCaseOutcome::kInfrastructureError : SelfTestCaseOutcome::kFailed;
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

	std::ofstream writeStream(ExtendedLengthPath(deepFile), std::ios::binary | std::ios::trunc);
	if (!writeStream.is_open())
	{
		int64_t iError = ::GetLastError();
		rFailureMessage = "failed to create >MAX_PATH file (Windows error " + std::to_string(iError) + ")";
		return IsPathLengthWindowsError(iError) ? SelfTestCaseOutcome::kFailed : SelfTestCaseOutcome::kInfrastructureError;
	}
	static constexpr std::string_view kPayload = "deep-path-payload";
	writeStream.write(kPayload.data(), static_cast<std::streamsize>(kPayload.size()));
	writeStream.close();
	if (!writeStream)
	{
		rFailureMessage = "failed to write >MAX_PATH file content";
		return SelfTestCaseOutcome::kInfrastructureError;
	}

	std::ifstream readStream(ExtendedLengthPath(deepFile), std::ios::binary);
	if (!readStream.is_open())
	{
		int64_t iError = ::GetLastError();
		rFailureMessage = "failed to open >MAX_PATH file for read (Windows error " + std::to_string(iError) + ")";
		return IsPathLengthWindowsError(iError) ? SelfTestCaseOutcome::kFailed : SelfTestCaseOutcome::kInfrastructureError;
	}
	std::string content;
	std::getline(readStream, content);
	readStream.close();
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

static SelfTestCaseOutcome MutateFixture(GitTestFixture& rFixture, std::string& rFailureMessage)
{
	std::string writeError;
	if (!WriteTextFile(rFixture.mRepositoryPath / L"Temp" / L"hooks" / L"pre-commit", "#!/bin/sh\nexit 1\n", writeError))
	{
		rFailureMessage = "failed to create Temp/hooks/pre-commit: " + writeError;
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (!WriteTextFile(rFixture.mRepositoryPath / L"untracked.txt", "leaked", writeError))
	{
		rFailureMessage = "failed to create untracked.txt: " + writeError;
		return SelfTestCaseOutcome::kInfrastructureError;
	}

	std::optional<ProcessResult> optionalHooksConfig = rFixture.RunGit({L"config", L"core.hooksPath", L"Temp/hooks"});
	if (!optionalHooksConfig)
	{
		rFailureMessage = "failed to launch git config core.hooksPath";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalHooksConfig->uiExitCode != 0)
	{
		rFailureMessage = "git config core.hooksPath failed";
		return SelfTestCaseOutcome::kFailed;
	}
	std::optional<ProcessResult> optionalCustomConfig = rFixture.RunGit({L"config", L"selftest.leaked", L"true"});
	if (!optionalCustomConfig)
	{
		rFailureMessage = "failed to launch git config selftest.leaked";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalCustomConfig->uiExitCode != 0)
	{
		rFailureMessage = "git config selftest.leaked failed";
		return SelfTestCaseOutcome::kFailed;
	}
	std::optional<ProcessResult> optionalBranch = rFixture.RunGit({L"checkout", L"-b", L"leaked-branch"});
	if (!optionalBranch)
	{
		rFailureMessage = "failed to launch git checkout -b leaked-branch";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalBranch->uiExitCode != 0)
	{
		rFailureMessage = "git checkout -b leaked-branch failed";
		return SelfTestCaseOutcome::kFailed;
	}
	std::optional<ProcessResult> optionalTag = rFixture.RunGit({L"tag", L"leaked-tag"});
	if (!optionalTag)
	{
		rFailureMessage = "failed to launch git tag leaked-tag";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalTag->uiExitCode != 0)
	{
		rFailureMessage = "git tag leaked-tag failed";
		return SelfTestCaseOutcome::kFailed;
	}
	std::optional<ProcessResult> optionalWorktreeRef = rFixture.RunGit({L"update-ref", L"refs/worktree/leaked", L"HEAD"});
	if (!optionalWorktreeRef)
	{
		rFailureMessage = "failed to launch git update-ref refs/worktree/leaked";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalWorktreeRef->uiExitCode != 0)
	{
		rFailureMessage = "git update-ref refs/worktree/leaked failed";
		return SelfTestCaseOutcome::kFailed;
	}
	std::filesystem::path linkedWorktreePath = rFixture.mWorkerRoot / L"leaked-wt";
	std::optional<ProcessResult> optionalAddWorktree = rFixture.RunGit({L"worktree", L"add", linkedWorktreePath.wstring(), L"-b", L"leaked-wt-branch"});
	if (!optionalAddWorktree)
	{
		rFailureMessage = "failed to launch git worktree add";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (optionalAddWorktree->uiExitCode != 0)
	{
		rFailureMessage = "git worktree add failed";
		return SelfTestCaseOutcome::kFailed;
	}
	return SelfTestCaseOutcome::kPassed;
}

static SelfTestCaseOutcome TestGitFixtureMutateState(GitTestFixture* pFixture, [[maybe_unused]] bool bWorkerBackgroundActive, SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage)
{
	SelfTestDirectoryIdentity identity {};
	if (!QueryDirectoryIdentity(pFixture->mRepositoryPath / L".git", identity, rFailureMessage))
	{
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	{
		std::scoped_lock lock(rResetProbe.mutex);
		rResetProbe.bRecorded = true;
		rResetProbe.iWorkerIndex = pFixture->miWorkerIndex;
		rResetProbe.gitDirectoryIdentity = identity;
	}
	return MutateFixture(*pFixture, rFailureMessage);
}

static SelfTestCaseOutcome TestGitFixtureVerifyResetState(GitTestFixture* pFixture, [[maybe_unused]] bool bWorkerBackgroundActive, SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage)
{
	SelfTestDirectoryIdentity currentIdentity {};
	if (!QueryDirectoryIdentity(pFixture->mRepositoryPath / L".git", currentIdentity, rFailureMessage))
	{
		return SelfTestCaseOutcome::kInfrastructureError;
	}

	bool bSharedWorkerWithMutate = false;
	SelfTestDirectoryIdentity recordedIdentity {};
	{
		std::scoped_lock lock(rResetProbe.mutex);
		if (rResetProbe.bRecorded && rResetProbe.iWorkerIndex == pFixture->miWorkerIndex)
		{
			bSharedWorkerWithMutate = true;
			recordedIdentity = rResetProbe.gitDirectoryIdentity;
		}
	}

	if (bSharedWorkerWithMutate && !SameDirectoryIdentity(currentIdentity, recordedIdentity))
	{
		rFailureMessage = ".git directory identity changed across sequential cases on the same worker";
		return SelfTestCaseOutcome::kFailed;
	}

	SelfTestCaseOutcome eCleanOutcome = VerifyFixtureCleanState(*pFixture, rFailureMessage);
	if (eCleanOutcome != SelfTestCaseOutcome::kPassed)
	{
		return eCleanOutcome;
	}

	if (!bSharedWorkerWithMutate)
	{
		SelfTestCaseOutcome eMutateOutcome = MutateFixture(*pFixture, rFailureMessage);
		if (eMutateOutcome != SelfTestCaseOutcome::kPassed)
		{
			return eMutateOutcome;
		}
		std::string resetError;
		FixtureOperationResult eResetResult = pFixture->Reset(resetError);
		if (eResetResult != FixtureOperationResult::kOk)
		{
			rFailureMessage = "GitTestFixture::Reset failed: " + resetError;
			return eResetResult == FixtureOperationResult::kInfrastructureError ? SelfTestCaseOutcome::kInfrastructureError : SelfTestCaseOutcome::kFailed;
		}
		SelfTestDirectoryIdentity afterResetIdentity {};
		if (!QueryDirectoryIdentity(pFixture->mRepositoryPath / L".git", afterResetIdentity, rFailureMessage))
		{
			return SelfTestCaseOutcome::kInfrastructureError;
		}
		if (!SameDirectoryIdentity(currentIdentity, afterResetIdentity))
		{
			rFailureMessage = ".git directory identity changed across explicit Reset()";
			return SelfTestCaseOutcome::kFailed;
		}
		return VerifyFixtureCleanState(*pFixture, rFailureMessage);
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
