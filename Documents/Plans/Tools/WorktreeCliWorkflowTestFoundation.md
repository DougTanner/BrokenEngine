<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-02T00:07:12.529Z","dependsOn":[]} -->
# WorktreeCli Workflow Test Foundation

## Context

The Change Workflow scripts and `ReviewRoundScenarios` test suite currently run
in PowerShell 7 and spawn many per-case `git.exe` processes and scratch
repositories on disk. Migrating those scripts and scenarios into compiled C++
inside `Tools/WorktreeCli/` requires a shared test-runner and OS-priority
foundation first, plus a recorded pre-migration measurement baseline so the
final migration stage can verify wall-time, disk, and memory improvements.

This Plan is stage 1 of a 5-Plan series. It establishes the physical-core
thread-pool runner (`WorktreeCli self-test`), low OS CPU/I/O/memory priority
primitives in `Tools/ToolCommon/`, a reused per-worker scratch-repository
fixture in `Tools/WorktreeCli/`, and dual-runner wiring in
`.agents/scripts/Invoke-StaticChecks.ps1` so later stages can migrate scripts
and scenarios incrementally without breaking checks.

## Design

### Priority and architecture order

1. Compiled C++ inside `Tools/WorktreeCli/` with `WorktreeCli self-test` as a
   built-in subcommand (no separate `.vcxproj` target).
2. Low disk usage: pure unit tests use zero disk bytes and zero `git.exe`
   processes; real-Git integration tests reuse one tiny scratch repository per
   worker thread, reset between cases, and delete it on exit.
3. Parallel execution up to physical core count via
   `GetLogicalProcessorInformationEx(RelationProcessorCore)` with a per-case
   work queue running at low OS CPU and I/O priority:
   `BELOW_NORMAL_PRIORITY_CLASS` on the runner process,
   `JOB_OBJECT_LIMIT_PRIORITY_CLASS` on `ToolCommon`'s Job Object so child
   `git.exe` processes inherit `BELOW_NORMAL_PRIORITY_CLASS`, and
   `THREAD_MODE_BACKGROUND_BEGIN` on worker threads (paired with
   `THREAD_MODE_BACKGROUND_END` before thread exit).
4. Low memory footprint: single native C++ process, reused per-worker buffers,
   and `MEMORY_PRIORITY_LOW` via `SetProcessInformation`
   (`ProcessMemoryPriority`).

### Before-migration baseline capture

Before implementing or migrating any cases, measure the current PowerShell
`ReviewRoundScenarios` suite once under `Invoke-StaticChecks.ps1` (or an
equivalent non-mutating wrapper measuring the unmodified suite) and record:

- Wall-clock duration in seconds.
- Peak scratch directory disk usage in bytes under `Temp/`.
- Peak aggregate working-set / commit memory across the suite processes.
- Machine physical-core count and PowerShell case count.

Record these numbers in
`Documents/Investigations/ChangeWorkflow/WorktreeCliMigrationBaseline.md` under
`## Before Migration` so stage 5 can append `## After Migration` and compare.

### ToolCommon helpers

Extend `Tools/ToolCommon/ToolCliCommon.h` and `ToolCliCommon.cpp`:

- `GetPhysicalCoreCount()` using
  `GetLogicalProcessorInformationEx(RelationProcessorCore)` (falling back to
  `1` only if the Win32 query fails).
- `ApplyLowResourcePriorityToCurrentProcess()` setting
  `BELOW_NORMAL_PRIORITY_CLASS` and `MEMORY_PRIORITY_LOW`.
- `ScopedBackgroundThreadPriority` RAII guard calling
  `SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN)` on
  entry and `THREAD_MODE_BACKGROUND_END` on exit.
