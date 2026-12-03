<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-02T20:11:21.903Z","dependsOn":[]} -->
# WorktreeCli Self-Test and Git Fixture Hardening

## Context

The `WorktreeCli self-test` runner, reused per-worker `GitTestFixture`, and
static-checks canonical-claim integration landed with nine deferred edge-case
and maintainability items identified during final review:

1. Pipe handle-leak probe race (`Tools/WorktreeCli/SelfTestRunner.cpp:587-608`):
   under valid handle isolation, `ReadFile` at `:587` can return
   `ERROR_BROKEN_PIPE`, after which the reader thread can be descheduled before
   loading `bSlowFinished` at `:595`. If the slow child times out and stores
   `bSlowFinished = true` at `:529` in the gap, `:605-607` misreports a handle
   leak (`SelfTestCaseOutcome::kFailed`, exit `2`).
2. Deep-path read error classification
   (`Tools/WorktreeCli/SelfTestRunner.cpp:850-857`): `std::getline(readStream,
   content)` ignores stream error state and compares only `content != kPayload`,
   so an I/O error after open can yield a partial payload and report `kFailed`
   (exit `2`) instead of `kInfrastructureError` (exit `1`).
3. Incomplete seed-snapshot read detection
   (`Tools/WorktreeCli/GitTestFixture.cpp:14-29`): `ReadBinaryFile` reads via
   `std::istreambuf_iterator<char>` and checks only `stream.bad()`. Under MSVC
   STL and UCRT, a read error can terminate iteration with `_IOERROR` while
   `ifstream::bad()` stays `false`, silently accepting a truncated seed
   snapshot of `.git/config`, `.git/logs/HEAD`, or `.git/logs/refs/heads/main`.
4. Duplicated scratch file writer (`Tools/WorktreeCli/GitTestFixture.cpp:31-54`
   and `Tools/WorktreeCli/SelfTestRunner.cpp:115-138`): `WriteBinaryFile` and
   `WriteTextFile` duplicate parent-directory creation, binary truncated
   `std::ofstream` open via `ExtendedLengthPath`, write, close, and error check.
5. Inherited `GIT_REFLOG_ACTION` leak
   (`Tools/WorktreeCli/GitTestFixture.cpp:122-153`, `:318`;
   `Tools/WorktreeCli/SelfTestRunner.cpp:291`): `BuildGitRunOptions()` does not
   unset `GIT_REFLOG_ACTION`. An inherited value alters the initial seed commit
   reflog subject at `:318`, causing `VerifyFixtureCleanState` at `:291` to fail
   falsely when checking `"commit (initial): seed"`.
6. `FETCH_HEAD` leak across fixture reset
   (`Tools/WorktreeCli/GitTestFixture.cpp:473-507`): `GitTestFixture::Reset()`
   discovers refs to delete via `git for-each-ref --include-root-refs
   --format=%(refname)`. Git for Windows omits `.git/FETCH_HEAD` from that
   listing even when `FETCH_HEAD` resolves, so a fetch in one case leaks
   `FETCH_HEAD` into the next case.
7. Dangling symbolic ref leak across fixture reset
   (`Tools/WorktreeCli/GitTestFixture.cpp:473-507`): `git for-each-ref
   --include-root-refs` also omits symbolic refs whose target does not exist, so
   a dangling alias under `refs/` survives `Reset()` and remains readable via
   `git symbolic-ref --no-recurse`.
8. `SelfTestRunner.cpp` file size (`Tools/WorktreeCli/SelfTestRunner.cpp`): at
   12,645 `bt-token-v1` tokens (over the 10,000-token threshold), the file mixes
   CLI parsing, JSON formatting, and worker-pool dispatch with all foundation
   self-test cases and probe helpers.
9. Canonical claim wait past shared suite deadline
   (`.agents/scripts/Invoke-StaticChecks.ps1:1138-1145` and
   `.agents/scripts/WorktreeCliSessionExclusion.psm1:132-148`):
   `Invoke-StaticChecks.ps1:1141` rounds `$claimWaitSeconds` up to at least `1`
   second even when under 1,000 ms remain on
   `$script:ReviewRoundScenarioDeadlineSeconds`, and
   `Register-WorktreeCliSession` resolves Git identity at `:135` before starting
   the mutex wait timer at `:136`, allowing registration under ledger contention
   to block past the shared suite deadline.

## Design

### GitTestFixture isolation, I/O, and reset hardening

