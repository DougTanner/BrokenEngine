# WorktreeCli

Standalone Windows console application for repository coordination. It owns
serialized MSBuild invocation, landing leases, and the Git-backed
`Documents/Plans` scheduler. It never connects to a game endpoint or owns the
AgentHarness lock.

## Executable and Commands

Use `Tools\WorktreeCli\Platforms\VisualStudio2026\Output\WorktreeCli.exe`
through the provisioned primary Output link. Routine linked-worktree workflows
never build or modify that output; source changes use the `/compile`
[candidate/promotion path](../../.agents/skills/compile/references/worker.md).

- `lock token|claim|status|refresh|recover|release` operates on landing locks
  identified by `--repo`. A lease is time-limited lock ownership that expires on
  its own unless renewed or released; lease state, not a record of which process
  took the claim, determines whether a lock is still held. `refresh` renews only
  a live lease held by the supplied owner; after expiry, `recover` and bounded
  `claim` can transfer ownership only while no registered worktree has a Git
  operation in progress. `claim` accepts a bounded blocking wait through
  `--wait-seconds` and `--poll-milliseconds`. Lock responses report lease
  identity, timing, and validation state only, never private record fields such
  as the process id that took the claim, so no caller can treat that id as proof
  of liveness; the stored record must still carry it in range to validate, and a
  lease record missing it reads as unverifiable and fails closed. The shared
  store can hold other lock domains, but this surface stays repository-only: do
  not add a `--domain` option or harness-key support.
