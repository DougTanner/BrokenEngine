#pragma once

#include "PlanSchedulerClaims.h"
#include "ToolCliCommon.h"

#include <unordered_map>
#include <unordered_set>

namespace toolcli
{

struct RemoteClaimRecord
{
	std::string computer;
	int64_t iClaimedAt = 0;
};

struct RemoteClaimRef
{
	std::string object;
	// Empty for a record this version cannot read, which counts as held by another computer.
	std::optional<RemoteClaimRecord> optionalRecord;
};

// The primary repository that owns a Plan, with what its Git remote held at the last fetch.
struct RemoteClaimRepository
{
	std::wstring directory;
	std::wstring prefix;
	std::wstring primaryCommit;
	// Empty for a repository without a Git remote, whose claims stay local.
	std::wstring remote;
	std::wstring remoteBranch;
	std::wstring trackingReference;
	// Keyed by the hash that names both the ref and the local claim file.
	std::unordered_map<std::wstring, RemoteClaimRef> refs;
	std::unordered_set<std::wstring> remoteChangedPlans;
	// Holds the failure text of the last refused delete of a leftover ref.
	std::string deleteFailure;
};

// One scheduler command's remote use; every remote Git call it makes shares the deadline its first fetch starts.
struct RemoteClaimRun
{
	std::filesystem::path schedulerRoot;
	std::string computer;
	std::optional<int64_t> optionalDeadlineTicks;
	std::string failure;
};

enum class RemoteClaimOutcome
{
	kClaimed,
	kHeld,
	kFailed,
};

// False leaves the reason in rRun.failure.
bool PrepareRemoteClaims(RemoteClaimRun& rRun, RemoteClaimRepository& rRepository);
// kClaimed sets riClaimedAt, the claim time the local claim must share with the ref; kHeld sets rRemoteHold and kFailed
// sets rRun.failure.
RemoteClaimOutcome ClaimRemotePlan(RemoteClaimRun& rRun, RemoteClaimRepository& rRepository, std::wstring_view plan, std::wstring_view hash, bool bTakeover, int64_t& riClaimedAt, std::string& rRemoteHold);
// False once the run's deadline has passed, with the reason in rRun.failure; always true for a repository without a
// Git remote.
bool CheckRemoteClaimDeadline(RemoteClaimRun& rRun, const RemoteClaimRepository& rRepository);
// Runs after the local claim is deleted; returns the failure text, or an empty string.
std::string ReleaseRemoteClaim(const std::filesystem::path& rSchedulerRoot, std::wstring_view repository, std::wstring_view plan, std::wstring_view hash);

} // namespace toolcli
