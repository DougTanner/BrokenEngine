<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T17:52:23.929Z","dependsOn":[],"tier":2} -->
# Quit only the run's own role before a relaunch or a build

## Context

During a harness run, worker step 25 closes the run's server or client so that
it can be started again. `/compile` worker step 4 closes them so that a build
can replace their executables. Both send `quit` to the role's port and never
look at which program listens there. If the role has already exited and another
program listens on that port, the other program is told to quit. This was found
by reading the code; no run has recorded it happening.

The cause is confirmed in the current tree:

- `.agents/skills/agent-harness/references/worker.md` step 25 (`:527-543`) has
  one shell call. Its first line sends `quit` with `--port <role port>`. The
  retained PID is used only afterwards, in `Wait-Process` and `Get-Process`.
- `Tools/AgentHarness/AgentHarness.cpp` `ExchangeFramedSocketCommand` sends the
  request to whoever accepts on `127.0.0.1` and that port (`:421-530`). It tests
  who owns the lock, never which process is listening.
- The two PID lines test no start time. If the role has exited and Windows gave
  its PID to another process, the call waits for that process and then reports
  `Role did not exit.`
- `.agents/skills/compile/references/worker.md` step 4, first bullet
  (`:127-129`), tells a session that holds the harness lock to send `quit` with
  its owner token and then wait for its retained PIDs. It asks for no listener
  test and no start time, and gives no shell call. The second bullet
  (`:130-133`) forbids quitting a process the session cannot prove it owns, but
  the first bullet's `quit` goes to a port, so nothing applies that rule to it.

Step 33 (`:612-615`) adds a second effect. After a step 25 quit it reads an exit
with code `0` and no crash report as the quit's expected result. A role that
exited by itself before the `quit` was sent is then reported as quit.

Step 25's reason for not using it before a release, "because the release script
quits both roles itself" (`:530-531`), is no longer exact.
`.agents/skills/agent-harness/scripts/Invoke-HarnessRelease.ps1` closes both
roles, but sends `quit` only to one that is the sole listener on its port. The
advice itself, no separate quit before a release, stays right.

The harness lock keeps other harness runs from starting a game meanwhile. The
program at risk is one started with an agent port outside the lock.

Originating gap: leftovers of the change that made the harness release close
only the run's own programs. Step 25 and `/compile` step 4 were outside that
change.

## Design

The author recommends giving step 25's call the test the release script already
makes in its role matching and `quit` loops. In the one shell call:

1. Get the process by the retained PID, open its handle, and then read its start
   time, so that the PID cannot be reused in between. Compare the start time
   with `startTimeUtc` of the same launch result.
2. No such process, one that has exited, or another start time: the role is
   already gone. Send nothing, say so in the output, and run `Check`.
3. A start time or handle that cannot be read (PowerShell returns `$null` and
   does not throw), or a role that is not the sole listener on its port: send
   nothing and fail the call. Step 25 already sends a role that survives to
   release (step 39), and release waits for it and closes it.
4. Otherwise send `quit` as today, wait up to the same 60 seconds through the
   held handle, fail if the role is still running, and run `Check`.

Add one sentence to the step: when nothing was sent, the exit is not a step 25
quit, so step 33 reports it as an unexpected exit. Reword the reason at
`:530-531` to say that the release script closes both roles itself.

For `/compile` step 4, the author recommends replacing the first bullet's own
`quit` and wait with a pointer to step 25: a session that holds the harness lock
closes each role it started with step 25's call before building. A role that is
already gone does not stop the build. When the call fails, the session does not
build, and reports the failure. The second bullet stays: it still decides about
a target executable that another process holds. Step 25's opening paragraph
then also names a build as a reason to quit a role.

The author prefers a longer shell call to a new script, because the call stays
short and is written only in step 25, where `/compile` step 4 points. A second
mode in `Invoke-HarnessRelease.ps1` is not recommended: that script has one
behavior for every caller, which ends with the lock released, and step 25 must
keep the lock.

## Critical files

- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/compile/references/worker.md`

## In scope

- `.agents/skills/agent-harness/references/worker.md` step 25: its opening
  paragraph, its shell call, the paragraph directly below the call, and one
  sentence for the case in which nothing was sent.
- `.agents/skills/compile/references/worker.md` step 4: its first bullet.

## Out of scope

- Step 14's `quit` during a takeover, which
  `Documents/Plans/ChangeWorkflow/CloseOnlyCheckedProgramsInTakeover.md` covers.
- `Invoke-HarnessRelease.ps1`, `Invoke-AgentHarnessProcessCheck.ps1`, and
  `Tools/AgentHarness/`.
- The short time between the listener test and the send, in which the tested role
  could exit and another program take its port.
- How step 33 classifies the `Check` after a `quit` that was sent.
- The rest of `/compile` step 4, including how it reports a target executable
  held by a process the session cannot prove it owns.

## Risk triggers and invariants

Tier 2: instruction edits that change agent behavior
(`.agents/references/risk-tiers.md`). The `/compile` edit does not reach that
file's Tier 3 trigger for build coordination that can block other sessions: it
only changes how a session closes its own roles before its own build. No lock,
save, replay, or wire format is touched.

- Step 25, also when `/compile` step 4 uses it, sends `quit` only while the
  run's own live process is the sole listener on the role's port.
- Step 25 never stops a process and never releases the lock.
- `/compile` never builds over a target executable that a process still holds.
- `Check` still runs after every exit the step observes.

## Acceptance criteria

Settle 1-4 by running the edited shell call from a script file under `Temp/`,
with stand-ins: an executable in place of AgentHarness that records its
arguments, small loopback listeners on unused ports, and a stand-in for the
process check that records its call. No real lock and no game launch are needed.

1. The PID has exited and another process listens on the port: no `quit` is
   recorded, the other process keeps running, and `Check` is called. Before the
   change, the `quit` is recorded.
2. The PID is alive with another start time: the result is the same as in 1, and
   the call does not wait for that process.
3. The PID and start time match, but the process does not listen, or shares the
   port with another listener: no `quit` is recorded and the call fails.
4. The PID and start time match and the process is the sole listener: one `quit`
   is recorded, and once the process exits, `Check` is called.
5. A read of steps 25 and 33 shows that a role which exited before the `quit` is
   reported as an unexpected exit.
6. A read of `/compile` step 4 shows that its only `quit` is step 25's call,
   that a role already gone does not stop the build, and that a failed call
   does.

No observed run of the wrong `quit` exists, so there is no recorded setup to
repeat.

## Notes

- Line numbers are from the time of writing. The named step or function decides.