- `plan validate|list|claim-next|claim-status|unclaim|complete|reject` is the
  only scheduler surface. It reads tracked `Documents/Plans` metadata under the
  [scheduler rules that document owns](../../Documents/Plans/AGENTS.md#git-backed-scheduler),
  also reading, as `Projects/<Project>/Documents/Plans` paths, the Plans of
  every nested private project repo in the primary checkout and session
  worktree, and stores only short-lived machine-local claim records. `validate`
  lints metadata and reports each valid Plan with its `tier`, plus excluded
  plans, stale dependency edges, and healed claims; it evaluates no baseline and
  compares no metadata across commits.
  `validate --lint-only` runs that lint alone: no scheduler guard, no storage,
  no healing, so `healedClaims` is an empty array; every other plan operation
  rejects the switch as a usage error. `list` previews the scheduler row states
  from the session tree without changing anything — no guard, no healing, no
  storage — and reports every executable Plan of that tree in selection order
  (with optional `agentCli` and `agentCliMismatch` under those scheduler rules)
  as `eligible`, `blocked` naming its unmet prerequisites, `excluded` with its
  diagnostic, or `claimed` with the live claim's session, worktree, and expiry;
  documents whose metadata never parsed stay in the diagnostics instead of
  becoming rows, and a claim record it cannot use is ignored rather than
  deleted. `list` requires session `HEAD` to be on the primary line — an
  ancestor of, equal to, or a descendant of the primary tip, the last being the
  shape a prepared landing candidate has — and reports `git-identity-mismatch`
  for a session related in neither direction.
  `claim-next` requires session `HEAD` to be an ancestor of (or equal to) the
  primary tip, and evaluates eligibility, dependency blocking, and healing
  against the primary tip so a behind session never heals a peer's claim or
  claims past a prerequisite landed after its baseline, while reading the exact
  bytes the selector uses from the session tree. Each session private project
  clone's `HEAD` must stand in the same relation to its primary `HEAD`, whose
  Plans join the primary tip whether or not the session holds a clone.
  WorktreeCli alone compares a targeted request with an existing session claim:
  `claim-status --plan` and `claim-next --plan` return `claim-plan-mismatch`
  with the differing normalized `requestedPlan` and `heldPlan`, leaving the
  claim unchanged. Targeted `claim-next --plan` accepts
  `--allow-agent-cli-mismatch` to override an `agentCli` lock under those
  scheduler rules (otherwise reporting `agentCliLock` on `none` only when the
  CLI lock caused the refusal). Bare `claim-next --tier N` (N is 1, 2, or 3)
  names the `tier` those scheduler rules restrict selection to, returning
  `none` when none is eligible, and still returns a held claim whatever its
  tier; `--tier` with `--plan` or on another operation is a usage error.
  `complete` and `reject` delete only the target Plan file (leaving any child
  Plan's `dependsOn` list intact as a satisfied stale edge) and report the
  deleted path in `changedPaths`; `reject` additionally requires
  `--user-authorized-rejection`.
- `build` prints one `broken-engine-build-result/v1` JSON object to stdout;
  human progress goes to stderr. It retains the combined MSBuild stream in the
  invoking worktree's ignored `Temp\AgentBuildLogs\` path and parses structured
  diagnostics from that same stream.
- `self-test [--filter <substring>] [--workers <n>] [--scratch-root <dir>]`
  runs the native test suite and prints one `broken-engine-self-test/v1` JSON
  object to stdout (`0` on pass, `2` on test failure, `1` on usage or OS
  error). Cases requiring a normal-priority parent run serially without a
  fixture before lowering process priority; the remaining selected cases run
  across a low-priority worker pool (defaulting to physical cores, capped by
  selected cases). `kPure` cases touch no scratch directory and spawn no child
  processes; `kGitIntegration` cases in the pool share one lazily created,
  reset-in-place `GitTestFixture` per worker that isolates fixture Git commands
  from inherited Git environment state (`GitTestFixture::BuildGitRunOptions`),
  verifies fixture identity, resets the fixture cleanly within its worker
  scratch root (`GitTestFixture::Reset`), and removes its scratch directory on
  exit.
- Exit code `0` is success, `2` is a state conflict or negative result, and `1`
  is usage, transport, or OS failure. A build whose MSBuild step succeeded but
  whose retained log came out incomplete still exits `1`, with
  `retainedLog.complete` false.

`BROKEN_ENGINE_MSBUILD_PATH` pins discovery and fails when invalid.

## Coordination State

Landing locks and scheduler claims live under
`%LOCALAPPDATA%\BrokenEngineLocks`; scheduler claims are keyed by Git common
directory. Marker shape, selection, exclusion, stale edges, and claim lifetime
are the
[Plans scheduler rules](../../Documents/Plans/AGENTS.md#git-backed-scheduler); a
document whose marker is absent or unparsable reports `invalid-metadata` naming
the path.

A claim records the Plan path, its owner, session, worktree, and branch, and its
claim and expiry timestamps. It stores no baseline commit, digest, or lifecycle
state, so a session that rebases or advances keeps the claim it holds. Healing
deletes a record only when it is unreadable, schema-invalid, stored under the
wrong claim filename, expired, bound to a worktree path that no longer resolves,
or bound to a Plan that is absent or invalid at the primary tip, the rule that
lets landing delete its own claim best-effort and heal a missed delete later.

Scheduler and claim paths require successful repository and Plan hash
derivation; if either is unavailable, the command returns the existing
`local-app-data-unavailable` error and never uses a fallback path. Healing
remains per-record, so a later Plan-path hash failure can leave legitimate
deletions already made for earlier records.

Enumeration skips unreadable, schema-invalid, and expired claim records instead
of failing on them; for claim-record read/validation, only a directory-scan
error aborts the operation. Recovery removes only the diagnosed `.lock` file.
Every scheduler change runs under the scheduler guard — a lock only one
scheduler change holds at a time — and waits up to `kiSchedulerGuardWaitSeconds`
for it: contention alone reports `busy` as a state conflict, while an unusable
lock file or its storage reports `guard-unavailable` as an OS failure. Before
deleting the target Plan, `complete` and `reject` check the target's exact
literal path in its owning repository's Git index and stop with a state conflict
(`plan-untracked`) when the target file exists untracked; an already absent
target is skipped idempotently, and a failed delete returns an OS-failure error
(`delete-failed`). Never broadly delete coordination state.

## Project Ownership

Keep source membership synchronized between `WorktreeCli.vcxproj` and
`.filters`. Shared Windows and coordination code belongs in `Tools/ToolCommon`
and is compiled into both tools. Transient operation claims around shared-tool
consumption use `.agents/scripts/WorktreeCliSessionExclusion.psm1`; bootstrap
incremental-rebuilds the WorktreeCli, AgentHarness, and ThirdParty primary
outputs at each worktree creation or `/reset-worktree`, and best-effort
prebuilds DataPacker Release so new worktrees seed it by verified copy. When
that prebuild is stamped, bootstrap then runs it to re-export the primary game
data; that run is not best-effort, and a nonzero exit fails session setup.
