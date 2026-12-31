<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T16:39:02.508Z","dependsOn":[],"tier":2} -->
# Quit only this run's own programs in the normal harness release

## Context

At the end of a harness run, the release block closes the run's server and
client and frees the lock. When one of them has already exited, the block still
sends `quit` to that program's port. If another program listens there, it is
told to quit although nothing showed it belongs to the run. This was found by
reading the code; no run has recorded it happening.

The cause is confirmed in the current tree:

- The release block in `.agents/skills/agent-harness/references/launch.md`
  `## Launch` (`:142-180`) leaves out the PID of a role that never started, has
  exited, or whose process name or start time does not match (`:158-167`). It
  then calls `Invoke-HarnessRelease.ps1` without `-OwnedRolesOnly` (`:174`).
- `.agents/skills/agent-harness/scripts/Invoke-HarnessRelease.ps1` tests the
  listener only under `-OwnedRolesOnly` (`:135-155`). Otherwise it sends `quit`
  to the server port and the client port in every case (`:156-158`), also for a
  role with no PID.
- With a PID supplied, the same send still goes to the port. A role that is
  alive but not listening can so have its `quit` go to another listener.

The instructions already know the hazard: worker step 39 (`worker.md:681-690`)
sends a release with no started role to the `-OwnedRolesOnly` call "because the
block could quit another session's game". That exception does not cover a role
that started and then exited, such as after a crash.

Originating gap: a leftover found while exploring options for the change that
stopped the last step of release-only recovery from sending `quit`. The release
calls in `launch.md` were outside that change.

## Design

Adding `-OwnedRolesOnly` to the block's call is not enough. Under that switch
the script skips a role that is alive but not listening, neither waiting for it
nor stopping it (`Invoke-HarnessRelease.ps1:149-153` and `:173`), and then frees
the lock. A hung game would stay open, and the next harness claim would wait for
it.

The author recommends fixing the script, so no caller has to remember a switch:

1. Without `-OwnedRolesOnly`, send `quit` for a role only when its supplied PID
   is the only listener on its port. Otherwise send nothing and add the same
   `not quit` entry to `quits` that the switch adds today.
2. Keep the rest of that mode: every supplied PID is still waited on, stopped if
   it survives, and keeps the lock held if it cannot be stopped.
   `$quitRoles` limits that list today, so a supplied PID must stay on it even
   when no `quit` was sent.
3. In the `launch.md` block, stop leaving out a live process whose start time
   matches the launch result only because its name differs. On 2026-12-23 a
   runner filled in the role name without the Debug suffix, and the PID was left
   out. Today the `quit` sent by port hides that mistake; after point 1 the game
   would stay open. PID and start time already prove the identity, as they do
   under `-OwnedRolesOnly`. Keep the name test for a process whose handle or
   start time cannot be read, where it tells a reused PID from this run's role.

Correct the script's header comment and the sentence in `launch.md` that says
the block "quits both ports", since both become untrue.

## Critical files

- `.agents/skills/agent-harness/scripts/Invoke-HarnessRelease.ps1`
- `.agents/skills/agent-harness/references/launch.md`
- `.agents/skills/agent-harness/references/worker.md`

## In scope

- `Invoke-HarnessRelease.ps1`: the header and parameter comments, the loop that
  sends `quit`, and the loop that builds `$tracked`.
- `launch.md` `## Launch`: the identity tests inside the release block, and the
  words about quitting both ports.
- `worker.md` step 39: only the reason that becomes untrue.

## Out of scope

- What `-OwnedRolesOnly` does, and the calls that pass it.
- The script's result codes and exit codes.
- The short time between the listener test and the connection, in which the
  tested program could exit and another take its port.
- Takeover and recovery (worker steps 11-15 and 43-46).
- `Tools/AgentHarness/`.

## Risk triggers and invariants

Tier 2: one subsystem's tool behavior, plus an instruction edit that changes
agent behavior (`.agents/references/risk-tiers.md`). The lock record and its
ownership test stay as they are.

- A release sends `quit` only where this run's own live process is the listener.
- The lock is freed only when every supplied PID is gone.
- A role of this run that is alive but not listening is still stopped.

## Acceptance criteria

Settle 1-4 by running the script with stand-ins: an executable in place of
AgentHarness that records its arguments and exits `0`, and small loopback
listeners on unused ports passed as `-ServerPort` and `-ClientPort`. No real
lock and no game launch are needed.

1. With no PID for a role and another process listening on its port, no `quit`
   is recorded for that port, and the lock release is still reached. Before the
   change, the `quit` is recorded.
2. With a supplied PID that is alive but not listening while another process
   listens on its port, no `quit` is recorded, the supplied process is stopped,
   the other process keeps running, and the lock release is reached.
3. With a supplied PID that is the only listener on its port, the `quit` is
   recorded as before.
4. With `-OwnedRolesOnly`, the recorded calls and the result for these setups
   are the same as before the change.
5. A read of the `launch.md` block shows that a live process with the matching
   start time is passed whatever name was filled in, and that a process that has
   exited or has another start time is still left out.

No observed run of the wrong `quit` exists, so there is no recorded setup to
repeat.

## Notes

- Line numbers are from the time of writing. The named block or loop decides.
