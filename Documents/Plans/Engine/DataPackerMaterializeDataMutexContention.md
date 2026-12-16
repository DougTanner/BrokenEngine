<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-16T20:24:49.255Z","dependsOn":[],"tier":3} -->
# Avoid Machine-Wide Export Mutex Contention in DataPacker --materialize-data

## Context

`ProcessMain` in `DataPacker/Source/Main.cpp:1395-1473` unconditionally
creates and acquires the machine-wide named Win32 mutex
`"BrokenEngineDataPacker"` (`Main.cpp:1397`) and waits in
`WaitForSingleObject(handleMutex, INFINITE)` (`Main.cpp:1429`) before
`RunCommand` (`Main.cpp:1328-1339`) checks whether `ppcArguments[1]` is
`"--materialize-data"` and dispatches `MaterializeData`
(`Main.cpp:1226-1238`).

`MaterializeData` initializes `FileManager` in
`FileManager::InitializationMode::kDataOnly`
(`DataPacker/Source/FileManager.cpp:359-363`), which returns before resolving
`%LOCALAPPDATA%\BrokenEngine\DataPackerCache\<Project>`
(`FileManager.cpp:382`) or opening `InputFingerprints.cache`
(`FileManager.cpp:388`). It runs no export jobs, reads no source assets, and
writes only to the linked worktree's own `Output\Data` directory via
`FileManager::EnsureLocal` -> `MaterializeOutput`
(`FileManager.cpp:218-308,493-546`), copying from primary's `Output\Data` into
a sibling staging directory and replacing only a recognized primary symlink.
Within a linked worktree,
`.agents/skills/compile/scripts/Invoke-CompileBuild.ps1:538-545` already
serializes `--materialize-data` with Shared link creation under
`Invoke-CompileDataOutputLock`.

During an observed `/reset-worktree` Local `ModelViewer` fallback build,
`DataPacker.exe --materialize-data` printed
`DataPacker is already running, waiting...` and stalled for 10 minutes 41
seconds behind another linked worktree's unrelated Local `DataPacker.exe`
export that was writing only to that other worktree's private `Output\Data`.

Confirmed root cause from current source: `ProcessMain`
(`DataPacker/Source/Main.cpp:1397-1469`) acquires the global
`"BrokenEngineDataPacker"` export mutex before command dispatch, forcing
`--materialize-data` to wait behind every unrelated linked-worktree Local
export on the machine.

## Unresolved decisions

1. **How `--materialize-data` coordinates with a concurrent primary
   `DataPacker.exe` publish into primary `Output\Data`**:
   - **(a) Separate primary-output publish coordination from the global export
     cache mutex**: Move `"BrokenEngineDataPacker"` acquisition out of
     `ProcessMain` into export commands only, and introduce a dedicated
     primary-output lock (for example, a named lock keyed to the canonical
     primary `Output\Data` directory, or shared-reader / exclusive-writer
     coordination) held by primary `Output\Data` publishers during staging and
     publication and by `--materialize-data` while reading that primary
     `Output\Data` directory, with a strict documented lock order relative to
     `AgentToolsBootstrap` and `BrokenEngineDataPacker`.
     - *Pros*: Linked-worktree Local exports never block another worktree's
       `--materialize-data`; concurrent primary `DataPacker.exe` publication
       still cannot race with `BuildMaterializationInventory` or
       `PublishMaterializedOutput` (`FileManager.cpp:218-308`), preventing
       copied `.tmp` files, missing-file `copy_file` failures, or torn
       manifest/pack snapshots.
     - *Cons*: Adds a second cross-process lock surface whose ordering against
       `AgentToolsBootstrap` and `BrokenEngineDataPacker` must be strictly
       enforced and documented.
   - **(b) Move `"BrokenEngineDataPacker"` to export commands only and tolerate
     concurrent primary writes in `MaterializeOutput`**: Acquire
     `"BrokenEngineDataPacker"` only for export commands (`RunProject` and the
     zero-argument project loop), let `--materialize-data` run without a
     cross-process mutex, skip `.tmp` staging files during
     `BuildMaterializationInventory`, and rely on the immediately-following
     Local `DataPacker.exe` run to republish any pack whose manifest/pack pair
     changed mid-copy.
     - *Pros*: No second cross-process lock or lock-ordering surface; smallest
       code change.
     - *Cons*: Leaves a reachable race against a concurrent primary
       `DataPacker.exe` publish deleting/replacing a header or pack while
       `PublishMaterializedOutput` copies it, and a standalone
       `--materialize-data` invocation could copy a mixed-generation output
       directory.
   - **Recommendation**: (a), because removing the cross-worktree stall while
     also keeping `--materialize-data` race-free against concurrent primary
     `Output\Data` publishers eliminates a reachable race by construction
     (root `AGENTS.md` `### Resolving Ambiguity`).

