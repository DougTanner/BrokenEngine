<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T02:14:46.521Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/agent-harness — no wait for another game client to exit

## Context

Only one game client or ModelViewer can be open per Windows session, because
they share a named mutex. Three `/next-plan` runs met that mutex held by another
session's short-lived client and lost a runner dispatch each time:

- 2026-12-23, `claude/6a016ffa-0030-4941-a0f7-a043048ca0b6`:
  `Invoke-HarnessLaunch.ps1` refused the server launch with
  `launch.client-running` after a passing claim, because another session's
  ModelViewer briefly held the mutex. The runner released the lock and returned
  0 of 1 criteria after 344 s; a second dispatch had to claim the lock again.
- 2026-12-23, `claude/efa1885e-24e9-4996-b8e2-30d1e32873e8`: a ModelViewer
  capture ended with `capture.mutex-held`. Main tried a shell polling loop,
  which `Invoke-PreToolUseHook.ps1` rejected, then waited on the holder's
  process and dispatched the runner again.
- 2026-12-23, `claude/f4be5d6f-02b6-4ad9-a50f-2124de4d1dbe`:
  `Invoke-ModelViewerCapture.ps1 -Flight` ended with `capture.mutex-held`; two
  runner dispatches returned 0 of 2 criteria and a third was sent to wait.

Cause, confirmed in the current scripts: each one tests the mutex once with
`Test-AgentNamedMutexExists` (`.agents/scripts/AgentScriptCommon.psm1`) and
exits at once when it exists. `Invoke-ModelViewerCapture.ps1` does so just
before it starts the viewer; `Invoke-HarnessLaunch.ps1` does so for its own
role's game name and, on a first server launch, for the client and ModelViewer
names. `references/launch.md` `## Launch` and `references/model-viewer.md`
`## Capture` then route the refusal straight to `BLOCKED`. The harness lock does
not prevent the overlap, because a ModelViewer capture takes no lock.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction, while the
`Landing ref` line names a ref whose tree contains this Plan:

- Client: claude
- Conversation session ID: b0019711-eaf2-4c27-a99c-c6143a20711c
- Worktree/branch UUID: 6a016ffa-0030-4941-a0f7-a043048ca0b6
- Session branch: claude/6a016ffa-0030-4941-a0f7-a043048ca0b6
- Worktree:
  .claude\worktrees\BrokenEngine\6a016ffa-0030-4941-a0f7-a043048ca0b6
- Landing ref: claude/6a016ffa-0030-4941-a0f7-a043048ca0b6. Worktree reuse moves
  this branch, so resolve it to the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  omitting `<ref>` when it is gone or prints nothing. Review that commit only
  when its diff is limited to the observing session's files.
- Run the review before /cleanup-worktrees removes the worktree recorded above.

## Design

First confirm the cause above still holds in the current tree. Only when the
transcript is genuinely needed, run `/next-plan-review <review ref>` in bounded
friction mode in a new session, supplying the client and conversation session ID
above. If the fix proves to lie outside `## In scope`, surface it for
re-planning instead of widening scope.

Recommended fix: have the two scripts wait a bounded time for the mutex to
disappear before they refuse. A script wait needs no agent judgment and no extra
dispatch, and the hook already forbids an agent's own polling loop.

- Add one function beside `Test-AgentNamedMutexExists` that polls it for a list
  of names until none exists or one fixed time limit passes, and returns the
  name still held, or nothing. The limit is one constant next to it.
- `Invoke-ModelViewerCapture.ps1` calls it in place of its single test, before
  `$clock` starts, so the wait does not use up the capture's own time.
- `Invoke-HarnessLaunch.ps1` calls it once for every name it now tests, so
  several names share one limit. Move this block above the
  `Compare-AgentSharedDataRecord` call, so the data is still compared right
  before the game starts, as the script's header comment assumes. It stays after
  the Baseline action, which a refused launch must already have run.
- On timeout both keep their present codes and exit values, and the message adds
  that the wait ran out. The `BLOCKED` routes in the two references then stay
  correct unchanged.

Recommended limit: 240 seconds, for three reasons. It outlasts an ordinary
capture. A flight capture that waits the whole time, then uses all of
`$CaptureTimeoutSeconds` and `$CloseTimeoutSeconds`, still ends inside the 600
second host limit for one call. And it is shorter than `$StaleHeartbeatSeconds`
in `Invoke-HarnessClaim.ps1`, so the lock held during a launch wait does not go
stale from the wait alone.

`Wait-HarnessReceipt.ps1` waits for a launch result on Antigravity CLI, and its
default time must now exceed the mutex limit plus `$PingTimeoutSeconds`. Raise
that default, and correct the sentence in `references/launch.md` that states
what it exceeds.

A user's own game that stays open still ends in `BLOCKED`, only later. That is
accepted: the scripts cannot tell it from a short capture.

## Critical files

- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/skills/agent-harness/scripts/Invoke-HarnessLaunch.ps1`
- `.agents/skills/agent-harness/scripts/Invoke-ModelViewerCapture.ps1`
- `.agents/skills/agent-harness/scripts/Wait-HarnessReceipt.ps1`
- `.agents/skills/agent-harness/references/launch.md`
- `.agents/skills/agent-harness/references/model-viewer.md`

## In scope

- Cause confirmation as `## Design` states.
- `AgentScriptCommon.psm1`: the wait function, its limit constant, and its
  export.
- `Invoke-HarnessLaunch.ps1`: the named-mutex block, its place before the data
  comparison, its messages, and the comments that describe them.
- `Invoke-ModelViewerCapture.ps1`: the mutex test, its message, and its comment.
- `Wait-HarnessReceipt.ps1`: the `$TimeoutSeconds` default.
- `launch.md` `## Launch`: the refusal paragraph and the receipt-timeout
  sentence. `model-viewer.md` `## Capture`: the `capture.mutex-held` text. Only
  where the wait makes the words untrue.

## Out of scope

- `Invoke-NormalLaunch.ps1`, which starts the game for the user and should
  report a running game at once.
- The harness lock, `Invoke-HarnessClaim.ps1`, and having ModelViewer take the
  lock.
- The single-instance policy in `Engine/` and `Projects/`.
- Stopping or signaling the process that holds the mutex.
- Any transcript path or transcript text in the repository.

## Risk tier and invariants

Tier 2: the fix changes how two harness scripts behave, which is scoped tool
behavior in `.agents/references/risk-tiers.md` `### Risk tiers`. It touches no
engine threading, wire, save, or build coordination.

- Both scripts still print exactly one JSON object with their present schema and
  codes.
- Nothing opens the mutex except to test that it exists, so a waiting script
  never keeps a real game from starting.

## Acceptance criteria

The incident evidence records no step sequence for reproducing the overlap.
Hold the mutex from a separate PowerShell process that creates
`[Threading.Mutex]::new($true, 'Broken Engine Sandbox')`, keeps it for the stated
time, and exits.

1. With the mutex held for about 20 seconds, `Invoke-ModelViewerCapture.ps1`
   as `model-viewer.md` `## Capture` documents it waits, then ends with `ok`.
2. With the mutex held for about 20 seconds after a passing claim, a first
   server launch as `launch.md` `## Launch` documents it waits, then ends with
   `ok`.
3. With the mutex held past the limit, each script starts nothing and ends with
   exit `2` and its present code, `capture.mutex-held` or
   `launch.client-running`.
4. The static-checks runner, invoked as the Run targeted pre-review checks step
   in `.agents/references/change-workflow.md` documents it, reports every row
   the change triggers passing.
