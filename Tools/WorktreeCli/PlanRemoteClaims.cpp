#include "PlanRemoteClaims.h"

#include "CoordinationStore.h"
#include "PlanMetadata.h"

#include <algorithm>
#include <charconv>

namespace toolcli
{

constexpr int64_t kiRemoteDeadlineSeconds = 60;
constexpr int64_t kiMaximumDeletesPerPush = 100;
constexpr int64_t kiRemoteClaimSchemaVersion = 1;
constexpr std::wstring_view kClaimRefPrefix = L"refs/plan-claims/";
constexpr std::wstring_view kPlansRoot = L"Documents/Plans";

static bool IsPastDeadline(const RemoteClaimRun& rRun)
{
	return static_cast<int64_t>(coordination::CurrentUtcTicks()) >= *rRun.optionalDeadlineTicks;
}

static std::string DescribeDeadline(const RemoteClaimRepository& rRepository)
{
	return "the claim or release that uses the Git remote of '" + WideToUtf8(rRepository.directory) + "' did not finish within " + std::to_string(kiRemoteDeadlineSeconds) + " seconds of its first remote call; if this computer is far behind the remote, run `git fetch` once in the primary checkout before the next claim";
}

static std::optional<std::string> RunRepositoryGit(const RemoteClaimRepository& rRepository, const std::vector<std::wstring>& rArguments)
{
	std::vector<std::wstring> arguments {L"-C", rRepository.directory};
	arguments.append_range(rArguments);
	return RunGit(arguments);
}

static bool RunRemoteGit(RemoteClaimRun& rRun, const RemoteClaimRepository& rRepository, const std::vector<std::wstring>& rArguments)
{
	if (!rRun.optionalDeadlineTicks)
	{
		rRun.optionalDeadlineTicks = static_cast<int64_t>(coordination::CurrentUtcTicks()) + kiRemoteDeadlineSeconds * 10'000'000;
	}
	if (IsPastDeadline(rRun))
	{
		rRun.failure = DescribeDeadline(rRepository);
		return false;
	}
	std::string output;
	RunProcessOptions options;
	options.uiFlags = kuiRunProcessMergeStandardError | kuiRunProcessNoWindow;
	options.optionalDeadlineUtcTicks = rRun.optionalDeadlineTicks;
	options.FailureSink = [&output](std::string_view failure)
	{
		output = failure;
	};
	std::vector<std::wstring> arguments {L"-C", rRepository.directory};
	arguments.append_range(rArguments);
	std::optional<ProcessResult> optionalResult = RunGitWithOptions(arguments, options);
	if (optionalResult && optionalResult->uiExitCode == 0)
	{
		return true;
	}
	if (optionalResult)
	{
		output = TrimLineEndings(std::move(optionalResult->output));
	}
	rRun.failure = IsPastDeadline(rRun) ? DescribeDeadline(rRepository) : "git " + WideToUtf8(rArguments.front()) + " failed for the Git remote of '" + WideToUtf8(rRepository.directory) + "'";
	if (!output.empty())
	{
		// Git relays the server's bytes, and the result JSON accepts only valid UTF-8.
		rRun.failure += ": " + nlohmann::json::parse(nlohmann::json(output).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace)).get<std::string>();
	}
	return false;
}

static bool ResolveUpstream(RemoteClaimRun& rRun, RemoteClaimRepository& rRepository, bool bSharedTarget)
{
	std::string directory = WideToUtf8(rRepository.directory);
	std::optional<std::string> optionalRemotes = RunRepositoryGit(rRepository, {L"remote"});
	if (!optionalRemotes)
	{
		rRun.failure = "could not list the Git remotes of '" + directory + "'";
		return false;
	}
	if (optionalRemotes->empty())
	{
		return true;
	}
	std::optional<PrimaryUpstream> optionalUpstream = ResolvePrimaryUpstream(rRepository.directory, bSharedTarget);
	if (!optionalUpstream)
	{
		rRun.failure = bSharedTarget ? DescribeUnknownPushedMain(rRepository.directory) : "the primary branch of '" + directory + "' has no upstream on a Git remote; set one there with `git branch --set-upstream-to=<remote>/<branch>`, then claim again";
		return false;
	}
	rRepository.remote = std::move(optionalUpstream->remote);
	rRepository.remoteBranch = std::move(optionalUpstream->remoteBranch);
	rRepository.trackingReference = std::move(optionalUpstream->trackingReference);
	return true;
}

