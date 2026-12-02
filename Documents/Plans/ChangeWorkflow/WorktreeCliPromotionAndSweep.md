<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-02T00:08:02.979Z","dependsOn":["Documents/Plans/ChangeWorkflow/WorktreeCliSessionSyncAndClaims.md"]} -->
# WorktreeCli AgentTools Promotion, Sweep, and Legacy Runner Removal

## Context

Stage 4 (`Documents/Plans/ChangeWorkflow/WorktreeCliSessionSyncAndClaims.md`)
left only two workflow scripts (`Invoke-AgentToolsPromotion.ps1` and
`Invoke-Sweep.ps1`) and two PowerShell scenario files
(`AgentToolsPromotion.ps1` and `SweepRound.ps1`) plus `ScenarioCommon.ps1` in
the legacy PowerShell test runner.

This Plan is stage 5 (final) of the 5-Plan migration series. It ports
`Invoke-AgentToolsPromotion.ps1` and `Invoke-Sweep.ps1` into
`Tools/WorktreeCli/`, migrates their scenarios into `WorktreeCli self-test`,
removes the entire `.agents/scripts/ReviewRoundScenarios/` directory and the
legacy PowerShell scenario runner from `Invoke-StaticChecks.ps1`, and records
the final after-migration performance, disk, and memory comparison against
stage 1's baseline.

## Design

### New WorktreeCli subcommands

- `Tools/WorktreeCli/AgentToolsPromotionCommand.h` and
  `AgentToolsPromotionCommand.cpp` (replaces `Invoke-AgentToolsPromotion.ps1`):
  - Subcommand `WorktreeCli promote-agent-tools` accepting `--primary-root`,
    `--worktree-cli-candidate`, `--agent-harness-candidate`,
    `--landed-commit`, `[--cooperating-session-owner]`, and
    `[--wait-seconds]`.
  - Preserves the cross-session exclusion/bootstrap lock protocol, staged
    candidate verification, atomic primary output replacement, and JSON output
    and exit codes.
- `Tools/WorktreeCli/SweepCommand.h` and `SweepCommand.cpp` (replaces
  `Invoke-Sweep.ps1`):
  - Subcommand `WorktreeCli sweep` accepting `[--spec]`, `[--model]`,
    `[--batch]`, `[--unit]`, `[--list]`, `[--list-models]`, `[--close]`,
    `[--review-round]`, and `[--throttle]`.
  - Uses in-process `WorkflowInventoryGit` and `WorkflowRounds` for
    `--review-round` and preserves all existing sweep batch, unit, listing, and
    close contracts.
- Wire `promote-agent-tools` and `sweep` into
  `Tools/WorktreeCli/WorktreeCli.cpp` and document them in
  `Tools/WorktreeCli/AGENTS.md`.

### Final scenario migration and legacy runner removal

- Add `Tools/WorktreeCli/PromotionAndSweepTests.cpp` and register its cases in
  `SelfTestRunner.cpp`, porting every assertion from
  `AgentToolsPromotion.ps1` and `SweepRound.ps1` (pure logic in-memory with 0
  disk / 0 `git.exe`; Git/promotion integration on the reused per-worker
  `GitTestFixture`).
- Delete:
  - `.agents/skills/finalize-changes/scripts/Invoke-AgentToolsPromotion.ps1`
  - `.agents/skills/sweep/scripts/Invoke-Sweep.ps1`
  - `.agents/scripts/ReviewRoundScenarios/AgentToolsPromotion.ps1`
  - `.agents/scripts/ReviewRoundScenarios/SweepRound.ps1`
  - `.agents/scripts/ReviewRoundScenarios/ScenarioCommon.ps1` (removing the
    now-empty `.agents/scripts/ReviewRoundScenarios/` directory).
- Update `.agents/scripts/Invoke-StaticChecks.ps1`:
  - Remove the legacy PowerShell `ReviewRoundScenarios/` process-spawning loop,
    `$script:ScenarioCommonScript`, and the old PowerShell script list from
    `Test-ReviewRoundScenarioTriggerPath`.
  - Keep `WorktreeCli self-test` (preferring
    `Temp\AgentToolsCandidate\WorktreeCli.exe`, falling back to canonical
    `Tools\WorktreeCli\Platforms\VisualStudio2026\Output\WorktreeCli.exe`) as
    the single implementation of the `review-round-scenarios` check row,
    triggered by changes under `Tools/WorktreeCli/` or `Tools/ToolCommon/`
    (and `Invoke-StaticChecks.ps1` itself).
- Update `.agents/scripts/Test-InvokeStaticChecks.ps1` to validate
  `Invoke-StaticChecks.ps1`'s `WorktreeCli self-test` integration (including
  blocked/failure reporting) instead of the deleted `ReviewRoundScenarios/`
  scripts.
- Update all remaining live callers directly to `WorktreeCli.exe`:
  - `.agents/skills/finalize-changes/SKILL.md`
  - `.agents/skills/finalize-changes/references/agenttools.md`
  - `.agents/skills/finalize-changes/references/scripts.md`
  - `.agents/skills/sweep/SKILL.md`