- Recommended approach for `GIT_REFLOG_ACTION`
  (`Tools/WorktreeCli/GitTestFixture.cpp`): add `{L"GIT_REFLOG_ACTION",
  std::nullopt}` to `GitTestFixture::BuildGitRunOptions()` so fixture commits
  always produce the default reflog subject regardless of caller environment,
  and exercise an inherited `GIT_REFLOG_ACTION` in the environment-isolation
  self-test.
- Recommended approach for `ReadBinaryFile`
  (`Tools/WorktreeCli/GitTestFixture.cpp`): replace the
  `std::istreambuf_iterator<char>` loop with a Win32 `CreateFileW` / `ReadFile`
  loop (or another API that reports read I/O errors separately from EOF) so
  truncated reads never pass as EOF under UCRT.
- Recommended approach for shared file writer
  (`Tools/WorktreeCli/GitTestFixture.h`, `GitTestFixture.cpp`,
  `SelfTestRunner.cpp`): expose one shared `WriteBinaryFile` helper (for
  example as a static helper on `GitTestFixture` or a shared internal helper)
  and remove the duplicate `WriteTextFile` implementation while preserving
  caller-specific error messages.
- Recommended approach for `Reset()` ref cleanup
  (`Tools/WorktreeCli/GitTestFixture.cpp`): after `for-each-ref` deletion,
  explicitly remove `.git/FETCH_HEAD` when present (returning
  `kInfrastructureError` on filesystem delete failure), and scan loose ref
  files under `.git/refs/` (and root-level `.git/*_HEAD` or symbolic ref files
  other than `HEAD` and `refs/heads/main`) so dangling symbolic refs are removed
  with `git update-ref --no-deref -d` or filesystem deletion. Extend the
  fixture-reset self-test to create `.git/FETCH_HEAD` and a dangling symbolic
  ref (e.g., `refs/worktree/dangling-alias`), reset, and assert both are absent
  independently of `for-each-ref` (via file absence / `git rev-parse --verify`
  and `git symbolic-ref --no-recurse`).

### SelfTestRunner probes and file split

- Recommended approach for pipe-isolation probe
  (`Tools/WorktreeCli/SelfTestRunner.cpp`): instead of inferring a handle leak
  from `bSlowFinished` after `ReadFile` returns, verify that the slow child is
  still holding its own release wait when `ReadFile` completes (for example,
  probe non-blocking / overlapped or check child exit status only to classify a
  missed overlap as `kInfrastructureError`, and fail with `kFailed` only when
  `ReadFile` blocks past a bounded probe window while the child is still alive
  and finishes only after releasing the child).
- Recommended approach for deep-path read check
  (`Tools/WorktreeCli/SelfTestRunner.cpp`): read the `>MAX_PATH` file with an
  error-checked binary read (reusing the `ReadBinaryFile` helper) and return
  `kInfrastructureError` on read I/O failure before comparing bytes against
  `kPayload`.
- Recommended approach for file split: extract the foundation self-test cases
  and their probe helpers into `Tools/WorktreeCli/SelfTestFoundationCases.cpp`
  (with a minimal internal header or registration function declared in
  `SelfTestRunner.h`), keeping CLI parsing, JSON output, and worker-pool
  execution in `SelfTestRunner.cpp` under 10,000 `bt-token-v1` tokens. Update
  `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj` and
  `WorktreeCli.vcxproj.filters` to register the new file(s).

### Shared deadline bound on canonical claim registration

- Recommended approach for `.agents/scripts/WorktreeCliSessionExclusion.psm1`
  and `.agents/scripts/Invoke-StaticChecks.ps1`: add an optional
  `[Nullable[DateTime]] $DeadlineUtc` parameter to
  `Register-WorktreeCliSession` (falling back to
  `[DateTime]::UtcNow.AddSeconds($WaitSeconds)` when omitted). Avoid unbounded
  Git identity resolution inside registration by either accepting the
  repository identity already computed at `Invoke-StaticChecks.ps1:997` or
  bounding the identity lookup itself by `$DeadlineUtc`. When `$DeadlineUtc` is
  supplied, pass it to `Invoke-LedgerTransition`, fail fast if already elapsed
  before waiting on the mutex, bound the mutex wait by the remaining budget,
  and recheck expiry after acquiring the mutex before writing a claim so a
  zero-clamped wait on an uncontended mutex cannot register a late claim.
  Update `Invoke-StaticChecks.ps1:1141-1144` to derive the UTC deadline from
  whatever suite budget governs `self-test` in the executing revision and pass
  `-DeadlineUtc`, reporting the existing `worktreecli-self-test` timeout
  failure when exceeded.

