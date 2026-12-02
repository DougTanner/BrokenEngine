<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-01T21:37:25.253Z","dependsOn":[]} -->
# Gate OrphanedBaseline on HEAD ancestry in AgentWorktreeSession

## Context

`Get-AgentWorktreeSessionContext` reports a stale recorded baseline as
`OrphanedBaseline` even when that commit is no longer on the session branch's
history (`HEAD`), causing false refusals in finalize approval preparation and
forcing callers to duplicate `HEAD`-ancestry checks.

- In `.agents/scripts/AgentWorktreeSession.psm1:186-204`, when Git worktree
  config `brokenengine.session.baseline` resolves to a commit `$candidate`,
  line 190 tests only `git merge-base --is-ancestor $candidate $primaryTip`.
  When that exits `1`, line 202 sets `$orphaned = $candidate` (returned as
  `OrphanedBaseline` at line 213) without checking whether `$candidate` is an
  ancestor of `HEAD`.
- When a session branch was rebased onto a replacement primary tip `P1` without
  updating `brokenengine.session.baseline` (which still holds pre-rewrite `B0`,
  now off both `primaryTip` and `HEAD`), `Get-AgentWorktreeSessionContext`
  resolves `Baseline` to `P1` while still reporting `OrphanedBaseline = B0`.
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeApprovalPreparation.ps1:346`
  checks `if ($null -ne $context.OrphanedBaseline -or $ancestry.ExitCode -eq 1)`
  and throws `git.baseline-not-in-primary` (line 360). Because
  `OrphanedBaseline` is non-null, a session already rebased onto `P1` with a
  stale off-`HEAD` config entry is falsely blocked from approval preparation.
- `.agents/scripts/Repair-SessionForkPoint.ps1:91-96` works around this locally
  by running `git merge-base --is-ancestor $orphaned HEAD` to compute
  `$configuredOrphaned`.
- `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1:361-380` exercises the
  stale off-`HEAD` config state and at line 375 currently asserts
  `$ctx.OrphanedBaseline -eq $c.B0`.

Origin: proven out-of-scope residual from `/external-diagnose-bug` while
diagnosing stale recorded baseline handling in fork-point repair;
`AgentWorktreeSession.psm1` and `Invoke-FinalizeApprovalPreparation.ps1` were
outside that change's approved boundary. Line numbers are at the commit that
adds this Plan.

## Design

The root cause is confirmed above by source inspection. The author recommends
moving the `HEAD`-ancestry check into `Get-AgentWorktreeSessionContext` so
`OrphanedBaseline` means an off-primary recorded baseline that is still on
`HEAD`'s history:

1. In `.agents/scripts/AgentWorktreeSession.psm1:190-202`, inside the
   `elseif ($LASTEXITCODE -eq 1)` branch at line 202, check
   `git -C $top merge-base --is-ancestor $candidate HEAD` and assign
   `$orphaned = $candidate` only when that exits `0`. Update the comment at
   lines 178-179 to state that `OrphanedBaseline` reports a recorded baseline
   that is off the primary tip's history and still on `HEAD`'s history.
   Rationale: a recorded baseline off `HEAD` cannot represent the session's
   unrebased pre-rewrite history, so clearing it at the single source of truth
   fixes `Invoke-FinalizeApprovalPreparation.ps1:346` without adding duplicate
   ancestry checks across callers.
2. In `.agents/scripts/Repair-SessionForkPoint.ps1:91-96`, simplify
   `$configuredOrphaned` to `-not [string]::IsNullOrEmpty($orphaned)` since
   `Get-AgentWorktreeSessionContext` now guarantees `OrphanedBaseline` is an
   ancestor of `HEAD`. Keep the downstream `-Advance` logic unchanged.
3. Update `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1:375` so the
   stale off-`HEAD` config case asserts `$null -eq $ctx.OrphanedBaseline`
   instead of `$ctx.OrphanedBaseline -eq $c.B0` and updates its assertion
   diagnostic to report no orphaned baseline instead of `B0 orphaned` (leaving
   line 355, where `B0` is still on `HEAD`, asserting
   `$ctx.OrphanedBaseline -eq $c.B0`).
4. Add a case to
   `.agents/scripts/ReviewRoundScenarios/ApprovalPreparationBaseline.ps1` where
   primary was rewritten, the session was rebased onto the replacement tip
   without updating `brokenengine.session.baseline`, and `Invoke-Prepare`
   succeeds instead of failing with `git.baseline-not-in-primary`.

Exposure: Change Workflow PowerShell scripts and scenarios only. No
determinism/CRC, serialization, `.pack`, replay, wire, affinity, threading,
shader, or build exposure. No result schema changes.

Change Workflow tier: **Tier 2**. Trigger: scoped tool behavior in one
subsystem (`AgentWorktreeSession.psm1` session context resolution and its
consumers).

## Critical files

- `.agents/scripts/AgentWorktreeSession.psm1`
- `.agents/scripts/Repair-SessionForkPoint.ps1`
- `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1`
- `.agents/scripts/ReviewRoundScenarios/ApprovalPreparationBaseline.ps1`

## In scope

- `Get-AgentWorktreeSessionContext` in
  `.agents/scripts/AgentWorktreeSession.psm1` (lines 178-203) to gate
  `OrphanedBaseline` on `HEAD` ancestry and update its inline comment.
- `.agents/scripts/Repair-SessionForkPoint.ps1:91-96` to remove the redundant
  local `HEAD`-ancestry check on `$context.OrphanedBaseline`.
- `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1:375` assertion
  predicate and diagnostic update for the stale off-`HEAD` recorded baseline
  case.
- One new scenario case in
  `.agents/scripts/ReviewRoundScenarios/ApprovalPreparationBaseline.ps1`
  verifying approval preparation passes with a stale off-`HEAD` baseline.

## Out of scope

- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeApprovalPreparation.ps1`
  logic (it inherits the fix via `$context.OrphanedBaseline` without code
  changes).
- The plain (non-`-Advance`) path of `Repair-SessionForkPoint.ps1` and
  `Repair-AgentWorktreeForkPoint`.
- `.agents/references/session-fork-point-repair.md` and `scripts.md`.

## Acceptance criteria

- `Get-AgentWorktreeSessionContext` sets `OrphanedBaseline` to `$null` when the
  recorded baseline is neither an ancestor of `PrimaryTip` nor an ancestor of
  `HEAD`, and still sets it when the recorded baseline is off `PrimaryTip` and
  on `HEAD`.
- `Invoke-FinalizeApprovalPreparation.ps1` succeeds (exit 0, `pass`, `ok`) on a
  session rebased onto a replacement primary tip with a stale off-`HEAD`
  `brokenengine.session.baseline`, while still refusing an on-`HEAD` orphaned
  baseline in the expired-reflog case `(e)`.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, passes for all
  triggered rows, including `review-round-scenarios`.

## Notes

Independent of
`Documents/Plans/ChangeWorkflow/RecoverForkPointFromOrphanedBaseline.md`: if
this Plan lands first, that Plan's plain-mode `HEAD`-ancestry check on
`$context.OrphanedBaseline` becomes redundant; if that Plan lands first, both
still compose cleanly.
