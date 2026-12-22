<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:26:35.737Z","dependsOn":[],"tier":2} -->
# Remove duplicated protocols and unused state from WorktreeCli

## Context

A review of `Tools/WorktreeCli` found two protocols written out several times
and three pieces of state that nothing needs, confirmed in the source at commit
`90a062e4d`. A review of `Tools/ToolCommon` added one unused function, confirmed
at commit `32bacf3af`. The unmet criteria are KISS and DRY in root `AGENTS.md`
`## Directives` and the reuse bullet of `.agents/references/cpp-conventions.md`.
None of them produces a wrong result today.

### 1. Five copies of scheduler guard acquisition

`RunValidate`, `RunClaimNext`, `RunClaimStatus`, `RunUnclaim`, and `RunTerminal`
(`PlanScheduler.cpp:189-201`, `:492-504`, `:758-770`, `:834-846`, `:889-901`)
repeat the same block: build the `scheduler.guard` path, create its parent
directory or return `storage-failed`, construct `coordination::Guard` with the
same two wait limits, and map a failure to `busy` or `guard-unavailable`. The
rule they implement is one paragraph in `Tools/WorktreeCli/AGENTS.md`
`## Coordination State`, so a change to it needs five equal edits.

### 2. Three readers of an environment variable

`GetEnvironmentValue` (`BuildCommand.cpp:41-56`) sizes a buffer, reads the
variable, and rejects an empty or grown value. `FindMsBuild` repeats those steps
for `ProgramFiles(x86)` (`BuildCommand.cpp:312-323`), and
`GetLocalApplicationDataPath` repeats them for `LOCALAPPDATA`
(`ToolCliCommon.cpp:534-550`).

### 3. A reset probe shared by workers that cannot use each other's record

`SelfTestResetProbeState` (`SelfTestRunner.h:26-32`) holds a mutex, a flag, a
worker index, and a directory identity. `RunSelfTestCommand` owns one
(`SelfTestRunner.cpp:666`) and passes it to all eight case functions through
`SelfTestCase::Run` (`:38`), but only two use it. `TestGitFixtureMutateState`
writes it (`GitTestFixture.cpp:897-902`), and `TestGitFixtureVerifyResetState`
accepts it only when the worker index matches its own (`:936-945`). Each worker
already keeps one `GitTestFixture` for its whole run
(`SelfTestRunner.cpp:777-812`), so the record belongs to that fixture. When no
usable record exists, the verify case does its own mutation and reset
(`GitTestFixture.cpp:959-971`).

### 4. Unused output of the MSBuild item evaluation

`EvaluateProjectCompileItems` (`BuildCommand.cpp:461-548`) returns a `BuildItem`
per compile item with `source` and `object`. Its only caller,
`InvalidateSelectedObjects` (`:550-596`), reads only `object`.
`EvaluatedCompileItems::intermediateDirectory` is read only inside the
evaluation itself (`:499-522`).

### 5. Four unread fields in `LandingLease`

`claimedAt`, `heartbeatAt`, `expiresAt`, and `iClaimedTicks`
(`LandingLockLifecycle.h:19-23`) are used only inside `ValidateLandingLease`
(`LandingLockLifecycle.cpp:61-68`). It parses `claimedAt` a second time to fill
a field nobody reads; `ValidateMetadataEnvelope` already parsed it and checked
its order (`CoordinationStore.cpp:375-377`). `LandingStatus` takes its
timestamps from the JSON record, not from the lease.

### 6. A path function nothing calls

`NormalizeRepositoryRelativeKey` (`CoordinationStore.cpp:237-252`, declared at
`CoordinationStore.h:50`) has no caller in the repository. It wraps
`NormalizeRelativeKey`.

## Design

Recommended, reusing what exists in each case:

1. Add one function local to `PlanScheduler.cpp` that acquires the scheduler
   guard and maps its failures. The guard object must stay in the calling
   function's scope, because its destructor releases the lock, and `Guard`
   cannot be copied.
2. Move `GetEnvironmentValue` to `ToolCliCommon.h` and `.cpp`, and use it in all
   three places. `GetLocalApplicationDataPath` keeps its signature and still
   returns an empty path when the variable is unusable.
