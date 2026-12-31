<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T16:38:57.427Z","dependsOn":[],"tier":2} -->
# Stop a leftover launch script before harness recovery frees the lock

## Context

Release-only recovery cleans up after a harness run that was stopped: it closes
the run's programs and frees the lock. It stops a claim script the run left
behind, but not a launch script. A launch script that is still waiting could
start a game after the recovery has looked. This was found by reading the code;
no run has recorded it happening.

Confirmed in the current tree:

- `.agents/skills/agent-harness/references/worker.md` step 43 (`:734-743`) calls
  `Stop-AgentHarnessOrphanClaimProcesses`. That function gets its candidates
  from `Get-AgentHarnessClaimProcesses`, which lists only command lines that
  name `Invoke-HarnessClaim.ps1` (`.agents/scripts/AgentScriptCommon.psm1`
  `:1122-1123` and `:1145`).
- Step 45 validates game processes, so a launch script that has started no game
  yet is not seen there either.
- `.agents/skills/agent-harness/scripts/Invoke-HarnessLaunch.ps1` can wait in
  `Wait-AgentNamedMutexAbsent` for a running game to exit (`:245`), for up to
  `$NamedMutexWaitSeconds`. It refreshes the lock heartbeat right after
  (`:246`), then compares the data and starts the game (`:302`). It does not
  test the lock again before the start.
- Step 45 itself can end that wait, because closing the old game frees the
  mutex. The lock is still held under the old owner then, so the heartbeat
  passes. Step 46 frees the lock without closing what the script then starts.

The result would be a game that no lock covers. The next claim gives the lock
back and waits while a game's mutex exists
(`.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1:345-363`), ending
each wait with `claim.wait-timeout`, which worker step 7 answers by claiming
again with no limit. Harness runs would wait until someone closes the game.

The heartbeat at `:246` limits this: a script that reaches it after step 46
freed the lock starts nothing.

Not confirmed: whether stopping a harness worker leaves its launch script
running. What points to it:

- On 2026-12-31 the Claude Code host moved a 200-second foreground script of a
  subagent to the background after 180 seconds, and the script ran to its end.
  A launch can take longer than that: the mutex wait plus the readiness wait
  (`$PingTimeoutSeconds`).
- Step 43 exists because a claim script, run the same way, was expected to
  outlive its worker.

Originating gap: a leftover found while preparing the change that stopped the
last step of release-only recovery from sending `quit`. Step 43 was outside that
change.

## Design

First confirm the root cause with `/external-diagnose-bug`. Use a harmless
script that only sleeps, never a game launch. For each way a session can stop a
worker, check whether a script the worker runs in the foreground, and one the
host already moved to the background, is still running afterwards.

- If a script can stay running, make the fix below.
- If no way of stopping a worker leaves a script running, change nothing, record
  the result, and complete this Plan with no change.

The author recommends this fix: let step 43's call also stop
`Invoke-HarnessLaunch.ps1` processes whose `-RepositoryRoot` is the adopted
worktree, under the rules it already applies to claim scripts: it leaves out the
caller and its ancestors, skips a process under another live agent CLI, and
compares the start time through a held handle before `Kill()`. Step 43 runs
before the lock is read and before step 45 looks, so a game the script had just
started is still found there.

Reuse the command-line parsing in `Get-AgentHarnessClaimProcesses`, and mind two
differences:

- A launch call carries no `-Session`, which that function requires today.
- `Invoke-HarnessClaim.ps1` `-LostClaim` uses the function (`:308`) to find a
  running claim, so its result there must keep listing claim scripts only.

A fix inside `Invoke-HarnessLaunch.ps1`, such as a second heartbeat right before
the start, would only shorten the gap, because the lock is still held until
step 46.

If the investigation points to a fix outside `## In scope`, bring it back for
re-planning.

## Critical files

- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/skills/agent-harness/references/worker.md`

## In scope

- The root-cause investigation `## Design` states.
- `AgentScriptCommon.psm1`: `Get-AgentHarnessClaimProcesses`,
  `Stop-AgentHarnessOrphanClaimProcesses`, and their names in the export list
  and at their callers if a rename is needed.
- `worker.md` `#### Release-only recovery`, step 43.

## Out of scope

- Steps 44-46, and which locks recovery may free.
- `Invoke-HarnessLaunch.ps1` and how long it waits.
- The takeover steps 11-15.
- `Invoke-NormalLaunch.ps1`, which starts the game for the user.
- Keeping a long claim in the foreground, which
  `Documents/Plans/ChangeWorkflow/KeepHarnessClaimInForeground.md` covers.

## Risk triggers and invariants

Tier 2: one subsystem's tool behavior, plus an instruction edit that changes
agent behavior (`.agents/references/risk-tiers.md`). Escalate if the fix changes
who may hold or take the lock.

- Recovery stops no script of another worktree or of another live agent CLI.
- Recovery stops no launch the user asked for.
- `-LostClaim` keeps the result it has today.

## Acceptance criteria

1. The investigation states, for each way of stopping a worker, whether the
   script kept running, with the command that showed it.
2. If a fix was needed: with a stand-in script named `Invoke-HarnessLaunch.ps1`
   that only sleeps, started for the adopted worktree and left with no agent CLI
   above it, step 43's call stops it and reports its PID. The same script
   started for another worktree path keeps running.
3. If a fix was needed: `Get-AgentHarnessClaimProcesses`, as `-LostClaim` calls
   it, does not list that stand-in script.
4. The static-checks runner, invoked as the Run targeted pre-review checks step
   in `.agents/references/change-workflow.md` documents it, reports every row
   the change triggers passing.

No observed run exists, so there is no recorded setup to repeat. No game launch
is needed.

## Notes

- Line numbers are from the time of writing. The named function or step decides.