### After-migration benchmark comparison

Measure the completed `WorktreeCli self-test` suite (wall-clock duration, peak
scratch disk usage under `Temp/`, peak process working-set / commit memory,
worker count, and pure vs Git case counts) and append `## After Migration` plus
a side-by-side comparison table to
`Documents/Investigations/ChangeWorkflow/WorktreeCliMigrationBaseline.md`.

## Critical files

- `Tools/WorktreeCli/WorktreeCli.cpp`
- `Tools/WorktreeCli/AgentToolsPromotionCommand.h` (new)
- `Tools/WorktreeCli/AgentToolsPromotionCommand.cpp` (new)
- `Tools/WorktreeCli/SweepCommand.h` (new)
- `Tools/WorktreeCli/SweepCommand.cpp` (new)
- `Tools/WorktreeCli/PromotionAndSweepTests.cpp` (new)
- `Tools/WorktreeCli/SelfTestRunner.cpp`
- `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj`
- `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj.filters`
- `Tools/WorktreeCli/AGENTS.md`
- `.agents/skills/finalize-changes/scripts/Invoke-AgentToolsPromotion.ps1` (delete)
- `.agents/skills/sweep/scripts/Invoke-Sweep.ps1` (delete)
- `.agents/scripts/ReviewRoundScenarios/AgentToolsPromotion.ps1` (delete)
- `.agents/scripts/ReviewRoundScenarios/SweepRound.ps1` (delete)
- `.agents/scripts/ReviewRoundScenarios/ScenarioCommon.ps1` (delete)
- `.agents/scripts/Invoke-StaticChecks.ps1`
- `.agents/scripts/Test-InvokeStaticChecks.ps1`
- `.agents/skills/finalize-changes/SKILL.md`
- `.agents/skills/finalize-changes/references/agenttools.md`
- `.agents/skills/finalize-changes/references/scripts.md`
- `.agents/skills/sweep/SKILL.md`
- `Documents/Investigations/ChangeWorkflow/WorktreeCliMigrationBaseline.md`

## In scope

- Implementing `AgentToolsPromotionCommand.{h,cpp}`, `SweepCommand.{h,cpp}`,
  and `PromotionAndSweepTests.cpp` in `Tools/WorktreeCli/`, registering them in
  `WorktreeCli.vcxproj` and `.filters`, wiring `promote-agent-tools` and
  `sweep` in `WorktreeCli.cpp`, and updating `Tools/WorktreeCli/AGENTS.md`.
- Deleting `Invoke-AgentToolsPromotion.ps1`, `Invoke-Sweep.ps1`, and the entire
  `.agents/scripts/ReviewRoundScenarios/` directory.
- Removing the legacy PowerShell scenario runner from
  `.agents/scripts/Invoke-StaticChecks.ps1`, updating
  `.agents/scripts/Test-InvokeStaticChecks.ps1`, and updating all 4 skill/doc
  callers listed in `## Critical files` to invoke `WorktreeCli.exe`.
- Recording the final after-migration wall-time, peak disk, and peak memory
  comparison in
  `Documents/Investigations/ChangeWorkflow/WorktreeCliMigrationBaseline.md`.

## Out of scope

- Migrating unrelated PowerShell scripts outside the 10 workflow scripts
  covered by stages 1 through 5 (such as `Invoke-StaticChecks.ps1` itself,
  `New-PlanFile.ps1`, or `Start-AgentWorktreeSession.ps1`).
- Changing AgentTools promotion locking semantics or `/sweep` workflow policy.

## Risk triggers and invariants

- Tier 3 (`Tools/WorktreeCli` plus AgentTools primary-binary promotion, which
  coordinates across all live worktree sessions).
- `WorktreeCli promote-agent-tools` preserves the exact session-exclusion and
  bootstrap-lock safety protocol so concurrent sessions never observe a
  half-replaced binary.
- `.agents/scripts/ReviewRoundScenarios/` is completely removed and
  `WorktreeCli self-test` is the sole workflow test suite.
- Every assertion from `AgentToolsPromotion.ps1` and `SweepRound.ps1` is
  preserved in `PromotionAndSweepTests.cpp`.

## Acceptance criteria

- `WorktreeCli` builds cleanly in `Release|x64` via `/compile`.
- `Temp\AgentToolsCandidate\WorktreeCli.exe self-test` exits `0` with the
  complete migrated workflow test suite passing and zero leftover scratch
  directories.
- `Invoke-AgentToolsPromotion.ps1`, `Invoke-Sweep.ps1`, and
  `.agents/scripts/ReviewRoundScenarios/` are deleted, and `git grep` finds
  zero live callers under `.agents/`.
- `Invoke-StaticChecks.ps1` runs `WorktreeCli self-test` as its sole
  `review-round-scenarios` implementation and passes;
  `Test-InvokeStaticChecks.ps1` passes.
- `Documents/Investigations/ChangeWorkflow/WorktreeCliMigrationBaseline.md`
  contains the completed before-vs-after wall-time, peak disk, and peak memory
  comparison.
