<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T13:53:04.553Z","dependsOn":[],"tier":2} -->
# Stop recovery from quitting a newly started program

## Context

Release-only recovery frees a harness lock that a stopped run left behind. Its
last step can tell a program to quit that the recovery never checked. This was
found by reading the code; no run has recorded it happening.

The cause is confirmed in the instructions and the script:

- Step 45 of `.agents/skills/agent-harness/references/worker.md`
  `#### Release-only recovery` validates the old run's programs and ends only
  once every one of them is gone.
- Step 46 (`worker.md:775-776`) then runs
  `.agents/skills/agent-harness/scripts/Invoke-HarnessRelease.ps1` with only
  `-AgentHarness` and `-Owner`.
- Without `-OwnedRolesOnly`, the script sends `quit` to the server port and the
  client port, whatever listens there
  (`Invoke-HarnessRelease.ps1:132-166`). The recovered owner still holds the
  lock at that point, so AgentHarness accepts the command.

A program that starts listening on either port after step 45 looked is therefore
told to quit, although nothing proved it belongs to the stopped run.

The same reference already has the right call for this case. Step 39
(`worker.md:684-687`) uses `-OwnedRolesOnly` with no PID for a release while no
role has started under the claim, "because the block could quit another
session's game". Recovery starts no role either, but it skips steps 3-42, so
that rule does not reach it.

## Design

The author recommends adding `-OwnedRolesOnly` to the call in step 46. With no
PID supplied, the script then quits neither port, waits for no process, and
releases the lock. The script needs no change, and its exit codes stay the same,
so step 41 still classifies the result.

Rewrite the step's opening sentence instead of adding a new rule. The bullet
that says step 45 confirmed every validated PID gone can carry the reason: there
is nothing left for this release to quit.

## Critical files

- `.agents/skills/agent-harness/references/worker.md`

## In scope

- `worker.md` `#### Release-only recovery`, step 46: the sentence that lists the
  arguments, and its first bullet.

## Out of scope

- `Invoke-HarnessRelease.ps1` and its result codes.
- Steps 39-45, and which locks recovery may free.
- The release calls in `.agents/skills/agent-harness/references/launch.md`.

## Risk triggers and invariants

Tier 2: an instruction file edit that changes agent behavior
(`.agents/references/risk-tiers.md`).

- Recovery sends `quit` only to programs that step 45 validated.
- Recovery still releases the lock with the owner token from the lock record.

## Acceptance criteria

1. A read of step 46 shows the release call passing `-AgentHarness`, `-Owner`,
   and `-OwnedRolesOnly`, and no PID.
2. A read of `Invoke-HarnessRelease.ps1` shows that this call sends no `quit`
   and still reaches `lock release`.

No game launch is needed.

## Notes

- The line numbers are from the time of writing. The named step decides.
- A program that starts after step 45 now stays open, even if the stopped run
  started it. A later launch refuses while it runs, as `launch.md` `## Launch`
  describes, which is safer than closing a program nobody checked.
