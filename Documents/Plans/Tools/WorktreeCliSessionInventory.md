<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-02T00:07:21.918Z","dependsOn":["Documents/Plans/Tools/WorktreeCliWorkflowTestFoundation.md"]} -->
# WorktreeCli Session Change Inventory and Review Rounds

## Context

Stage 1 (`Documents/Plans/Tools/WorktreeCliWorkflowTestFoundation.md`) added
`WorktreeCli self-test`, low-priority process/thread primitives, and a reused
per-worker Git test fixture. The heaviest per-invocation overhead in the Change
Workflow today comes from `SessionChangeInventory.psm1`,
`Get-SessionChangeInventory.ps1`, and `ReviewRounds.psm1`, which spawn many
`git.exe` calls per file and tokenize C++ and GLSL files in PowerShell.

This Plan is stage 2 of the 5-Plan migration series. It ports the session
change inventory, comment-only classifier, review-round chain reader/writer,
and landing-coverage core into `Tools/WorktreeCli/`, adds pure in-memory and
per-worker Git self-tests, and cuts over `Get-SessionChangeInventory.ps1`
callers directly to `WorktreeCli`.

## Design

### Pure in-memory core vs thin Git adapter

Split the port into two layers so pure logic tests execute with zero disk I/O
and zero `git.exe` spawns:

- `Tools/WorktreeCli/WorkflowInventoryCore.h` and `WorkflowInventoryCore.cpp`:
  - Path normalization, `Projects/Coretide/` prefix handling, and path
    classification matching `SessionChangeInventory.psm1`
    (`dual-language-header`, `glsl`, `cpp`, `skill`, `plan`, `script`,
    `vcxproj`, `doc`, `binary`, `other`).
  - Routing triggers (including the separate path-based `instruction-doc` and
    `skill-package` triggers), review-exemption rules, coherence-review
    selection, skill-package manifest resolution, and guard-side
    (`BT_CLIENT`/`BT_SERVER`) detection.
  - Native C++ and GLSL comment-only change tokenizer (matching the behavior of
    `Test-InventoryCommentOnlyChange` without regex backtracking).
  - Review-round commit-message parser and formatter
    (`Format-ReviewRoundSnapshotMessage`, `Format-ReviewRoundCloseMessage`,
    `ConvertFrom-ReviewRoundMessage`) and round-chain key folding
    (`Get-ReviewRoundKeyFold`, `Get-ReviewRoundPlan`, landing-state coverage
    evaluation).
- `Tools/WorktreeCli/WorkflowInventoryGit.h` and `WorkflowInventoryGit.cpp`:
  - Thin Git adapter invoking `RunGitWithOptions` with `GIT_OPTIONAL_LOCKS=0`
    and `bLowPriorityJob = true`.
  - Batches `git diff --raw`, `--numstat`, and blob reads
    (`git cat-file --batch`) instead of spawning one `git.exe` per path; caches
    side text in memory per invocation and skips unused blob SHA-256 hashes
    when not required by the requested mode.
  - Computes SHA-256 digests directly in C++ via `Common/Sha256Hasher.h`.
  - Handles engine and optional session `Projects/Coretide/` clone inventory,
    untracked file enumeration, region tables (`--regions`), C++ manifest
    emission (`--emit-manifest`), `--since-last-round`, and `--landing`
    coverage checks.
- `Tools/WorktreeCli/WorkflowRounds.h` and `WorkflowRounds.cpp`:
  - Ports `ReviewRounds.psm1` Git ref/tree/commit operations
    (`New-ReviewRoundTree`, `New-ReviewRoundCommit`, `Update-ReviewRoundRef`,
    `New-ReviewRoundCoretideSnapshot`, ref CAS update) plus C++ entry points
    for round-state (`--chain-only` and `--baseline`), landing round-coverage,
    and closed sweep-round recording (`sweep` snapshot + `done` close commit +
    CAS ref update) for reuse by stage 3's `workflow-steps` and `workflow`
    (`round-state`, `round-coverage`, `record-sweep-round`) CLI subcommands
    and stage 2's Git adapter tests.

### CLI surface and cutover boundary

- Add `WorktreeCli inventory` subcommand to `Tools/WorktreeCli/WorktreeCli.cpp`
  accepting `--repo-root`, `--baseline`, `--head`, `--include-untracked`,
  `--untracked-path <path>` (repeatable), `--path-prefix` (repeatable),
  `--coherence-only`, `--regions`, `--since-last-round`, `--landing`,
  `--emit-manifest`, `--output`, `--save-plan-paths`, and
  `--landed-coretide-commit`.
- Preserve the `broken-engine-session-change-inventory/v3` JSON output schema
  (and `broken-engine-cpp-manifest/v1` when `--emit-manifest` is passed) and
  exit codes (`kiExitOk`, `kiExitStateConflict`, `kiExitFailure`).
- Delete `.agents/scripts/Get-SessionChangeInventory.ps1` and update all direct
  callers to invoke `WorktreeCli.exe inventory`.
