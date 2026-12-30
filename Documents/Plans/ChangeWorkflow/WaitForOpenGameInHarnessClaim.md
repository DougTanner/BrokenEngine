<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-30T00:24:00.840Z","dependsOn":[],"tier":2} -->
# Make harness runs wait for an open game instead of asking the user

## Context

The user, verbatim: "Edit the skill to do this automatically, you should never
halt and ask permission to start the client/server", and "you'll need to wait or
queue on the other session active right now". In a later directive for live game
tests, verbatim: "Never take over another session's lock or close its game or
server."

On 2026-12-29 a harness claim ended at once with `claim.game-server-running`,
and main stopped to ask the user to close a game server. That server had already
closed. The run's record names no setup beyond an open server that was started
without `--agent-port`.

The cause is confirmed in the code at commit 8d9cae35f:

- `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1` lists such
  servers with `Get-NonAgentGameServers` (lines 195-199) before each claim
  attempt and after a successful one (lines 364-376).
  `Complete-GameServerRunning` (lines 98-113) then releases the lock and ends
  the script instead of waiting.
- `.agents/skills/agent-harness/SKILL.md:200-202` makes that result a user stop.
  `references/worker.md:202-206` and `references/launch.md:331-332` in the same
  skill do the same, and `SKILL.md:35-40` sends main to the user for it too.

Related behavior today:

- Another session's lock already waits. The loop polls every `$PollMilliseconds`
  until `$WaitBudgetSeconds` ends the call with `claim.wait-timeout`, and the
  worker claims again with no limit (`worker.md:161-163`).
- The claim does not look at an open client or ModelViewer. It passes, and
  `Invoke-HarnessLaunch.ps1:240-252` then waits `$NamedMutexWaitSeconds` and
  refuses with `launch.<role>-running` or `launch.client-running`, another
  result `SKILL.md:38-40` has main take to the user. Commit 8855d700c counted 39
  refused launches and captures from 2026-12-07 to 2026-12-23.
- A ModelViewer capture has the same gap. It takes no harness lock, waits the
  same limited time, and ends with `capture.mutex-held`
  (`Invoke-ModelViewerCapture.ps1:546-549`), which `model-viewer.md:72-73` turns
  into a `BLOCKED` criterion while a client or viewer stays open.

The server stop came from commit 383d8f903, because a waiting run cannot itself
tell the user what it waits for. Hours earlier, commit 08df2922f had the claim
wait for such a server without holding the lock.

## Unresolved decisions

The user was shown these three options and has not picked one. Ask before any
edit. `## Design` describes Option 1.

- **Option 1 (recommended): wait before claiming.** The claim script waits,
  without holding the lock, until no other game client, server, or ModelViewer
  is open, then claims. A game opened between the claim and the launch makes the
  run release and start over without asking. It is the smallest change, leaves
  the lock free for others while it waits, and makes the claim and the launch
  test the same thing. Its cost is that late start over.
- **Option 2: claim first, keep the lock, and wait at each launch** with the
  existing `Wait-AgentNamedMutexAbsent` in
  `.agents/scripts/AgentScriptCommon.psm1`. This also covers games opened late
  and ModelViewer captures. It holds the lock for as long as the user plays,
  and the lock counts as abandoned without a timely heartbeat: one call of that
  function is kept shorter than `$StaleHeartbeatSeconds` for this reason, so a
  longer wait needs repeated calls with heartbeats between them.
- **Option 3: give agent-launched games their own single-instance names and
  ports** (`Engine/Source/LaunchOptions.h`) so they run beside the user's game.
  It needs engine changes and an exception to the rule of one client and one
  server in `Engine/Source/AGENTS.md` `## Crash Reporting`. Normal launches and
  runs that use other machines still need a wait.

If the user picks Option 2 or 3, rewrite `## Design`, both scope sections, the
acceptance criteria, and the tier for that option, and review the result before
implementing it. Option 3 reaches the engine and the harness, so expect Tier 3.

## Design

These are the author's recommendations for Option 1. Only the quotes in
`## Context` are the user's words.

