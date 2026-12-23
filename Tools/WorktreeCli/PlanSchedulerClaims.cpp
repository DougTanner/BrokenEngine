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
	if (rClaim.size() != 9)
	{
		return false;
	}
	if (!rClaim.contains("schemaVersion"))
	{
		return false;
	}
	if (!coordination::JsonIntegerEquals(rClaim["schemaVersion"], 2))
	{
		return false;
	}
	std::unordered_map<std::string, std::string> fields;
	for (const char* pcField : {"repository", "plan", "owner", "session", "worktree", "branch", "claimedAt", "expiresAt"})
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
	int64_t iExpiresAt = 0;
	return ParseCanonicalUtcTimestamp(fields.at("claimedAt"), iClaimedAt) && ParseCanonicalUtcTimestamp(fields.at("expiresAt"), iExpiresAt) && iExpiresAt > iClaimedAt && iExpiresAt - iClaimedAt == kiClaimLifetimeTicks;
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

bool ClaimIsLive(const Claim& rClaim)
{
	int64_t iExpiry = 0;
	return coordination::ParseUtcTimestamp(rClaim.json["expiresAt"].get<std::string>(), iExpiry) && iExpiry > static_cast<int64_t>(coordination::CurrentUtcTicks());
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

bool HealClaims(const std::filesystem::path& rRoot, std::wstring_view repository, const std::unordered_map<std::wstring, Plan>& rPrimaryPlans, bool bLandingInProgress, nlohmann::json& rHealed)
{
	std::filesystem::path claims = rRoot / L"claims";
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
		if (!bRemove && !ClaimIsLive(claim))
		{
			bRemove = true;
		}
		// Absent or demoted at the primary tip means a peer landing already completed or rejected the plan.  This
		// rule is what lets the landing script delete its own claim best-effort: a missed delete heals here.
		// While a landing lease or incomplete-batch marker is active, or primary moved during the snapshot, a
		// multi-repository batch may have advanced only some repositories, so defer primary-tip absence healing.
		if (!bRemove && !bLandingInProgress)
		{
			auto primaryIt = rPrimaryPlans.find(path);
			if (primaryIt == rPrimaryPlans.end() || !primaryIt->second.bValid)
			{
				bRemove = true;
			}
		}
		if (!bRemove && !coordination::CanonicalizeDirectoryPath(Utf8ToWide(claim.json["worktree"].get<std::string>())))
		{
			bRemove = true;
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

// Primary private project repositories sit in the main engine worktree, the first worktree list entry.  A session
// clone's origin is that same path, so this one rule holds in every session, with or without a clone.
static std::optional<std::filesystem::path> ResolvePrimaryWorktreePath(std::wstring_view repository)
{
	std::optional<std::string> optionalListing = RunGit({L"--git-dir", std::wstring(repository), L"worktree", L"list", L"--porcelain", L"-z"});
	if (!optionalListing || !optionalListing->starts_with("worktree "))
	{
		return std::nullopt;
	}
	int64_t iEnd = static_cast<int64_t>(optionalListing->find('\0'));
	if (iEnd == -1)
	{
		return std::nullopt;
	}
	int64_t iBegin = std::ssize(std::string_view("worktree "));
	return std::filesystem::path(Utf8ToWide(std::string_view(optionalListing->data() + iBegin, static_cast<size_t>(iEnd - iBegin))));
}

bool ResolvePrimaryPrivateProjectHeads(std::wstring_view repository, std::vector<PrivateProjectHead>& rHeads, PrivateProjectHeadFailure& rFailure)
{
	rFailure = {};
	std::optional<std::filesystem::path> optionalPrimaryWorktree = ResolvePrimaryWorktreePath(repository);
	if (!optionalPrimaryWorktree)
	{
		return false;
	}
	return ResolvePrivateProjectHeads(*optionalPrimaryWorktree, rHeads, rFailure);
}

bool CollectPrimaryProjectNames(std::wstring_view repository, std::vector<std::wstring>& rProjectNames, PrivateProjectHeadFailure& rFailure)
{
	rProjectNames.clear();
	rFailure = {};
	std::optional<std::filesystem::path> optionalPrimaryWorktree = ResolvePrimaryWorktreePath(repository);
	if (!optionalPrimaryWorktree)
	{
		return false;
	}
	std::vector<PrivateProjectRepository> repositories;
	if (!FindPrivateProjectRepositories(*optionalPrimaryWorktree, repositories, rFailure))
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

bool IsPrimaryTipUnchanged(std::wstring_view repository, std::string_view expectedEngineCommit, const std::vector<PrivateProjectHead>& rExpectedProjects)
{
	std::optional<std::string> optionalReference = ResolvePrimaryReference(repository);
	std::optional<std::string> optionalTip = optionalReference ? ResolveRepositoryCommit(repository, Utf8ToWide(*optionalReference)) : std::nullopt;
	if (!optionalTip)
	{
		return false;
	}
	std::vector<PrivateProjectHead> currentProjects;
	PrivateProjectHeadFailure ignoredFailure {};
	if (!ResolvePrimaryPrivateProjectHeads(repository, currentProjects, ignoredFailure))
	{
		return false;
	}
	return *optionalTip == expectedEngineCommit && PrimaryProjectHeadsMatch(rExpectedProjects, currentProjects);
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

// Healing classifies against the primary tip rather than the caller's tree, so a session that has already
// deleted its own terminal target never heals its own live claim.  Primary private project Plans join whatever the
// caller's clone state, so a session without a clone never heals a live peer claim.
bool BuildPrimaryTipPlans(std::wstring_view repository, const std::filesystem::path& rWorktree, std::unordered_map<std::wstring, Plan>& rPlans, PrivateProjectHeadFailure& rHeadFailure, PrimaryTipState& rState)
{
	rHeadFailure = {};
	std::optional<std::string> optionalReference = ResolvePrimaryReference(repository);
	std::optional<std::string> optionalTip = optionalReference ? ResolveRepositoryCommit(repository, Utf8ToWide(*optionalReference)) : std::nullopt;
	if (!optionalTip)
	{
		return false;
	}
	nlohmann::json ignored = nlohmann::json::array();
	std::vector<PrivateProjectHead> primaryProjects;
	if (!BuildPlansAtCommit(rWorktree, Utf8ToWide(*optionalTip), L"", rPlans, ignored))
	{
		return false;
	}
	if (!ResolvePrimaryPrivateProjectHeads(repository, primaryProjects, rHeadFailure))
	{
		return false;
	}
	if (!AddPrivateProjectPlans(primaryProjects, rPlans, ignored))
	{
		return false;
	}
	rState.engineCommit = std::move(*optionalTip);
	rState.privateProjects = std::move(primaryProjects);
	return true;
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
		if (!ClaimIsLive(claim))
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
	PrintResult({{"status", "ok"}, {"code", code}, {"plan", WideToUtf8(planPath)}, {"owner", rClaim["owner"]}, {"session", rClaim["session"]}, {"worktree", rClaim["worktree"]}, {"branch", rClaim["branch"]}, {"claimedAt", rClaim["claimedAt"]}, {"expiresAt", rClaim["expiresAt"]}}, 2);
}

} // namespace toolcli