// The id must outlive every ref that carries it, so an unusable file fails instead of being replaced.
static bool LoadComputerId(RemoteClaimRun& rRun)
{
	std::filesystem::path path = rRun.schedulerRoot / L"computer-id";
	FileIoResult readResult = ReadBinaryFile(path, rRun.computer);
	if (readResult.eErrorPhase == FileIoErrorPhase::kOpen && readResult.uiWindowsError == ERROR_FILE_NOT_FOUND)
	{
		std::optional<std::string> optionalToken = GenerateToken();
		if (!optionalToken || !coordination::WriteBytesAtomic(path, *optionalToken))
		{
			rRun.failure = "could not create the computer id file '" + WideToUtf8(path.wstring()) + "'";
			return false;
		}
		rRun.computer = std::move(*optionalToken);
		return true;
	}
	bool bValid = std::ssize(rRun.computer) == 36 && std::ranges::all_of(rRun.computer, [](char cValue)
	{
		return cValue == '-' || IsLowerHex(std::string_view(&cValue, 1), 1);
	});
	if (!readResult.Succeeded() || !bValid)
	{
		rRun.failure = "the computer id file '" + WideToUtf8(path.wstring()) + "' cannot be read";
		return false;
	}
	return true;
}

static std::optional<RemoteClaimRecord> ParseRecord(std::string_view bytes)
{
	nlohmann::json record = nlohmann::json::parse(bytes, nullptr, false);
	if (!record.is_object() || record.size() != 3)
	{
		return std::nullopt;
	}
	if (!record.contains("schemaVersion") || !coordination::JsonIntegerEquals(record["schemaVersion"], kiRemoteClaimSchemaVersion))
	{
		return std::nullopt;
	}
	if (!record.contains("computer") || !record["computer"].is_string())
	{
		return std::nullopt;
	}
	int64_t iClaimedAt = 0;
	if (!record.contains("claimedAt") || !record["claimedAt"].is_string() || !ParseCanonicalUtcTimestamp(record["claimedAt"].get<std::string>(), iClaimedAt))
	{
		return std::nullopt;
	}
	return RemoteClaimRecord {.computer = record["computer"].get<std::string>(), .iClaimedAt = iClaimedAt};
}

static bool ReadClaimRefs(RemoteClaimRun& rRun, RemoteClaimRepository& rRepository)
{
	rRepository.refs.clear();
	rRun.failure = "could not read the fetched claim refs of '" + WideToUtf8(rRepository.directory) + "'";
	// A record can hold any byte, so its size delimits it; Git ends each entry with a line feed.
	std::optional<std::string> optionalListing = RunRepositoryGit(rRepository, {L"for-each-ref", L"--format=%(refname)%00%(objectname)%00%(raw:size)%00%(raw)", std::wstring(kClaimRefPrefix)});
	if (!optionalListing)
	{
		return false;
	}
	std::string_view remaining = *optionalListing;
	while (!remaining.empty())
	{
		std::string_view pFields[3];
		for (std::string_view& rField : pFields)
		{
			int64_t iEnd = static_cast<int64_t>(remaining.find('\0'));
			if (iEnd == -1)
			{
				return false;
			}
			rField = remaining.substr(0, static_cast<size_t>(iEnd));
			remaining.remove_prefix(static_cast<size_t>(iEnd + 1));
		}
		int64_t iSize = 0;
		std::from_chars_result sizeResult = std::from_chars(pFields[2].data(), pFields[2].data() + pFields[2].size(), iSize);
		if (sizeResult.ec != std::errc() || iSize < 0 || iSize >= std::ssize(remaining))
		{
			return false;
		}
		std::wstring hash = Utf8ToWide(pFields[0].substr(kClaimRefPrefix.size()));
		rRepository.refs.insert_or_assign(std::move(hash), RemoteClaimRef {.object = std::string(pFields[1]), .optionalRecord = ParseRecord(remaining.substr(0, static_cast<size_t>(iSize)))});
		remaining.remove_prefix(static_cast<size_t>(iSize + 1));
	}
	return true;
}

