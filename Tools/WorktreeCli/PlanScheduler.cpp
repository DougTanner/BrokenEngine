#include "PlanScheduler.h"

#include "CoordinationStore.h"
#include "PlanMetadata.h"
#include "PlanRemoteClaims.h"
#include "PlanSchedulerClaims.h"
#include "ToolCliCommon.h"

#include <algorithm>
#include <span>
#include <unordered_map>

namespace toolcli
{

// Scheduler changes queue behind peer sessions, so the guard waits far longer than the
// Guard default; deliberately separate from the build lock's wait.
constexpr int64_t kiSchedulerGuardWaitSeconds = 500;

constexpr uint32_t kuiArgumentUserAuthorizedRejection = 1ui32 << 0;
constexpr uint32_t kuiArgumentLintOnly = 1ui32 << 1;
constexpr uint32_t kuiArgumentAllowAgentCliMismatch = 1ui32 << 2;
constexpr uint32_t kuiArgumentUserAuthorizedTakeover = 1ui32 << 3;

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
		if (option == L"--user-authorized-takeover")
		{
			rArguments.uiFlags |= kuiArgumentUserAuthorizedTakeover;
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

static bool PlanSelectionLess(const Plan* pLeft, const Plan* pRight)
{
	return pLeft->createdUtc != pRight->createdUtc ? pLeft->createdUtc > pRight->createdUtc : Utf8PathLess(pLeft->path, pRight->path);
}

static int64_t AcquireSchedulerGuard(const std::filesystem::path& rSchedulerRoot, std::optional<coordination::Guard>& rOptionalGuard)
{
	std::filesystem::path guardPath = rSchedulerRoot / L"scheduler.guard";
	if (!coordination::EnsureParentDirectory(guardPath))
	{
		return Failure("storage-failed");
	}
	bool bContentionObserved = false;
	std::string failureReason;
	rOptionalGuard.emplace(guardPath, bContentionObserved, failureReason, kiSchedulerGuardWaitSeconds * 1'000, 10'000);
	if (!rOptionalGuard->mbValid)
	{
		// Only contention is a state conflict; anything else means the lock file itself is unusable.
		return bContentionObserved ? Failure("busy", kiExitStateConflict) : Failure("guard-unavailable");
	}
	return kiExitOk;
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
		std::optional<coordination::Guard> optionalGuard;
		int64_t iGuardResult = AcquireSchedulerGuard(*optionalSchedulerRoot, optionalGuard);
		if (iGuardResult != kiExitOk)
		{
			return iGuardResult;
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
	std::sort(outputPlans.begin(), outputPlans.end(), PlanSelectionLess);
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
	std::sort(rows.begin(), rows.end(), PlanSelectionLess);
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
	std::optional<coordination::Guard> optionalGuard;
	int64_t iGuardResult = AcquireSchedulerGuard(root, optionalGuard);
	if (iGuardResult != kiExitOk)
	{
		return iGuardResult;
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
	std::sort(candidates.begin(), candidates.end(), PlanSelectionLess);
	RemoteClaimRun remoteRun {.schedulerRoot = root};
	std::unordered_map<std::wstring, RemoteClaimRepository> remoteRepositories;
	std::string remoteHold;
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
		// Network use must end before the landing guard below, which landings in other sessions wait for.
		RemoteClaimRepository owningRepository {.directory = repository, .primaryCommit = Utf8ToWide(*optionalPrimaryCommit)};
		for (const PrivateProjectHead& rPrimaryProject : primaryProjects)
		{
			if (pPlan->path.starts_with(rPrimaryProject.project.prefix))
			{
				owningRepository = {.directory = rPrimaryProject.project.repository.wstring(), .prefix = rPrimaryProject.project.prefix, .primaryCommit = Utf8ToWide(rPrimaryProject.commit)};
			}
		}
		auto [remoteIt, bInserted] = remoteRepositories.try_emplace(owningRepository.directory, owningRepository);
		if (bInserted && !PrepareRemoteClaims(remoteRun, remoteIt->second))
		{
			return Failure("remote-claims-unavailable", remoteRun.failure);
		}
		int64_t iClaimedAt = 0;
		RemoteClaimOutcome eRemoteOutcome = ClaimRemotePlan(remoteRun, remoteIt->second, pPlan->path, optionalClaimPath->stem().wstring(), (rArguments.uiFlags & kuiArgumentUserAuthorizedTakeover) != 0, iClaimedAt, remoteHold);
		if (eRemoteOutcome == RemoteClaimOutcome::kFailed)
		{
			return Failure("remote-claims-unavailable", remoteRun.failure);
		}
		if (eRemoteOutcome == RemoteClaimOutcome::kHeld)
		{
			continue;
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
		nlohmann::json claim = {{"schemaVersion", 2}, {"repository", WideToUtf8(repository)}, {"plan", WideToUtf8(pPlan->path)}, {"owner", WideToUtf8(rArguments.owner)}, {"session", WideToUtf8(rArguments.session)}, {"worktree", WideToUtf8(worktree.wstring())}, {"branch", WideToUtf8(rArguments.branch)}, {"claimedAt", coordination::FormatUtcTimestamp(static_cast<uint64_t>(iClaimedAt))}, {"expiresAt", coordination::FormatUtcTimestamp(static_cast<uint64_t>(iClaimedAt + kiClaimLifetimeTicks))}};
		if (!coordination::EnsureParentDirectory(*optionalClaimPath))
		{
			return Failure("claim-write-failed");
		}
		// A computer that slept after the push could write a local claim long after the claim time the ref records.
		if (!CheckRemoteClaimDeadline(remoteRun, remoteIt->second))
		{
			return Failure("remote-claims-unavailable", remoteRun.failure);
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
	if (!requestedPlan.empty() && !remoteHold.empty())
	{
		result["remoteHold"] = remoteHold;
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
	std::optional<coordination::Guard> optionalGuard;
	int64_t iGuardResult = AcquireSchedulerGuard(root, optionalGuard);
	if (iGuardResult != kiExitOk)
	{
		return iGuardResult;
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
	std::optional<coordination::Guard> optionalGuard;
	int64_t iGuardResult = AcquireSchedulerGuard(root, optionalGuard);
	if (iGuardResult != kiExitOk)
	{
		return iGuardResult;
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
	nlohmann::json result = {{"status", "ok"}, {"code", "released"}};
	std::string remoteFailure = ReleaseRemoteClaim(root, repository, plan, claim.path.stem().wstring());
	if (!remoteFailure.empty())
	{
		result["remoteFailure"] = std::move(remoteFailure);
	}
	PrintResult(std::move(result), 2);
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
	std::optional<coordination::Guard> optionalGuard;
	int64_t iGuardResult = AcquireSchedulerGuard(root, optionalGuard);
	if (iGuardResult != kiExitOk)
	{
		return iGuardResult;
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
	if ((arguments.uiFlags & (kuiArgumentAllowAgentCliMismatch | kuiArgumentUserAuthorizedTakeover)) != 0 && (operation != L"claim-next" || arguments.plan.empty()))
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