- Extend `RunProcessOptions` with `bool bLowPriorityJob = false` (and optional
  `std::optional<std::filesystem::path> workingDirectory` plus environment
  overrides for `GIT_OPTIONAL_LOCKS=0` and Git test author/committer vars).
  When `bLowPriorityJob` is true, create/attach a Job Object carrying
  `JOB_OBJECT_LIMIT_PRIORITY_CLASS` with
  `BasicLimitInformation.PriorityClass = BELOW_NORMAL_PRIORITY_CLASS`
  (combined with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` when `bKillOnJobClose` is
  also set) so every spawned child `git.exe` inherits low CPU priority.
- Add `RunGitWithOptions(...)` accepting `RunProcessOptions` so `WorktreeCli`
  workflow and test code can pass working directory, environment, and
  `bLowPriorityJob` without duplicating process launch code.

### WorktreeCli `self-test` subcommand and per-worker fixture

- Add `Tools/WorktreeCli/SelfTestRunner.h` and `SelfTestRunner.cpp`:
  - Subcommand `WorktreeCli self-test` accepting `[--filter <substring>]`,
    `[--workers <n>]`, and `[--scratch-root <dir>]`.
  - Applies `ApplyLowResourcePriorityToCurrentProcess()`.
  - Default worker count is `GetPhysicalCoreCount()`, capped by the number of
    selected test cases and overridable with `--workers`.
  - Shared atomic index work queue pulling one test case at a time across
    worker threads wrapped in `ScopedBackgroundThreadPriority`.
  - Each case is tagged as either `Pure` (never creates a scratch directory or
    spawns `git.exe`) or `GitIntegration` (receives the worker's lazily created
    `GitTestFixture`).
  - Emits one compact JSON result on stdout (`broken-engine-self-test/v1`)
    carrying `status` (`pass` or `fail`), `caseCount`, `passCount`, `failCount`,
    `durationMs`, `workers`, and `failures` (`name`, `message`), exiting with
    `kiExitOk` on pass, `kiExitStateConflict` on test failure, and
    `kiExitFailure` on usage or OS error.
  - Seed with initial foundation self-tests verifying `GetPhysicalCoreCount()`,
    low-priority job inheritance, pure-test zero-scratch isolation, and
    `GitTestFixture` reset/cleanup.
- Add `Tools/WorktreeCli/GitTestFixture.h` and `GitTestFixture.cpp`:
  - Lazily initializes one tiny scratch Git repository per worker thread under
    `--scratch-root` (or a unique subdirectory under `%TEMP%` when omitted),
    using `ExtendedLengthPath` on Win32/filesystem paths.
  - `Reset()` cleans untracked files, resets `HEAD` to the initial empty/seed
    commit, and prunes temporary refs/worktrees in place so the next case on
    that worker reuses the same `.git` directory without re-running `git init`.
  - Destructor removes the worker's scratch directory on normal exit.
- Wire `self-test` into `Tools/WorktreeCli/WorktreeCli.cpp` (`PrintUsage` and
  `wmain`).

### Invoke-StaticChecks.ps1 dual-runner wiring

Update `.agents/scripts/Invoke-StaticChecks.ps1`:

- Extend `Test-ReviewRoundScenarioTriggerPath` so changes under
  `Tools/WorktreeCli/` or `Tools/ToolCommon/` also trigger the scenario check.
- Resolve the `WorktreeCli.exe` binary by preferring
  `Temp\AgentToolsCandidate\WorktreeCli.exe` under `-RepositoryRoot` when
  present, falling back to
  `Tools\WorktreeCli\Platforms\VisualStudio2026\Output\WorktreeCli.exe`.
- Inside `Invoke-ReviewRoundScenarioCheck`, run `WorktreeCli.exe self-test`
  (passing a subdirectory of the check's scratch root under `Temp/`), fold its
  `caseCount`, `passCount`, and `failures` into the `review-round-scenarios`
  row alongside the remaining PowerShell cases, and preserve the existing
  `$script:ReviewRoundScenarioDeadlineSeconds` deadline and cross-worktree
  mutex.

## Critical files

- `Tools/ToolCommon/ToolCliCommon.h`
- `Tools/ToolCommon/ToolCliCommon.cpp`
- `Tools/ToolCommon/AGENTS.md`
- `Tools/WorktreeCli/WorktreeCli.cpp`
- `Tools/WorktreeCli/SelfTestRunner.h` (new)
- `Tools/WorktreeCli/SelfTestRunner.cpp` (new)
- `Tools/WorktreeCli/GitTestFixture.h` (new)
- `Tools/WorktreeCli/GitTestFixture.cpp` (new)
- `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj`
- `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj.filters`
- `Tools/WorktreeCli/AGENTS.md`
- `.agents/scripts/Invoke-StaticChecks.ps1`
- `Documents/Investigations/ChangeWorkflow/WorktreeCliMigrationBaseline.md` (new)

## In scope

- Recording the pre-migration PowerShell `ReviewRoundScenarios` baseline
  metrics in
  `Documents/Investigations/ChangeWorkflow/WorktreeCliMigrationBaseline.md`.
- Adding physical-core detection, process/thread low-priority helpers, and
  `RunProcessOptions` low-priority Job Object + working-directory/environment
  support in `Tools/ToolCommon/ToolCliCommon.h` and `ToolCliCommon.cpp`, and
  documenting them in `Tools/ToolCommon/AGENTS.md`.
- Adding `SelfTestRunner.{h,cpp}` and `GitTestFixture.{h,cpp}`, wiring
  `WorktreeCli self-test` in `Tools/WorktreeCli/WorktreeCli.cpp`, registering
  the new files in `WorktreeCli.vcxproj` and `WorktreeCli.vcxproj.filters`, and
  documenting `self-test` in `Tools/WorktreeCli/AGENTS.md`.
- Updating `.agents/scripts/Invoke-StaticChecks.ps1` to trigger on
  `Tools/WorktreeCli/` and `Tools/ToolCommon/` changes and run
  `WorktreeCli self-test` (candidate-first, then canonical) alongside the
  existing PowerShell scenarios.

## Out of scope

- Porting any PowerShell workflow script or existing `ReviewRoundScenarios`
  test file (handled in stages 2 through 5).
- Deleting any `.ps1` or `.psm1` workflow script.
- Adding a separate `.vcxproj` test project.
- Changing `WorktreeCli` `lock`, `plan`, or `build` command behavior.

## Risk triggers and invariants

- Tier 3 (`Tools/WorktreeCli` and `Tools/ToolCommon` are build/bootstrap
  coordination tools shared across sessions; `ToolCommon` is compiled into both
  `WorktreeCli` and `AgentHarness`).
- `Tools/ToolCommon/` remains independent of `WorktreeCli` workflow dispatch
  and `AgentHarness` socket transport; both `WorktreeCli` and `AgentHarness`
  must compile cleanly in `Release|x64`.
- `WorktreeCli.vcxproj` and `WorktreeCli.vcxproj.filters` stay synchronized.
- Every raw Win32 or `std::filesystem` call on scratch/coordination paths uses
  `ExtendedLengthPath`.
- Pure self-test cases create no files on disk and spawn no child processes;
  `GitTestFixture` cleans up its scratch directory on exit.
- `Invoke-StaticChecks.ps1` preserves its existing exit codes, JSON schema,
  deadline enforcement, and cross-worktree mutex.

## Acceptance criteria

- `Documents/Investigations/ChangeWorkflow/WorktreeCliMigrationBaseline.md`
  records wall time, peak disk usage, peak memory usage, physical-core count,
  and case count for the unmodified PowerShell `ReviewRoundScenarios` suite.
- `WorktreeCli` and `AgentHarness` build cleanly in `Release|x64` through
  `/compile` with zero warnings or errors.
- Running `Temp\AgentToolsCandidate\WorktreeCli.exe self-test` exits `0` with
  valid `broken-engine-self-test/v1` JSON, passes all foundation tests, creates
  no leftover scratch directories, and runs pure cases with zero scratch-repo
  creation.
- Running `.agents/scripts/Invoke-StaticChecks.ps1` with a change under
  `Tools/WorktreeCli/` executes both `WorktreeCli self-test` (using the
  candidate binary) and the existing PowerShell `ReviewRoundScenarios` cases
  and reports `status: pass`.
