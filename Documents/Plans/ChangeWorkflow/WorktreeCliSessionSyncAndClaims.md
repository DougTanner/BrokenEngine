<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-02T00:07:52.300Z","dependsOn":["Documents/Plans/ChangeWorkflow/WorktreeCliWorkflowSteps.md"]} -->
# WorktreeCli Session Sync, Plan Claims, and Finalize Preparation

## Context

Stage 3 (`Documents/Plans/ChangeWorkflow/WorktreeCliWorkflowSteps.md`) migrated
the workflow-steps engine, session inventory, review rounds, and seven scenario
files into `Tools/WorktreeCli/`. Four Git-intensive session-lifecycle scripts
still run in PowerShell alongside three multi-worktree scenario files:
`Repair-SessionForkPoint.ps1`, `Invoke-NextPlanClaim.ps1`,
`Invoke-FinalizeApprovalPreparation.ps1`, and `Invoke-FinalizeCoretide.ps1`.

This Plan is stage 4 of the 5-Plan migration series. It ports all four scripts
into `Tools/WorktreeCli/` subcommands, migrates `SessionSync.ps1`,
`ClaimRefreshCarry.ps1`, and `ApprovalPreparationBaseline.ps1` into
`WorktreeCli self-test` using reused per-worker primary/worktree/Coretide
fixtures, updates all callers directly to `WorktreeCli`, and deletes the
replaced PowerShell scripts and scenarios.

## Design

### New WorktreeCli subcommands

- `Tools/WorktreeCli/SessionSyncCommand.h` and `SessionSyncCommand.cpp`
  (replaces `Repair-SessionForkPoint.ps1`):
  - Subcommand `WorktreeCli session-sync [--advance --baseline <sha>]`.
  - Preserves `broken-engine-fork-point-repair/v1` JSON output and exit codes,
    fast-forwarding or repairing the session fork point and carrying eligible
    uncommitted edits safely.
- `Tools/WorktreeCli/ClaimCommand.h` and `ClaimCommand.cpp`
  (replaces `Invoke-NextPlanClaim.ps1`):
  - Subcommand `WorktreeCli next-plan-claim` accepting `[--plan <path>]`,
    `[--resume-retained]`, `[--user-authorized-takeover]`, and
    `[--allow-agent-cli-mismatch]`.
  - Calls the existing in-process `PlanScheduler` and `SessionSyncCommand`
    directly instead of spawning nested `WorktreeCli.exe` processes.
  - Preserves `broken-engine-next-plan-claim-result/v11` JSON output, dirty-path
    NUL-delimited porcelain parsing, `Test-CarryableOverlap` three-way
    `git merge-tree` check, and claim-carry semantics.
- `Tools/WorktreeCli/FinalizePrepareCommand.h` and `FinalizePrepareCommand.cpp`
  (replaces `Invoke-FinalizeApprovalPreparation.ps1`):
  - Subcommand `WorktreeCli finalize-prepare` accepting `--current-worktree`,
    `--primary-worktree`, `--current-branch`, `--primary-branch`,
    `--expected-current-tip`, `--expected-primary-tip`,
    `[--verified-candidate-commit]`, `[--verified-candidate-tree]`, and
    `[--commit-message-file]`.
  - Preserves the existing JSON output contract, fork-point baseline
    preparation, and candidate verification checks.
- `Tools/WorktreeCli/FinalizeCoretideCommand.h` and
  `FinalizeCoretideCommand.cpp` (replaces `Invoke-FinalizeCoretide.ps1`):
  - Subcommand `WorktreeCli finalize-coretide` accepting `--prepare` or
    `--land`, `--current-worktree`, and all existing `--commit-message-file`,
    `--primary-worktree`, `--owner-token`, `--approved-coretide-commit`,
    `--approval-review-result-file`, `--approved-engine-commit`,
    `--engine-approval-review-result-file`, `--release-plan-claim`, and
    `--save-plan-paths` options.
  - Calls in-process `WorkflowInventoryGit` and `LandingLockCommands` /
    `PlanScheduler` helpers directly and preserves the
    `broken-engine-finalize-coretide/v3` JSON schema.
- Wire all four subcommands into `Tools/WorktreeCli/WorktreeCli.cpp` and
  document them in `Tools/WorktreeCli/AGENTS.md`.

### Reused multi-repo per-worker test fixtures and scenario migration

Extend `GitTestFixture` (or add a companion `SessionWorktreeFixture` in
`Tools/WorktreeCli/SessionSyncAndClaimTests.cpp`) so each worker thread lazily
creates one reusable primary + linked-worktree + optional Coretide clone
layout under its scratch directory and resets refs/branches/working trees
between cases instead of creating fresh clones per test.

Port all assertions from:

- `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1`
- `.agents/scripts/ReviewRoundScenarios/ClaimRefreshCarry.ps1`
- `.agents/scripts/ReviewRoundScenarios/ApprovalPreparationBaseline.ps1`

into `Tools/WorktreeCli/SessionSyncAndClaimTests.cpp` and register them in
`SelfTestRunner.cpp`.

### Deletions and direct caller cutover

Delete the 7 replaced PowerShell files:

- `.agents/scripts/Repair-SessionForkPoint.ps1`
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeApprovalPreparation.ps1`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeCoretide.ps1`
- `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1`
- `.agents/scripts/ReviewRoundScenarios/ClaimRefreshCarry.ps1`
- `.agents/scripts/ReviewRoundScenarios/ApprovalPreparationBaseline.ps1`

Update all 13 live callers directly to `WorktreeCli.exe`:

- `.agents/references/change-workflow.md`
- `.agents/references/session-fork-point-repair.md`
- `.agents/scripts/Invoke-StaticChecks.ps1` (remove the 4 deleted scripts from
  `Test-ReviewRoundScenarioTriggerPath`)