3. Store the recorded `.git` directory identity as an optional value on
   `GitTestFixture`, which keeps it across `Reset`. Remove
   `SelfTestResetProbeState` and the parameter that carries it.
4. Map each comparable source path directly to its object path, remove
   `BuildItem`, and keep the intermediate directory as a local variable.
5. Remove the four `LandingLease` fields and parse the heartbeat and expiry
   times straight from the metadata.
6. Delete `NormalizeRepositoryRelativeKey` and its declaration.

Risk trigger: Tier 2. Behavior is preserved, but the change alters shared
function signatures and the code that takes the scheduler lock, which Tier 1
excludes. Lock names, wait limits, record formats, and results do not change.

## Critical files

- `Tools/WorktreeCli/PlanScheduler.cpp`
- `Tools/WorktreeCli/BuildCommand.cpp`
- `Tools/WorktreeCli/LandingLockLifecycle.h`
- `Tools/WorktreeCli/LandingLockLifecycle.cpp`
- `Tools/WorktreeCli/GitTestFixture.h`
- `Tools/WorktreeCli/GitTestFixture.cpp`
- `Tools/WorktreeCli/SelfTestRunner.h`
- `Tools/WorktreeCli/SelfTestRunner.cpp`
- `Tools/ToolCommon/ToolCliCommon.h`
- `Tools/ToolCommon/ToolCliCommon.cpp`
- `Tools/ToolCommon/CoordinationStore.h`
- `Tools/ToolCommon/CoordinationStore.cpp`

## In scope

- The guard acquisition block in the five `PlanScheduler.cpp` functions named
  above, and one new local function.
- `GetEnvironmentValue`, the `ProgramFiles(x86)` read in `FindMsBuild`, and the
  body of `GetLocalApplicationDataPath`.
- `SelfTestResetProbeState`, `SelfTestDirectoryIdentity`, `SelfTestCase::Run`,
  the eight case signatures and their call sites, and the two cases that use the
  record.
- `BuildItem`, `EvaluatedCompileItems`, and their uses in
  `EvaluateProjectCompileItems` and `InvalidateSelectedObjects`.
- The four `LandingLease` fields and the lines of `ValidateLandingLease` that
  fill or read them, with their comment.
- `NormalizeRepositoryRelativeKey`: its declaration and definition.
- Includes these edits add or leave unused.

## Out of scope

- The landing guard inside `RunClaimNext` (`PlanScheduler.cpp:701-708`), which
  has different waits and failure results.
- The `LandingLease` fields that are read: `owner`, `duration`,
  `iHeartbeatTicks`, and `iExpiresTicks`.
- Any change to lock, lease, or claim behavior, command output, or exit codes.
- Other repeated code in these files, and new or changed self-test coverage.

## Acceptance criteria

- One function in `PlanScheduler.cpp` acquires `scheduler.guard`. Each of the
  five callers holds the guard from the same point until it returns, and
  `validate --lint-only` still takes no guard and creates no storage.
- `storage-failed`, `busy` (exit 2), and `guard-unavailable` (exit 1) are
  returned under the same conditions as before.
- `GetEnvironmentVariableW` is called from one function under `Tools/`. An
  invalid `BROKEN_ENGINE_MSBUILD_PATH` still fails discovery, and the order of
  the fallbacks is unchanged.
- `SelfTestResetProbeState`, `BuildItem`, the four `LandingLease` fields, and
  `NormalizeRepositoryRelativeKey` no longer exist.
- `WorktreeCli.exe self-test` passes with default workers, with `--workers 1`,
  and with `--filter Git_FixtureVerifyResetState`. With one worker, the verify
  case still compares the identity recorded by the mutate case.
- A build with `--files` still invalidates and reports the same object path, and
  still refuses an object path outside `IntDir`.
- WorktreeCli and AgentHarness build.

## Notes

- Build and test a candidate through `/compile`; a linked worktree never writes
  the provisioned WorktreeCli output.
- The six parts do not depend on each other.
