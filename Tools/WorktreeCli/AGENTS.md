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
  worktree, and stores only machine-local claim records and the
  [remote claim refs](#remote-claim-refs), which only `claim-next` and `unclaim`
  read or change. `validate` lints metadata and reports each valid Plan with its
  `tier`, plus excluded plans, stale dependency edges, and healed claims; it
  evaluates no baseline and compares no metadata across commits.
  `validate --lint-only` runs that lint alone: no scheduler guard, no storage,
  no healing, so `healedClaims` is an empty array; every other plan operation
  rejects the switch as a usage error. `list` previews the scheduler row states
  from the session tree without changing anything — no guard, no healing, no
  storage — and reports every executable Plan of that tree in selection order
  (with optional `priority`, `priorityFrom`, `agentCli`, and `agentCliMismatch`
  under those scheduler rules) as `eligible`, `blocked` naming its unmet
  prerequisites, `excluded` with its diagnostic, or `claimed` with the live
  claim's `session`, `worktree`, and `claimedAt`; documents whose metadata never
  parsed stay in the diagnostics instead of becoming rows, and a claim record it
  cannot use is ignored rather than deleted. The target tip is the local primary
  tip, or, for a worktree whose recorded `brokenengine.session.targetBranch`
  starts with `shared/`, that branch's remote-tracking ref (`ReadSharedTarget`,
  `ResolveSessionTarget`).
  `list` requires session `HEAD` to be on the target line — an ancestor of,
  equal to, or a descendant of the target tip, the last being the shape a
  prepared landing candidate has — and reports `git-identity-mismatch` for a
  session related in neither direction.
  `claim-next` requires session `HEAD` to be an ancestor of (or equal to) the
  target tip, and evaluates eligibility, dependency blocking, priority, and
  healing against the target tip so a behind session never heals a peer's claim
  or claims past a prerequisite landed after its baseline, while reading the
  other bytes the selector uses from the session tree. On a shared target,
  `list` marks inherited main Plans and private project Plans `excluded`, and
  `claim-next` never picks one, even when `--plan` names it. Each session
  private project clone's `HEAD` must stand in the same relation to its primary
  `HEAD`, whose Plans join the target tip whether or not the session holds a
  clone.
  WorktreeCli alone compares a targeted request with an existing session claim:
  `claim-status --plan` and `claim-next --plan` return `claim-plan-mismatch`
  with the differing normalized `requestedPlan` and `heldPlan`, leaving the
  claim unchanged. Targeted `claim-next --plan` accepts
  `--allow-agent-cli-mismatch` to override an `agentCli` lock under those
  scheduler rules (otherwise reporting `agentCliLock` on `none` only when the
  CLI lock caused the refusal), and `--user-authorized-takeover` to take a Plan
  over from another computer; either switch without `--plan` or on another
  operation is a usage error. Bare `claim-next` takes two filters, `--tier N` (N
  is 1, 2, or 3) and a repeatable `--among <Plan path>`; a filtered claim
  returns `none` when no Plan that passes is eligible and still returns a held
  claim the filters would skip; either one with `--plan` or on another operation
  is a usage error. `unclaim` deletes the session's local claim and its remote
  claim ref; with a primary target it keeps the ref of a Plan finished here
  (**Lifetime** in [Remote claim refs](#remote-claim-refs)). `complete` and
  `reject` delete only the target Plan file (leaving any child Plan's
  `dependsOn` list intact as a satisfied stale edge) and report the deleted path
  in `changedPaths`; `reject` additionally requires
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

A local claim records the Plan path, its owner, session, worktree, and branch,
and its claim timestamp. It stores no expiry, baseline commit, digest, or
lifecycle state, so a session that rebases or advances keeps the claim it holds.
Healing deletes a record only when it is unreadable, schema-invalid, stored
under the wrong claim filename, bound to a worktree that Git no longer has
registered or whose folder is missing, or bound to a Plan that is absent or
invalid at the running session's target tip, the rule that lets landing delete
its own claim best-effort and heal a missed delete later. A claim stays when Git
cannot list the worktrees or a listed one exists but cannot be resolved
(`ClaimIsLive`). The target-tip reason applies only when the claim's own
worktree can be read and records the same target, so no session heals a live
claim of a session that lands on another branch.

Scheduler and claim paths require successful repository and Plan hash
derivation; if either is unavailable, the command returns the existing
`local-app-data-unavailable` error and never uses a fallback path. Healing
remains per-record, so a later Plan-path hash failure can leave legitimate
deletions already made for earlier records.

Enumeration skips unreadable and schema-invalid claim records instead of failing
on them; for claim-record read/validation, only a directory-scan error aborts
the operation. Recovery removes only the diagnosed `.lock` file.
Every scheduler change runs under the scheduler guard — a lock only one
scheduler change holds at a time — and waits up to `kiSchedulerGuardWaitSeconds`
for it: contention alone reports `busy` as a state conflict, while an unusable
lock file or its storage reports `guard-unavailable` as an OS failure. Before
deleting the target Plan, `complete` and `reject` check the target's exact
literal path in its owning repository's Git index and stop with a state conflict
(`plan-untracked`) when the target file exists untracked; an already absent
target is skipped idempotently, and a failed delete returns an OS-failure error
(`delete-failed`). Never broadly delete coordination state.

### Remote claim refs

In a repository with a Git remote, `claim-next` writes the local claim only
after the remote accepted the ref `refs/plan-claims/<hash>`, where `<hash>` also
names the local claim file; a repository without a remote has local claims only.
A private-project Plan's ref goes only to that project's own remote. Every push
states the value it expects at the ref, so of two racing computers one wins.

- **Record.** The ref points at a blob, because a commit or tag would carry the
  Git user's name and e-mail. Its JSON holds only `schemaVersion`, `computer` (a
  random id kept in the scheduler folder's `computer-id` file), and `claimedAt`,
  equal to the local claim's. The refs are in no branch or tag list, but anyone
  who can read the repository can list them, so add nothing that identifies a
  person, computer, or Plan. A record this version cannot read counts as held by
  another computer and is freed only by deleting its ref by hand.
- **Fetch only.** The remote's primary is the upstream of the branch the primary
  checkout has open, or, for a shared target, of local `main`, whatever branch
  is open. A claim fetches it into its tracking ref, the claim refs into local
  copies, and, for a shared target, the shared branch into its tracking ref in
  the same call. It never moves local primary or changes its index, working
  tree, or any other branch, tag, or stash. Returning a claim the session
  already holds uses no network.
- **Refusal.** A Plan whose ref another computer holds, that the remote's
  primary changed or deleted since its merge base with local primary, or that is
  finished here (**Lifetime**) is skipped; a targeted claim that nothing else
  keeps from taking the Plan then returns `none` with the cause in `remoteHold`.
  A shared claim whose fetch moved the shared tip or the remote's primary
  returns `landing-in-progress` before it pushes a ref, because either move can
  change which Plans are inherited. It fetches again after the remote accepted
  the ref; when a tip moved meanwhile or that fetch fails, it tries to delete
  the ref and claims nothing.
- **Takeover.** `--user-authorized-takeover` replaces another computer's ref
  once its `claimedAt` is at least `kiRemoteClaimTakeoverTicks` old; that
  computer's local claim may still be held then. It overrides neither an
  unreadable record, nor a Plan the remote changed or deleted, nor a Plan
  finished here (**Lifetime**). When the other computer's ref disappears during
  the takeover, the result is `none` without `remoteHold`, and a rerun can claim
  the Plan.
- **Lifetime.** A computer's ref stays while its Plan has a local claim file or
  is finished here: finished, rejected, or moved in a commit of a local branch
  with an upstream, and still absent at that branch's tip. That hold ends when
  this computer's tracking ref of the branch's upstream, or of `main` on that
  upstream's remote, has the commit, when the Plan is back on the branch, or
  when the branch is deleted; which branch the primary checkout has open does
  not matter. A push of `main` from another computer therefore counts only from
  this computer's next fetch of `main`. With a primary target, `claim-next` and
  `unclaim` try to delete this computer's other refs in the Plan's repository.
  The `unclaim` of a landed Plan that is not pushed yet uses no network; after a
  push it tries to delete the ref itself. With a shared target, whose landing is
  itself a push, `unclaim` tries to delete only the ref of the claim it
  releases, and `claim-next` cleans up none; any other leftover ref waits for
  one of these commands with a primary target. With either target, `claim-next`
  replaces this computer's own ref of the Plan it claims. When the released
  claim's target cannot be read, `unclaim` deletes no ref and reports
  `remoteFailure`. No cleanup deletes another computer's ref, whatever its age.
- **Failure.** `claim-next` returns `remote-claims-unavailable`, exit
  `kiExitFailure`, and claims nothing when the remote cannot be reached or
  refuses the write, when a primary target's primary branch has no upstream on
  a remote, when the primary branch has no common history with the remote's
  primary, or when the deadline its remote Git calls share
  (`kiRemoteDeadlineSeconds`) passes during one of them or before the local
  claim write starts. For a shared target whose local `main` has no fetched
  upstream on a remote, `validate` (without `--lint-only`), `list`, and
  `claim-next` return `primary-revision-failed` with the remedy in `message`.
  `unclaim` still returns `released` and adds the failure text as
  `remoteFailure`. For a shared target, a `main` without an upstream is such a
  failure; an upstream not fetched yet is not, because `unclaim` fetches it.
- **Waiting.** Remote Git calls run under the scheduler guard, never under the
  landing guard, so a landing's `unclaim` can wait for another session's remote
  calls while it holds the landing lock.

## Project Ownership

Keep source membership synchronized between `WorktreeCli.vcxproj` and
`.filters`. Shared Windows and coordination code belongs in `Tools/ToolCommon`
and is compiled into both tools. Transient operation claims around shared-tool
consumption use `.agents/scripts/WorktreeCliSessionExclusion.psm1`; bootstrap
incremental-rebuilds the WorktreeCli, AgentHarness, and ThirdParty primary
outputs at each worktree creation or `/reset-worktree`, and best-effort
prebuilds DataPacker Release so new worktrees seed it by verified copy. When
that prebuild is stamped, bootstrap then runs it to re-export the primary game
data; `.agents/skills/compile/references/runtime-data-mode.md`
`## Wrapper bootstrap Shared-data refresh` states when a nonzero exit of that
run stops session setup.