- `.agents/skills/finalize-changes/references/scripts.md`
- `.agents/skills/finalize-changes/references/worker.md`
- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/references/claim-exceptions.md`
- `.agents/skills/next-plan/references/claim-results.md`
- `.agents/skills/prepare-change/SKILL.md`
- `.agents/skills/prepare-change/references/claimed-plan.md`
- `.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1`
- `Tools/WorktreeCli/WorkflowStepsCore.cpp` (switch the emitted sync row from
  `Repair-SessionForkPoint.ps1` to `WorktreeCli session-sync`)
- `Tools/WorktreeCli/WorkflowStepsTests.cpp` (switch ported `LandingCheck`
  Coretide cases from `Invoke-FinalizeCoretide.ps1` to
  `WorktreeCli finalize-coretide` and update sync-row expectations to
  `WorktreeCli session-sync`)

## Critical files

- `Tools/WorktreeCli/WorktreeCli.cpp`
- `Tools/WorktreeCli/SessionSyncCommand.h` (new)
- `Tools/WorktreeCli/SessionSyncCommand.cpp` (new)
- `Tools/WorktreeCli/ClaimCommand.h` (new)
- `Tools/WorktreeCli/ClaimCommand.cpp` (new)
- `Tools/WorktreeCli/FinalizePrepareCommand.h` (new)
- `Tools/WorktreeCli/FinalizePrepareCommand.cpp` (new)
- `Tools/WorktreeCli/FinalizeCoretideCommand.h` (new)
- `Tools/WorktreeCli/FinalizeCoretideCommand.cpp` (new)
- `Tools/WorktreeCli/SessionSyncAndClaimTests.cpp` (new)
- `Tools/WorktreeCli/WorkflowStepsCore.cpp`
- `Tools/WorktreeCli/WorkflowStepsTests.cpp`
- `Tools/WorktreeCli/SelfTestRunner.cpp`
- `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj`
- `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj.filters`
- `Tools/WorktreeCli/AGENTS.md`
- `.agents/scripts/Repair-SessionForkPoint.ps1` (delete)
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1` (delete)
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeApprovalPreparation.ps1`
  (delete)
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeCoretide.ps1` (delete)
- `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1` (delete)
- `.agents/scripts/ReviewRoundScenarios/ClaimRefreshCarry.ps1` (delete)
- `.agents/scripts/ReviewRoundScenarios/ApprovalPreparationBaseline.ps1` (delete)
- `.agents/references/change-workflow.md`
- `.agents/references/session-fork-point-repair.md`
- `.agents/scripts/Invoke-StaticChecks.ps1`
- `.agents/skills/finalize-changes/references/scripts.md`
- `.agents/skills/finalize-changes/references/worker.md`
- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/references/claim-exceptions.md`
- `.agents/skills/next-plan/references/claim-results.md`
- `.agents/skills/prepare-change/SKILL.md`
- `.agents/skills/prepare-change/references/claimed-plan.md`
- `.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1`

## In scope

- Implementing `SessionSyncCommand.{h,cpp}`, `ClaimCommand.{h,cpp}`,
  `FinalizePrepareCommand.{h,cpp}`, `FinalizeCoretideCommand.{h,cpp}`, and
  `SessionSyncAndClaimTests.cpp` in `Tools/WorktreeCli/`, registering them in
  `WorktreeCli.vcxproj` and `.filters`, wiring the 4 subcommands in
  `WorktreeCli.cpp`, and updating `Tools/WorktreeCli/AGENTS.md`.
- Deleting the 4 replaced PowerShell scripts and 3 migrated scenario files.
- Updating all 13 caller files listed in `## Critical files` (including
  `Tools/WorktreeCli/WorkflowStepsCore.cpp` and
  `Tools/WorktreeCli/WorkflowStepsTests.cpp`) to invoke `WorktreeCli.exe`
  directly.

## Out of scope

- Porting `Invoke-AgentToolsPromotion.ps1`, `Invoke-Sweep.ps1`,
  `AgentToolsPromotion.ps1`, or `SweepRound.ps1` (stage 5).
- Removing `.agents/scripts/ReviewRoundScenarios/ScenarioCommon.ps1` or the
  legacy PowerShell scenario runner in `Invoke-StaticChecks.ps1` (stage 5).
- Changing scheduler claim storage format or landing-lock lease rules.

## Risk triggers and invariants

- Tier 3 (`Tools/WorktreeCli` plus session fork-point repair, Plan claims, and
  landing preparation / Coretide landing).
- All dirty-worktree safety checks, overlap carry checks, and Coretide landing
  guards match the replaced PowerShell scripts' contracts.
- Every assertion from `SessionSync.ps1`, `ClaimRefreshCarry.ps1`, and
  `ApprovalPreparationBaseline.ps1` is preserved in
  `SessionSyncAndClaimTests.cpp` with reused per-worker fixtures cleaned up on
  exit.
- Zero live references to the 4 deleted scripts remain under `.agents/` or
  `Tools/WorktreeCli/`.

## Acceptance criteria

- `WorktreeCli` builds cleanly in `Release|x64` via `/compile`.
- `Temp\AgentToolsCandidate\WorktreeCli.exe self-test` exits `0` with all
  migrated `SessionSync`, `ClaimRefreshCarry`, and
  `ApprovalPreparationBaseline` cases passing.
- The 7 deleted `.ps1` files are absent and `git grep` reports zero live
  callers under `.agents/` or `Tools/WorktreeCli/`.
- `Invoke-StaticChecks.ps1` passes all triggered checks, including
  `WorktreeCli self-test`, the remaining PowerShell scenarios
  (`AgentToolsPromotion.ps1` and `SweepRound.ps1`), and `session-context`.
