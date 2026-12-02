<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-01T17:04:06.990Z","dependsOn":[]} -->
# Recover the session fork point from the orphaned recorded baseline

## Context

The plain session fork-point repair cannot recover a session whose primary
branch was rewritten after the pre-rewrite tip expired from primary's reflog,
even though the session context still knows that tip.

- `Repair-SessionForkPoint.ps1` without `-Advance` calls
  `Repair-AgentWorktreeForkPoint` with no `ForkPoint`
  (`.agents/scripts/Repair-SessionForkPoint.ps1:124`). That helper
  (`.agents/scripts/AgentWorktreeSession.psm1:281-289`) looks the fork point up
  with `git merge-base --fork-point refs/heads/<primary> HEAD`, which reads
  primary's reflog. Once the pre-rewrite tip has expired, the lookup fails and
  falls back to the plain `merge-base HEAD <primary tip>`, which is an ancestor
  of the primary tip, so the helper returns `ancestor` and the script exits 2
  with `fork-point.not-recoverable` and changes nothing
  (`Repair-SessionForkPoint.ps1:128-134`).
- `Get-AgentWorktreeSessionContext`
  (`.agents/scripts/AgentWorktreeSession.psm1`, comment at line 178, property at
  line 213) reports the session baseline recorded in Git worktree config
  (`brokenengine.session.baseline`) as `OrphanedBaseline` when that recorded
  commit is not an ancestor of the primary tip. After a rewrite, that recorded
  commit is the pre-rewrite primary commit the session's tooling last recorded,
  which is the lost fork point or, when the session was synced without
  re-recording it, an older commit that predates the fork point.
- The approval preparation script refuses an off-primary baseline with
  `git.baseline-not-in-primary`
  (`.agents/skills/finalize-changes/scripts/Invoke-FinalizeApprovalPreparation.ps1`,
  condition at line 345, message at lines 349-358, `Throw-Preparation` call at
  line 359). When the reflog still holds the pre-rewrite tip, the message
  directs the operator to `Repair-SessionForkPoint.ps1` and names the
  pre-repair range. In the expired-reflog state, where only `OrphanedBaseline`
  flags the rewrite, the message instead names the orphaned baseline, states
  that the repair returns `fork-point.not-recoverable`, and says to return that
  as a user blocker; the comment at lines 347-348 says the repair cannot
  recover the orphaned baseline. Its scenario case `(e)` in
  `.agents/scripts/ReviewRoundScenarios/ApprovalPreparationBaseline.ps1` builds
  that state (pre-rewrite tip recorded as the baseline, primary soft-reset and
  recommitted, `reflog expire --expire=all`), in which the session is stuck
  without manual Git work.

Origin: a review-round validator finding on the change that added
`OrphanedBaseline`; the repair script was outside that change's approved
boundary. Line numbers are at the commit that adds this Plan.

## Design

The root cause of the refusal is confirmed above by code inspection; what the
executing session confirms first is that the recorded baseline is a safe fork
point. The author recommends this fix:

1. In the plain (non-`-Advance`) path of `Repair-SessionForkPoint.ps1`, when
   `$context.OrphanedBaseline` is set and is an ancestor of `HEAD`
   (`git merge-base --is-ancestor`), pass it as the `ForkPoint` argument of
   `Repair-AgentWorktreeForkPoint`, so the replay runs
   `rebase --onto <primary tip> <OrphanedBaseline> <branch>` without the reflog
   lookup. Otherwise keep the current call and the current
   `fork-point.not-recoverable` result. Rationale: the recorded baseline is a
   commit the session's own tooling wrote (wrapper creation, a finished repair,
   or a sync), so using it is no guess, unlike the merge-base fallback the
   script's comment at lines 128-130 rightly refuses; the ancestor-of-`HEAD`
   check rejects a value off the session's history, but not a stale one that
   predates the fork point, which step 2 covers.
2. Before writing the fix, confirm with a scenario that a recorded baseline can
   lag the true fork point only by primary commits that the session branch
   also holds, and that replaying them onto the rewritten tip is harmless (Git
   drops patch-identical commits) or else refuse in that case. If the
   confirmation shows the recorded baseline is unsafe in a case the guard in
   step 1 does not reject, surface that for re-planning instead of widening the
   fix.