## Design

Author's recommendation, written for decision 1(a) (the claiming session's
plan review and Tier-3 grill may revise it):

1. In `DataPacker/Source/Main.cpp`, extract `"BrokenEngineDataPacker"` mutex
   acquisition from `ProcessMain` (`lines 1395-1458`) into a scoped helper
   acquired only on export commands (`RunProject` and the zero-argument
   all-projects loop in `RunCommand`), not on `--materialize-data`.
2. Add a dedicated primary-output synchronization lock (keyed by canonical
   primary `Output\Data` path so unrelated game projects do not contend) that:
   - `MaterializeData` / `FileManager::MaterializeOutput` acquires around
     reading primary `Output\Data` (`BuildMaterializationInventory` and
     `PublishMaterializedOutput` when copying from `rRoot.source`); and
   - primary-checkout export publication in `Main.cpp` acquires around staging
     and publishing into primary `Output\Data` (linked-worktree Local exports
     do not write to primary `Output\Data`, so they never acquire it).
3. Enforce a single strict lock order across all callers:
   `AgentToolsBootstrap` -> `BrokenEngineDataPacker` -> primary-output lock
   (and `--materialize-data` acquires only the worktree-local
   `Invoke-CompileDataOutputLock` outside C++ and the primary-output lock
   inside C++, never `BrokenEngineDataPacker`), so no deadlock cycle can form.
4. Keep `DataPacker/Source/Main.cpp` exception handling, diagnostic reporting,
   and non-zero exit codes unchanged on mutex or wait failure.
5. Update `DataPacker/Source/AGENTS.md` (the single-instance mutex paragraph
   under `## Architecture`) and, if needed,
   `.agents/skills/compile/references/runtime-data-mode.md` (`## Local
   generation`) to document the exact `--materialize-data` locking contract.

Exposure: DataPacker process-level Win32 mutex coordination and worktree
materialization concurrency only; no determinism/CRC, serialization, `.pack`,
`kiVersion`, replay, wire, or shader exposure.

## Critical files

- `DataPacker/Source/Main.cpp` — `ProcessMain`, `RunCommand`,
  `MaterializeData`, `PublishPendingExports` / primary publication path
- `DataPacker/Source/FileManager.cpp` — `MaterializeOutput`,
  `BuildMaterializationInventory`, `PublishMaterializedOutput`
- `DataPacker/Source/AGENTS.md` — `## Architecture` mutex contract
- `.agents/skills/compile/references/runtime-data-mode.md` — `## Local
  generation` (only if its wording describes `--materialize-data` mutex wait
  behavior)

## In scope

- `DataPacker/Source/Main.cpp`: move `"BrokenEngineDataPacker"` mutex
  acquisition out of `ProcessMain` so `--materialize-data` does not acquire
  it, and wire the resolved decision 1 synchronization for primary
  `Output\Data` publication.
