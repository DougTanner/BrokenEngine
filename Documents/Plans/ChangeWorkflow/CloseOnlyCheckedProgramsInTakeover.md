<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T16:38:52.429Z","dependsOn":[],"tier":2} -->
# Close only the checked program when a harness lock is taken over

## Context

Before a harness run takes over or frees the lock of a run that ended, it closes
the game programs that run left open. It checks each program first, but then
sends `quit` to a port, not to the program it checked. Another program that took
the port in between is told to quit instead. This was found by reading the code;
no run has recorded it happening.

The cause is confirmed in the instructions and the tool:

- `.agents/skills/agent-harness/references/worker.md` step 13 (`:263-284`)
  proves each listening process by its executable path and `--agent-port`.
- Step 14 (`:286-296`) then sends `quit` "to every validated listening port".
  Nothing ties the send to the process step 13 checked.
- `Tools/AgentHarness/AgentHarness.cpp` `ExchangeFramedSocketCommand` connects
  to `127.0.0.1` on the port and retries until the `--timeout-ms` deadline
  (`:421-498`), then sends the request to whoever accepted (`:525-528`). It
  tests who owns the lock (`:607`), never which process is listening. The retry
  widens the gap: a checked program can exit and another can start listening
  while the tool is still trying.
- Step 14's fallback stops a remaining process with `Stop-Process -Id`. It holds
  no handle from step 13, so it also relies on the PID still naming the checked
  process.

Three routes run step 14: the takeover steps (step 11), release-only recovery
(step 45), and the `claim.foreign-owner` route in
`.agents/skills/agent-harness/references/launch.md` `## Normal launch`.

The gap is short, and the lock keeps other harness runs from starting a game
meanwhile. The program at risk is one started with an agent port outside the
lock.

Originating gap: a plan audit finding accepted as separate from the change that
stopped the last step of release-only recovery from sending `quit`. That change
left step 14 out of its scope.

## Design

In every option, step 14 keeps its test that the lock still has the old owner,
and stops nothing when the owner changed.

The author recommends the first option under `## Unresolved decisions`: rewrite
step 14 so it stops each process step 13 validated through a handle, and sends
no `quit`. In one shell call, for each process: open the process and its handle,
compare the start time with the one step 13 recorded, confirm the lock owner,
stop the process through that handle, and wait a bounded time for it to exit.
Step 13 then has to record each process's start time.
`Stop-AgentHarnessOrphanScriptProcesses` in
`.agents/scripts/AgentScriptCommon.psm1` (`:1203-1209`) already uses this order
of handle, start time, and `Kill()`. The step gets shorter, because listening
and non-listening processes are then handled the same way.

## Unresolved decisions

How should a takeover close the old run's programs?

- **Stop the checked process directly (recommended).** An instruction edit with
  no new tool code, and no gap remains. The cost is that the old run's programs
  do not exit cleanly: the server writes no exit autosave, and the last log
  lines may be lost. Step 14 already accepts this for a program that does not
  answer `quit`, and the run being closed has ended.
- **Give AgentHarness an expected PID.** A new optional argument makes it check,
  after connecting, that the process on the other end is the expected one, and
  send nothing otherwise. Programs still exit cleanly, and
  `Invoke-HarnessRelease.ps1` could use it too. It adds C++ and an argument for
  an event nobody has seen, and needs the tier derived again.
- **Look at the listener again right before each `quit`.** The smallest edit,
  but it only shortens the gap, because the tool keeps retrying the connection.

## Critical files

- `.agents/skills/agent-harness/references/worker.md`
- Only if the user picks the expected PID:
  `Tools/AgentHarness/AgentHarness.cpp` and `Tools/AgentHarness/AGENTS.md`

## In scope

- `worker.md` `### Ownership and takeover`, step 14, and in step 13 only what
  step 14 needs recorded about each validated process.
- `worker.md` step 45 and `launch.md` `## Normal launch`, only words the step 14
  edit makes untrue.
- Only if the user picks the expected PID: one optional argument in
  `ParseSocketCommandArguments`, its check in `ExchangeFramedSocketCommand`
  between connecting and sending, and its `AGENTS.md` entry.

## Out of scope

- Which holders may be taken over, and which processes step 13 accepts.
- `Invoke-HarnessRelease.ps1`, and the release calls in `launch.md`.
- Step 25's quit of a role the current run started.
- Orphaned launch scripts (step 43).

## Risk triggers and invariants

Tier 2: an instruction file edit that changes agent behavior
(`.agents/references/risk-tiers.md`). Picking the expected PID adds a C++ tool
change, so derive the tier again.

- A takeover closes only processes step 13 validated.
- Nothing is stopped once the lock has another owner.
- A listener that cannot be validated still ends the run as `BLOCKED`.

No determinism, save, replay, pack, or wire format is touched.

## Acceptance criteria

1. A read of steps 13 and 14 shows that nothing is sent or stopped unless it is
   bound to the validated process itself, by its handle and start time or by the
   expected PID check.
2. A trace of this order shows the second program left open: step 13 validates a
   listener, that process exits, and another process starts listening on the
   same port before step 14 acts.
3. Step 14 still confirms the lock owner before it stops a process, and still
   covers validated processes that are not listening.
4. Only if the user picks the expected PID: AgentHarness builds, and with a
   small loopback listener as the peer, a wrong expected PID sends no request
   and the right one does.

No game launch is needed.

## Notes

- Line numbers are from the time of writing. The named step or function decides.