3. Update the script header comment and the comment at lines 128-130, and the
   `.agents/skills/finalize-changes/references/scripts.md`
   `### Session fork-point repair` text, only where they would otherwise be
   false: `fork-point.not-recoverable` then means the pre-rewrite fork point is
   gone from both the reflog and the recorded baseline. In the approval
   preparation refusal, rewrite the expired-reflog message branch and the
   comment above it to direct the operator to the repair, naming
   `'<orphaned baseline>'..'<session tip>'` as the pre-repair range (the range
   the repair replays), as the other branch does; leave the condition, code,
   and exit unchanged. Update the
   `.agents/skills/finalize-changes/references/worker.md` `## Recovery`
   rewritten-history bullet only where it would otherwise be false.
4. Add a case to `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1`
   building the expired-reflog state as `ApprovalPreparationBaseline.ps1` case
   `(e)` does, asserting the plain repair exits 0 with `rebased` true and
   `baseline` equal to the new primary tip, that the session's own commits sit
   on the new tip, and that `Get-AgentWorktreeSessionContext` then reports no
   `OrphanedBaseline`. Keep the existing "Plain mode" case (primary only
   advanced, so no orphaned baseline) asserting `fork-point.not-recoverable`.

Passing the value as `ForkPoint` changes the helper's refusal text to its
advance wording; the author recommends accepting that, or adjusting only the
refusal sentence in the script, rather than adding a helper parameter.

Exposure: Change Workflow scripts and references only. No determinism/CRC,
serialization, `.pack`, replay, wire, affinity, threading, shader, or build
exposure. The `broken-engine-fork-point-repair/v1` result schema is unchanged.

Change Workflow tier: **Tier 2**. Trigger: scoped tool behavior in one
subsystem, the session fork-point repair script.

## Critical files

- `.agents/scripts/Repair-SessionForkPoint.ps1`
- `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1`
- `.agents/skills/finalize-changes/references/scripts.md`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeApprovalPreparation.ps1`

## In scope

- The plain-mode block of `Repair-SessionForkPoint.ps1` (from
  `$repair = $resume` to the end of the file) and its header comment.
- The `### Session fork-point repair` text in `scripts.md`, only sentences the
  change makes false.
- One new expired-reflog case in `SessionSync.ps1`.
- In `Invoke-FinalizeApprovalPreparation.ps1`, the
  `git.baseline-not-in-primary` refusal block's comment and its expired-reflog
  message branch.
- The `## Recovery` rewritten-history bullet in `worker.md`, only sentences the
  change makes false.

## Out of scope

- `Repair-AgentWorktreeForkPoint`, `Get-AgentWorktreeSessionContext`, and the
  rest of `AgentWorktreeSession.psm1`.
- The `-Advance` path and its `-Baseline` guard.
- The result schema and its codes.
- The rest of `Invoke-FinalizeApprovalPreparation.ps1`, including the refusal
  condition, code, and exit; `Invoke-NextPlanClaim.ps1`,
  `Reset-AgentWorktree.ps1`, and the step script's sync row.

## Acceptance criteria

- With primary rewritten under a session whose recorded baseline is the
  pre-rewrite primary tip, after primary's reflog has expired, the plain
  `Repair-SessionForkPoint.ps1` exits 0 with `rebased` true and records the
  primary tip as the session baseline.
- With primary only advanced (no orphaned baseline), the plain repair still
  exits 2 with `fork-point.not-recoverable` and changes nothing.
- In the expired-reflog state, the approval preparation refusal directs the
  operator to the repair with a pre-repair range and no longer states that the
  repair returns `fork-point.not-recoverable`.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing, including `review-round-scenarios`.

## Notes

The step script's sync row calls `Repair-SessionForkPoint.ps1 -Advance`, which
handles a rewritten primary via primary's reflog `--fork-point`
(`.agents/scripts/Repair-SessionForkPoint.ps1:84-143`) and leaves the plain
repair's behavior unchanged.
