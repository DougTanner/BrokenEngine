<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-02T00:07:31.159Z","dependsOn":["Documents/Plans/ChangeWorkflow/FixStep8HarnessRowBaselineRedCheck.md","Documents/Plans/Tools/WorktreeCliSessionInventory.md"]} -->
# WorktreeCli Change Workflow Steps and Review Round Migration

## Context

Stage 2 (`Documents/Plans/Tools/WorktreeCliSessionInventory.md`) ported the
session change inventory, comment-only classifier, and review-round chain
primitives into `Tools/WorktreeCli/` and deleted
`Get-SessionChangeInventory.ps1`. However, `Get-ChangeWorkflowSteps.ps1`,
`SessionChangeInventory.psm1`, `ReviewRounds.psm1`, and the seven core
review-round scenario files still execute in PowerShell.

This Plan is stage 3 of the 5-Plan migration series. It ports
`Get-ChangeWorkflowSteps.ps1` into `WorktreeCli workflow-steps`, migrates all
seven review-row, round-sequence, and landing-check scenario files into
`WorktreeCli self-test`, updates all remaining PowerShell callers of
`SessionChangeInventory.psm1` and `ReviewRounds.psm1` to `WorktreeCli`, and
deletes the replaced PowerShell scripts, modules, and scenarios.

## Design

### Workflow-steps C++ port

- `Tools/WorktreeCli/WorkflowStepsCore.h` and `WorkflowStepsCore.cpp`:
  - Pure in-memory dispatch-table planner covering Change Workflow Steps 4-8
    (review rows, retests, removals, sync rows, triggered cleanup rows, static
    check and build rows, diagnosis escalation rows, and landing-readiness
    rows) from the folded inventory and round state produced by
    `WorkflowInventoryCore`.
  - Pure formatting of the exact dispatch lines, `-StartRound` output, and
    `-CloseRound` output expected by main-session workflow callers.
- `Tools/WorktreeCli/WorkflowStepsCommand.h` and `WorkflowStepsCommand.cpp`:
  - CLI command `WorktreeCli workflow-steps` supporting:
    - Row generation: `--repo-root`, `--baseline`, `--tier <1|2|3>`,
      `[--landing]`, `[--harness-checks]`.
    - Round start: `--repo-root`, `--baseline`, `--tier <1|2|3>`,
      `--start-round`, `[--landing]`, `[--harness-checks]`.
    - Round close: `--repo-root`, `--close-round`, `--head <sha>`,
      `--results <spec>`.
  - Uses `WorkflowInventoryGit` and `WorkflowRounds` directly in-process (zero
    PowerShell overhead, batched Git queries, `bLowPriorityJob = true`).
  - Exposes three `WorktreeCli workflow` subcommands backed by
    `WorkflowRounds` so remaining PowerShell callers cut over cleanly before
    `ReviewRounds.psm1` is deleted:
    - `WorktreeCli workflow round-state` (`--repo-root <dir>` with
      `--chain-only` or `--baseline <sha>`), emitting JSON matching
      `Get-ReviewRoundState` (used by `Repair-SessionForkPoint.ps1` and
      `Invoke-Sweep.ps1`).
    - `WorktreeCli workflow round-coverage` (`--repo-root <dir>`,
      `--engine-base <sha>`, `--engine-candidate <sha>`, optional
      `--coretide-base <sha>` / `--coretide-candidate <sha>`, and optional
      `--save-plan-paths <paths>`), emitting JSON matching
      `Test-ReviewRoundCoverage` (used by `Invoke-FinalizeLanding.ps1` and
      `Invoke-FinalizeCoretide.ps1`).
    - `WorktreeCli workflow record-sweep-round` (`--repo-root <dir>`,
      `--baseline <sha>`, and optional `--expected-tip <sha>`), creating the
      optional Coretide snapshot, engine tree, `sweep` snapshot commit, and
      `done` close commit with CAS updates to `refs/worktree/review-rounds`
      (used by `Invoke-Sweep.ps1 -ReviewRound` and `SweepRound.ps1`).