## Critical files

- `Tools/WorktreeCli/GitTestFixture.h`
- `Tools/WorktreeCli/GitTestFixture.cpp`
- `Tools/WorktreeCli/SelfTestRunner.h`
- `Tools/WorktreeCli/SelfTestRunner.cpp`
- `Tools/WorktreeCli/SelfTestFoundationCases.cpp` (new)
- `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj`
- `Tools/WorktreeCli/Platforms/VisualStudio2026/WorktreeCli.vcxproj.filters`
- `.agents/scripts/Invoke-StaticChecks.ps1`
- `.agents/scripts/WorktreeCliSessionExclusion.psm1`

## In scope

- Hardening `GitTestFixture` (`BuildGitRunOptions`, `ReadBinaryFile`,
  `WriteBinaryFile`, and `Reset`) for `GIT_REFLOG_ACTION`, UCRT read errors,
  shared scratch-file writing, `FETCH_HEAD`, and dangling symbolic refs.
- Fixing the pipe-isolation probe race and deep-path read error classification
  in the `WorktreeCli self-test` foundation cases, and adding regression
  coverage for `GIT_REFLOG_ACTION`, `FETCH_HEAD`, and dangling symbolic refs.
- Splitting foundation self-test cases out of `SelfTestRunner.cpp` into
  `SelfTestFoundationCases.cpp` and synchronizing `WorktreeCli.vcxproj` and
  `.filters`.
- Bounding `Register-WorktreeCliSession` in `WorktreeCliSessionExclusion.psm1`
  and its caller in `Invoke-StaticChecks.ps1` by the shared suite UTC deadline.

## Out of scope

- Changing the `broken-engine-self-test/v1` JSON schema, exit-code contract,
  or CLI flags.
- Changing the `WorktreeCliSessionExclusion.psm1` ledger schema, mutex naming,
  or promotion quiescence protocol.
- Porting additional PowerShell test suites to `WorktreeCli self-test` (owned
  by downstream migration Plans).

## Risk triggers and invariants

- Tier 3 (`WorktreeCliSessionExclusion.psm1` participates in cross-session
  bootstrap/promotion coordination that can block other sessions, and the
  change spans `Tools/WorktreeCli/` and `.agents/scripts/`).
- `WorktreeCli self-test` keeps exit codes `0` (pass), `2` (test failure), and
  `1` (usage or OS/infrastructure error) without misclassifying OS/scheduling
  noise as test failure.
- `GitTestFixture::Reset()` leaves no `FETCH_HEAD`, dangling symbolic ref, or
  extra reflog entry across reused-worker cases.
- `SelfTestRunner.cpp` and `SelfTestFoundationCases.cpp` each stay under
  10,000 `bt-token-v1` tokens.
- Canonical claim registration in `Invoke-StaticChecks.ps1` never grants a
  mutex wait or writes a claim past the suite budget governing `self-test`.

## Acceptance criteria

- `WorktreeCli` builds cleanly in `Release|x64` via `/compile`, and
  `/update-vcxproj` reports zero membership differences for
  `WorktreeCli.vcxproj` and `.filters`.
- `Temp\AgentToolsCandidate\WorktreeCli.exe self-test` exits `0` with all
  foundation cases passing, including the new `GIT_REFLOG_ACTION`,
  `FETCH_HEAD`, and dangling symbolic-ref assertions.
- `Measure-Tokens.ps1` reports both `Tools/WorktreeCli/SelfTestRunner.cpp` and
  `Tools/WorktreeCli/SelfTestFoundationCases.cpp` under 10,000 `bt-token-v1`
  tokens.
- `Invoke-StaticChecks.ps1` passes with the updated `WorktreeCli self-test` and
  `WorktreeCliSessionExclusion.psm1` deadline bound, and a canonical-fallback
  check (without a candidate binary) with the session ledger mutex held and
  under one second remaining verifies that registration reports a blocked
  timeout without leaving a claim in the ledger.

## Notes

- All nine items were explicitly deferred by user direction from the final
  review round of the `WorktreeCli self-test` foundation stage.
- No game or engine runtime files are touched; no `/agent-harness` run is
  required.
