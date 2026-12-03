#include "GitTestFixture.h"

#include <atomic>
#include <fstream>
#include <iterator>
#include <sstream>
#include <system_error>

namespace toolcli
{

static std::atomic<int64_t> siFixtureCounter = 0;

static bool ReadBinaryFile(const std::filesystem::path& rPath, std::string& rBytes, std::string_view label, std::string& rError)
{
	std::ifstream stream(ExtendedLengthPath(rPath), std::ios::binary);
	if (!stream.is_open())
	{
		rError = "failed to snapshot seed " + std::string(label);
		return false;
	}
	rBytes.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
	if (stream.bad())
	{
		rError = "failed to read seed " + std::string(label);
		return false;
	}
	return true;
}

static bool WriteBinaryFile(const std::filesystem::path& rPath, std::string_view bytes, std::string_view label, std::string& rError)
{
	std::error_code errorCode;
	std::filesystem::create_directories(ExtendedLengthPath(rPath.parent_path()), errorCode);
	if (errorCode)
	{
		rError = "failed to create parent directory for " + std::string(label) + ": " + errorCode.message();
		return false;
	}
	std::ofstream stream(ExtendedLengthPath(rPath), std::ios::binary | std::ios::trunc);
	if (!stream.is_open())
	{
		rError = "failed to open " + std::string(label) + " for restore";
		return false;
	}
	stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
	stream.close();
	if (!stream)
	{
		rError = "failed to write restored " + std::string(label);
		return false;
	}
	return true;
}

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
	if (normalizedChild.size() <= normalizedParent.size())
	{
		return false;
	}
	if (!normalizedChild.starts_with(normalizedParent))
	{
		return false;
	}
	return normalizedChild.at(normalizedParent.size()) == L'\\';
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

RunProcessOptions GitTestFixture::BuildGitRunOptions()
{
	RunProcessOptions options;
	options.uiFlags = kuiRunProcessKillOnJobClose | kuiRunProcessNoWindow | kuiRunProcessLowPriority;
	options.environmentOverrides =
	{
		{L"GIT_DIR", std::nullopt},
		{L"GIT_WORK_TREE", std::nullopt},
		{L"GIT_COMMON_DIR", std::nullopt},
		{L"GIT_INDEX_FILE", std::nullopt},
		{L"GIT_OBJECT_DIRECTORY", std::nullopt},
		{L"GIT_ALTERNATE_OBJECT_DIRECTORIES", std::nullopt},
		{L"GIT_NAMESPACE", std::nullopt},
		{L"GIT_CONFIG", std::nullopt},
		{L"GIT_CONFIG_PARAMETERS", std::nullopt},
		{L"GIT_CONFIG_COUNT", std::nullopt},
		{L"GIT_TEMPLATE_DIR", std::nullopt},
		{L"GIT_QUARANTINE_PATH", std::nullopt},
		{L"GIT_SHALLOW_FILE", std::nullopt},
		{L"GIT_GRAFT_FILE", std::nullopt},
		{L"GIT_DEFAULT_REF_FORMAT", std::nullopt},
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
	std::optional<ProcessResult> optionalTopLevel = RunGit({L"rev-parse", L"--show-toplevel"});
	if (!optionalTopLevel)
	{
		rError = "failed to launch git rev-parse --show-toplevel during fixture identity check";
		return FixtureOperationResult::kInfrastructureError;
	}
	if (optionalTopLevel->uiExitCode != 0)
	{
		rError = "git rev-parse --show-toplevel failed during fixture identity check";
		return FixtureOperationResult::kFailed;
	}
	std::optional<ProcessResult> optionalGitDir = RunGit({L"rev-parse", L"--git-dir"});
	if (!optionalGitDir)
	{
		rError = "failed to launch git rev-parse --git-dir during fixture identity check";
		return FixtureOperationResult::kInfrastructureError;
	}
	if (optionalGitDir->uiExitCode != 0)
	{
		rError = "git rev-parse --git-dir failed during fixture identity check";
		return FixtureOperationResult::kFailed;
	}
	std::optional<ProcessResult> optionalGitCommonDir = RunGit({L"rev-parse", L"--git-common-dir"});
	if (!optionalGitCommonDir)
	{
		rError = "failed to launch git rev-parse --git-common-dir during fixture identity check";
		return FixtureOperationResult::kInfrastructureError;
	}
	if (optionalGitCommonDir->uiExitCode != 0)
	{
		rError = "git rev-parse --git-common-dir failed during fixture identity check";
		return FixtureOperationResult::kFailed;
	}

	std::filesystem::path topLevelPath(Utf8ToWide(TrimLineEndings(optionalTopLevel->output)));
	std::filesystem::path gitDirPath(Utf8ToWide(TrimLineEndings(optionalGitDir->output)));
	if (gitDirPath.is_relative())
	{
		gitDirPath = mRepositoryPath / gitDirPath;
	}
	std::filesystem::path gitCommonDirPath(Utf8ToWide(TrimLineEndings(optionalGitCommonDir->output)));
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
	if (errorCode)
	{
		rError = "failed to create fixture worker directory: " + errorCode.message();
		return false;
	}
	if (!bCreatedWorkerRoot)
	{
		rError = "fixture worker directory already exists";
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

	std::optional<ProcessResult> optionalInit = RunGit({L"-c", L"core.longpaths=true", L"init", L"--template=", L"-b", L"main"});
	if (!optionalInit || optionalInit->uiExitCode != 0)
	{
		rError = "git init -b main failed" + (optionalInit ? ": " + TrimLineEndings(optionalInit->output) : std::string());
		return false;
	}

	std::optional<ProcessResult> optionalLongPaths = RunGit({L"-c", L"core.longpaths=true", L"config", L"--local", L"core.longpaths", L"true"});
	if (!optionalLongPaths || optionalLongPaths->uiExitCode != 0)
	{
		rError = "git config --local core.longpaths true failed" + (optionalLongPaths ? ": " + TrimLineEndings(optionalLongPaths->output) : std::string());
		return false;
	}

	std::optional<ProcessResult> optionalAutocrlf = RunGit({L"config", L"core.autocrlf", L"false"});
	if (!optionalAutocrlf || optionalAutocrlf->uiExitCode != 0)
	{
		rError = "git config core.autocrlf false failed";
		return false;
	}

	std::optional<ProcessResult> optionalCommit = RunGit({L"commit", L"--allow-empty", L"-m", L"seed"});
	if (!optionalCommit || optionalCommit->uiExitCode != 0)
	{
		rError = "seed commit failed" + (optionalCommit ? ": " + TrimLineEndings(optionalCommit->output) : std::string());
		return false;
	}

	std::optional<ProcessResult> optionalHead = RunGit({L"rev-parse", L"HEAD"});
	if (!optionalHead || optionalHead->uiExitCode != 0)
	{
		rError = "git rev-parse HEAD failed";
		return false;
	}
	mSeedCommit = TrimLineEndings(optionalHead->output);
	if (mSeedCommit.empty())
	{
		rError = "seed commit SHA was empty";
		return false;
	}

	if (!ReadBinaryFile(mRepositoryPath / L".git" / L"config", mSeedConfigBytes, ".git/config", rError))
	{
		return false;
	}
	if (!ReadBinaryFile(mRepositoryPath / L".git" / L"logs" / L"HEAD", mSeedHeadReflogBytes, ".git/logs/HEAD", rError))
	{
		return false;
	}
	if (!ReadBinaryFile(mRepositoryPath / L".git" / L"logs" / L"refs" / L"heads" / L"main", mSeedMainReflogBytes, ".git/logs/refs/heads/main", rError))
	{
		return false;
	}

	if (VerifyIdentity(rError) != FixtureOperationResult::kOk)
	{
		return false;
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
			rError = "refusing to remove linked worktree outside worker scratch root";
			return FixtureOperationResult::kFailed;
		}
		std::optional<ProcessResult> optionalRemove = RunGit({L"worktree", L"remove", L"--force", L"--force", worktreePath.wstring()});
		if (!optionalRemove)
		{
			rError = "failed to launch git worktree remove --force --force during reset";
			return FixtureOperationResult::kInfrastructureError;
		}
		if (optionalRemove->uiExitCode != 0)
		{
			rError = "git worktree remove --force --force failed: " + TrimLineEndings(optionalRemove->output);
			return FixtureOperationResult::kFailed;
		}
	}

	std::optional<ProcessResult> optionalPrune = RunGit({L"worktree", L"prune"});
	if (!optionalPrune)
	{
		rError = "failed to launch git worktree prune during reset";
		return FixtureOperationResult::kInfrastructureError;
	}
	if (optionalPrune->uiExitCode != 0)
	{
		rError = "git worktree prune failed during reset";
		return FixtureOperationResult::kFailed;
	}

	std::filesystem::path configWorktreePath = ExtendedLengthPath(mRepositoryPath / L".git" / L"config.worktree");
	std::error_code errorCode;
	bool bConfigWorktreeExists = std::filesystem::exists(configWorktreePath, errorCode);
	if (errorCode)
	{
		rError = "failed to inspect .git/config.worktree: " + errorCode.message();
		return FixtureOperationResult::kInfrastructureError;
	}
	if (bConfigWorktreeExists)
	{
		std::filesystem::remove(configWorktreePath, errorCode);
		if (errorCode)
		{
			rError = "failed to delete .git/config.worktree: " + errorCode.message();
			return FixtureOperationResult::kInfrastructureError;
		}
	}

	if (!WriteBinaryFile(mRepositoryPath / L".git" / L"config", mSeedConfigBytes, ".git/config", rError))
	{
		return FixtureOperationResult::kInfrastructureError;
	}

	std::wstring wideSeedCommit = Utf8ToWide(mSeedCommit);
	std::optional<ProcessResult> optionalCheckout = RunGit({L"checkout", L"--force", L"-B", L"main", wideSeedCommit});
	if (!optionalCheckout)
	{
		rError = "failed to launch git checkout --force -B main during reset";
		return FixtureOperationResult::kInfrastructureError;
	}
	if (optionalCheckout->uiExitCode != 0)
	{
		rError = "git checkout --force -B main failed during reset";
		return FixtureOperationResult::kFailed;
	}

	std::optional<ProcessResult> optionalReset = RunGit({L"reset", L"--hard", wideSeedCommit});
	if (!optionalReset)
	{
		rError = "failed to launch git reset --hard during reset";
		return FixtureOperationResult::kInfrastructureError;
	}
	if (optionalReset->uiExitCode != 0)
	{
		rError = "git reset --hard failed during reset";
		return FixtureOperationResult::kFailed;
	}

	std::optional<ProcessResult> optionalRefs = RunGit({L"for-each-ref", L"--include-root-refs", L"--format=%(refname)"});
	if (!optionalRefs)
	{
		rError = "failed to launch git for-each-ref during reset";
		return FixtureOperationResult::kInfrastructureError;
	}
	if (optionalRefs->uiExitCode != 0)
	{
		rError = "git for-each-ref failed during reset";
		return FixtureOperationResult::kFailed;
	}
	std::istringstream refStream(optionalRefs->output);
	while (std::getline(refStream, line))
	{
		line = TrimLineEndings(std::move(line));
		if (line.empty())
		{
			continue;
		}
		if (line == "HEAD" || line == "refs/heads/main")
		{
			continue;
		}
		std::optional<ProcessResult> optionalDeleteRef = RunGit({L"update-ref", L"--no-deref", L"-d", Utf8ToWide(line)});
		if (!optionalDeleteRef)
		{
			rError = "failed to launch git update-ref --no-deref -d for " + line;
			return FixtureOperationResult::kInfrastructureError;
		}
		if (optionalDeleteRef->uiExitCode != 0)
		{
			rError = "git update-ref --no-deref -d failed for " + line;
			return FixtureOperationResult::kFailed;
		}
	}

	std::optional<ProcessResult> optionalClean = RunGit({L"clean", L"-ffdx"});
	if (!optionalClean)
	{
		rError = "failed to launch git clean -ffdx during reset";
		return FixtureOperationResult::kInfrastructureError;
	}
	if (optionalClean->uiExitCode != 0)
	{
		rError = "git clean -ffdx failed during reset";
		return FixtureOperationResult::kFailed;
	}

	std::filesystem::path logsDirectory = mRepositoryPath / L".git" / L"logs";
	if (!RemoveDirectoryTree(logsDirectory, rError))
	{
		return FixtureOperationResult::kInfrastructureError;
	}
	if (!WriteBinaryFile(logsDirectory / L"HEAD", mSeedHeadReflogBytes, ".git/logs/HEAD", rError))
	{
		return FixtureOperationResult::kInfrastructureError;
	}
	if (!WriteBinaryFile(logsDirectory / L"refs" / L"heads" / L"main", mSeedMainReflogBytes, ".git/logs/refs/heads/main", rError))
	{
		return FixtureOperationResult::kInfrastructureError;
	}
	return FixtureOperationResult::kOk;
}

} // namespace toolcli