bool FetchClaimRefs(RemoteClaimRun& rRun, RemoteClaimRepository& rRepository)
{
	std::wstring branchRefspec = L"+" + rRepository.remoteBranch + L":" + rRepository.trackingReference;
	std::vector<std::wstring> arguments {L"fetch", L"--quiet", L"--prune", L"--no-tags", L"--no-auto-maintenance", L"--no-write-fetch-head", L"--no-recurse-submodules", rRepository.remote, std::move(branchRefspec), L"+refs/plan-claims/*:refs/plan-claims/*"};
	if (!rRepository.sharedBranch.empty())
	{
		arguments.push_back(L"+refs/heads/" + rRepository.sharedBranch + L":" + rRepository.sharedTrackingReference);
	}
	return RunRemoteGit(rRun, rRepository, arguments) && ReadClaimRefs(rRun, rRepository);
}

// Without --no-renames Git leaves out the old path of a deleted Plan it pairs with a similar new one.
static std::optional<std::vector<std::wstring>> ListDifferingPlans(const RemoteClaimRepository& rRepository, const std::vector<std::wstring>& rSelection)
{
	std::vector<std::wstring> arguments {L"diff", L"--no-renames", L"--name-only", L"-z"};
	arguments.append_range(rSelection);
	arguments.insert(arguments.end(), {L"--", std::wstring(kPlansRoot)});
	std::optional<std::string> optionalListing = RunRepositoryGit(rRepository, arguments);
	if (!optionalListing)
	{
		return std::nullopt;
	}
	std::vector<std::string_view> paths = SplitTerminatedFields(*optionalListing);
	std::vector<std::wstring> plans;
	plans.reserve(static_cast<size_t>(std::ssize(paths)));
	for (std::string_view path : paths)
	{
		plans.push_back(rRepository.prefix + Utf8ToWide(path));
	}
	return plans;
}

static bool IsOwnRef(const RemoteClaimRun& rRun, const RemoteClaimRef& rRef)
{
	return rRef.optionalRecord && rRef.optionalRecord->computer == rRun.computer;
}

// This computer's refs whose Plan neither has a local claim file nor is finished here and not pushed yet.
static std::optional<std::vector<std::wstring>> ListLeftoverRefs(RemoteClaimRun& rRun, const RemoteClaimRepository& rRepository)
{
	std::optional<std::vector<std::wstring>> optionalFinishedPlans = ListDifferingPlans(rRepository, {L"--diff-filter=D", rRepository.trackingReference, rRepository.primaryCommit});
	if (!optionalFinishedPlans)
	{
		rRun.failure = "could not compare the primary branch of '" + WideToUtf8(rRepository.directory) + "' with its upstream";
		return std::nullopt;
	}
	std::unordered_set<std::wstring> finishedHashes;
	for (const std::wstring& rPlan : *optionalFinishedPlans)
	{
		std::optional<std::filesystem::path> optionalClaimPath = ClaimPath(rRun.schedulerRoot, rPlan);
		if (!optionalClaimPath)
		{
			rRun.failure = "could not hash a Plan path";
			return std::nullopt;
		}
		finishedHashes.insert(optionalClaimPath->stem().wstring());
	}
	std::vector<std::wstring> leftovers;
	for (const auto& [rHash, rRef] : rRepository.refs)
	{
		if (!IsOwnRef(rRun, rRef))
		{
			continue;
		}

		if (finishedHashes.contains(rHash))
		{
			continue;
		}
		std::error_code error;
		bool bClaimed = std::filesystem::exists(ExtendedLengthPath(rRun.schedulerRoot / L"claims" / (rHash + L".json")), error);
		if (!bClaimed && !error)
		{
			leftovers.push_back(rHash);
		}
	}
	return leftovers;
}

static std::wstring BuildLease(std::wstring_view hash, std::string_view expectedObject)
{
	return L"--force-with-lease=" + std::wstring(kClaimRefPrefix) + std::wstring(hash) + L":" + Utf8ToWide(expectedObject);
}