- `DataPacker/Source/FileManager.cpp`: wire the resolved decision 1
  synchronization (or transient-file handling under 1(b)) around
  `MaterializeOutput` (`lines 218-308,503-546`).
- `DataPacker/Source/AGENTS.md` and
  `.agents/skills/compile/references/runtime-data-mode.md`: sync the mutex and
  materialization concurrency documentation.

## Out of scope

- Replacing `"BrokenEngineDataPacker"` for ordinary export jobs or allowing
  concurrent writes to `%LOCALAPPDATA%\BrokenEngine\DataPackerCache\<Project>`.
- Fixing the IBL OpenCL fallback or `Bootstrap-AgentTools.ps1`
  `Clear-BootstrapDataPackerCache` cascade (tracked in a separate Plan).
- Fixing `Reset-AgentWorktree.ps1` / `Initialize-AgentWorktreeSession.ps1`
  post-setup cleanliness checks (tracked in a separate Plan).
- Changing `Invoke-CompileBuild.ps1`'s per-worktree
  `Invoke-CompileDataOutputLock` or `FileManager`'s reparse-point validation
  and disk-space prompt contracts.

## Risk triggers and invariants

- **Tier 3**: cross-process synchronization and build/bootstrap coordination
  that can block other sessions (`BrokenEngineDataPacker` mutex in
  `DataPacker/Source/Main.cpp` and primary `Output\Data` publication
  coordination).
- **Invariants**:
  - `DataPacker.exe --materialize-data` never blocks on
    `"BrokenEngineDataPacker"` held by an unrelated linked-worktree Local
    export.
  - Concurrent non-`--materialize-data` `DataPacker.exe` export runs still
    serialize on `"BrokenEngineDataPacker"`, keeping shared cache and
    `InputFingerprints.cache` single-writer.
  - Lock acquisition order across `AgentToolsBootstrap`,
    `BrokenEngineDataPacker`, `Invoke-CompileDataOutputLock`, and any
    primary-output lock is strictly acyclic.
  - Packed `.pack`, `.manifest`, and generated header bytes are unchanged.

## Acceptance criteria

1. `DataPacker` (`Release|x64`) builds cleanly via `/compile`, and
   `Invoke-StaticChecks.ps1` exits `0`.
2. **No stall behind linked-worktree export mutex**: While another process
   holds the named `"BrokenEngineDataPacker"` Win32 mutex, invoking the built
   `DataPacker.exe --materialize-data <engine-data> <project-data>
   <worktree-output-data>` completes promptly with exit `0` without printing
   `DataPacker is already running, waiting...` and leaves the target worktree
   `Output\Data` local and populated.
3. **Export serialization preserved**: While another process holds
   `"BrokenEngineDataPacker"`, a normal (non-`--materialize-data`)
   `DataPacker.exe` invocation still prints
   `DataPacker is already running, waiting...` and waits until the mutex is
   released.
4. **Lock-order and race verification**: Code inspection verifies that under
   decision 1(a) no deadlock cycle exists across `AgentToolsBootstrap`,
   `BrokenEngineDataPacker`, `Invoke-CompileDataOutputLock`, and the
   primary-output lock, and that primary `Output\Data` publication serializes
   with `--materialize-data` reading that same primary directory (or under
   decision 1(b) documents the accepted trade-off and verifies `.tmp` skipping).
5. **Documentation alignment**: `DataPacker/Source/AGENTS.md` (and
   `.agents/skills/compile/references/runtime-data-mode.md` if updated)
   matches the implemented locking behavior.

## Notes

- Observed during a `/reset-worktree` Local `ModelViewer` fallback build,
  where `--materialize-data` waited 10 minutes 41 seconds on
  `"BrokenEngineDataPacker"` behind another worktree's unrelated Local
  `DataPacker.exe` export.
- Independent of `Documents/Plans/Engine/DataPackerColdCacheConvergenceAndProvenance.md`
  and the companion IBL and worktree-cleanliness Plans.