- Wire `workflow-steps` and `workflow` (`round-state`, `round-coverage`,
  `record-sweep-round`) into `Tools/WorktreeCli/WorktreeCli.cpp` and document
  them in `Tools/WorktreeCli/AGENTS.md`.

### Scenario migration into `WorktreeCli self-test`

Add `Tools/WorktreeCli/WorkflowStepsTests.cpp` and register its cases in
`SelfTestRunner.cpp`, porting every assertion from:

- `.agents/scripts/ReviewRoundScenarios/ReviewRows.ps1`
- `.agents/scripts/ReviewRoundScenarios/ReviewRowsRetests.ps1`
- `.agents/scripts/ReviewRoundScenarios/ReviewRowsRemovals.ps1`
- `.agents/scripts/ReviewRoundScenarios/RoundSequence.ps1`
- `.agents/scripts/ReviewRoundScenarios/RoundSequenceChecks.ps1`
- `.agents/scripts/ReviewRoundScenarios/RoundSequenceLanding.ps1`
- `.agents/scripts/ReviewRoundScenarios/LandingCheck.ps1`

Split each scenario so pure routing/row-selection assertions run as `Pure`
in-memory cases (0 disk, 0 `git.exe`), and end-to-end ref/snapshot/landing
assertions run as `GitIntegration` cases on the reused per-worker
`GitTestFixture`.

### Script deletions and direct caller cutover

Delete the 10 replaced PowerShell files:

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/scripts/ReviewRounds.psm1`
- The 7 migrated scenario files listed above.

Update every live caller directly to `WorktreeCli.exe` (preferring candidate
binary when invoked from static checks or tests, canonical `WorktreeCli.exe`
otherwise, matching the existing repository invocation pattern):

- `.agents/references/change-workflow.md`
- `.agents/references/session-fork-point-repair.md`
- `.agents/scripts/Invoke-StaticChecks.ps1` (switch its inventory query from
  `SessionChangeInventory.psm1` to `WorktreeCli.exe inventory`, and remove the
  deleted scripts from `Test-ReviewRoundScenarioTriggerPath`)
- `.agents/scripts/Find-SessionCandidates.ps1`
- `.agents/scripts/Test-InvokeStaticChecks.ps1`
- `.agents/scripts/Repair-SessionForkPoint.ps1`
- `.agents/scripts/ReviewRoundScenarios/ScenarioCommon.ps1`
- `.agents/scripts/ReviewRoundScenarios/SweepRound.ps1`
- `.agents/skills/coherence-review/SKILL.md`
- `.agents/skills/comment-review/scripts/Find-CommentBlocks.ps1`
- `.agents/skills/finalize-changes/references/landing-acceptance-table.md`
- `.agents/skills/finalize-changes/references/scripts.md`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeCoretide.ps1`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`
- `.agents/skills/glsl-review/SKILL.md`
- `.agents/skills/progressive-disclosure-review/SKILL.md`
- `.agents/skills/repo-code-review/SKILL.md`
- `.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1`
- `.agents/skills/sweep/scripts/Invoke-Sweep.ps1`

## Critical files

- `Tools/WorktreeCli/WorktreeCli.cpp`
- `Tools/WorktreeCli/WorkflowStepsCore.h` (new)
- `Tools/WorktreeCli/WorkflowStepsCore.cpp` (new)
- `Tools/WorktreeCli/WorkflowStepsCommand.h` (new)
- `Tools/WorktreeCli/WorkflowStepsCommand.cpp` (new)
- `Tools/WorktreeCli/WorkflowStepsTests.cpp` (new)
- `Tools/WorktreeCli/SelfTestRunner.cpp`
- `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj`
- `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj.filters`
- `Tools/WorktreeCli/AGENTS.md`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1` (delete)
- `.agents/scripts/SessionChangeInventory.psm1` (delete)
- `.agents/scripts/ReviewRounds.psm1` (delete)
- `.agents/scripts/ReviewRoundScenarios/ReviewRows.ps1` (delete)
- `.agents/scripts/ReviewRoundScenarios/ReviewRowsRetests.ps1` (delete)
- `.agents/scripts/ReviewRoundScenarios/ReviewRowsRemovals.ps1` (delete)
- `.agents/scripts/ReviewRoundScenarios/RoundSequence.ps1` (delete)
- `.agents/scripts/ReviewRoundScenarios/RoundSequenceChecks.ps1` (delete)
- `.agents/scripts/ReviewRoundScenarios/RoundSequenceLanding.ps1` (delete)
- `.agents/scripts/ReviewRoundScenarios/LandingCheck.ps1` (delete)
- `.agents/references/change-workflow.md`
- `.agents/references/session-fork-point-repair.md`
- `.agents/scripts/Invoke-StaticChecks.ps1`
- `.agents/scripts/Find-SessionCandidates.ps1`
- `.agents/scripts/Test-InvokeStaticChecks.ps1`
- `.agents/scripts/Repair-SessionForkPoint.ps1`
- `.agents/scripts/ReviewRoundScenarios/ScenarioCommon.ps1`
- `.agents/scripts/ReviewRoundScenarios/SweepRound.ps1`
- `.agents/skills/coherence-review/SKILL.md`
- `.agents/skills/comment-review/scripts/Find-CommentBlocks.ps1`
- `.agents/skills/finalize-changes/references/landing-acceptance-table.md`
- `.agents/skills/finalize-changes/references/scripts.md`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeCoretide.ps1`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`
- `.agents/skills/glsl-review/SKILL.md`
- `.agents/skills/progressive-disclosure-review/SKILL.md`
- `.agents/skills/repo-code-review/SKILL.md`
- `.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1`
- `.agents/skills/sweep/scripts/Invoke-Sweep.ps1`