static bool PushClaimRefs(RemoteClaimRun& rRun, const RemoteClaimRepository& rRepository, const std::vector<std::wstring>& rLeases, const std::vector<std::wstring>& rRefspecs)
{
	std::vector<std::wstring> arguments {L"push", L"--quiet", L"--no-recurse-submodules", L"--no-follow-tags"};
	arguments.append_range(rLeases);
	arguments.push_back(rRepository.remote);
	arguments.append_range(rRefspecs);
	return RunRemoteGit(rRun, rRepository, arguments);
}

static bool DeleteRefs(RemoteClaimRun& rRun, RemoteClaimRepository& rRepository, std::span<const std::wstring> hashes)
{
	bool bSucceeded = true;
	while (!hashes.empty())
	{
		std::span<const std::wstring> batch = hashes.first((std::min)(hashes.size(), static_cast<size_t>(kiMaximumDeletesPerPush)));
		hashes = hashes.subspan(batch.size());
		std::vector<std::wstring> leases;
		std::vector<std::wstring> refspecs;
		leases.reserve(batch.size());
		refspecs.reserve(batch.size());
		for (const std::wstring& rHash : batch)
		{
			leases.push_back(BuildLease(rHash, rRepository.refs.at(rHash).object));
			refspecs.push_back(L":" + std::wstring(kClaimRefPrefix) + rHash);
		}
		if (!PushClaimRefs(rRun, rRepository, leases, refspecs))
		{
			rRepository.deleteFailure = rRun.failure;
			bSucceeded = false;
		}
	}
	return bSucceeded;
}

static bool ReadRemoteChangedPlans(RemoteClaimRun& rRun, RemoteClaimRepository& rRepository)
{
	std::optional<std::vector<std::wstring>> optionalChangedPlans = ListDifferingPlans(rRepository, {rRepository.primaryCommit + L"..." + rRepository.trackingReference});
	if (!optionalChangedPlans)
	{
		rRun.failure = "could not compare the primary branch of '" + WideToUtf8(rRepository.directory) + "' with '" + WideToUtf8(rRepository.trackingReference) + "'; the two may have no common history";
		return false;
	}
	rRepository.remoteChangedPlans.clear();
	rRepository.remoteChangedPlans.insert_range(*optionalChangedPlans);
	return true;
}

// Lists the refs this command may delete.  For a shared target that is only this computer's ref of the released claim, and
// a new claim passes an empty hash.  Also empty for a repository without a remote, whose remote field stays empty.
static std::optional<std::vector<std::wstring>> FetchDeletableRefs(RemoteClaimRun& rRun, RemoteClaimRepository& rRepository, bool bSharedTarget, std::wstring_view releasedHash)
{
	if (!ResolveUpstream(rRun, rRepository, bSharedTarget))
	{
		return std::nullopt;
	}
	if (rRepository.remote.empty())
	{
		return std::vector<std::wstring>();
	}
	if (!LoadComputerId(rRun))
	{
		return std::nullopt;
	}

	if (!FetchClaimRefs(rRun, rRepository))
	{
		return std::nullopt;
	}
	if (!bSharedTarget)
	{
		return ListLeftoverRefs(rRun, rRepository);
	}
	std::vector<std::wstring> releasedRefs;
	auto it = rRepository.refs.find(std::wstring(releasedHash));
	if (it != rRepository.refs.end() && IsOwnRef(rRun, it->second))
	{
		releasedRefs.push_back(it->first);
	}
	return releasedRefs;
}

bool PrepareRemoteClaims(RemoteClaimRun& rRun, RemoteClaimRepository& rRepository)
{
	std::optional<std::vector<std::wstring>> optionalLeftovers = FetchDeletableRefs(rRun, rRepository, !rRepository.sharedBranch.empty(), L"");
	if (!optionalLeftovers)
	{
		return false;
	}
	if (rRepository.remote.empty())
	{
		return true;
	}
	if (!optionalLeftovers->empty())
	{
		// A refused delete fails the run only when a candidate meets the ref that stayed.
		DeleteRefs(rRun, rRepository, *optionalLeftovers);
		if (!FetchClaimRefs(rRun, rRepository))
		{
			return false;
		}
	}
	return ReadRemoteChangedPlans(rRun, rRepository);
}