- Keep `.agents/scripts/SessionChangeInventory.psm1` and
  `.agents/scripts/ReviewRounds.psm1` in place only until stage 3 deletes the
  remaining PowerShell callers (`Get-ChangeWorkflowSteps.ps1`,
  `Invoke-StaticChecks.ps1`, `Find-SessionCandidates.ps1`,
  `Find-CommentBlocks.ps1`, `Invoke-FinalizeLanding.ps1`,
  `Invoke-FinalizeCoretide.ps1`, and `Invoke-Sweep.ps1`). Do not add wrapper
  shims between PowerShell and `WorktreeCli` for deleted scripts.

### Self-test migration

Add `Tools/WorktreeCli/WorkflowInventoryTests.cpp` and register its cases in
`SelfTestRunner.cpp`:

- Pure in-memory unit tests (0 bytes disk, 0 `git.exe` calls) covering path
  classification, routing triggers, comment-only tokenization, review-round
  message parsing/formatting, round-chain folding, and landing-coverage
  decisions extracted from `ReviewRows*`, `RoundSequence*`, and `LandingCheck`.
- Git-adapter integration tests using the reused per-worker `GitTestFixture`
  covering batched diff/cat-file inventory, SHA-256 identity, Coretide prefix
  folding, untracked files (`--include-untracked` and repeatable
  `--untracked-path`), `--coherence-only` filtering, region tables, manifest
  emission, round-state (`--chain-only` and `--baseline`), round-coverage, and
  review-round / sweep-round ref/tree/commit creation and CAS updates.

## Critical files

- `Tools/WorktreeCli/WorktreeCli.cpp`
- `Tools/WorktreeCli/WorkflowInventoryCore.h` (new)
- `Tools/WorktreeCli/WorkflowInventoryCore.cpp` (new)
- `Tools/WorktreeCli/WorkflowInventoryGit.h` (new)
- `Tools/WorktreeCli/WorkflowInventoryGit.cpp` (new)
- `Tools/WorktreeCli/WorkflowRounds.h` (new)
- `Tools/WorktreeCli/WorkflowRounds.cpp` (new)
- `Tools/WorktreeCli/WorkflowInventoryTests.cpp` (new)
- `Tools/WorktreeCli/SelfTestRunner.cpp`
- `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj`
- `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj.filters`
- `Tools/WorktreeCli/AGENTS.md`
- `.agents/scripts/Get-SessionChangeInventory.ps1` (delete)
- `.agents/scripts/Invoke-StaticChecks.ps1`
- `.agents/references/subagent-reporting.md`
- `.agents/skills/adversarial-review/SKILL.md`
- `.agents/skills/code-style-review/references/worker.md`
- `.agents/skills/finalize-changes/references/landing-acceptance-table.md`
- `.agents/skills/over-engineering-review/references/worker.md`
- `.agents/skills/session-audit/references/worker.md`
- `.agents/skills/update-affected-code/references/worker.md`
- `.agents/scripts/ReviewRoundScenarios/ScenarioCommon.ps1`
- `.agents/scripts/ReviewRoundScenarios/SweepRound.ps1`

## In scope

- Implementing `WorkflowInventoryCore.{h,cpp}`, `WorkflowInventoryGit.{h,cpp}`,
  `WorkflowRounds.{h,cpp}`, and `WorkflowInventoryTests.cpp` in
  `Tools/WorktreeCli/`, using `Common/Sha256Hasher.h`.
- Adding the `inventory` subcommand to `WorktreeCli.cpp`, registering new files
  in `WorktreeCli.vcxproj` and `.filters`, and documenting `inventory` in
  `Tools/WorktreeCli/AGENTS.md`.
- Deleting `.agents/scripts/Get-SessionChangeInventory.ps1`, removing it from
  `Invoke-StaticChecks.ps1`'s `Test-ReviewRoundScenarioTriggerPath`, and
  updating every caller of `Get-SessionChangeInventory.ps1` listed in
  `## Critical files` to invoke `WorktreeCli.exe inventory`.

## Out of scope

- Deleting `SessionChangeInventory.psm1`, `ReviewRounds.psm1`, or
  `Get-ChangeWorkflowSteps.ps1` (handled in stage 3 once all their PowerShell
  callers move).
- Porting `Get-ChangeWorkflowSteps.ps1` or deleting the PowerShell scenario
  files under `.agents/scripts/ReviewRoundScenarios/` (stage 3).
- Modifying `Common/Sha256Hasher.h`.

## Risk triggers and invariants

- Tier 3 (`Tools/WorktreeCli` is a shared coordination tool; inventory
  classification and landing coverage gate review rounds and landing).
- `WorktreeCli inventory` output matches the
  `broken-engine-session-change-inventory/v3` and
  `broken-engine-cpp-manifest/v1` contracts required by all callers.
- Pure inventory/round unit tests perform zero disk writes and spawn zero
  `git.exe` processes.
- No references to the deleted `Get-SessionChangeInventory.ps1` remain in live
  scripts, skills, or references.

## Acceptance criteria

- `WorktreeCli` builds cleanly in `Release|x64` via `/compile`.
- `Temp\AgentToolsCandidate\WorktreeCli.exe self-test` exits `0` with all pure
  inventory/round tests and Git-adapter tests passing.
- `Get-SessionChangeInventory.ps1` is deleted, and `git grep` finds zero live
  callers under `.agents/`.
- `Invoke-StaticChecks.ps1` passes both `WorktreeCli self-test` and the
  remaining PowerShell `ReviewRoundScenarios` suite.