### Claim script

In `Invoke-HarnessClaim.ps1`:

1. Remove `Get-NonAgentGameServers`, `Complete-GameServerRunning`, and the code
   `claim.game-server-running`.
2. In the wait loop, once this call holds the lock, test both single-instance
   names with the existing `Get-AgentInstanceMutexName` and
   `Test-AgentNamedMutexExists`. When neither exists, pass as today. When either
   exists, release the lock under this call's own token, sleep, and poll again
   under the same `$WaitBudgetSeconds`. Release exit `2` still means this call
   holds no lock, and any other release failure still ends with
   `claim.own-release-failed`.
3. Test both names with `-ServerOnly` too, because the first server launch waits
   for the client name in every case (`launch.md:81-82`).
4. When the limit ends while a program is open, end with `claim.wait-timeout`, a
   `message` naming the kind of program, and a null `currentOwner`. The existing
   rule then claims again with no limit.
5. Leave the branch for a lock another owner holds, and every result it reaches,
   as it is.
6. Correct the comments that describe the removed stop: the header, the
   `$WaitBudgetSeconds` comment, and the comment above the loop.

Taking the lock before the test keeps a dead session's leftover harness server
from hiding that session's lock from the takeover result. The lock is held only
for the length of one test. Every documented reclaim follows a release that quit
the run's own game, so a run does not wait for its own programs.

### Instructions

All files are in `.agents/skills/agent-harness/`.

- `SKILL.md` `## When to use`, the user-launch bullet: run the later step, and
  ask the user only when `/compile` reports a program still live. A harness
  claim waits by itself until no game client, server, or ModelViewer is open.
  When dispatching one, main tells the user once that the run starts when the
  open game is closed. That is a statement, not a question, and it answers the
  reason commit 383d8f903 gave.
- `SKILL.md` `## Handoff`: add a launch refusal naming an open game or
  ModelViewer to the residuals routed "with no user stop". It routes a new
  harness dispatch for the criteria still unsettled. Delete the
  `claim.game-server-running` sentence.
- `references/worker.md` step 7, the "User stops" bullet: delete the
  `claim.game-server-running` clause.
- `references/launch.md` `## Normal launch`: delete the
  `claim.game-server-running` bullet. The `claim.wait-timeout` bullet then
  covers an open game. When `launchError` reports a running game, claim again
  once the lock is released. Every other launch failure is still reported with
  no new claim.
- `references/model-viewer.md` `## Capture`: on `capture.mutex-held`, run the
  same capture again with a fresh app-data path and no limit, as
  `claim.wait-timeout` does, instead of ending the criterion `BLOCKED`. Each
  call already waits inside the script, so no polling is added.

The refusal route in `launch.md` `## Launch` stays: the worker releases, marks
the unsettled criteria `BLOCKED`, and returns. Main then dispatches again
without asking, and the new claim waits.

### Stops that stay

`claim.owner-unverifiable` and `claim.own-session-stranded` still ask the user,
who has been told so. They ask whether to take another run's lock, not whether
to start the game.

## Critical files

- `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`
- `.agents/skills/agent-harness/SKILL.md`
- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/agent-harness/references/launch.md`
- `.agents/skills/agent-harness/references/model-viewer.md`

## In scope

Nothing is edited until the user picks an option. With Option 1:

- `Invoke-HarnessClaim.ps1`: the two functions and the result code named for
  removal, the wait loop and its time-limit result, and the three comments.
- `SKILL.md`: the user-launch bullet of `## When to use`, and in `## Handoff`
  the no-user-stop residual paragraph and the `claim.game-server-running`
  sentence.
- `worker.md` step 7: the "User stops" bullet.
- `launch.md` `## Normal launch`: the `claim.game-server-running` bullet and the
  sentence on a running game's `launchError`.
- `model-viewer.md` `## Capture`: the `capture.mutex-held` clause.

## Out of scope

- Closing, probing, or stopping a program the harness did not start.
- The two takeover stops, `-TakeoverOwner`, worker steps 11-15, and release-only
  recovery.