static std::string DescribeHold(std::wstring_view hash, const RemoteClaimRef& rRef)
{
	if (!rRef.optionalRecord)
	{
		return "the remote claim record " + WideToUtf8(kClaimRefPrefix) + WideToUtf8(hash) + " cannot be read";
	}
	int64_t iClaimedAt = rRef.optionalRecord->iClaimedAt;
	return "claimed on another computer since " + coordination::FormatUtcTimestamp(static_cast<uint64_t>(iClaimedAt)) + ", or finished there and not pushed yet; a takeover is accepted from " + coordination::FormatUtcTimestamp(static_cast<uint64_t>(iClaimedAt + kiClaimLifetimeTicks));
}

static std::optional<std::string> WriteRecord(RemoteClaimRun& rRun, const RemoteClaimRepository& rRepository, int64_t iClaimedAt)
{
	nlohmann::ordered_json record = {{"schemaVersion", kiRemoteClaimSchemaVersion}, {"computer", rRun.computer}, {"claimedAt", coordination::FormatUtcTimestamp(static_cast<uint64_t>(iClaimedAt))}};
	std::filesystem::path path = rRun.schedulerRoot / L"claim-record.json";
	std::optional<std::string> optionalObject;
	if (WriteBinaryFile(path, record.dump() + "\n").Succeeded())
	{
		// The scheduler folder can be deeper than MAX_PATH, which Git opens only with core.longpaths.
		optionalObject = RunRepositoryGit(rRepository, {L"-c", L"core.longpaths=true", L"hash-object", L"-w", L"--no-filters", path.wstring()});
		std::error_code error;
		std::filesystem::remove(ExtendedLengthPath(path), error);
	}
	if (!optionalObject)
	{
		rRun.failure = "could not write the claim record into '" + WideToUtf8(rRepository.directory) + "'";
		return std::nullopt;
	}
	return TrimLineEndings(std::move(*optionalObject));
}

RemoteClaimOutcome ClaimRemotePlan(RemoteClaimRun& rRun, RemoteClaimRepository& rRepository, std::wstring_view plan, std::wstring_view hash, bool bTakeover, int64_t& riClaimedAt, std::string& rRemoteHold)
{
	riClaimedAt = static_cast<int64_t>(coordination::CurrentUtcTicks());
	if (rRepository.remote.empty())
	{
		return RemoteClaimOutcome::kClaimed;
	}
	if (rRepository.remoteChangedPlans.contains(std::wstring(plan)))
	{
		rRemoteHold = "changed or deleted on the remote; update local primary, then claim again";
		return RemoteClaimOutcome::kHeld;
	}
	std::wstring ownedHash(hash);
	std::string expectedObject;
	if (auto it = rRepository.refs.find(ownedHash); it != rRepository.refs.end())
	{
		const RemoteClaimRef& rRef = it->second;
		if (IsOwnRef(rRun, rRef))
		{
			// No local claim holds this Plan, or it would not be a candidate.  No leftover cleanup ran for a shared target, so
			// the push below replaces the ref.
			if (rRepository.sharedBranch.empty())
			{
				rRun.failure = "the remote still holds this computer's earlier claim of '" + WideToUtf8(plan) + "': " + rRepository.deleteFailure;
				return RemoteClaimOutcome::kFailed;
			}
		}
		else if (!bTakeover || !rRef.optionalRecord || riClaimedAt - rRef.optionalRecord->iClaimedAt < kiClaimLifetimeTicks)
		{
			rRemoteHold = DescribeHold(hash, rRef);
			return RemoteClaimOutcome::kHeld;
		}
		expectedObject = rRef.object;
	}
	std::optional<std::string> optionalObject = WriteRecord(rRun, rRepository, riClaimedAt);
	if (!optionalObject)
	{
		return RemoteClaimOutcome::kFailed;
	}
	if (!PushClaimRefs(rRun, rRepository, {BuildLease(hash, expectedObject)}, {Utf8ToWide(*optionalObject) + L":" + std::wstring(kClaimRefPrefix) + ownedHash}))
	{
		// The ref, not Git's message, tells a lost reply from a lost race and from a refused write.
		std::string pushFailure = rRun.failure;
		// The next candidate reads both the refs and the changed Plans, so they must come from the same fetch.
		if (!FetchClaimRefs(rRun, rRepository))
		{
			return RemoteClaimOutcome::kFailed;
		}

		if (!ReadRemoteChangedPlans(rRun, rRepository))
		{
			return RemoteClaimOutcome::kFailed;
		}
		auto it = rRepository.refs.find(ownedHash);
		std::string currentObject = it != rRepository.refs.end() ? it->second.object : std::string();
		if (currentObject == expectedObject)
		{
			rRun.failure = std::move(pushFailure);
			return RemoteClaimOutcome::kFailed;
		}
		if (currentObject != *optionalObject)
		{
			// A holder that released the ref during a takeover leaves no record to describe.
			rRemoteHold = it != rRepository.refs.end() ? DescribeHold(hash, it->second) : std::string();
			return RemoteClaimOutcome::kHeld;
		}
	}
	rRepository.claimedObject = std::move(*optionalObject);
	return RemoteClaimOutcome::kClaimed;
}

