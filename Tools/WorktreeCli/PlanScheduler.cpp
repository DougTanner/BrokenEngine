#include "PlanScheduler.h"

#include "CoordinationStore.h"
#include "LandingLockLifecycle.h"
#include "PlanMetadata.h"
#include "ToolCliCommon.h"

#include <algorithm>
#include <iostream>
#include <span>
#include <unordered_map>

namespace toolcli
{

constexpr int64_t kiClaimLifetimeTicks = 48i64 * 60i64 * 60i64 * 10'000'000i64;
// Scheduler changes queue behind peer sessions, so the guard waits far longer than the
// Guard default; deliberately separate from the build lock's wait.
constexpr int64_t kiSchedulerGuardWaitSeconds = 500;

constexpr uint32_t kuiArgumentUserAuthorizedRejection = 1ui32 << 0;
constexpr uint32_t kuiArgumentLintOnly = 1ui32 << 1;
constexpr uint32_t kuiArgumentAllowAgentCliMismatch = 1ui32 << 2;

struct Arguments
{
	std::wstring repository;
	std::wstring worktree;
	std::wstring primaryWorktree;
	std::wstring branch;
	std::wstring owner;
	std::wstring session;
	std::wstring plan;
	int64_t iTier = 0;
	uint32_t uiFlags = 0;
};

struct Claim
{
	std::filesystem::path path;
	nlohmann::json json;
};

static bool IsLowerHex(std::string_view text, int64_t iLength)
{
	return std::cmp_equal(text.size(), iLength) && std::all_of(text.begin(), text.end(), [](char cValue)
	{
		return (cValue >= '0' && cValue <= '9') || (cValue >= 'a' && cValue <= 'f');
	});
}

static std::string_view ParseSessionAgentCli(std::string_view branch)
{
	int64_t iSlash = static_cast<int64_t>(branch.find('/'));
	if (iSlash == -1)
	{
		return std::string_view();
	}
	std::string_view cli = branch.substr(0, static_cast<size_t>(iSlash));
	std::string_view uuid = branch.substr(static_cast<size_t>(iSlash + 1));
	if (!IsValidAgentCli(cli))
	{
		return std::string_view();
	}
	if (std::ssize(uuid) != 36)
	{
		return std::string_view();
	}
	if (uuid[8] != '-' || uuid[13] != '-' || uuid[18] != '-' || uuid[23] != '-')
	{
		return std::string_view();
	}
	if (!IsLowerHex(uuid.substr(0, 8), 8) || !IsLowerHex(uuid.substr(9, 4), 4) || !IsLowerHex(uuid.substr(14, 4), 4) || !IsLowerHex(uuid.substr(19, 4), 4) || !IsLowerHex(uuid.substr(24, 12), 12))
	{
		return std::string_view();
	}
	return cli;
}

static std::string_view FindAgentCliMismatch(const Plan& rSessionPlan, const Plan* pPrimaryPlan, std::string_view sessionAgentCli)
{
	if (!rSessionPlan.agentCli.empty() && rSessionPlan.agentCli != sessionAgentCli)
	{
		return rSessionPlan.agentCli;
	}
	if (pPrimaryPlan != nullptr && !pPrimaryPlan->agentCli.empty() && pPrimaryPlan->agentCli != sessionAgentCli)
	{
		return pPrimaryPlan->agentCli;
	}
	return std::string_view();
}


static bool ReadRequiredString(const nlohmann::json& rValue, std::string_view field, std::string& rResult)
{
	if (!rValue.is_object() || !rValue.contains(field) || !rValue[field].is_string())
	{
		return false;
	}
	rResult = rValue[field].get<std::string>();
	return !rResult.empty();
}

static void PrintResult(nlohmann::json value, int64_t iSchemaVersion)
{
	value["schemaVersion"] = iSchemaVersion;
	std::cout << value.dump() << '\n';
}

static int64_t Failure(std::string_view code, int64_t iExitCode = kiExitFailure)
{
	PrintResult({{"status", "error"}, {"code", code}}, 2);
	return iExitCode;
}

static int64_t Failure(std::string_view code, std::string_view message, int64_t iExitCode = kiExitFailure)
{
	PrintResult({{"status", "error"}, {"code", code}, {"message", message}}, 2);
	return iExitCode;
}


static bool ParseArguments(std::span<wchar_t* const> argumentValues, int64_t iStart, Arguments& rArguments)
{
	for (int64_t i = iStart; i < std::ssize(argumentValues); ++i)
	{
		std::wstring_view option = argumentValues[i];
		if (option == L"--user-authorized-rejection")
		{
			rArguments.uiFlags |= kuiArgumentUserAuthorizedRejection;
			continue;
		}
		if (option == L"--lint-only")
		{
			rArguments.uiFlags |= kuiArgumentLintOnly;
			continue;
		}
		if (option == L"--allow-agent-cli-mismatch")
		{
			rArguments.uiFlags |= kuiArgumentAllowAgentCliMismatch;
			continue;
		}
		if (option == L"--tier")
		{
			if (++i >= std::ssize(argumentValues))
			{
				return false;
			}
			std::wstring_view tier = argumentValues[i];
			if (tier != L"1" && tier != L"2" && tier != L"3")
			{
				return false;
			}
			rArguments.iTier = tier[0] - L'0';
			continue;
		}
		std::wstring* pDestination = nullptr;
		if (option == L"--repo")
		{
			pDestination = &rArguments.repository;
		}
		else if (option == L"--worktree")
		{
			pDestination = &rArguments.worktree;
		}
		else if (option == L"--primary-worktree")
		{
			pDestination = &rArguments.primaryWorktree;
		}
		else if (option == L"--branch")
		{
			pDestination = &rArguments.branch;
		}
		else if (option == L"--owner")
		{
			pDestination = &rArguments.owner;
		}
		else if (option == L"--session")
		{
			pDestination = &rArguments.session;
		}
		else if (option == L"--plan")
		{
			pDestination = &rArguments.plan;
		}
		else
		{
			return false;
		}
		if (++i >= std::ssize(argumentValues))
		{
			return false;
		}
		*pDestination = argumentValues[i];
	}
	return true;
}

static std::optional<std::filesystem::path> SchedulerRoot(std::wstring_view repository)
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

static std::optional<std::filesystem::path> ClaimPath(const std::filesystem::path& rRoot, std::wstring_view plan)
{
	std::optional<std::string> optionalHash = coordination::HashSha256(WideToUtf8(plan));
	if (!optionalHash)
	{
		return std::nullopt;
	}
	return rRoot / L"claims" / Utf8ToWide(*optionalHash + ".json");
}

static bool ValidateClaim(const nlohmann::json& rClaim, std::wstring_view repository, std::wstring_view plan)
{
	// An exact field count rejects every schema-v1 record, which is how the pre-cutover claims are collected.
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

static bool ReadClaim(const std::filesystem::path& rPath, Claim& rClaim)
{
	std::string bytes;
	if (!ReadBytes(rPath, bytes))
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

static bool ClaimIsLive(const Claim& rClaim)
{
	int64_t iExpiry = 0;
	return coordination::ParseUtcTimestamp(rClaim.json["expiresAt"].get<std::string>(), iExpiry) && iExpiry > static_cast<int64_t>(coordination::CurrentUtcTicks());
}

// Checks both the incomplete-batch marker (persisted across lease release if a multi-repo landing stops mid-batch)
// and the landing lease's validated liveness.  An expired landing lease with no batch marker is not active; an
// unreadable or unverifiable lease record fails closed while it remains on disk.
static bool IsLandingOrBatchActive(std::wstring_view repository, bool& rbActive)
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

static bool HealClaims(const std::filesystem::path& rRoot, std::wstring_view repository, const std::unordered_map<std::wstring, Plan>& rPrimaryPlans, bool bLandingInProgress, nlohmann::json& rHealed)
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
			auto primary = rPrimaryPlans.find(path);
			if (primary == rPrimaryPlans.end() || !primary->second.bValid)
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


static std::optional<std::wstring> ResolveGitCommonDirectory(const std::filesystem::path& rWorktree)
{
	std::optional<std::string> optionalCommonDirectory = RunGit({L"-C", rWorktree.wstring(), L"rev-parse", L"--path-format=absolute", L"--git-common-dir"});
	if (!optionalCommonDirectory)
	{
		return std::nullopt;
	}
	*optionalCommonDirectory = TrimLineEndings(std::move(*optionalCommonDirectory));
	return coordination::CanonicalizeDirectoryPath(Utf8ToWide(*optionalCommonDirectory));
}

static std::optional<std::string> ResolveGitBranch(const std::filesystem::path& rWorktree)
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

static std::optional<std::string> ResolvePrimaryBranch(std::wstring_view repository)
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

static std::optional<std::string> ResolvePrimaryReference(std::wstring_view repository)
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

static std::optional<std::string> ResolveCommit(const std::filesystem::path& rWorktree, std::wstring_view revision)
{
	std::optional<std::string> optionalCommit = RunGit({L"-C", rWorktree.wstring(), L"rev-parse", L"--verify", std::wstring(revision) + L"^{commit}"});
	if (!optionalCommit)
	{
		return std::nullopt;
	}
	*optionalCommit = TrimLineEndings(std::move(*optionalCommit));
	return IsLowerHex(*optionalCommit, 40) ? optionalCommit : std::nullopt;
}

static std::optional<std::string> ResolveRepositoryCommit(std::wstring_view repository, std::wstring_view revision)
{
	std::optional<std::string> optionalCommit = RunGit({L"--git-dir", std::wstring(repository), L"rev-parse", L"--verify", std::wstring(revision) + L"^{commit}"});
	if (!optionalCommit)
	{
		return std::nullopt;
	}
	*optionalCommit = TrimLineEndings(std::move(*optionalCommit));
	return IsLowerHex(*optionalCommit, 40) ? optionalCommit : std::nullopt;
}

struct PrivateProjectRepository
{
	std::wstring name;
	std::wstring prefix;
	std::filesystem::path repository;
};

struct PrivateProjectHead
{
	PrivateProjectRepository project;
	std::string commit;
};

struct PrivateProjectHeadFailure
{
	std::string code;
	std::string project;
	std::string message;
};

struct PrimaryTipState
{
	std::string engineCommit;
	std::vector<PrivateProjectHead> privateProjects;
};

static int64_t Failure(const PrivateProjectHeadFailure& rFailure, int64_t iExitCode = kiExitFailure)
{
	PrintResult({{"status", "error"}, {"code", rFailure.code}, {"project", rFailure.project}, {"message", rFailure.message}}, 2);
	return iExitCode;
}

// Nested private project repositories live directly under Projects/<Name> and are their own Git toplevels;
// tracked project directories share BrokenEngine's toplevel and are skipped. Returns false on a Git or path discovery failure.
static bool FindPrivateProjectRepositories(const std::filesystem::path& rWorktree, std::vector<PrivateProjectRepository>& rRepositories, PrivateProjectHeadFailure& rFailure)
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
static bool ResolvePrivateProjectHeads(const std::filesystem::path& rWorktree, std::vector<PrivateProjectHead>& rHeads, PrivateProjectHeadFailure& rFailure)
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

static bool ResolvePrimaryPrivateProjectHeads(std::wstring_view repository, std::vector<PrivateProjectHead>& rHeads, PrivateProjectHeadFailure& rFailure)
{
	rFailure = {};
	std::optional<std::filesystem::path> optionalPrimaryWorktree = ResolvePrimaryWorktreePath(repository);
	if (!optionalPrimaryWorktree)
	{
		return false;
	}
	return ResolvePrivateProjectHeads(*optionalPrimaryWorktree, rHeads, rFailure);
}

static bool CollectPrimaryProjectNames(std::wstring_view repository, std::vector<std::wstring>& rProjectNames, PrivateProjectHeadFailure& rFailure)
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

static void AppendMissingProjectName(std::vector<std::wstring>& rProjectNames, std::wstring_view name)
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

static const PrivateProjectHead* FindPrivateProjectHead(const std::vector<PrivateProjectHead>& rHeads, std::wstring_view name)
{
	auto it = std::ranges::find_if(rHeads, [name](const PrivateProjectHead& rHead)
	{
		return rHead.project.name == name;
	});
	return it != rHeads.end() ? &*it : nullptr;
}

static bool AddPrivateProjectPlans(const std::vector<PrivateProjectHead>& rHeads, std::unordered_map<std::wstring, Plan>& rPlans, nlohmann::json& rDiagnostics)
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
static bool IsPrivateProjectAncestor(const PrivateProjectHead& rSession, std::string_view ancestor, std::string_view descendant)
{
	return RunGit({L"-C", rSession.project.repository.wstring(), L"merge-base", L"--is-ancestor", Utf8ToWide(ancestor), Utf8ToWide(descendant)}).has_value();
}

static std::vector<std::wstring> CollectProjectNames(const std::vector<PrivateProjectHead>& rHeads)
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

static bool IsPrimaryTipUnchanged(std::wstring_view repository, std::string_view expectedEngineCommit, const std::vector<PrivateProjectHead>& rExpectedProjects)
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
static bool BuildWorktreePlans(const std::filesystem::path& rWorktree, std::unordered_map<std::wstring, Plan>& rPlans, nlohmann::json& rDiagnostics, std::vector<std::wstring>& rProjectNames, PrivateProjectHeadFailure& rFailure)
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
static bool BuildPrimaryTipPlans(std::wstring_view repository, const std::filesystem::path& rWorktree, std::unordered_map<std::wstring, Plan>& rPlans, PrivateProjectHeadFailure& rHeadFailure, PrimaryTipState& rState)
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

static bool ResolveContext(const Arguments& rArguments, std::wstring& rRepository, std::filesystem::path& rWorktree)
{
	std::optional<std::wstring> optionalRepository = coordination::CanonicalizeDirectoryPath(rArguments.repository);
	std::optional<std::wstring> optionalWorktree = coordination::CanonicalizeDirectoryPath(rArguments.worktree);
	if (!optionalRepository || !optionalWorktree || ResolveGitCommonDirectory(*optionalWorktree) != optionalRepository)
	{
		return false;
	}
	rRepository = std::move(*optionalRepository); rWorktree = std::move(*optionalWorktree);
	return true;
}

static bool ResolveWorktreeContext(const Arguments& rArguments, std::wstring& rRepository, std::filesystem::path& rWorktree)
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
static bool FindSessionClaim(const std::filesystem::path& rRoot, std::wstring_view repository, const Arguments& rArguments, std::wstring& rPlanPath, Claim& rClaim, bool& rbFound)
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

static void PrintClaim(std::string_view code, std::wstring_view planPath, const nlohmann::json& rClaim)
{
	PrintResult({{"status", "ok"}, {"code", code}, {"plan", WideToUtf8(planPath)}, {"owner", rClaim["owner"]}, {"session", rClaim["session"]}, {"worktree", rClaim["worktree"]}, {"branch", rClaim["branch"]}, {"claimedAt", rClaim["claimedAt"]}, {"expiresAt", rClaim["expiresAt"]}}, 2);
}

static int64_t RunValidate(const Arguments& rArguments)
{
	std::wstring repository; std::filesystem::path worktree;
	if (!ResolveContext(rArguments, repository, worktree))
	{
		return Failure("invalid-context");
	}
	std::wstring requestedPlan;
	if (!rArguments.plan.empty() && !NormalizePlanPath(rArguments.plan, requestedPlan))
	{
		return Failure("invalid-plan");
	}
	std::unordered_map<std::wstring, Plan> plans; nlohmann::json diagnostics = nlohmann::json::array();
	std::vector<std::wstring> worktreeProjectNames;
	PrivateProjectHeadFailure worktreeHeadFailure {};
	if (!BuildWorktreePlans(worktree, plans, diagnostics, worktreeProjectNames, worktreeHeadFailure))
	{
		return !worktreeHeadFailure.code.empty() ? Failure(worktreeHeadFailure) : Failure("scan-failed");
	}
	std::vector<std::wstring> knownProjectNames;
	PrivateProjectHeadFailure primaryProjectFailure {};
	if (!CollectPrimaryProjectNames(repository, knownProjectNames, primaryProjectFailure))
	{
		return !primaryProjectFailure.code.empty() ? Failure(primaryProjectFailure) : Failure("scan-failed");
	}
	for (const std::wstring& rProjectName : worktreeProjectNames)
	{
		AppendMissingProjectName(knownProjectNames, rProjectName);
	}
	if (!requestedPlan.empty() && FindNonCanonicalProjectName(requestedPlan, knownProjectNames))
	{
		return Failure("invalid-plan");
	}
	if (!requestedPlan.empty() && !plans.contains(requestedPlan))
	{
		return Failure("plan-not-found", kiExitStateConflict);
	}
	RejectNonCanonicalProjectDependencies(plans, knownProjectNames, diagnostics);
	MarkCycles(plans, diagnostics);
	// The lint result is complete above; only the heal below needs scheduler storage and the guard, so
	// --lint-only skips that block entirely and reports an empty healedClaims to keep one output shape.
	nlohmann::json healed = nlohmann::json::array();
	if ((rArguments.uiFlags & kuiArgumentLintOnly) == 0)
	{
		std::optional<std::filesystem::path> optionalSchedulerRoot = SchedulerRoot(repository);
		if (!optionalSchedulerRoot)
		{
			return Failure("local-app-data-unavailable");
		}
		std::filesystem::path guardPath = *optionalSchedulerRoot / L"scheduler.guard";
		if (!coordination::EnsureParentDirectory(guardPath))
		{
			return Failure("storage-failed");
		}
		bool bContentionObserved = false;
		std::string failureReason;
		coordination::Guard guard(guardPath, bContentionObserved, failureReason, kiSchedulerGuardWaitSeconds * 1'000, 10'000);
		if (!guard.mbValid)
		{
			// Only contention is a state conflict; anything else means the lock file itself is unusable.
			return bContentionObserved ? Failure("busy", kiExitStateConflict) : Failure("guard-unavailable");
		}
		bool bLandingBefore = false;
		if (!IsLandingOrBatchActive(repository, bLandingBefore))
		{
			return Failure("local-app-data-unavailable");
		}
		std::unordered_map<std::wstring, Plan> primaryPlans;
		PrivateProjectHeadFailure headFailure {};
		PrimaryTipState primaryState {};
		if (BuildPrimaryTipPlans(repository, worktree, primaryPlans, headFailure, primaryState))
		{
			bool bLandingAfter = false;
			if (!IsLandingOrBatchActive(repository, bLandingAfter))
			{
				return Failure("local-app-data-unavailable");
			}
			bool bPrimaryUnchanged = IsPrimaryTipUnchanged(repository, primaryState.engineCommit, primaryState.privateProjects);
			bool bLandingInProgress = bLandingBefore || bLandingAfter || !bPrimaryUnchanged;
			// Healing must classify the primary tip exactly as claim-next does, so a cycle or non-canonical
			// project dependency there invalidates the same plans.  Its diagnostics go to a separate sink because
			// the reported ones describe only the working tree.
			nlohmann::json primaryDiagnostics = nlohmann::json::array();
			std::vector<std::wstring> primaryProjectNames = CollectProjectNames(primaryState.privateProjects);
			RejectNonCanonicalProjectDependencies(primaryPlans, primaryProjectNames, primaryDiagnostics);
			MarkCycles(primaryPlans, primaryDiagnostics);
			if (!HealClaims(*optionalSchedulerRoot, repository, primaryPlans, bLandingInProgress, healed))
			{
				return Failure("local-app-data-unavailable");
			}
		}
		else if (!headFailure.code.empty())
		{
			return Failure(headFailure);
		}
	}
	nlohmann::json output = {{"operation", "validate"}, {"status", diagnostics.empty() ? "valid" : "invalid"}, {"code", diagnostics.empty() ? "ok" : "invalid-plans"}, {"message", diagnostics.empty() ? "plan metadata is valid" : "some plans are excluded from selection"}, {"diagnostics", std::move(diagnostics)}, {"notices", nlohmann::json::array()}, {"healedClaims", std::move(healed)}, {"plans", nlohmann::json::array()}};
	for (const std::wstring& rPath : GetSortedPlanPaths(plans))
	{
		const Plan& rPlan = plans.at(rPath);
		if (!rPlan.bValid)
		{
			continue;
		}
		if (!requestedPlan.empty() && rPath != requestedPlan)
		{
			continue;
		}
		for (const std::wstring& rDependency : rPlan.dependencies)
		{
			if (plans.find(rDependency) == plans.end())
			{
				output["notices"].push_back({{"plan", WideToUtf8(rPath)}, {"code", "stale-dependency"}, {"dependency", WideToUtf8(rDependency)}});
			}
		}
	}
	std::vector<const Plan*> outputPlans;
	for (const auto& [rPath, rPlan] : plans)
	{
		if (rPlan.bValid && (requestedPlan.empty() || rPath == requestedPlan))
		{
			outputPlans.push_back(&rPlan);
		}
	}
	std::sort(outputPlans.begin(), outputPlans.end(), [](const Plan* pLeft, const Plan* pRight)
	{
		return pLeft->createdUtc != pRight->createdUtc ? pLeft->createdUtc > pRight->createdUtc : Utf8PathLess(pLeft->path, pRight->path);
	});
	for (const Plan* pPlan : outputPlans)
	{
		nlohmann::json dependencies = nlohmann::json::array();
		for (const std::wstring& rDependency : pPlan->dependencies)
		{
			dependencies.push_back(WideToUtf8(rDependency));
		}
		output["plans"].push_back({{"path", WideToUtf8(pPlan->path)}, {"createdUtc", pPlan->createdUtc}, {"dependsOn", std::move(dependencies)}, {"tier", pPlan->iTier}});
	}
	PrintResult(std::move(output), 1);
	return kiExitOk;
}

// A read-only preview of the scheduler row states from the session tree.  It heals nothing, takes no scheduler
// guard, and creates no scheduler storage, so a claim record it cannot use is ignored here rather than deleted.
static int64_t RunList(const Arguments& rArguments)
{
	std::wstring repository; std::filesystem::path worktree;
	if (!ResolveContext(rArguments, repository, worktree))
	{
		return Failure("invalid-context");
	}
	bool bLandingBefore = false;
	if (!IsLandingOrBatchActive(repository, bLandingBefore))
	{
		return Failure("local-app-data-unavailable");
	}
	std::optional<std::string> optionalPrimaryReference = ResolvePrimaryReference(repository);
	std::optional<std::string> optionalPrimaryCommit = optionalPrimaryReference ? ResolveRepositoryCommit(repository, Utf8ToWide(*optionalPrimaryReference)) : std::nullopt;
	if (!optionalPrimaryCommit)
	{
		return Failure("primary-revision-failed");
	}
	// Listing reads only committed trees, so any session on the primary line is a legitimate view: behind the
	// primary tip, or ahead of it after landing preparation rebased the session onto the current tip.
	std::optional<std::string> optionalSessionCommit = ResolveCommit(worktree, L"HEAD");
	if (!optionalSessionCommit || (!RunGit({L"--git-dir", repository, L"merge-base", L"--is-ancestor", Utf8ToWide(*optionalSessionCommit), Utf8ToWide(*optionalPrimaryCommit)}) && !RunGit({L"--git-dir", repository, L"merge-base", L"--is-ancestor", Utf8ToWide(*optionalPrimaryCommit), Utf8ToWide(*optionalSessionCommit)})))
	{
		return Failure("git-identity-mismatch");
	}
	std::vector<PrivateProjectHead> primaryProjects;
	PrivateProjectHeadFailure headFailure {};
	if (!ResolvePrimaryPrivateProjectHeads(repository, primaryProjects, headFailure))
	{
		return !headFailure.code.empty() ? Failure(headFailure) : Failure("primary-revision-failed");
	}
	std::vector<PrivateProjectHead> sessionProjects;
	if (!ResolvePrivateProjectHeads(worktree, sessionProjects, headFailure))
	{
		return !headFailure.code.empty() ? Failure(headFailure) : Failure("git-identity-mismatch");
	}
	for (const PrivateProjectHead& rSessionProject : sessionProjects)
	{
		const PrivateProjectHead* pPrimaryProject = FindPrivateProjectHead(primaryProjects, rSessionProject.project.name);
		if (pPrimaryProject == nullptr)
		{
			return Failure("git-identity-mismatch");
		}
		if (!IsPrivateProjectAncestor(rSessionProject, rSessionProject.commit, pPrimaryProject->commit) && !IsPrivateProjectAncestor(rSessionProject, pPrimaryProject->commit, rSessionProject.commit))
		{
			return Failure("git-identity-mismatch");
		}
	}
	// Same two Plan maps claim-next evaluates: the primary tip decides eligibility, the session tree supplies the
	// rows and their marker bytes.  Metadata that never parsed cannot fill a row, so it stays in the diagnostics.
	std::unordered_map<std::wstring, Plan> primaryPlans; nlohmann::json primaryDiagnostics = nlohmann::json::array();
	std::unordered_map<std::wstring, Plan> sessionPlans; nlohmann::json diagnostics = nlohmann::json::array();
	if (!BuildPlansAtCommit(worktree, Utf8ToWide(*optionalPrimaryCommit), L"", primaryPlans, primaryDiagnostics))
	{
		return Failure("scan-failed");
	}
	if (!AddPrivateProjectPlans(primaryProjects, primaryPlans, primaryDiagnostics))
	{
		return Failure("scan-failed");
	}
	if (!BuildPlansAtCommit(worktree, Utf8ToWide(*optionalSessionCommit), L"", sessionPlans, diagnostics))
	{
		return Failure("scan-failed");
	}
	if (!AddPrivateProjectPlans(sessionProjects, sessionPlans, diagnostics))
	{
		return Failure("scan-failed");
	}
	std::vector<std::wstring> primaryProjectNames = CollectProjectNames(primaryProjects);
	RejectNonCanonicalProjectDependencies(primaryPlans, primaryProjectNames, primaryDiagnostics);
	RejectNonCanonicalProjectDependencies(sessionPlans, primaryProjectNames, diagnostics);
	MarkCycles(primaryPlans, diagnostics);
	std::vector<const Plan*> rows;
	for (const auto& [rPath, rPlan] : sessionPlans)
	{
		if (rPlan.bValid)
		{
			rows.push_back(&rPlan);
		}
	}
	std::sort(rows.begin(), rows.end(), [](const Plan* pLeft, const Plan* pRight)
	{
		return pLeft->createdUtc != pRight->createdUtc ? pLeft->createdUtc > pRight->createdUtc : Utf8PathLess(pLeft->path, pRight->path);
	});
	std::optional<std::filesystem::path> optionalSchedulerRoot = SchedulerRoot(repository);
	if (!optionalSchedulerRoot)
	{
		return Failure("local-app-data-unavailable");
	}
	bool bLandingAfter = false;
	if (!IsLandingOrBatchActive(repository, bLandingAfter))
	{
		return Failure("local-app-data-unavailable");
	}
	bool bPrimaryUnchanged = IsPrimaryTipUnchanged(repository, *optionalPrimaryCommit, primaryProjects);
	bool bLandingInProgress = bLandingBefore || bLandingAfter || !bPrimaryUnchanged;
	const std::filesystem::path& root = *optionalSchedulerRoot;
	std::optional<std::string> optionalWorktreeBranch = ResolveGitBranch(worktree);
	std::string_view sessionAgentCli = optionalWorktreeBranch ? ParseSessionAgentCli(*optionalWorktreeBranch) : std::string_view();
	nlohmann::json output = {{"operation", "list"}, {"status", "ok"}, {"code", "ok"}, {"diagnostics", std::move(diagnostics)}, {"plans", nlohmann::json::array()}};
	for (const Plan* pPlan : rows)
	{
		nlohmann::json dependencies = nlohmann::json::array();
		for (const std::wstring& rDependency : pPlan->dependencies)
		{
			dependencies.push_back(WideToUtf8(rDependency));
		}
		nlohmann::json row = {{"path", WideToUtf8(pPlan->path)}, {"createdUtc", pPlan->createdUtc}, {"dependsOn", std::move(dependencies)}};
		if (!pPlan->agentCli.empty())
		{
			row["agentCli"] = pPlan->agentCli;
		}
		Claim claim;
		std::optional<std::filesystem::path> optionalClaimPath = ClaimPath(root, pPlan->path);
		if (!optionalClaimPath)
		{
			return Failure("local-app-data-unavailable");
		}
		bool bClaimed = ReadClaim(*optionalClaimPath, claim) && ValidateClaim(claim.json, repository, pPlan->path) && ClaimIsLive(claim) && coordination::CanonicalizeDirectoryPath(Utf8ToWide(claim.json["worktree"].get<std::string>())).has_value();
		if (bClaimed)
		{
			row["claim"] = {{"session", claim.json["session"]}, {"worktree", claim.json["worktree"]}, {"expiresAt", claim.json["expiresAt"]}};
		}
		auto primary = primaryPlans.find(pPlan->path);
		std::string_view cliMismatch = sessionAgentCli.empty() ? std::string_view() : FindAgentCliMismatch(*pPlan, primary != primaryPlans.end() ? &primary->second : nullptr, sessionAgentCli);
		if (!cliMismatch.empty())
		{
			row["agentCliMismatch"] = cliMismatch;
		}
		if (primary == primaryPlans.end() || !primary->second.bValid)
		{
			// Excluded from selection for a reason that is not a dependency edge: a peer landing already removed
			// the plan, or the primary tip invalidates it.
			row["state"] = "excluded";
			row["diagnostic"] = primary == primaryPlans.end() ? "absent at the primary tip" : primary->second.diagnostic;
		}
		else
		{
			bool bBlocked = IsBlockedByDependencies(*pPlan, sessionPlans) || IsBlockedByDependencies(primary->second, primaryPlans);
			if (bBlocked)
			{
				std::vector<std::wstring> blocking;
				for (const std::wstring& rDependency : pPlan->dependencies)
				{
					if (sessionPlans.contains(rDependency))
					{
						blocking.push_back(rDependency);
					}
				}
				for (const std::wstring& rDependency : primary->second.dependencies)
				{
					if (primaryPlans.contains(rDependency) && !std::ranges::contains(blocking, rDependency))
					{
						blocking.push_back(rDependency);
					}
				}
				std::sort(blocking.begin(), blocking.end(), Utf8PathLess);
				row["blockedBy"] = nlohmann::json::array();
				for (const std::wstring& rDependency : blocking)
				{
					row["blockedBy"].push_back(WideToUtf8(rDependency));
				}
			}
			if (!cliMismatch.empty())
			{
				row["state"] = "excluded";
				row["diagnostic"] = "locked to agent CLI '" + std::string(cliMismatch) + "'";
			}
			else if (bBlocked)
			{
				row["state"] = "blocked";
			}
			else if (bClaimed)
			{
				row["state"] = "claimed";
			}
			else if (bLandingInProgress)
			{
				row["state"] = "excluded";
				row["diagnostic"] = "landing in progress";
			}
			else
			{
				row["state"] = "eligible";
			}
		}
		output["plans"].push_back(std::move(row));
	}
	PrintResult(std::move(output), 1);
	return kiExitOk;
}

static int64_t RunClaimNext(const Arguments& rArguments)
{
	std::wstring repository; std::filesystem::path worktree;
	if (!ResolveContext(rArguments, repository, worktree))
	{
		return Failure("invalid-context");
	}
	if (rArguments.owner.empty() || rArguments.session.empty() || rArguments.branch.empty() || rArguments.primaryWorktree.empty())
	{
		return Failure("invalid-context");
	}
	std::optional<std::filesystem::path> optionalSchedulerRoot = SchedulerRoot(repository);
	if (!optionalSchedulerRoot)
	{
		return Failure("local-app-data-unavailable");
	}
	const std::filesystem::path& root = *optionalSchedulerRoot;
	std::filesystem::path guardPath = root / L"scheduler.guard";
	if (!coordination::EnsureParentDirectory(guardPath))
	{
		return Failure("storage-failed");
	}
	bool bContentionObserved = false;
	std::string failureReason;
	coordination::Guard guard(guardPath, bContentionObserved, failureReason, kiSchedulerGuardWaitSeconds * 1'000, 10'000);
	if (!guard.mbValid)
	{
		// Only contention is a state conflict; anything else means the lock file itself is unusable.
		return bContentionObserved ? Failure("busy", kiExitStateConflict) : Failure("guard-unavailable");
	}
	std::optional<std::wstring> optionalPrimaryWorktree = coordination::CanonicalizeDirectoryPath(rArguments.primaryWorktree);
	std::optional<std::string> optionalWorktreeBranch = ResolveGitBranch(worktree);
	std::optional<std::string> optionalPrimaryBranch = ResolvePrimaryBranch(repository);
	if (!optionalPrimaryWorktree || ResolveGitCommonDirectory(*optionalPrimaryWorktree) != std::optional<std::wstring>(repository))
	{
		return Failure("git-identity-mismatch");
	}
	if (!optionalWorktreeBranch || *optionalWorktreeBranch != WideToUtf8(rArguments.branch))
	{
		return Failure("git-identity-mismatch");
	}
	if (!optionalPrimaryBranch || ResolveGitBranch(*optionalPrimaryWorktree) != optionalPrimaryBranch)
	{
		return Failure("git-identity-mismatch");
	}
	std::wstring requestedPlan;
	if (!rArguments.plan.empty() && !NormalizePlanPath(rArguments.plan, requestedPlan))
	{
		return Failure("invalid-plan");
	}
	bool bLandingBefore = false;
	if (!IsLandingOrBatchActive(repository, bLandingBefore))
	{
		return Failure("local-app-data-unavailable");
	}
	std::optional<std::string> optionalPrimaryCommit = ResolveCommit(*optionalPrimaryWorktree, L"HEAD");
	if (!optionalPrimaryCommit)
	{
		return Failure("primary-revision-failed");
	}
	std::optional<std::string> optionalSessionCommit = ResolveCommit(worktree, L"HEAD");
	if (!optionalSessionCommit || !RunGit({L"--git-dir", repository, L"merge-base", L"--is-ancestor", Utf8ToWide(*optionalSessionCommit), Utf8ToWide(*optionalPrimaryCommit)}))
	{
		return Failure("git-identity-mismatch");
	}
	std::vector<PrivateProjectHead> primaryProjects;
	PrivateProjectHeadFailure headFailure {};
	if (!ResolvePrimaryPrivateProjectHeads(repository, primaryProjects, headFailure))
	{
		return !headFailure.code.empty() ? Failure(headFailure) : Failure("primary-revision-failed");
	}
	std::vector<std::wstring> primaryProjectNames = CollectProjectNames(primaryProjects);
	if (!requestedPlan.empty() && FindNonCanonicalProjectName(requestedPlan, primaryProjectNames))
	{
		return Failure("invalid-plan");
	}
	std::vector<PrivateProjectHead> sessionProjects;
	if (!ResolvePrivateProjectHeads(worktree, sessionProjects, headFailure))
	{
		return !headFailure.code.empty() ? Failure(headFailure) : Failure("git-identity-mismatch");
	}
	for (const PrivateProjectHead& rSessionProject : sessionProjects)
	{
		const PrivateProjectHead* pPrimaryProject = FindPrivateProjectHead(primaryProjects, rSessionProject.project.name);
		if (pPrimaryProject == nullptr)
		{
			return Failure("git-identity-mismatch");
		}
		if (!IsPrivateProjectAncestor(rSessionProject, rSessionProject.commit, pPrimaryProject->commit))
		{
			return Failure("git-identity-mismatch");
		}
	}
	// Two Plan maps: the primary tip drives healing and eligibility - including dependency blocking, so a behind
	// session neither heals a peer's claim on a plan present only at primary nor claims past a dependency edge
	// landed after its baseline; the session tree drives selection bytes and its own dependency evaluation.
	std::unordered_map<std::wstring, Plan> plans; nlohmann::json diagnostics = nlohmann::json::array();
	if (!BuildPlansAtCommit(*optionalPrimaryWorktree, Utf8ToWide(*optionalPrimaryCommit), L"", plans, diagnostics))
	{
		return Failure("scan-failed");
	}
	if (!AddPrivateProjectPlans(primaryProjects, plans, diagnostics))
	{
		return Failure("scan-failed");
	}
	RejectNonCanonicalProjectDependencies(plans, primaryProjectNames, diagnostics);
	MarkCycles(plans, diagnostics);
	bool bLandingAfter = false;
	if (!IsLandingOrBatchActive(repository, bLandingAfter))
	{
		return Failure("local-app-data-unavailable");
	}
	bool bPrimaryUnchanged = IsPrimaryTipUnchanged(repository, *optionalPrimaryCommit, primaryProjects);
	bool bLandingInProgress = bLandingBefore || bLandingAfter || !bPrimaryUnchanged;
	nlohmann::json healed = nlohmann::json::array();
	if (!HealClaims(root, repository, plans, bLandingInProgress, healed))
	{
		return Failure("local-app-data-unavailable");
	}
	std::unordered_map<std::wstring, Plan> sessionPlans; nlohmann::json sessionDiagnostics = nlohmann::json::array();
	if (!BuildPlansAtCommit(worktree, Utf8ToWide(*optionalSessionCommit), L"", sessionPlans, sessionDiagnostics))
	{
		return Failure("scan-failed");
	}
	if (!AddPrivateProjectPlans(sessionProjects, sessionPlans, sessionDiagnostics))
	{
		return Failure("scan-failed");
	}
	RejectNonCanonicalProjectDependencies(sessionPlans, primaryProjectNames, sessionDiagnostics);
	std::wstring existingPlanPath; Claim existing; bool bFound = false;
	if (!FindSessionClaim(root, repository, rArguments, existingPlanPath, existing, bFound))
	{
		return Failure("claim-scan-failed");
	}
	if (bFound)
	{
		if (!requestedPlan.empty() && requestedPlan != existingPlanPath)
		{
			PrintResult({{"status", "error"}, {"code", "claim-plan-mismatch"}, {"requestedPlan", WideToUtf8(requestedPlan)}, {"heldPlan", WideToUtf8(existingPlanPath)}}, 2);
			return kiExitStateConflict;
		}
		PrintClaim("existing", existingPlanPath, existing.json);
		return kiExitOk;
	}
	if (bLandingInProgress)
	{
		return Failure("landing-in-progress", "a landing or incomplete landing batch is active for this repository; retry after landing completes", kiExitStateConflict);
	}
	std::string_view sessionAgentCli = ParseSessionAgentCli(*optionalWorktreeBranch);
	std::string_view targetedAgentCliLock;
	std::vector<Plan*> candidates;
	for (auto& [rPath, rPlan] : sessionPlans)
	{
		if (!rPlan.bValid)
		{
			continue;
		}
		if (rArguments.iTier != 0 && rPlan.iTier != rArguments.iTier)
		{
			continue;
		}
		if (IsBlockedByDependencies(rPlan, sessionPlans))
		{
			continue;
		}
		if (!requestedPlan.empty() && rPath != requestedPlan)
		{
			continue;
		}
		auto primary = plans.find(rPath);
		if (primary == plans.end() || !primary->second.bValid)
		{
			continue; // absent or demoted at the primary tip: a peer landing already completed or rejected it
		}
		if (IsBlockedByDependencies(primary->second, plans))
		{
			continue; // a prerequisite landed at the primary tip after this session's baseline
		}
		if ((rArguments.uiFlags & kuiArgumentAllowAgentCliMismatch) == 0)
		{
			std::string_view cliMismatch = FindAgentCliMismatch(rPlan, &primary->second, sessionAgentCli);
			if (!cliMismatch.empty())
			{
				if (!requestedPlan.empty())
				{
					std::optional<std::filesystem::path> optionalClaimPath = ClaimPath(root, rPath);
					if (!optionalClaimPath)
					{
						return Failure("local-app-data-unavailable");
					}
					Claim occupied;
					if (!ReadClaim(*optionalClaimPath, occupied))
					{
						targetedAgentCliLock = cliMismatch;
					}
				}
				continue;
			}
		}
		candidates.push_back(&rPlan);
	}
	std::sort(candidates.begin(), candidates.end(), [](const Plan* pLeft, const Plan* pRight)
	{
		return pLeft->createdUtc != pRight->createdUtc ? pLeft->createdUtc > pRight->createdUtc : Utf8PathLess(pLeft->path, pRight->path);
	});
	for (const Plan* pPlan : candidates)
	{
		std::optional<std::filesystem::path> optionalClaimPath = ClaimPath(root, pPlan->path);
		if (!optionalClaimPath)
		{
			return Failure("local-app-data-unavailable");
		}
		Claim occupied;
		if (ReadClaim(*optionalClaimPath, occupied))
		{
			continue; // claimed by another session, or an unhealable record
		}
		std::optional<coordination::Locator> optionalLandingLocator = coordination::MakeLocator(L"landing", repository);
		if (!optionalLandingLocator)
		{
			return Failure("local-app-data-unavailable");
		}
		if (!coordination::EnsureParentDirectory(optionalLandingLocator->path))
		{
			return Failure("storage-failed");
		}
		bool bLandingGuardContention = false;
		std::string landingGuardFailureReason;
		// Lock order is always scheduler.guard -> landing .guard; LandingLockCommands never takes scheduler.guard.
		coordination::Guard landingGuard(optionalLandingLocator->path.wstring() + L".guard", bLandingGuardContention, landingGuardFailureReason);
		if (!landingGuard.mbValid)
		{
			return bLandingGuardContention ? Failure("landing-in-progress", "a landing or incomplete landing batch is active for this repository; retry after landing completes", kiExitStateConflict) : Failure("guard-unavailable");
		}
		bool bLandingBeforeWrite = false;
		if (!IsLandingOrBatchActive(repository, bLandingBeforeWrite))
		{
			return Failure("local-app-data-unavailable");
		}
		bool bPrimaryStillUnchanged = IsPrimaryTipUnchanged(repository, *optionalPrimaryCommit, primaryProjects);
		if (bLandingBeforeWrite || !bPrimaryStillUnchanged)
		{
			return Failure("landing-in-progress", "a landing or incomplete landing batch is active for this repository; retry after landing completes", kiExitStateConflict);
		}
		int64_t iClaimedAt = static_cast<int64_t>(coordination::CurrentUtcTicks());
		nlohmann::json claim = {{"schemaVersion", 2}, {"repository", WideToUtf8(repository)}, {"plan", WideToUtf8(pPlan->path)}, {"owner", WideToUtf8(rArguments.owner)}, {"session", WideToUtf8(rArguments.session)}, {"worktree", WideToUtf8(worktree.wstring())}, {"branch", WideToUtf8(rArguments.branch)}, {"claimedAt", coordination::FormatUtcTimestamp(static_cast<uint64_t>(iClaimedAt))}, {"expiresAt", coordination::FormatUtcTimestamp(static_cast<uint64_t>(iClaimedAt + kiClaimLifetimeTicks))}};
		if (!coordination::EnsureParentDirectory(*optionalClaimPath))
		{
			return Failure("claim-write-failed");
		}
		if (!coordination::WriteMetadataAtomic(*optionalClaimPath, claim))
		{
			return Failure("claim-write-failed");
		}
		PrintClaim("claimed", pPlan->path, claim);
		return kiExitOk;
	}
	nlohmann::json result = {{"status", "ok"}, {"code", "none"}};
	if (!targetedAgentCliLock.empty())
	{
		result["agentCliLock"] = targetedAgentCliLock;
	}
	PrintResult(std::move(result), 2);
	return kiExitOk;
}

static int64_t RunClaimStatus(const Arguments& rArguments)
{
	std::wstring repository; std::filesystem::path worktree;
	if (!ResolveWorktreeContext(rArguments, repository, worktree))
	{
		return Failure("invalid-context");
	}
	if (rArguments.owner.empty() || rArguments.session.empty())
	{
		return Failure("invalid-context");
	}
	std::optional<std::filesystem::path> optionalSchedulerRoot = SchedulerRoot(repository);
	if (!optionalSchedulerRoot)
	{
		return Failure("local-app-data-unavailable");
	}
	const std::filesystem::path& root = *optionalSchedulerRoot;
	std::filesystem::path guardPath = root / L"scheduler.guard";
	if (!coordination::EnsureParentDirectory(guardPath))
	{
		return Failure("storage-failed");
	}
	bool bContentionObserved = false;
	std::string failureReason;
	coordination::Guard guard(guardPath, bContentionObserved, failureReason, kiSchedulerGuardWaitSeconds * 1'000, 10'000);
	if (!guard.mbValid)
	{
		// Only contention is a state conflict; anything else means the lock file itself is unusable.
		return bContentionObserved ? Failure("busy", kiExitStateConflict) : Failure("guard-unavailable");
	}
	std::wstring requestedPlan;
	if (!rArguments.plan.empty() && !NormalizePlanPath(rArguments.plan, requestedPlan))
	{
		return Failure("invalid-plan");
	}
	if (requestedPlan.starts_with(kProjectsPrefix))
	{
		std::vector<std::wstring> knownProjectNames;
		PrivateProjectHeadFailure projectFailure {};
		if (!CollectPrimaryProjectNames(repository, knownProjectNames, projectFailure))
		{
			return !projectFailure.code.empty() ? Failure(projectFailure) : Failure("scan-failed");
		}
		std::vector<PrivateProjectRepository> worktreeProjects;
		if (!FindPrivateProjectRepositories(worktree, worktreeProjects, projectFailure))
		{
			return !projectFailure.code.empty() ? Failure(projectFailure) : Failure("scan-failed");
		}
		for (const PrivateProjectRepository& rProject : worktreeProjects)
		{
			AppendMissingProjectName(knownProjectNames, rProject.name);
		}
		if (FindNonCanonicalProjectName(requestedPlan, knownProjectNames))
		{
			return Failure("invalid-plan");
		}
	}
	std::wstring plan; Claim claim; bool bFound = false;
	if (!FindSessionClaim(root, repository, rArguments, plan, claim, bFound))
	{
		return Failure("claim-scan-failed");
	}
	if (!bFound)
	{
		PrintResult({{"status", "ok"}, {"code", "none"}}, 2);
		return kiExitOk;
	}
	if (!requestedPlan.empty() && requestedPlan != plan)
	{
		PrintResult({{"status", "error"}, {"code", "claim-plan-mismatch"}, {"requestedPlan", WideToUtf8(requestedPlan)}, {"heldPlan", WideToUtf8(plan)}}, 2);
		return kiExitStateConflict;
	}
	PrintClaim("claimed", plan, claim.json);
	return kiExitOk;
}

static int64_t RunUnclaim(const Arguments& rArguments)
{
	std::wstring repository; std::filesystem::path worktree;
	if (!ResolveWorktreeContext(rArguments, repository, worktree))
	{
		return Failure("invalid-context");
	}
	if (rArguments.owner.empty() || rArguments.session.empty())
	{
		return Failure("invalid-context");
	}
	std::optional<std::filesystem::path> optionalSchedulerRoot = SchedulerRoot(repository);
	if (!optionalSchedulerRoot)
	{
		return Failure("local-app-data-unavailable");
	}
	const std::filesystem::path& root = *optionalSchedulerRoot;
	std::filesystem::path guardPath = root / L"scheduler.guard";
	if (!coordination::EnsureParentDirectory(guardPath))
	{
		return Failure("storage-failed");
	}
	bool bContentionObserved = false;
	std::string failureReason;
	coordination::Guard guard(guardPath, bContentionObserved, failureReason, kiSchedulerGuardWaitSeconds * 1'000, 10'000);
	if (!guard.mbValid)
	{
		// Only contention is a state conflict; anything else means the lock file itself is unusable.
		return bContentionObserved ? Failure("busy", kiExitStateConflict) : Failure("guard-unavailable");
	}
	std::wstring plan; Claim claim; bool bFound = false;
	if (!FindSessionClaim(root, repository, rArguments, plan, claim, bFound))
	{
		return Failure("claim-scan-failed");
	}
	if (!bFound)
	{
		PrintResult({{"status", "ok"}, {"code", "already-absent"}}, 2);
		return kiExitOk;
	}
	std::error_code error;
	if (!std::filesystem::remove(ExtendedLengthPath(claim.path), error))
	{
		return Failure("delete-failed");
	}
	PrintResult({{"status", "ok"}, {"code", "released"}}, 2);
	return kiExitOk;
}

// Terminal preparation deletes the target Plan file; an absent target is skipped so the operation is idempotent.
static int64_t RunTerminal(std::wstring_view operation, const Arguments& rArguments)
{
	bool bReject = operation == L"reject";
	if (bReject && (rArguments.uiFlags & kuiArgumentUserAuthorizedRejection) == 0)
	{
		return Failure("authorization-required");
	}
	std::wstring repository; std::filesystem::path worktree;
	if (!ResolveWorktreeContext(rArguments, repository, worktree))
	{
		return Failure("invalid-context");
	}
	if (rArguments.owner.empty() || rArguments.session.empty())
	{
		return Failure("invalid-context");
	}
	std::optional<std::filesystem::path> optionalSchedulerRoot = SchedulerRoot(repository);
	if (!optionalSchedulerRoot)
	{
		return Failure("local-app-data-unavailable");
	}
	const std::filesystem::path& root = *optionalSchedulerRoot;
	std::filesystem::path guardPath = root / L"scheduler.guard";
	if (!coordination::EnsureParentDirectory(guardPath))
	{
		return Failure("storage-failed");
	}
	bool bContentionObserved = false;
	std::string failureReason;
	coordination::Guard guard(guardPath, bContentionObserved, failureReason, kiSchedulerGuardWaitSeconds * 1'000, 10'000);
	if (!guard.mbValid)
	{
		// Only contention is a state conflict; anything else means the lock file itself is unusable.
		return bContentionObserved ? Failure("busy", kiExitStateConflict) : Failure("guard-unavailable");
	}
	std::wstring target; Claim claim; bool bFound = false;
	if (!FindSessionClaim(root, repository, rArguments, target, claim, bFound))
	{
		return Failure("claim-scan-failed");
	}
	if (!bFound)
	{
		return Failure("claim-missing", kiExitStateConflict);
	}
	// The claim is found by owner/session identity, so a session invoked from the wrong checkout would otherwise
	// delete the Plan in that unrelated tree.  Both sides are canonical final paths.
	if (WideToUtf8(worktree.wstring()) != claim.json["worktree"].get<std::string>())
	{
		return Failure("claim-worktree-mismatch", kiExitStateConflict);
	}
	std::filesystem::path targetDiskPath = worktree / target;
	std::error_code targetError;
	bool bTargetPresent = std::filesystem::exists(ExtendedLengthPath(targetDiskPath), targetError);
	if (targetError)
	{
		return Failure("target-read-failed");
	}
	nlohmann::json changed = nlohmann::json::array();
	if (bTargetPresent)
	{
		std::filesystem::path owningRepository = worktree;
		std::wstring_view repositoryRelativeTarget = target;
		if (target.starts_with(kProjectsPrefix))
		{
			std::vector<PrivateProjectRepository> privateProjects;
			PrivateProjectHeadFailure headFailure {};
			if (!FindPrivateProjectRepositories(worktree, privateProjects, headFailure))
			{
				return !headFailure.code.empty() ? Failure(headFailure) : Failure("scan-failed");
			}
			const PrivateProjectRepository* pMatchedProject = nullptr;
			for (const PrivateProjectRepository& rProject : privateProjects)
			{
				if (target.starts_with(rProject.prefix))
				{
					pMatchedProject = &rProject;
					break;
				}
			}
			if (pMatchedProject == nullptr)
			{
				return Failure("plan-untracked", kiExitStateConflict);
			}
			owningRepository = pMatchedProject->repository;
			repositoryRelativeTarget.remove_prefix(pMatchedProject->prefix.size());
		}
		std::optional<std::string> optionalListing = RunGit({L"-C", owningRepository.wstring(), L"--literal-pathspecs", L"ls-files", L"--deduplicate", L"-z", L"--", std::wstring(repositoryRelativeTarget)});
		if (!optionalListing)
		{
			return Failure("scan-failed");
		}
		if (*optionalListing != WideToUtf8(repositoryRelativeTarget) + '\0')
		{
			return Failure("plan-untracked", kiExitStateConflict);
		}
		std::error_code removeError;
		if (!std::filesystem::remove(ExtendedLengthPath(targetDiskPath), removeError))
		{
			return Failure("delete-failed");
		}
		changed.push_back(WideToUtf8(target));
	}
	PrintResult({{"status", "ok"}, {"code", bReject ? "rejected" : "completed"}, {"plan", WideToUtf8(target)}, {"changedPaths", std::move(changed)}}, 2);
	return kiExitOk;
}

int64_t RunPlanSchedulerCommand(std::span<wchar_t* const> argumentValues)
{
	if (std::ssize(argumentValues) < 3)
	{
		return Failure("usage");
	}
	std::wstring operation = ToLowerInvariant(argumentValues[2]);
	Arguments arguments {};
	if (!ParseArguments(argumentValues, 3, arguments))
	{
		return Failure("usage");
	}
	if ((arguments.uiFlags & kuiArgumentLintOnly) != 0 && operation != L"validate")
	{
		return Failure("usage");
	}
	if ((arguments.uiFlags & kuiArgumentAllowAgentCliMismatch) != 0 && (operation != L"claim-next" || arguments.plan.empty()))
	{
		return Failure("usage");
	}
	if (arguments.iTier != 0 && (operation != L"claim-next" || !arguments.plan.empty()))
	{
		return Failure("usage");
	}
	if (operation == L"validate")
	{
		return RunValidate(arguments);
	}
	if (operation == L"list")
	{
		return RunList(arguments);
	}
	if (operation == L"claim-next")
	{
		return RunClaimNext(arguments);
	}
	if (operation == L"claim-status")
	{
		return RunClaimStatus(arguments);
	}
	if (operation == L"unclaim")
	{
		return RunUnclaim(arguments);
	}
	if (operation == L"complete" || operation == L"reject")
	{
		return RunTerminal(operation, arguments);
	}
	return Failure("usage");
}

} // namespace toolcli
