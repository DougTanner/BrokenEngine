#include "GitTestFixture.h"

#include "SelfTestRunner.h"

#include <algorithm>
#include <atomic>
#include <sstream>
#include <system_error>

namespace toolcli
{

static std::atomic<int64_t> siFixtureCounter = 0;
constexpr std::string_view kCrossRootRefusalError = "refusing to remove linked worktree outside worker scratch root";

std::wstring GitTestFixture::StripExtendedPrefix(std::wstring value)
{
	if (value.size() >= 8 && ToLowerInvariant(value.substr(0, 8)) == LR"(\\?\unc\)")
	{
		value.replace(0, 8, LR"(\\)");
	}
	else if (value.starts_with(LR"(\\?\)"))
	{
		value.erase(0, 4);
	}
	return value;
}

static std::wstring NormalizePathForComparison(const std::filesystem::path& rPath)
{
	std::error_code errorCode;
	std::filesystem::path canonicalPath = std::filesystem::weakly_canonical(ExtendedLengthPath(rPath), errorCode);
	std::filesystem::path normalized = errorCode ? rPath.lexically_normal() : canonicalPath;
	normalized.make_preferred();
	std::wstring result = GitTestFixture::StripExtendedPrefix(normalized.native());
	while (result.size() > 3 && result.back() == L'\\')
	{
		result.pop_back();
	}
	return ToLowerInvariant(std::move(result));
}

static bool PathIsInsideDirectory(std::wstring_view normalizedChild, std::wstring_view normalizedParent)
{
	return normalizedChild.size() > normalizedParent.size() && normalizedChild.starts_with(normalizedParent)
	    && normalizedChild.at(normalizedParent.size()) == L'\\';
}

GitTestFixture::GitTestFixture(std::filesystem::path scratchRoot, int64_t iWorkerIndex) :
	miWorkerIndex(iWorkerIndex),
	mScratchRoot(std::move(scratchRoot))
{
}

GitTestFixture::~GitTestFixture()
{
	std::string ignoredError;
	Cleanup(ignoredError);
}

bool GitTestFixture::Cleanup(std::string& rError)
{
	if ((muiStateFlags & kuiStateOwnsWorkerRoot) == 0)
	{
		return true;
	}
	if (!RemoveDirectoryTree(mWorkerRoot, rError))
	{
		return false;
	}
	muiStateFlags &= ~kuiStateOwnsWorkerRoot;
	return true;
}

const std::vector<GitTestFixture::SeedGitFile>& GitTestFixture::GetSeedGitFiles() const
{
	return mSeedGitFiles;
}

RunProcessOptions GitTestFixture::BuildGitRunOptions()
{
	RunProcessOptions options;
	options.uiFlags = kuiRunProcessKillOnJobClose | kuiRunProcessNoWindow | kuiRunProcessLowPriority;
	options.removedEnvironmentPrefix = L"GIT_";
	options.environmentOverrides =
	{
		{L"GIT_CONFIG_GLOBAL", std::wstring(L"NUL")},
		{L"GIT_CONFIG_SYSTEM", std::wstring(L"NUL")},
		{L"GIT_CONFIG_NOSYSTEM", std::wstring(L"1")},
		{L"GIT_OPTIONAL_LOCKS", std::wstring(L"0")},
		{L"GIT_AUTHOR_NAME", std::wstring(L"BrokenEngine SelfTest")},
		{L"GIT_AUTHOR_EMAIL", std::wstring(L"selftest@brokenengine.local")},
		{L"GIT_COMMITTER_NAME", std::wstring(L"BrokenEngine SelfTest")},
		{L"GIT_COMMITTER_EMAIL", std::wstring(L"selftest@brokenengine.local")},
	};
	return options;
}

bool GitTestFixture::RemoveDirectoryTree(const std::filesystem::path& rDirectory, std::string& rError)
{
	std::filesystem::path extendedRoot = ExtendedLengthPath(rDirectory);
	std::error_code errorCode;
	if (!std::filesystem::exists(extendedRoot, errorCode))
	{
		if (errorCode)
		{
			rError = "failed to inspect scratch directory: " + errorCode.message();
			return false;
		}
		return true;
	}

	std::filesystem::remove_all(extendedRoot, errorCode);
	if (errorCode)
	{
		rError = "failed to remove scratch directory: " + errorCode.message();
		return false;
	}
	return true;
}

std::optional<ProcessResult> GitTestFixture::RunGit(const std::vector<std::wstring>& rArguments) const
{
	std::vector<std::wstring> arguments;
	arguments.reserve(rArguments.size() + 2);
	arguments.emplace_back(L"-C");
	arguments.emplace_back(mRepositoryPath.wstring());
	arguments.append_range(rArguments);
	return RunGitWithOptions(arguments, BuildGitRunOptions());
}

FixtureOperationResult GitTestFixture::VerifyIdentity(std::string& rError) const
{
	auto RunIdentityQuery = [this, &rError](std::wstring_view flag, std::string& rOutput) -> FixtureOperationResult
	{
		std::optional<ProcessResult> optionalResult = RunGit({L"rev-parse", std::wstring(flag)});
		if (!optionalResult)
		{
			rError = "failed to launch git rev-parse " + WideToUtf8(flag) + " during fixture identity check";
			return FixtureOperationResult::kInfrastructureError;
		}
		if (optionalResult->uiExitCode != 0)
		{
			rError = "git rev-parse " + WideToUtf8(flag) + " failed during fixture identity check";
			return FixtureOperationResult::kFailed;
		}
		rOutput = TrimLineEndings(std::move(optionalResult->output));
		return FixtureOperationResult::kOk;
	};

	std::string topLevelOutput;
	FixtureOperationResult eResult = RunIdentityQuery(L"--show-toplevel", topLevelOutput);
	if (eResult != FixtureOperationResult::kOk)
	{
		return eResult;
	}
	std::string gitDirOutput;
	eResult = RunIdentityQuery(L"--git-dir", gitDirOutput);
	if (eResult != FixtureOperationResult::kOk)
	{
		return eResult;
	}
	std::string gitCommonDirOutput;
	eResult = RunIdentityQuery(L"--git-common-dir", gitCommonDirOutput);
	if (eResult != FixtureOperationResult::kOk)
	{
		return eResult;
	}

	std::filesystem::path topLevelPath(Utf8ToWide(topLevelOutput));
	std::filesystem::path gitDirPath(Utf8ToWide(gitDirOutput));
	if (gitDirPath.is_relative())
	{
		gitDirPath = mRepositoryPath / gitDirPath;
	}
	std::filesystem::path gitCommonDirPath(Utf8ToWide(gitCommonDirOutput));
	if (gitCommonDirPath.is_relative())
	{
		gitCommonDirPath = mRepositoryPath / gitCommonDirPath;
	}

	std::wstring normalizedWorkerRoot = NormalizePathForComparison(mWorkerRoot);
	std::wstring normalizedRepository = NormalizePathForComparison(mRepositoryPath);
	std::wstring normalizedExpectedGitDir = NormalizePathForComparison(mRepositoryPath / L".git");
	std::wstring normalizedTopLevel = NormalizePathForComparison(topLevelPath);
	std::wstring normalizedGitDir = NormalizePathForComparison(gitDirPath);
	std::wstring normalizedGitCommonDir = NormalizePathForComparison(gitCommonDirPath);

	if (normalizedTopLevel != normalizedRepository || !PathIsInsideDirectory(normalizedTopLevel, normalizedWorkerRoot))
	{
		rError = "fixture toplevel resolved outside worker scratch root";
		return FixtureOperationResult::kFailed;
	}
	if (normalizedGitDir != normalizedExpectedGitDir || !PathIsInsideDirectory(normalizedGitDir, normalizedWorkerRoot))
	{
		rError = "fixture git-dir resolved outside worker scratch root";
		return FixtureOperationResult::kFailed;
	}
	if (normalizedGitCommonDir != normalizedExpectedGitDir || !PathIsInsideDirectory(normalizedGitCommonDir, normalizedWorkerRoot))
	{
		rError = "fixture git-common-dir resolved outside worker scratch root";
		return FixtureOperationResult::kFailed;
	}
	return FixtureOperationResult::kOk;
}

bool GitTestFixture::EnsureInitialized(std::string& rError)
{
	int64_t iUniqueId = siFixtureCounter.fetch_add(1, std::memory_order_relaxed);
	int64_t iProcessId = ::GetCurrentProcessId();
	std::wstring workerDirectoryName = L"worker-" + std::to_wstring(miWorkerIndex) + L"-" + std::to_wstring(iProcessId) + L"-" + std::to_wstring(iUniqueId);
	mWorkerRoot = mScratchRoot / workerDirectoryName;
	mRepositoryPath = mWorkerRoot / L"repo";

	std::error_code errorCode;
	bool bCreatedWorkerRoot = std::filesystem::create_directory(ExtendedLengthPath(mWorkerRoot), errorCode);
	if (errorCode || !bCreatedWorkerRoot)
	{
		rError = errorCode ? ("failed to create fixture worker directory: " + errorCode.message()) : "fixture worker directory already exists";
		return false;
	}
	muiStateFlags |= kuiStateOwnsWorkerRoot;

	bool bCreatedRepository = std::filesystem::create_directory(ExtendedLengthPath(mRepositoryPath), errorCode);
	if (errorCode || !bCreatedRepository)
	{
		rError = "failed to create fixture repository directory" + (errorCode ? ": " + errorCode.message() : std::string());
		return false;
	}

	std::filesystem::path canonicalWorkerRoot = std::filesystem::weakly_canonical(ExtendedLengthPath(mWorkerRoot), errorCode);
	if (!errorCode)
	{
		mWorkerRoot = std::filesystem::path(StripExtendedPrefix(canonicalWorkerRoot.native()));
		mRepositoryPath = mWorkerRoot / L"repo";
	}

	auto RunInitStep = [this, &rError](const std::vector<std::wstring>& rArguments, std::string_view label, std::string* pOutput = nullptr) -> bool
	{
		std::optional<ProcessResult> optionalResult = RunGit(rArguments);
		if (!optionalResult || optionalResult->uiExitCode != 0)
		{
			rError = std::string(label) + " failed" + (optionalResult ? ": " + TrimLineEndings(optionalResult->output) : std::string());
			return false;
		}
		if (pOutput != nullptr)
		{
			*pOutput = TrimLineEndings(std::move(optionalResult->output));
		}
		return true;
	};
	if (!RunInitStep({L"-c", L"core.longpaths=true", L"init", L"--template=", L"-b", L"main"}, "git init -b main")
	 || !RunInitStep({L"-c", L"core.longpaths=true", L"config", L"--local", L"core.longpaths", L"true"}, "git config --local core.longpaths true")
	 || !RunInitStep({L"config", L"core.autocrlf", L"false"}, "git config core.autocrlf false")
	 || !RunInitStep({L"commit", L"--allow-empty", L"-m", L"seed"}, "seed commit")
	 || !RunInitStep({L"rev-parse", L"HEAD"}, "git rev-parse HEAD", &mSeedCommit))
	{
		return false;
	}
	if (mSeedCommit.empty())
	{
		rError = "seed commit SHA was empty";
		return false;
	}

	std::filesystem::path gitDirectory = mRepositoryPath / L".git";
	std::filesystem::path extendedGitDirectory = ExtendedLengthPath(gitDirectory);
	mSeedGitDirectories.clear();
	mSeedGitFiles.clear();

	std::filesystem::recursive_directory_iterator it(extendedGitDirectory, errorCode);
	if (errorCode)
	{
		rError = "failed to enumerate seed .git directory: " + errorCode.message();
		return false;
	}
	for (std::filesystem::recursive_directory_iterator end; it != end; )
	{
		std::filesystem::path entryPath = it->path();
		std::filesystem::path relativePath = entryPath.lexically_relative(extendedGitDirectory);
		std::string relativeName = WideToUtf8(relativePath.generic_wstring());
		DWORD uiAttributes = ::GetFileAttributesW(entryPath.c_str());
		if (uiAttributes == INVALID_FILE_ATTRIBUTES)
		{
			rError = "GetFileAttributesW failed for seed .git/" + relativeName + " (Windows error " + std::to_string(::GetLastError()) + ")";
			return false;
		}
		std::filesystem::file_status entryStatus = it->symlink_status(errorCode);
		if (errorCode)
		{
			rError = "failed to inspect seed .git/" + relativeName + ": " + errorCode.message();
			return false;
		}
		if ((uiAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
		{
			rError = "unexpected reparse point in seed .git/" + relativeName;
			return false;
		}
		if (std::filesystem::is_directory(entryStatus))
		{
			mSeedGitDirectories.push_back(std::move(relativePath));
		}
		else if (std::filesystem::is_regular_file(entryStatus))
		{
			std::string bytes;
			FileIoResult readResult = ReadBinaryFile(gitDirectory / relativePath, bytes);
			if (!readResult.Succeeded())
			{
				rError = "failed to snapshot seed .git/" + relativeName + " (Windows error " + std::to_string(readResult.uiWindowsError) + ")";
				return false;
			}
			mSeedGitFiles.push_back(SeedGitFile
			{
				.relativePath = std::move(relativePath),
				.bytes = std::move(bytes),
				.bReadOnly = (uiAttributes & FILE_ATTRIBUTE_READONLY) != 0,
			});
		}
		else
		{
			rError = "unexpected entry type in seed .git/" + relativeName;
			return false;
		}

		it.increment(errorCode);
		if (errorCode)
		{
			rError = "failed while enumerating seed .git directory: " + errorCode.message();
			return false;
		}
	}

	return VerifyIdentity(rError) == FixtureOperationResult::kOk;
}

static bool RemoveDirectoryChildren(const std::filesystem::path& rDirectory, std::wstring_view skipLowerFilename, std::string_view label, std::string& rError)
{
	std::error_code errorCode;
	std::vector<std::filesystem::path> children;
	std::filesystem::directory_iterator it(ExtendedLengthPath(rDirectory), errorCode);
	if (errorCode)
	{
		rError = "failed to enumerate " + std::string(label) + " during reset: " + errorCode.message();
		return false;
	}
	for (std::filesystem::directory_iterator end; it != end; )
	{
		std::filesystem::path childPath = it->path();
		if (skipLowerFilename.empty() || ToLowerInvariant(childPath.filename().wstring()) != skipLowerFilename)
		{
			children.push_back(std::move(childPath));
		}
		it.increment(errorCode);
		if (errorCode)
		{
			rError = "failed while enumerating " + std::string(label) + " during reset: " + errorCode.message();
			return false;
		}
	}
	for (const std::filesystem::path& rChildPath : children)
	{
		std::filesystem::remove_all(rChildPath, errorCode);
		if (errorCode)
		{
			rError = "failed to remove " + std::string(label) + " entry during reset: " + errorCode.message();
			return false;
		}
	}
	return true;
}

FixtureOperationResult GitTestFixture::Reset(std::string& rError)
{
	FixtureOperationResult eIdentityResult = VerifyIdentity(rError);
	if (eIdentityResult != FixtureOperationResult::kOk)
	{
		return eIdentityResult;
	}

	std::optional<ProcessResult> optionalWorktrees = RunGit({L"worktree", L"list", L"--porcelain"});
	if (!optionalWorktrees)
	{
		rError = "failed to launch git worktree list --porcelain during reset";
		return FixtureOperationResult::kInfrastructureError;
	}
	if (optionalWorktrees->uiExitCode != 0)
	{
		rError = "git worktree list --porcelain failed during reset";
		return FixtureOperationResult::kFailed;
	}

	std::wstring normalizedRepository = NormalizePathForComparison(mRepositoryPath);
	std::wstring normalizedWorkerRoot = NormalizePathForComparison(mWorkerRoot);
	std::vector<std::filesystem::path> linkedWorktreesToRemove;
	std::istringstream worktreeStream(optionalWorktrees->output);
	std::string line;
	while (std::getline(worktreeStream, line))
	{
		line = TrimLineEndings(std::move(line));
		if (!line.starts_with("worktree "))
		{
			continue;
		}
		std::filesystem::path worktreePath(Utf8ToWide(std::string_view(line).substr(9)));
		std::wstring normalizedWorktree = NormalizePathForComparison(worktreePath);
		if (normalizedWorktree == normalizedRepository)
		{
			continue;
		}
		if (!PathIsInsideDirectory(normalizedWorktree, normalizedWorkerRoot))
		{
			rError = std::string(kCrossRootRefusalError);
			return FixtureOperationResult::kFailed;
		}
		linkedWorktreesToRemove.push_back(std::move(worktreePath));
	}

	for (const std::filesystem::path& rWorktreePath : linkedWorktreesToRemove)
	{
		if (!RemoveDirectoryTree(rWorktreePath, rError))
		{
			return FixtureOperationResult::kInfrastructureError;
		}
	}

	// Clear .git children in place rather than deleting .git itself so its directory identity stays constant across resets.
	std::filesystem::path gitDirectory = mRepositoryPath / L".git";
	if (!RemoveDirectoryChildren(gitDirectory, {}, ".git directory", rError))
	{
		return FixtureOperationResult::kInfrastructureError;
	}

	std::error_code errorCode;
	for (const std::filesystem::path& rRelativeDirectory : mSeedGitDirectories)
	{
		std::filesystem::create_directories(ExtendedLengthPath(gitDirectory / rRelativeDirectory), errorCode);
		if (errorCode)
		{
			rError = "failed to restore seed .git/" + WideToUtf8(rRelativeDirectory.generic_wstring()) + ": " + errorCode.message();
			return FixtureOperationResult::kInfrastructureError;
		}
	}
	for (const SeedGitFile& rSeedFile : mSeedGitFiles)
	{
		std::filesystem::path targetPath = gitDirectory / rSeedFile.relativePath;
		FileIoResult writeResult = WriteBinaryFile(targetPath, rSeedFile.bytes);
		if (!writeResult.Succeeded())
		{
			rError = "failed to restore seed .git/" + WideToUtf8(rSeedFile.relativePath.generic_wstring()) + " (Windows error " + std::to_string(writeResult.uiWindowsError) + ")";
			return FixtureOperationResult::kInfrastructureError;
		}
		if (rSeedFile.bReadOnly)
		{
			std::filesystem::path extendedTarget = ExtendedLengthPath(targetPath);
			DWORD uiAttributes = ::GetFileAttributesW(extendedTarget.c_str());
			if (uiAttributes == INVALID_FILE_ATTRIBUTES || ::SetFileAttributesW(extendedTarget.c_str(), uiAttributes | FILE_ATTRIBUTE_READONLY) == FALSE)
			{
				rError = "failed to restore read-only attribute on seed .git/" + WideToUtf8(rSeedFile.relativePath.generic_wstring()) + " (Windows error " + std::to_string(::GetLastError()) + ")";
				return FixtureOperationResult::kInfrastructureError;
			}
		}
	}

	if (!RemoveDirectoryChildren(mRepositoryPath, L".git", "fixture working tree", rError))
	{
		return FixtureOperationResult::kInfrastructureError;
	}
	return FixtureOperationResult::kOk;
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
	BY_HANDLE_FILE_INFORMATION fileInformation {};
	if (::GetFileInformationByHandle(handleDirectory.Get(), &fileInformation) == FALSE)
	{
		rError = "GetFileInformationByHandle failed (Windows error " + std::to_string(::GetLastError()) + ")";
		return false;
	}
	rIdentity.uiVolumeSerial = fileInformation.dwVolumeSerialNumber;
	rIdentity.uiFileIndexHigh = fileInformation.nFileIndexHigh;
	rIdentity.uiFileIndexLow = fileInformation.nFileIndexLow;
	return true;
}

static bool SameDirectoryIdentity(const SelfTestDirectoryIdentity& rLeft, const SelfTestDirectoryIdentity& rRight)
{
	return rLeft.uiVolumeSerial == rRight.uiVolumeSerial && rLeft.uiFileIndexHigh == rRight.uiFileIndexHigh && rLeft.uiFileIndexLow == rRight.uiFileIndexLow;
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

static SelfTestCaseOutcome RunFixtureGitCheck(const GitTestFixture& rFixture, const std::vector<std::wstring>& rArguments, bool bExpectSuccess, std::string_view label, std::string& rOutput, std::string& rFailureMessage)
{
	std::optional<ProcessResult> optionalResult = rFixture.RunGit(rArguments);
	if (!optionalResult)
	{
		rFailureMessage = "failed to launch git " + std::string(label);
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	bool bSucceeded = optionalResult->uiExitCode == 0;
	if (bSucceeded != bExpectSuccess)
	{
		rFailureMessage = bExpectSuccess ? ("git " + std::string(label) + " failed") : (std::string(label) + " remained present after reset");
		return SelfTestCaseOutcome::kFailed;
	}
	rOutput = std::move(optionalResult->output);
	return SelfTestCaseOutcome::kPassed;
}

static SelfTestCaseOutcome RequirePathAbsent(const std::filesystem::path& rPath, std::string_view label, std::string& rFailureMessage)
{
	std::error_code errorCode;
	if (std::filesystem::exists(ExtendedLengthPath(rPath), errorCode))
	{
		rFailureMessage = std::string(label) + " leaked across reset";
		return SelfTestCaseOutcome::kFailed;
	}
	if (errorCode)
	{
		rFailureMessage = "failed to inspect " + std::string(label) + ": " + errorCode.message();
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	return SelfTestCaseOutcome::kPassed;
}

static SelfTestCaseOutcome WriteFixtureFile(const std::filesystem::path& rPath, std::string_view content, std::string_view label, std::string& rFailureMessage)
{
	FileIoResult writeResult = WriteBinaryFile(rPath, content);
	if (!writeResult.Succeeded())
	{
		rFailureMessage = "failed to create " + std::string(label) + " (Windows error " + std::to_string(writeResult.uiWindowsError) + ")";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	return SelfTestCaseOutcome::kPassed;
}

static std::vector<std::string> SplitNonEmptyLines(std::string_view text)
{
	std::vector<std::string> lines;
	std::string textCopy(text);
	std::istringstream stream(std::move(textCopy));
	std::string line;
	while (std::getline(stream, line))
	{
		line = TrimWhitespace(std::move(line));
		if (!line.empty())
		{
			lines.push_back(std::move(line));
		}
	}
	return lines;
}

static SelfTestCaseOutcome VerifyFixtureCleanState(const GitTestFixture& rFixture, std::string& rFailureMessage)
{
	const std::pair<std::filesystem::path, std::string_view> pAbsentPaths[] =
	{
		{rFixture.mRepositoryPath / L"Temp" / L"hooks", "Temp/hooks"},
		{rFixture.mRepositoryPath / L"untracked.txt", "untracked.txt"},
		{rFixture.mWorkerRoot / L"leaked-wt", "linked worktree directory leaked-wt"},
		{rFixture.mRepositoryPath / L".git" / L"FETCH_HEAD", ".git/FETCH_HEAD"},
		{rFixture.mRepositoryPath / L".git" / L"refs" / L"worktree" / L"dangling-alias", "dangling symbolic ref file"},
	};
	for (const auto& [rPath, label] : pAbsentPaths)
	{
		SelfTestCaseOutcome eOutcome = RequirePathAbsent(rPath, label, rFailureMessage);
		if (eOutcome != SelfTestCaseOutcome::kPassed)
		{
			return eOutcome;
		}
	}

	const std::pair<std::vector<std::wstring>, std::string_view> pExpectedAbsentQueries[] =
	{
		{{L"config", L"--get", L"core.hooksPath"}, "config --get core.hooksPath"},
		{{L"config", L"--get", L"selftest.leaked"}, "config --get selftest.leaked"},
		{{L"rev-parse", L"--verify", L"FETCH_HEAD"}, "rev-parse --verify FETCH_HEAD"},
		{{L"symbolic-ref", L"--no-recurse", L"refs/worktree/dangling-alias"}, "symbolic-ref --no-recurse refs/worktree/dangling-alias"},
	};
	std::string gitOutput;
	for (const auto& [rArguments, label] : pExpectedAbsentQueries)
	{
		SelfTestCaseOutcome eOutcome = RunFixtureGitCheck(rFixture, rArguments, false, label, gitOutput, rFailureMessage);
		if (eOutcome != SelfTestCaseOutcome::kPassed)
		{
			return eOutcome;
		}
	}

	int64_t iReadOnlySeedCount = 0;
	for (const GitTestFixture::SeedGitFile& rSeedFile : rFixture.GetSeedGitFiles())
	{
		iReadOnlySeedCount += rSeedFile.bReadOnly ? 1 : 0;
		std::filesystem::path extendedSeedFile = ExtendedLengthPath(rFixture.mRepositoryPath / L".git" / rSeedFile.relativePath);
		DWORD uiAttributes = ::GetFileAttributesW(extendedSeedFile.c_str());
		if (uiAttributes == INVALID_FILE_ATTRIBUTES)
		{
			rFailureMessage = "GetFileAttributesW failed for restored seed .git/" + WideToUtf8(rSeedFile.relativePath.generic_wstring()) + " (Windows error " + std::to_string(::GetLastError()) + ")";
			return SelfTestCaseOutcome::kInfrastructureError;
		}
		if (((uiAttributes & FILE_ATTRIBUTE_READONLY) != 0) != rSeedFile.bReadOnly)
		{
			rFailureMessage = "restored seed .git/" + WideToUtf8(rSeedFile.relativePath.generic_wstring()) + (rSeedFile.bReadOnly ? " lost FILE_ATTRIBUTE_READONLY" : " unexpectedly gained FILE_ATTRIBUTE_READONLY");
			return SelfTestCaseOutcome::kFailed;
		}
	}
	if (iReadOnlySeedCount == 0)
	{
		rFailureMessage = "seed snapshot recorded no read-only Git files";
		return SelfTestCaseOutcome::kFailed;
	}

	SelfTestCaseOutcome eOutcome = RunFixtureGitCheck(rFixture, {L"branch", L"--show-current"}, true, "branch --show-current", gitOutput, rFailureMessage);
	if (eOutcome != SelfTestCaseOutcome::kPassed)
	{
		return eOutcome;
	}
	if (TrimWhitespace(std::move(gitOutput)) != "main")
	{
		rFailureMessage = "expected branch main after reset";
		return SelfTestCaseOutcome::kFailed;
	}

	eOutcome = RunFixtureGitCheck(rFixture, {L"rev-parse", L"HEAD"}, true, "rev-parse HEAD", gitOutput, rFailureMessage);
	if (eOutcome != SelfTestCaseOutcome::kPassed)
	{
		return eOutcome;
	}
	if (TrimWhitespace(std::move(gitOutput)) != rFixture.mSeedCommit)
	{
		rFailureMessage = "HEAD did not match seed commit after reset";
		return SelfTestCaseOutcome::kFailed;
	}

	eOutcome = RunFixtureGitCheck(rFixture, {L"for-each-ref", L"--include-root-refs", L"--format=%(refname)"}, true, "for-each-ref", gitOutput, rFailureMessage);
	if (eOutcome != SelfTestCaseOutcome::kPassed)
	{
		return eOutcome;
	}
	std::vector<std::string> refs = SplitNonEmptyLines(gitOutput);
	std::ranges::sort(refs);
	if (std::ssize(refs) != 2 || refs.at(0) != "HEAD" || refs.at(1) != "refs/heads/main")
	{
		rFailureMessage = "non-seed refs remained after reset";
		return SelfTestCaseOutcome::kFailed;
	}

	eOutcome = RunFixtureGitCheck(rFixture, {L"worktree", L"list", L"--porcelain"}, true, "worktree list --porcelain", gitOutput, rFailureMessage);
	if (eOutcome != SelfTestCaseOutcome::kPassed)
	{
		return eOutcome;
	}
	int64_t iWorktreeCount = 0;
	for (const std::string& rLine : SplitNonEmptyLines(gitOutput))
	{
		if (rLine.starts_with("worktree "))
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
		eOutcome = RunFixtureGitCheck(rFixture, {L"log", L"-g", L"--format=%gs", std::wstring(target)}, true, "log -g " + WideToUtf8(target), gitOutput, rFailureMessage);
		if (eOutcome != SelfTestCaseOutcome::kPassed)
		{
			return eOutcome;
		}
		std::vector<std::string> reflogEntries = SplitNonEmptyLines(gitOutput);
		if (std::ssize(reflogEntries) != 1 || reflogEntries.at(0) != "commit (initial): seed")
		{
			rFailureMessage = "reflog leaked across reset for " + WideToUtf8(target);
			return SelfTestCaseOutcome::kFailed;
		}
	}
	return SelfTestCaseOutcome::kPassed;
}

static SelfTestCaseOutcome MutateFixture(const GitTestFixture& rFixture, std::string& rFailureMessage)
{
	struct FileMutation
	{
		std::filesystem::path path;
		std::string_view content;
		std::string_view label;
	};
	std::string fetchHeadContent = rFixture.mSeedCommit + "\t\tbranch 'main' of .\n";
	const FileMutation pFilesToWrite[] =
	{
		{.path = rFixture.mRepositoryPath / L"Temp" / L"hooks" / L"pre-commit", .content = "#!/bin/sh\nexit 1\n", .label = "Temp/hooks/pre-commit"},
		{.path = rFixture.mRepositoryPath / L"untracked.txt", .content = "leaked", .label = "untracked.txt"},
		{.path = rFixture.mRepositoryPath / L".git" / L"FETCH_HEAD", .content = fetchHeadContent, .label = ".git/FETCH_HEAD"},
	};
	for (const FileMutation& rMutation : pFilesToWrite)
	{
		SelfTestCaseOutcome eOutcome = WriteFixtureFile(rMutation.path, rMutation.content, rMutation.label, rFailureMessage);
		if (eOutcome != SelfTestCaseOutcome::kPassed)
		{
			return eOutcome;
		}
	}

	std::filesystem::path linkedWorktreePath = rFixture.mWorkerRoot / L"leaked-wt";
	const std::pair<std::vector<std::wstring>, std::string_view> pMutationCommands[] =
	{
		{{L"config", L"core.hooksPath", L"Temp/hooks"}, "config core.hooksPath"},
		{{L"config", L"selftest.leaked", L"true"}, "config selftest.leaked"},
		{{L"checkout", L"-b", L"leaked-branch"}, "checkout -b leaked-branch"},
		{{L"tag", L"leaked-tag"}, "tag leaked-tag"},
		{{L"update-ref", L"refs/worktree/leaked", L"HEAD"}, "update-ref refs/worktree/leaked"},
		{{L"symbolic-ref", L"refs/worktree/dangling-alias", L"refs/heads/nonexistent-branch"}, "symbolic-ref refs/worktree/dangling-alias"},
		{{L"worktree", L"add", linkedWorktreePath.wstring(), L"-b", L"leaked-wt-branch"}, "worktree add"},
	};
	std::string gitOutput;
	for (const auto& [rArguments, label] : pMutationCommands)
	{
		SelfTestCaseOutcome eOutcome = RunFixtureGitCheck(rFixture, rArguments, true, label, gitOutput, rFailureMessage);
		if (eOutcome != SelfTestCaseOutcome::kPassed)
		{
			return eOutcome;
		}
	}
	return SelfTestCaseOutcome::kPassed;
}

SelfTestCaseOutcome TestGitRoutingEnvironmentStrippingAndIdentity(GitTestFixture* pFixture, [[maybe_unused]] bool bWorkerBackgroundActive, [[maybe_unused]] SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage)
{
	RunProcessOptions gitOptions = GitTestFixture::BuildGitRunOptions();
	if (gitOptions.removedEnvironmentPrefix != L"GIT_")
	{
		rFailureMessage = "BuildGitRunOptions missing GIT_ removedEnvironmentPrefix";
		return SelfTestCaseOutcome::kFailed;
	}
	static constexpr std::pair<std::wstring_view, std::wstring_view> kpExpectedOverrides[] =
	{
		{L"GIT_CONFIG_GLOBAL", L"NUL"},
		{L"GIT_CONFIG_SYSTEM", L"NUL"},
		{L"GIT_CONFIG_NOSYSTEM", L"1"},
		{L"GIT_OPTIONAL_LOCKS", L"0"},
		{L"GIT_AUTHOR_NAME", L"BrokenEngine SelfTest"},
		{L"GIT_AUTHOR_EMAIL", L"selftest@brokenengine.local"},
		{L"GIT_COMMITTER_NAME", L"BrokenEngine SelfTest"},
		{L"GIT_COMMITTER_EMAIL", L"selftest@brokenengine.local"},
	};
	for (const auto& [name, value] : kpExpectedOverrides)
	{
		bool bMatched = std::ranges::any_of(gitOptions.environmentOverrides, [name, value](const std::pair<std::wstring, std::optional<std::wstring>>& rEntry)
		{
			return rEntry.first == name && rEntry.second == value;
		});
		if (!bMatched)
		{
			rFailureMessage = "BuildGitRunOptions missing override entry for " + WideToUtf8(name);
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
		rFailureMessage = "failed to launch environment override probe process: " + environmentLaunchError;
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
	SelfTestCaseOutcome ePoisonWrite = WriteFixtureFile(poisonConfigPath, "[core]\n\thooksPath = poisoned-hooks\n", "poison gitconfig", rFailureMessage);
	if (ePoisonWrite != SelfTestCaseOutcome::kPassed)
	{
		return ePoisonWrite;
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
		{L"GIT_REFLOG_ACTION", std::wstring(L"poisoned-reflog-action")},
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
		rFailureMessage = "failed to launch nested fixture self-test: " + childLaunchError;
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
		rFailureMessage = "fixture self-test failed under inherited GIT_* variables: " + TrimWhitespace(optionalChild->output);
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

SelfTestCaseOutcome TestGitFixtureMutateState(GitTestFixture* pFixture, [[maybe_unused]] bool bWorkerBackgroundActive, SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage)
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

static SelfTestCaseOutcome ResetAndVerifyCleanState(GitTestFixture& rFixture, const SelfTestDirectoryIdentity& rExpectedIdentity, std::string_view context, std::string& rFailureMessage)
{
	std::string resetError;
	FixtureOperationResult eResetResult = rFixture.Reset(resetError);
	if (eResetResult != FixtureOperationResult::kOk)
	{
		rFailureMessage = "GitTestFixture::Reset failed (" + std::string(context) + "): " + resetError;
		return eResetResult == FixtureOperationResult::kInfrastructureError ? SelfTestCaseOutcome::kInfrastructureError : SelfTestCaseOutcome::kFailed;
	}
	SelfTestDirectoryIdentity afterResetIdentity {};
	if (!QueryDirectoryIdentity(rFixture.mRepositoryPath / L".git", afterResetIdentity, rFailureMessage))
	{
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (!SameDirectoryIdentity(rExpectedIdentity, afterResetIdentity))
	{
		rFailureMessage = ".git directory identity changed across " + std::string(context);
		return SelfTestCaseOutcome::kFailed;
	}
	return VerifyFixtureCleanState(rFixture, rFailureMessage);
}

SelfTestCaseOutcome TestGitFixtureVerifyResetState(GitTestFixture* pFixture, [[maybe_unused]] bool bWorkerBackgroundActive, SelfTestResetProbeState& rResetProbe, std::string& rFailureMessage)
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
		SelfTestCaseOutcome eAfterResetClean = ResetAndVerifyCleanState(*pFixture, currentIdentity, "explicit Reset()", rFailureMessage);
		if (eAfterResetClean != SelfTestCaseOutcome::kPassed)
		{
			return eAfterResetClean;
		}
	}

	std::filesystem::path outsideWorktreePath = pFixture->mWorkerRoot.parent_path() / (pFixture->mWorkerRoot.filename().wstring() + L"-outside-wt");
	std::error_code errorCode;
	bool bCreatedOutside = std::filesystem::create_directory(ExtendedLengthPath(outsideWorktreePath), errorCode);
	if (errorCode || !bCreatedOutside)
	{
		rFailureMessage = errorCode ? ("failed to reserve outside worktree directory: " + errorCode.message()) : "outside worktree probe directory already exists";
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	std::string gitOutput;
	std::string cleanupError;
	SelfTestCaseOutcome eAddOutside = RunFixtureGitCheck(*pFixture, {L"worktree", L"add", outsideWorktreePath.wstring(), L"-b", L"outside-wt-branch"}, true, "worktree add for cross-root refusal probe", gitOutput, rFailureMessage);
	if (eAddOutside != SelfTestCaseOutcome::kPassed)
	{
		GitTestFixture::RemoveDirectoryTree(outsideWorktreePath, cleanupError);
		return eAddOutside;
	}

	std::string crossRootError;
	FixtureOperationResult eCrossRootResult = pFixture->Reset(crossRootError);
	errorCode.clear();
	bool bOutsideStillExists = std::filesystem::exists(ExtendedLengthPath(outsideWorktreePath), errorCode);
	bool bOutsideInspectFailed = static_cast<bool>(errorCode);

	std::optional<ProcessResult> optionalRemoveOutside = pFixture->RunGit({L"worktree", L"remove", L"--force", L"--force", outsideWorktreePath.wstring()});
	if (!optionalRemoveOutside || optionalRemoveOutside->uiExitCode != 0)
	{
		GitTestFixture::RemoveDirectoryTree(outsideWorktreePath, cleanupError);
	}

	if (eCrossRootResult != FixtureOperationResult::kFailed || crossRootError != kCrossRootRefusalError)
	{
		rFailureMessage = "expected Reset() cross-root refusal, got: " + (crossRootError.empty() ? std::string("kOk") : crossRootError);
		return eCrossRootResult == FixtureOperationResult::kInfrastructureError ? SelfTestCaseOutcome::kInfrastructureError : SelfTestCaseOutcome::kFailed;
	}
	if (bOutsideInspectFailed)
	{
		rFailureMessage = "failed to inspect outside worktree directory after cross-root refusal: " + errorCode.message();
		return SelfTestCaseOutcome::kInfrastructureError;
	}
	if (!bOutsideStillExists)
	{
		rFailureMessage = "Reset() deleted linked worktree outside worker root";
		return SelfTestCaseOutcome::kFailed;
	}
	if (!optionalRemoveOutside || optionalRemoveOutside->uiExitCode != 0)
	{
		rFailureMessage = "failed to remove temporary outside worktree after cross-root refusal probe";
		return SelfTestCaseOutcome::kInfrastructureError;
	}

	return ResetAndVerifyCleanState(*pFixture, currentIdentity, "post-cross-root Reset()", rFailureMessage);
}

} // namespace toolcli