bool WithdrawRemoteClaim(RemoteClaimRun& rRun, const RemoteClaimRepository& rRepository, std::wstring_view hash)
{
	return PushClaimRefs(rRun, rRepository, {BuildLease(hash, rRepository.claimedObject)}, {L":" + std::wstring(kClaimRefPrefix) + std::wstring(hash)});
}

bool CheckRemoteClaimDeadline(RemoteClaimRun& rRun, const RemoteClaimRepository& rRepository)
{
	if (rRepository.remote.empty() || !IsPastDeadline(rRun))
	{
		return true;
	}
	rRun.failure = DescribeDeadline(rRepository);
	return false;
}

std::string ReleaseRemoteClaim(const std::filesystem::path& rSchedulerRoot, std::wstring_view repository, std::wstring_view plan, std::wstring_view hash, bool bSharedTarget)
{
	RemoteClaimRepository remoteRepository {.directory = std::wstring(repository)};
	if (plan.starts_with(kProjectsPrefix))
	{
		std::vector<PrivateProjectHead> primaryProjects;
		PrivateProjectHeadFailure headFailure {};
		if (!ResolvePrimaryPrivateProjectHeads(repository, primaryProjects, headFailure))
		{
			return !headFailure.message.empty() ? headFailure.message : "could not read the primary private project repositories";
		}
		auto it = std::ranges::find_if(primaryProjects, [plan](const PrivateProjectHead& rHead)
		{
			return plan.starts_with(rHead.project.prefix);
		});
		if (it == primaryProjects.end())
		{
			return std::string();
		}
		remoteRepository.directory = it->project.repository.wstring();
		remoteRepository.prefix = it->project.prefix;
	}
	std::optional<std::string> optionalCommit = ResolveCommit(remoteRepository.directory, L"HEAD");
	std::optional<std::string> optionalListing;
	if (optionalCommit)
	{
		remoteRepository.primaryCommit = Utf8ToWide(*optionalCommit);
		optionalListing = RunRepositoryGit(remoteRepository, {L"ls-tree", L"-z", L"--full-tree", L"--name-only", remoteRepository.primaryCommit, L"--", std::wstring(plan.substr(remoteRepository.prefix.size()))});
	}
	if (!optionalListing)
	{
		return "could not read the primary tip of '" + WideToUtf8(remoteRepository.directory) + "'";
	}
	if (optionalListing->empty() && !bSharedTarget)
	{
		// Finished or rejected here: the ref must outlive the landing until primary is pushed.  A landing on a shared
		// branch is itself a push, so its ref has nothing to outlive.
		return std::string();
	}
	RemoteClaimRun run {.schedulerRoot = rSchedulerRoot};
	std::optional<std::vector<std::wstring>> optionalLeftovers = FetchDeletableRefs(run, remoteRepository, bSharedTarget, hash);
	if (!optionalLeftovers)
	{
		return run.failure;
	}
	if (DeleteRefs(run, remoteRepository, *optionalLeftovers))
	{
		return std::string();
	}
	if (!FetchClaimRefs(run, remoteRepository))
	{
		return run.failure;
	}
	auto it = remoteRepository.refs.find(std::wstring(hash));
	return it != remoteRepository.refs.end() && IsOwnRef(run, it->second) ? remoteRepository.deleteFailure : std::string();
}

} // namespace toolcli
