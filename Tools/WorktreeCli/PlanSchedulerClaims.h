#pragma once

#include "PlanMetadata.h"
#include "ToolCliCommon.h"

#include <unordered_map>
#include <unordered_set>

namespace toolcli
{

struct Arguments
{
	std::wstring repository;
	std::wstring worktree;
	std::wstring primaryWorktree;
	std::wstring branch;
	std::wstring owner;
	std::wstring session;
	std::wstring plan;
	std::vector<std::wstring> among;
	int64_t iTier = 0;
	uint32_t uiFlags = 0;
};

struct Claim
{
	std::filesystem::path path;
	nlohmann::json json;
};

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

// The Git remote branch that the primary checkout's branch tracks, or that local main tracks for a shared target.
struct PrimaryUpstream
{
	std::wstring remote;
	std::wstring remoteBranch;
	std::wstring trackingReference;
};

// The branch a session lands on, with the commits its refs held when it was resolved.
struct SessionTarget
{
	// Empty for the primary branch.
	std::wstring sharedBranch;
	std::wstring reference;
	std::string commit;
	// The commit of the remote-tracking ref local main tracks; set only for a shared target.
	std::string pushedMainCommit;
};

bool IsLowerHex(std::string_view text, int64_t iLength);
void PrintResult(nlohmann::json value, int64_t iSchemaVersion);
int64_t Failure(std::string_view code, int64_t iExitCode = kiExitFailure);
int64_t Failure(std::string_view code, std::string_view message, int64_t iExitCode = kiExitFailure);
int64_t Failure(const PrivateProjectHeadFailure& rFailure, int64_t iExitCode = kiExitFailure);
void PrintClaim(std::string_view code, std::wstring_view planPath, const nlohmann::json& rClaim);

std::optional<std::filesystem::path> SchedulerRoot(std::wstring_view repository);
std::optional<std::filesystem::path> ClaimPath(const std::filesystem::path& rRoot, std::wstring_view plan);
bool ValidateClaim(const nlohmann::json& rClaim, std::wstring_view repository, std::wstring_view plan);
bool ReadClaim(const std::filesystem::path& rPath, Claim& rClaim);
bool ClaimIsLive(const Claim& rClaim, const std::optional<std::vector<std::filesystem::path>>& rOptionalWorktrees);
bool IsLandingOrBatchActive(std::wstring_view repository, bool& rbActive);
bool HealClaims(const std::filesystem::path& rRoot, std::wstring_view repository, std::wstring_view sharedBranch, const std::unordered_map<std::wstring, Plan>& rPrimaryPlans, bool bLandingInProgress, nlohmann::json& rHealed);
bool FindSessionClaim(const std::filesystem::path& rRoot, std::wstring_view repository, const Arguments& rArguments, std::wstring& rPlanPath, Claim& rClaim, bool& rbFound);

std::optional<std::wstring> ResolveGitCommonDirectory(const std::filesystem::path& rWorktree);
std::optional<std::string> ResolveGitBranch(const std::filesystem::path& rWorktree);
std::optional<std::string> ResolvePrimaryBranch(std::wstring_view repository);
std::optional<std::string> ResolvePrimaryReference(std::wstring_view repository);
std::optional<std::string> ResolveCommit(const std::filesystem::path& rWorktree, std::wstring_view revision);
std::optional<std::string> ResolveRepositoryCommit(std::wstring_view repository, std::wstring_view revision);
std::vector<std::string_view> SplitTerminatedFields(std::string_view text);
std::optional<std::vector<std::filesystem::path>> ListWorktreePaths(std::wstring_view repository);
std::optional<PrimaryUpstream> ResolvePrimaryUpstream(std::wstring_view directory, bool bSharedTarget);
std::string DescribeUnknownPushedMain(std::wstring_view directory);
std::optional<std::wstring> ReadSharedTarget(std::wstring_view repository, const std::filesystem::path& rWorktree);
std::optional<SessionTarget> ResolveSessionTarget(std::wstring_view repository, const std::optional<std::wstring>& rOptionalSharedBranch, std::string& rFailure);
std::optional<std::unordered_set<std::wstring>> ListInheritedPlans(std::wstring_view repository, const SessionTarget& rTarget);
bool FindPrivateProjectRepositories(const std::filesystem::path& rWorktree, std::vector<PrivateProjectRepository>& rRepositories, PrivateProjectHeadFailure& rFailure);
bool ResolvePrivateProjectHeads(const std::filesystem::path& rWorktree, std::vector<PrivateProjectHead>& rHeads, PrivateProjectHeadFailure& rFailure);
bool ResolvePrimaryPrivateProjectHeads(std::wstring_view repository, std::vector<PrivateProjectHead>& rHeads, PrivateProjectHeadFailure& rFailure);
bool CollectPrimaryProjectNames(std::wstring_view repository, std::vector<std::wstring>& rProjectNames, PrivateProjectHeadFailure& rFailure);
void AppendMissingProjectName(std::vector<std::wstring>& rProjectNames, std::wstring_view name);
const PrivateProjectHead* FindPrivateProjectHead(const std::vector<PrivateProjectHead>& rHeads, std::wstring_view name);
bool AddPrivateProjectPlans(const std::vector<PrivateProjectHead>& rHeads, std::unordered_map<std::wstring, Plan>& rPlans, nlohmann::json& rDiagnostics);
bool IsPrivateProjectAncestor(const PrivateProjectHead& rSession, std::string_view ancestor, std::string_view descendant);
std::vector<std::wstring> CollectProjectNames(const std::vector<PrivateProjectHead>& rHeads);
bool IsPrimaryTipUnchanged(std::wstring_view repository, const SessionTarget& rExpectedTarget, const std::vector<PrivateProjectHead>& rExpectedProjects);
bool BuildWorktreePlans(const std::filesystem::path& rWorktree, std::unordered_map<std::wstring, Plan>& rPlans, nlohmann::json& rDiagnostics, std::vector<std::wstring>& rProjectNames, PrivateProjectHeadFailure& rFailure);
bool BuildPrimaryTipPlans(std::wstring_view repository, const std::filesystem::path& rWorktree, const SessionTarget& rTarget, std::unordered_map<std::wstring, Plan>& rPlans, PrivateProjectHeadFailure& rHeadFailure, std::vector<PrivateProjectHead>& rPrimaryProjects);
bool ResolveContext(const Arguments& rArguments, std::wstring& rRepository, std::filesystem::path& rWorktree);
bool ResolveWorktreeContext(const Arguments& rArguments, std::wstring& rRepository, std::filesystem::path& rWorktree);

} // namespace toolcli