## In scope

- Implementing `WorkflowStepsCore.{h,cpp}`, `WorkflowStepsCommand.{h,cpp}`, and
  `WorkflowStepsTests.cpp` in `Tools/WorktreeCli/`, registering them in
  `WorktreeCli.vcxproj` and `.filters`, wiring `workflow-steps` and `workflow`
  (`round-state`, `round-coverage`, `record-sweep-round`) in
  `WorktreeCli.cpp`, and updating `Tools/WorktreeCli/AGENTS.md`.
- Deleting `Get-ChangeWorkflowSteps.ps1`, `SessionChangeInventory.psm1`,
  `ReviewRounds.psm1`, and the 7 migrated scenario files.
- Updating all 19 caller files listed in `## Critical files` to invoke
  `WorktreeCli.exe` directly with no PowerShell compatibility shims.

## Out of scope

- Porting `Repair-SessionForkPoint.ps1`, `Invoke-NextPlanClaim.ps1`,
  `Invoke-FinalizeApprovalPreparation.ps1`, or `Invoke-FinalizeCoretide.ps1`
  (stage 4).
- Porting `Invoke-AgentToolsPromotion.ps1` or `Invoke-Sweep.ps1`, or removing
  the remaining 5 scenario files and `ScenarioCommon.ps1` (stages 4 and 5).
- Changing Change Workflow policy or review-round semantics.

## Risk triggers and invariants

- Tier 3 (`Tools/WorktreeCli` plus core Change Workflow round-gating and
  landing-coverage contracts).
- Every assertion from all 7 deleted PowerShell scenario files is preserved in
  `WorkflowStepsTests.cpp` with no coverage loss.
- Zero references to `Get-ChangeWorkflowSteps.ps1`,
  `SessionChangeInventory.psm1`, or `ReviewRounds.psm1` remain in live
  `.agents/` scripts, skills, or references.
- `Invoke-StaticChecks.ps1` continues to pass `session-context` after editing
  `change-workflow.md`, and continues to pass `review-round-scenarios`.

## Acceptance criteria

- `WorktreeCli` builds cleanly in `Release|x64` via `/compile`.
- `Temp\AgentToolsCandidate\WorktreeCli.exe self-test` exits `0` with all
  migrated `ReviewRows*`, `RoundSequence*`, and `LandingCheck` cases passing.
- The 10 deleted `.ps1`/`.psm1` files are absent and `git grep` reports zero
  live callers under `.agents/`.
- `Invoke-StaticChecks.ps1` passes all triggered checks, including
  `WorktreeCli self-test`, the remaining PowerShell scenarios, and
  `session-context`.
