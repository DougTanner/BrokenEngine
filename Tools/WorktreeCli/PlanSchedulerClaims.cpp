#include "PlanSchedulerClaims.h"

#include "CoordinationStore.h"
#include "LandingLockLifecycle.h"
#include "PlanMetadata.h"
#include "ToolCliCommon.h"

#include <algorithm>
#include <iostream>
#include <unordered_map>

namespace toolcli
{

bool IsLowerHex(std::string_view text, int64_t iLength)
{
	return std::cmp_equal(text.size(), iLength) && std::all_of(text.begin(), text.end(), [](char cValue)
	{
		return (cValue >= '0' && cValue <= '9') || (cValue >= 'a' && cValue <= 'f');
	});
}

static bool ReadRequiredString(const nlohmann::json& rValue, std::string_view field, std::string& rResult)
{
	if (!rValue.contains(field) || !rValue[field].is_string())
	{
		return false;
	}
	rResult = rValue[field].get<std::string>();
	return !rResult.empty();
}

void PrintResult(nlohmann::json value, int64_t iSchemaVersion)
{
	value["schemaVersion"] = iSchemaVersion;
	std::cout << value.dump() << '\n';
}

int64_t Failure(std::string_view code, int64_t iExitCode)
{
	PrintResult({{"status", "error"}, {"code", code}}, 2);
	return iExitCode;
}

int64_t Failure(std::string_view code, std::string_view message, int64_t iExitCode)
{
	PrintResult({{"status", "error"}, {"code", code}, {"message", message}}, 2);
	return iExitCode;
}

int64_t Failure(const PrivateProjectHeadFailure& rFailure, int64_t iExitCode)
{
	PrintResult({{"status", "error"}, {"code", rFailure.code}, {"project", rFailure.project}, {"message", rFailure.message}}, 2);
	return iExitCode;
}

std::optional<std::filesystem::path> SchedulerRoot(std::wstring_view repository)
{
	std::filesystem::path localApplicationData = GetLocalApplicationDataPath();
	if (localApplicationData.empty())
	{
		return std::nullopt;
	}
	std::optional<std::string> optionalHash = coordination::HashSha256(WideToUtf8(repository));
	if (!optionalHash)
	{
		return std::nullopt;
	}
	return localApplicationData / L"BrokenEngineLocks" / L"plan-scheduler" / Utf8ToWide(*optionalHash);
}

std::optional<std::filesystem::path> ClaimPath(const std::filesystem::path& rRoot, std::wstring_view plan)
{
	std::optional<std::string> optionalHash = coordination::HashSha256(WideToUtf8(plan));
	if (!optionalHash)
	{
		return std::nullopt;
	}
	return rRoot / L"claims" / Utf8ToWide(*optionalHash + ".json");
}

bool ValidateClaim(const nlohmann::json& rClaim, std::wstring_view repository, std::wstring_view plan)
{
	if (!rClaim.is_object())
	{
		return false;
	}
	if (rClaim.size() != 8)
	{
		return false;
	}
	if (!rClaim.contains("schemaVersion"))
	{
		return false;
	}
	if (!coordination::JsonIntegerEquals(rClaim["schemaVersion"], 3))
	{
		return false;
	}
	std::unordered_map<std::string, std::string> fields;
	for (const char* pcField : {"repository", "plan", "owner", "session", "worktree", "branch", "claimedAt"})
	{
		if (!ReadRequiredString(rClaim, pcField, fields.try_emplace(pcField).first->second))
		{
			return false;
		}
	}
	if (fields.at("repository") != WideToUtf8(repository))
	{
		return false;
	}
	if (fields.at("plan") != WideToUtf8(plan))
	{
		return false;
	}
	int64_t iClaimedAt = 0;
	return ParseCanonicalUtcTimestamp(fields.at("claimedAt"), iClaimedAt);
}

bool ReadClaim(const std::filesystem::path& rPath, Claim& rClaim)
{
	std::string bytes;
	if (!ReadBinaryFile(rPath, bytes).Succeeded())
	{
		return false;
	}
	try
	{
		rClaim.json = nlohmann::json::parse(bytes);
		rClaim.path = rPath;
		return true;
	}
	catch (const nlohmann::json::exception&)
	{
		return false;
	}
}

// A claim lasts while Git lists its worktree and that folder resolves.  The folder alone proves nothing: git worktree
// remove drops a worktree from the list even when a file in use keeps its folder.  Without a listing, or when any
// listed folder cannot be resolved but may exist, the answer is unknown, and every claim counts as live.
bool ClaimIsLive(const Claim& rClaim, const std::optional<std::vector<std::filesystem::path>>& rOptionalWorktrees)
{
	if (!rOptionalWorktrees)
	{
		return true;
	}
	std::wstring claimWorktree = Utf8ToWide(rClaim.json["worktree"].get<std::string>());
	return std::ranges::any_of(*rOptionalWorktrees, [&claimWorktree](const std::filesystem::path& rWorktree)
	{
		std::optional<std::wstring> optionalWorktree = coordination::CanonicalizeDirectoryPath(rWorktree.native());
		if (optionalWorktree)
		{
			return *optionalWorktree == claimWorktree;
		}
		std::error_code error;
		return std::filesystem::exists(ExtendedLengthPath(rWorktree), error) || error;
	});
}

// Checks both the incomplete-batch marker (persisted across lease release if a multi-repo landing stops mid-batch)
// and the landing lease's validated liveness.  An expired landing lease with no batch marker is not active; an
// unreadable or unverifiable lease record fails closed while it remains on disk.
bool IsLandingOrBatchActive(std::wstring_view repository, bool& rbActive)
{
	rbActive = false;
	std::filesystem::path batchMarker = std::filesystem::path(repository) / L"worktree-landing-batch.lock";
	std::error_code batchError;
	if (std::filesystem::exists(ExtendedLengthPath(batchMarker), batchError))
	{
		rbActive = true;
		return true;
	}
	if (batchError)
	{
		return false;
	}
	std::optional<coordination::Locator> optionalLocator = coordination::MakeLocator(L"landing", repository);
	if (!optionalLocator)
	{
		return false;
	}
	std::error_code lockError;
	if (!std::filesystem::exists(ExtendedLengthPath(optionalLocator->path), lockError))
	{
		return !lockError;
	}
	nlohmann::json metadata;
	if (!coordination::ReadMetadata(optionalLocator->path, metadata))
	{
		std::error_code recheckError;
		bool bStillExists = std::filesystem::exists(ExtendedLengthPath(optionalLocator->path), recheckError);
		if (recheckError)
		{
			return false;
		}
		rbActive = bStillExists;
		return true;
	}
	int64_t iCurrentTicks = static_cast<int64_t>(coordination::CurrentUtcTicks());
	std::optional<landing::LandingLease> optionalLease = landing::ValidateLandingLease(metadata, *optionalLocator, iCurrentTicks);
	if (!optionalLease || iCurrentTicks < optionalLease->iExpiresTicks)
	{
		rbActive = true;
	}
	return true;
}

bool HealClaims(const std::filesystem::path& rRoot, std::wstring_view repository, std::wstring_view sharedBranch, const std::unordered_map<std::wstring, Plan>& rPrimaryPlans, bool bLandingInProgress, nlohmann::json& rHealed)
{
	std::filesystem::path claims = rRoot / L"claims";
	std::optional<std::vector<std::filesystem::path>> optionalWorktrees = ListWorktreePaths(repository);
	std::error_code error;
	for (std::filesystem::directory_iterator it(ExtendedLengthPath(claims), error), end; !error && it != end; it.increment(error))
	{
		if (!it->is_regular_file(error) || error || it->path().extension() != L".json")
		{
			continue;
		}
		Claim claim;
		std::wstring path;
		bool bRemove = !ReadClaim(it->path(), claim) || !claim.json.contains("plan") || !claim.json["plan"].is_string() || !NormalizePlanPath(Utf8ToWide(claim.json["plan"].get<std::string>()), path) || !ValidateClaim(claim.json, repository, path);
		if (!bRemove)
		{
			std::optional<std::filesystem::path> optionalClaimPath = ClaimPath(rRoot, path);
			if (!optionalClaimPath)
			{
				return false;
			}
			bRemove = it->path().filename() != optionalClaimPath->filename();
		}
		if (!bRemove && !ClaimIsLive(claim, optionalWorktrees))
		{
			bRemove = true;
		}
		// Absent at the target tip means a peer landing already completed or rejected the plan; a claim on a plan
		// invalid there is healed whatever the cause.  Healing an absent plan's claim is what lets the landing
		// script delete its own claim best-effort: a missed delete heals here.
		// While a landing lease or incomplete-batch marker is active, or primary moved during the snapshot, a
		// multi-repository batch may have advanced only some repositories, so defer target-tip absence healing.
		// This tip says nothing about a claim whose worktree lands on another branch or on one that cannot be read.
		if (!bRemove && !bLandingInProgress)
		{
			auto primaryIt = rPrimaryPlans.find(path);
			if (primaryIt == rPrimaryPlans.end() || !primaryIt->second.bValid)
			{
				bRemove = ReadSharedTarget(repository, Utf8ToWide(claim.json["worktree"].get<std::string>())) == sharedBranch;
			}
		}
		std::error_code removeError;
		if (bRemove && std::filesystem::remove(ExtendedLengthPath(it->path()), removeError))
		{
			rHealed.push_back(WideToUtf8(it->path().filename().wstring()));
		}
	}
	return true;
}

std::optional<std::wstring> ResolveGitCommonDirectory(const std::filesystem::path& rWorktree)
{
	std::optional<std::string> optionalCommonDirectory = RunGit({L"-C", rWorktree.wstring(), L"rev-parse", L"--path-format=absolute", L"--git-common-dir"});
	if (!optionalCommonDirectory)
	{
		return std::nullopt;
	}
	*optionalCommonDirectory = TrimLineEndings(std::move(*optionalCommonDirectory));
	return coordination::CanonicalizeDirectoryPath(Utf8ToWide(*optionalCommonDirectory));
}

std::optional<std::string> ResolveGitBranch(const std::filesystem::path& rWorktree)
{
	std::optional<std::string> optionalBranch = RunGit({L"-C", rWorktree.wstring(), L"symbolic-ref", L"--quiet", L"--short", L"HEAD"});
	if (!optionalBranch)
	{
		return std::nullopt;
	}
	*optionalBranch = TrimLineEndings(std::move(*optionalBranch));
	if (optionalBranch->empty())
	{
		return std::nullopt;
	}
	return optionalBranch;
}

std::optional<std::string> ResolvePrimaryBranch(std::wstring_view repository)
{
	std::optional<std::string> optionalBranch = RunGit({L"--git-dir", std::wstring(repository), L"symbolic-ref", L"--quiet", L"--short", L"HEAD"});
	if (!optionalBranch)
	{
		return std::nullopt;
	}
	*optionalBranch = TrimLineEndings(std::move(*optionalBranch));
	if (optionalBranch->empty())
	{
		return std::nullopt;
	}
	return optionalBranch;
}

std::optional<std::string> ResolvePrimaryReference(std::wstring_view repository)
{
	std::optional<std::string> optionalReference = RunGit({L"--git-dir", std::wstring(repository), L"symbolic-ref", L"--quiet", L"HEAD"});
	if (!optionalReference)
	{
		return std::nullopt;
	}
	*optionalReference = TrimLineEndings(std::move(*optionalReference));
	if (!optionalReference->starts_with("refs/heads/") || optionalReference->size() == std::string_view("refs/heads/").size())
	{
		return std::nullopt;
	}
	return optionalReference;
}

std::optional<std::string> ResolveCommit(const std::filesystem::path& rWorktree, std::wstring_view revision)
{
	std::optional<std::string> optionalCommit = RunGit({L"-C", rWorktree.wstring(), L"rev-parse", L"--verify", std::wstring(revision) + L"^{commit}"});
	if (!optionalCommit)
	{
		return std::nullopt;
	}
	*optionalCommit = TrimLineEndings(std::move(*optionalCommit));
	return IsLowerHex(*optionalCommit, 40) ? optionalCommit : std::nullopt;
}

std::optional<std::string> ResolveRepositoryCommit(std::wstring_view repository, std::wstring_view revision)
{
	std::optional<std::string> optionalCommit = RunGit({L"--git-dir", std::wstring(repository), L"rev-parse", L"--verify", std::wstring(revision) + L"^{commit}"});
	if (!optionalCommit)
	{
		return std::nullopt;
	}
	*optionalCommit = TrimLineEndings(std::move(*optionalCommit));
	return IsLowerHex(*optionalCommit, 40) ? optionalCommit : std::nullopt;
}

std::vector<std::string_view> SplitTerminatedFields(std::string_view text)
{
	std::vector<std::string_view> fields;
	for (int64_t iEnd = static_cast<int64_t>(text.find('\0')); iEnd != -1; iEnd = static_cast<int64_t>(text.find('\0')))
	{
		fields.push_back(text.substr(0, static_cast<size_t>(iEnd)));
		text.remove_prefix(static_cast<size_t>(iEnd + 1));
	}
	return fields;
}

std::optional<PrimaryUpstream> ResolvePrimaryUpstream(std::wstring_view directory, bool bSharedTarget)
{
	// A shared branch is cut from main, and the primary checkout can have another branch open.
	std::optional<std::string> optionalReference = bSharedTarget ? std::optional<std::string>("refs/heads/main") : RunGit({L"-C", std::wstring(directory), L"symbolic-ref", L"--quiet", L"HEAD"});
	std::optional<std::string> optionalUpstream = optionalReference ? RunGit({L"-C", std::wstring(directory), L"for-each-ref", L"--format=%(upstream:remotename)%00%(upstream:remoteref)%00%(upstream)%00", Utf8ToWide(TrimLineEndings(*optionalReference))}) : std::nullopt;
	std::vector<std::string_view> fields = optionalUpstream ? SplitTerminatedFields(*optionalUpstream) : std::vector<std::string_view>();
	if (std::ssize(fields) != 3)
	{
		return std::nullopt;
	}
	// Git names a local branch used as an upstream with the remote ".".
	if (fields.at(0) == ".")
	{
		return std::nullopt;
	}
	if (std::ranges::contains(fields, std::string_view()))
	{
		return std::nullopt;
	}
	return PrimaryUpstream {.remote = Utf8ToWide(fields.at(0)), .remoteBranch = Utf8ToWide(fields.at(1)), .trackingReference = Utf8ToWide(fields.at(2))};
}

std::string DescribeUnknownPushedMain(std::wstring_view directory)
{
	return "pushed main is unknown for '" + WideToUtf8(directory) + "': a shared branch needs local `main` to have a fetched upstream on a Git remote; in that repository run `git fetch <remote>`, then `git branch --set-upstream-to=<remote>/main main`, or `git branch --track main <remote>/main` when there is no local `main`";
}

// Returns the shared branch a worktree's session lands on; empty means the primary branch, which is also the target of a
// worktree that records none.  Fails when the directory is not a worktree of the repository or Git cannot read its config.
std::optional<std::wstring> ReadSharedTarget(std::wstring_view repository, const std::filesystem::path& rWorktree)
{
	if (ResolveGitCommonDirectory(rWorktree) != repository)
	{
		return std::nullopt;
	}
	RunProcessOptions options;
	options.uiFlags = kuiRunProcessNoWindow;
	// Git refuses --worktree in a linked worktree of a repository that has not enabled worktree config.
	std::optional<ProcessResult> optionalResult = RunGitWithOptions({L"-C", rWorktree.wstring(), L"config", L"--get", L"brokenengine.session.targetBranch"}, options);
	if (!optionalResult)
	{
		return std::nullopt;
	}
	// Git's exit code for a key that is not set.
	if (optionalResult->uiExitCode == 1)
	{
		return std::wstring();
	}
	if (optionalResult->uiExitCode != 0)
	{
		return std::nullopt;
	}
	if (!optionalResult->output.starts_with("shared/"))
	{
		return std::wstring();
	}
	return Utf8ToWide(TrimLineEndings(std::move(optionalResult->output)));
}

// A shared branch has no local branch, so its tip is the remote-tracking ref of the last fetch.  Fails for a branch
// ReadSharedTarget could not read.  Sets rFailure only when a shared target cannot read pushed main.
std::optional<SessionTarget> ResolveSessionTarget(std::wstring_view repository, const std::optional<std::wstring>& rOptionalSharedBranch, std::string& rFailure)
{
	if (!rOptionalSharedBranch)
	{
		return std::nullopt;
	}
	SessionTarget target {.sharedBranch = *rOptionalSharedBranch};
	if (target.sharedBranch.empty())
	{
		std::optional<std::string> optionalReference = ResolvePrimaryReference(repository);
		if (!optionalReference)
		{
			return std::nullopt;
		}
		target.reference = Utf8ToWide(*optionalReference);
	}
	else
	{
		std::optional<PrimaryUpstream> optionalUpstream = ResolvePrimaryUpstream(repository, true);
		std::optional<std::string> optionalPushedMainCommit = optionalUpstream ? ResolveRepositoryCommit(repository, optionalUpstream->trackingReference) : std::nullopt;
		if (!optionalPushedMainCommit)
		{
			rFailure = DescribeUnknownPushedMain(repository);
			return std::nullopt;
		}
		target.reference = L"refs/remotes/" + optionalUpstream->remote + L"/" + target.sharedBranch;
		target.pushedMainCommit = std::move(*optionalPushedMainCommit);
	}
	std::optional<std::string> optionalCommit = ResolveRepositoryCommit(repository, target.reference);
	if (!optionalCommit)
	{
		return std::nullopt;
	}
	target.commit = std::move(*optionalCommit);
	return target;
}

// The Plans a shared branch holds only because main held them when the branch was cut or main was last merged in; always
// empty for the primary branch.
std::optional<std::unordered_set<std::wstring>> ListInheritedPlans(std::wstring_view repository, const SessionTarget& rTarget)
{
	std::unordered_set<std::wstring> plans;
	if (rTarget.sharedBranch.empty())
	{
		return plans;
	}
	std::optional<std::string> optionalMergeBase = RunGit({L"--git-dir", std::wstring(repository), L"merge-base", Utf8ToWide(rTarget.pushedMainCommit), Utf8ToWide(rTarget.commit)});
	std::optional<std::string> optionalListing = optionalMergeBase ? RunGit({L"--git-dir", std::wstring(repository), L"ls-tree", L"-rz", L"--full-tree", L"--name-only", Utf8ToWide(TrimLineEndings(*optionalMergeBase)), L"--", L"Documents/Plans"}) : std::nullopt;
	if (!optionalListing)
	{
		return std::nullopt;
	}
	for (std::string_view path : SplitTerminatedFields(*optionalListing))
	{
		plans.insert(Utf8ToWide(path));
	}
	return plans;
}

// Nested private project repositories live directly under Projects/<Name> and are their own Git toplevels;
// tracked project directories share BrokenEngine's toplevel and are skipped. Returns false on a Git or path discovery failure.
bool FindPrivateProjectRepositories(const std::filesystem::path& rWorktree, std::vector<PrivateProjectRepository>& rRepositories, PrivateProjectHeadFailure& rFailure)
{
	rRepositories.clear();
	rFailure = {};
	std::filesystem::path projectsDirectory = rWorktree / L"Projects";
	std::error_code error;
	bool bExists = std::filesystem::exists(ExtendedLengthPath(projectsDirectory), error);
	if (error)
	{
		return false;
	}
	if (!bExists)
	{
		return true;
	}
	bool bIsDirectory = std::filesystem::is_directory(ExtendedLengthPath(projectsDirectory), error);
	if (error)
	{
		return false;
	}
	if (!bIsDirectory)
	{
		return true;
	}
	std::optional<std::wstring> optionalProjectsDirectory = coordination::CanonicalizeDirectoryPath(projectsDirectory.wstring());
	if (!optionalProjectsDirectory)
	{
		return false;
	}
	for (std::filesystem::directory_iterator it(ExtendedLengthPath(projectsDirectory), error), end; !error && it != end; it.increment(error))
	{
		std::error_code entryError;
		bool bEntrySymlink = it->is_symlink(entryError);
		if (entryError)
		{
			return false;
		}
		if (bEntrySymlink)
		{
			continue;
		}
		bool bEntryDirectory = it->is_directory(entryError);
		if (entryError)
		{
			return false;
		}
		if (!bEntryDirectory)
		{
			continue;
		}
		std::wstring name = it->path().filename().wstring();
		std::optional<std::wstring> optionalDirectory = coordination::CanonicalizeDirectoryPath((projectsDirectory / name).wstring());
		if (!optionalDirectory)
		{
			return false;
		}
		std::wstring expectedDirectory = *optionalProjectsDirectory + L"\\" + ToLowerInvariant(name);
		if (*optionalDirectory != expectedDirectory)
		{
			continue;
		}
		std::optional<std::string> optionalToplevel = RunGit({L"-C", *optionalDirectory, L"rev-parse", L"--show-toplevel"});
		if (!optionalToplevel)
		{
			return false;
		}
		*optionalToplevel = TrimLineEndings(std::move(*optionalToplevel));
		std::optional<std::wstring> optionalToplevelDirectory = coordination::CanonicalizeDirectoryPath(Utf8ToWide(*optionalToplevel));
		if (!optionalToplevelDirectory)
		{
			return false;
		}
		if (*optionalToplevelDirectory != *optionalDirectory)
		{
			continue;
		}
		if (!IsValidPrivateProjectName(name))
		{
			std::string projectName = WideToUtf8(name);
			rFailure = PrivateProjectHeadFailure
			{
				.code = "invalid-private-project-name",
				.project = projectName,
				.message = "private project repository '" + projectName + "' has an invalid name; private project names must match '^[A-Za-z0-9._-]+$'",
			};
			return false;
		}
		std::filesystem::path canonicalDirectory(std::move(*optionalDirectory));
		std::wstring prefix = std::wstring(kProjectsPrefix) + name + L"/";
		rRepositories.push_back({.name = std::move(name), .prefix = std::move(prefix), .repository = std::move(canonicalDirectory)});
	}
	if (error)
	{
		return false;
	}
	std::sort(rRepositories.begin(), rRepositories.end(), [](const PrivateProjectRepository& rLeft, const PrivateProjectRepository& rRight)
	{
		return Utf8PathLess(rLeft.name, rRight.name);
	});
	return true;
}

// Fails when Projects/ cannot be scanned or any present private project repository's HEAD cannot be read.
bool ResolvePrivateProjectHeads(const std::filesystem::path& rWorktree, std::vector<PrivateProjectHead>& rHeads, PrivateProjectHeadFailure& rFailure)
{
	rFailure = {};
	std::vector<PrivateProjectRepository> repositories;
	if (!FindPrivateProjectRepositories(rWorktree, repositories, rFailure))
	{
		return false;
	}
	rHeads.reserve(static_cast<size_t>(std::ssize(rHeads) + std::ssize(repositories)));
	for (PrivateProjectRepository& rProject : repositories)
	{
		std::optional<std::string> optionalCommit = ResolveCommit(rProject.repository, L"HEAD");
		if (!optionalCommit)
		{
			if (ResolveGitBranch(rProject.repository))
			{
				std::string projectName = WideToUtf8(rProject.name);
				rFailure = PrivateProjectHeadFailure
				{
					.code = "private-project-unborn-head",
					.project = projectName,
					.message = "private project repository '" + projectName + "' has no initial commit (unborn HEAD)",
				};
			}
			return false;
		}
		rHeads.push_back({.project = std::move(rProject), .commit = std::move(*optionalCommit)});
	}
	return true;
}

// The first entry is the primary worktree, where primary private project repositories sit.  A session clone's origin
// is that same path, so this one rule holds in every session, with or without a clone.
std::optional<std::vector<std::filesystem::path>> ListWorktreePaths(std::wstring_view repository)
{
	std::optional<std::string> optionalListing = RunGit({L"--git-dir", std::wstring(repository), L"worktree", L"list", L"--porcelain", L"-z"});
	if (!optionalListing)
	{
		return std::nullopt;
	}
	static constexpr std::string_view kWorktreeField = "worktree ";
	std::vector<std::filesystem::path> worktrees;
	for (std::string_view field : SplitTerminatedFields(*optionalListing))
	{
		if (field.starts_with(kWorktreeField))
		{
			worktrees.emplace_back(Utf8ToWide(field.substr(kWorktreeField.size())));
		}
	}
	if (worktrees.empty())
	{
		return std::nullopt;
	}
	return worktrees;
}

bool ResolvePrimaryPrivateProjectHeads(std::wstring_view repository, std::vector<PrivateProjectHead>& rHeads, PrivateProjectHeadFailure& rFailure)
{
	rFailure = {};
	std::optional<std::vector<std::filesystem::path>> optionalWorktrees = ListWorktreePaths(repository);
	if (!optionalWorktrees)
	{
		return false;
	}
	return ResolvePrivateProjectHeads(optionalWorktrees->at(0), rHeads, rFailure);
}

bool CollectPrimaryProjectNames(std::wstring_view repository, std::vector<std::wstring>& rProjectNames, PrivateProjectHeadFailure& rFailure)
{
	rProjectNames.clear();
	rFailure = {};
	std::optional<std::vector<std::filesystem::path>> optionalWorktrees = ListWorktreePaths(repository);
	if (!optionalWorktrees)
	{
		return false;
	}
	std::vector<PrivateProjectRepository> repositories;
	if (!FindPrivateProjectRepositories(optionalWorktrees->at(0), repositories, rFailure))
	{
		return false;
	}
	rProjectNames.reserve(static_cast<size_t>(std::ssize(repositories)));
	for (PrivateProjectRepository& rProject : repositories)
	{
		rProjectNames.push_back(std::move(rProject.name));
	}
	return true;
}

void AppendMissingProjectName(std::vector<std::wstring>& rProjectNames, std::wstring_view name)
{
	std::wstring lowerName = ToLowerInvariant(std::wstring(name));
	bool bPresent = std::ranges::any_of(rProjectNames, [&lowerName](const std::wstring& rExisting)
	{
		return ToLowerInvariant(rExisting) == lowerName;
	});
	if (!bPresent)
	{
		rProjectNames.emplace_back(name);
	}
}

const PrivateProjectHead* FindPrivateProjectHead(const std::vector<PrivateProjectHead>& rHeads, std::wstring_view name)
{
	auto it = std::ranges::find_if(rHeads, [name](const PrivateProjectHead& rHead)
	{
		return rHead.project.name == name;
	});
	return it != rHeads.end() ? &*it : nullptr;
}

bool AddPrivateProjectPlans(const std::vector<PrivateProjectHead>& rHeads, std::unordered_map<std::wstring, Plan>& rPlans, nlohmann::json& rDiagnostics)
{
	for (const PrivateProjectHead& rHead : rHeads)
	{
		if (!BuildPlansAtCommit(rHead.project.repository, Utf8ToWide(rHead.commit), rHead.project.prefix, rPlans, rDiagnostics))
		{
			return false;
		}
	}
	return true;
}

// Run in the session clone, which holds its own commits and the fetched primary history; a commit the clone lacks
// fails the check, so it counts as unrelated.
bool IsPrivateProjectAncestor(const PrivateProjectHead& rSession, std::string_view ancestor, std::string_view descendant)
{
	return RunGit({L"-C", rSession.project.repository.wstring(), L"merge-base", L"--is-ancestor", Utf8ToWide(ancestor), Utf8ToWide(descendant)}).has_value();
}

std::vector<std::wstring> CollectProjectNames(const std::vector<PrivateProjectHead>& rHeads)
{
	std::vector<std::wstring> names;
	names.reserve(static_cast<size_t>(std::ssize(rHeads)));
	for (const PrivateProjectHead& rHead : rHeads)
	{
		names.push_back(rHead.project.name);
	}
	return names;
}

static bool PrimaryProjectHeadsMatch(const std::vector<PrivateProjectHead>& rLeft, const std::vector<PrivateProjectHead>& rRight)
{
	return std::ranges::equal(rLeft, rRight, [](const PrivateProjectHead& rLeftHead, const PrivateProjectHead& rRightHead)
	{
		return rLeftHead.project.name == rRightHead.project.name && rLeftHead.commit == rRightHead.commit;
	});
}

bool IsPrimaryTipUnchanged(std::wstring_view repository, const SessionTarget& rExpectedTarget, const std::vector<PrivateProjectHead>& rExpectedProjects)
{
	std::string ignoredTargetFailure;
	std::optional<SessionTarget> optionalTarget = ResolveSessionTarget(repository, rExpectedTarget.sharedBranch, ignoredTargetFailure);
	if (!optionalTarget)
	{
		return false;
	}
	std::vector<PrivateProjectHead> currentProjects;
	PrivateProjectHeadFailure ignoredFailure {};
	if (!ResolvePrimaryPrivateProjectHeads(repository, currentProjects, ignoredFailure))
	{
		return false;
	}
	return optionalTarget->commit == rExpectedTarget.commit && optionalTarget->pushedMainCommit == rExpectedTarget.pushedMainCommit && PrimaryProjectHeadsMatch(rExpectedProjects, currentProjects);
}

// The working-tree Plans of a checkout: its own tree plus every nested private project clone's.
bool BuildWorktreePlans(const std::filesystem::path& rWorktree, std::unordered_map<std::wstring, Plan>& rPlans, nlohmann::json& rDiagnostics, std::vector<std::wstring>& rProjectNames, PrivateProjectHeadFailure& rFailure)
{
	rFailure = {};
	std::vector<PrivateProjectRepository> privateProjects;
	if (!FindPrivateProjectRepositories(rWorktree, privateProjects, rFailure))
	{
		return false;
	}
	if (!BuildPlans(rWorktree, L"", rPlans, rDiagnostics))
	{
		return false;
	}
	rProjectNames.reserve(static_cast<size_t>(std::ssize(rProjectNames) + std::ssize(privateProjects)));
	for (const PrivateProjectRepository& rProject : privateProjects)
	{
		if (!BuildPlans(rProject.repository, rProject.prefix, rPlans, rDiagnostics))
		{
			return false;
		}
		rProjectNames.push_back(rProject.name);
	}
	return true;
}

// Healing classifies against the target tip rather than the caller's tree, so a session that has already
// deleted its own terminal target never heals its own live claim.  Primary private project Plans join whatever the
// caller's clone state, so a session without a clone never heals a live peer claim.
bool BuildPrimaryTipPlans(std::wstring_view repository, const std::filesystem::path& rWorktree, const SessionTarget& rTarget, std::unordered_map<std::wstring, Plan>& rPlans, PrivateProjectHeadFailure& rHeadFailure, std::vector<PrivateProjectHead>& rPrimaryProjects)
{
	rHeadFailure = {};
	nlohmann::json ignored = nlohmann::json::array();
	if (!BuildPlansAtCommit(rWorktree, Utf8ToWide(rTarget.commit), L"", rPlans, ignored))
	{
		return false;
	}
	if (!ResolvePrimaryPrivateProjectHeads(repository, rPrimaryProjects, rHeadFailure))
	{
		return false;
	}
	return AddPrivateProjectPlans(rPrimaryProjects, rPlans, ignored);
}

bool ResolveContext(const Arguments& rArguments, std::wstring& rRepository, std::filesystem::path& rWorktree)
{
	std::optional<std::wstring> optionalRepository = coordination::CanonicalizeDirectoryPath(rArguments.repository);
	std::optional<std::wstring> optionalWorktree = coordination::CanonicalizeDirectoryPath(rArguments.worktree);
	if (!optionalRepository || !optionalWorktree)
	{
		return false;
	}
	if (ResolveGitCommonDirectory(*optionalWorktree) != optionalRepository)
	{
		return false;
	}
	rRepository = std::move(*optionalRepository); rWorktree = std::move(*optionalWorktree);
	return true;
}

bool ResolveWorktreeContext(const Arguments& rArguments, std::wstring& rRepository, std::filesystem::path& rWorktree)
{
	std::optional<std::wstring> optionalWorktree = coordination::CanonicalizeDirectoryPath(rArguments.worktree);
	if (!optionalWorktree)
	{
		return false;
	}
	std::optional<std::wstring> optionalCommonDirectory = ResolveGitCommonDirectory(*optionalWorktree);
	if (!optionalCommonDirectory)
	{
		return false;
	}
	std::optional<std::wstring> optionalRepository = optionalCommonDirectory;
	if (!rArguments.repository.empty())
	{
		optionalRepository = coordination::CanonicalizeDirectoryPath(rArguments.repository);
	}
	if (!optionalRepository || optionalRepository != optionalCommonDirectory)
	{
		return false;
	}
	rRepository = std::move(*optionalRepository);
	rWorktree = std::move(*optionalWorktree);
	return true;
}

// One claim per session, discovered by owner/session identity rather than by plan membership: a session whose
// tree no longer carries its claimed plan still owns the claim, and gating discovery on a plan map would let it
// escape and mint a duplicate.  Any scan ambiguity fails closed for the same reason.
bool FindSessionClaim(const std::filesystem::path& rRoot, std::wstring_view repository, const Arguments& rArguments, std::wstring& rPlanPath, Claim& rClaim, bool& rbFound)
{
	rbFound = false;
	std::error_code error;
	for (std::filesystem::directory_iterator it(ExtendedLengthPath(rRoot / L"claims"), error), end; !error && it != end; it.increment(error))
	{
		if (!it->is_regular_file(error) || error || it->path().extension() != L".json")
		{
			continue;
		}
		Claim claim;
		std::wstring path;
		if (!ReadClaim(it->path(), claim) || !claim.json.contains("plan") || !claim.json["plan"].is_string() || !NormalizePlanPath(Utf8ToWide(claim.json["plan"].get<std::string>()), path) || !ValidateClaim(claim.json, repository, path))
		{
			continue;
		}
		if (claim.json["owner"].get<std::string>() != WideToUtf8(rArguments.owner) || claim.json["session"].get<std::string>() != WideToUtf8(rArguments.session))
		{
			continue;
		}
		rPlanPath = std::move(path);
		rClaim = std::move(claim);
		rbFound = true;
		return true;
	}
	return !error || error == std::errc::no_such_file_or_directory;
}

void PrintClaim(std::string_view code, std::wstring_view planPath, const nlohmann::json& rClaim)
{
	PrintResult({{"status", "ok"}, {"code", code}, {"plan", WideToUtf8(planPath)}, {"owner", rClaim["owner"]}, {"session", rClaim["session"]}, {"worktree", rClaim["worktree"]}, {"branch", rClaim["branch"]}, {"claimedAt", rClaim["claimedAt"]}}, 3);
}

} // namespace toolcli