- `Invoke-HarnessLaunch.ps1`, `Invoke-NormalLaunch.ps1`,
  `Invoke-ModelViewerCapture.ps1`, `AgentScriptCommon.psm1`, `AgentHarness.exe`,
  and the lock record.
- The refusal route in `launch.md` `## Launch`.
- `/compile` contention, which asks about a locked build output.
- A first-come order between waiting sessions, and a total wait limit.
- Engine code, and running two clients or two servers side by side.

## Risk triggers and invariants

Tier 2: one subsystem's tool behavior, plus instruction files that change agent
behavior (`.agents/references/risk-tiers.md`).

- The claim result keeps its schema, fields, and exit codes. One code
  disappears, and `claim.wait-timeout` carries a null `currentOwner` when an
  open program was the blocker.
- A claim that passes holds the lock, and neither single-instance name existed
  when it was tested.
- A waiting claim never touches an open program or another owner's lock.
- Waiting has no total limit, and each call ends within its own.

## Acceptance criteria

Criteria 1 to 3 run the edited claim script from the worktree root, after a
`/compile` of the TestGame Debug client and server, with
`-Session 'wait-check' -Project 'TestGame' -Key 'harness-wait-check'` and a new
GUID as `-Owner`. The private key leaves the real slot alone. The driver holds a
name with `[Threading.Mutex]::new($false, '<name>')` in a child process. While
it does, no real game of that kind can start on the machine, so keep the holds
short and start them only when no game is open.

1. **An open program is waited for.** A child process holds
   `Broken Engine Client` for 60 seconds while the claim runs; repeat with
   `Broken Engine Server`. The claim ends after the child, with exit `0`, code
   `ok`, and more than one attempt in `message`. Release the key afterward; the
   release exits `0`. The unedited script tests neither name and passes on its
   first attempt.
2. **One call's limit.** Copy the edited script to
   `Temp/HarnessWaitCheck/a/b/`, a depth at which its module path still
   resolves, and set `$WaitBudgetSeconds` to 10. Run it while a child process
   holds `Broken Engine Client` for 90 seconds. It ends with exit `2`, code
   `claim.wait-timeout`, a `message` naming an open client or ModelViewer, and a
   null `currentOwner`. `lock status --key harness-wait-check` then shows the
   lock not held.
3. **Another session's lock is waited for.** With neither name held, one claim
   under GUID A holds the private key. Start a second under GUID B and release A
   20 seconds later. B ends after that release with exit `0`, code `ok`, and
   more than one attempt. Release B.
4. **No instruction asks before starting.** A search of `.agents/`, `.codex/`,
   `.claude/agents/`, `Tools/`, `Projects/`, and root `AGENTS.md` finds neither
   `game-server-running` nor `Get-NonAgentGameServers`. A read of the edited
   sections and of `launch.md` `## Launch` shows that every route for an open
   game, an open ModelViewer, or another live session's lock waits, claims
   again, runs again, or dispatches again. The two takeover codes, a takeover
   that itself ends `BLOCKED`, and `/compile` contention stay as they are.
5. **Takeover rules kept.** The diff leaves the staleness test, the liveness
   test, `-TakeoverOwner`, and the results `claim.foreign-owner`,
   `claim.owner-unverifiable`, and `claim.own-session-stranded` unchanged, and
   nothing in it stops a process.

## Notes

- A program left open with no lock, such as a hidden viewer whose capture script
  was killed, is waited for until someone closes it. Today a refusal reports it.
  With Option 1 only main's one statement points to it.
- The claim compares Shared data before it waits, so data that changes during a
  long wait is still caught only at the launch, as `shared-data.changed`. That
  result already routes to `/compile` without asking the user.
- The existing takeover of a lock whose owning session has ended
  (`claim.foreign-owner`, worker steps 11-15) is unchanged here. The user's
  "Never take over another session's lock" was given for live game tests, and
  whether it should also end that takeover was not asked. Ask it together with
  the option choice; a yes is a separate change to those steps.
