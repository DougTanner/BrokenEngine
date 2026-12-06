<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T19:47:08.534Z","dependsOn":["Documents/Plans/ChangeWorkflow/StopInFlightNativeClaimBeforeRecoveryLockRead.md"],"tier":2} -->
# Re-add automatic recovery of a harness lock stranded under the session's own agent CLI

## Context

Deferred capability: a harness worker that meets a stale lock stranded under
its own agent CLI recovers that lock itself and claims again, instead of
stopping for the user. The harness-claim live-owner change built this and
backed it out at the user's direction during Change Workflow Review and
resolve correctness, round 3.

Current behavior (tracked paths):

- `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`, wait loop:
  once a refused holder's heartbeat is `$StaleHeartbeatSeconds` old, a holder
  whose `session` suffix `|<pid>|<start>` (parsed by `Split-AgentHarnessSession`)
  equals this invocation's own agent CLI (`Get-AgentCliAncestor`) ends the
  wait with `claim.own-session-stranded` (exit `2`), carrying the holder in
  `currentOwner` (`owner`, `session`, `worktree`, `claimedAt`, `heartbeatAt`).
- `.agents/skills/agent-harness/references/worker.md` step 7 returns
  `BLOCKED` with the code and those holder fields for the user; step 11 admits
  takeover steps 12-15 only when the brief records the user directing this
  run to take over that exact `currentOwner.owner`.
- `.agents/skills/agent-harness/references/launch.md` `## Normal launch`
  routes the code the same way.
- `#### Release-only recovery` (worker.md steps 43-46) runs only as a separate
  dispatch after main stopped a worker, keyed on worktree and label, with the
  brief's game and configuration.

Verified removal: the backed-out mechanism was an `Invoke-HarnessRelease.ps1`
recovery mode (`-RecoverWorktree`, `-StrandedOwner`) that the `## When to use`
recovery trigger in `.agents/skills/agent-harness/SKILL.md` invoked for a
stranded owner token. Neither parameter, nor its result codes, nor that
trigger exists in the tree.

Observed failure that led to the back-out: the claim decides "stranded" from
the holder's agent CLI identity, but the recovery it routed to chose what to
stop and free from the worktree, the session label, and the brief's
configuration. Each review round found a holder where the two disagreed: a
Normal-launch holder (the user's games), a holder from another agent CLI, a
holder from another worktree under the same CLI, a holder launched in another
configuration (the lock record carries none, so step 45 would reject its
listener or miss a hung process that is not yet listening), and a recovery run
with no owner token.

## Design

Re-add the capability only keyed on one holder identity, every part taken
from the stranded claim result itself:

1. Admission. The author recommends that worker step 7 route a
   `claim.own-session-stranded` result to automatic recovery only when its
   `currentOwner.worktree` is the adopted worktree (compared as the
   `#### Release-only recovery` opening paragraph directs) and its
   `currentOwner.session` label is not `normal-launch`; every other stranded
   result keeps today's user stop. At most one automatic recovery runs per
   claim entry; a second stranded result stops for the user.
2. Token. The recovery runs steps 43-46 within the same run with
   `currentOwner.owner` as the expected owner: step 44 frees the holder only
   when the record's `owner` equals it, and ends early otherwise, so a holder
   that changed since the claim result is never touched. Step 44's check comes
   too late to protect claim processes: a new harness claim this same agent
   CLI starts while the worker enters recovery can be acquiring or waiting
   when step 43 runs, and the prerequisite Plan's step 43 stops claim
   processes of this run's own agent CLI before step 44 reads the owner. So
   bind every stop on this route to the expected owner before acting. The
   author recommends that step 43 on this route stop only a process proven
   bound to `currentOwner.owner` (an `AgentHarness.exe lock claim` whose
   `--owner` argument equals it), leaving every other claim process running.
3. Configuration and project. The lock record carries neither. The author
   recommends that this route's step 45 accept, inside the adopted worktree,
   the expected server and client executables of every game project
   `Get-AgentGameProjects` (`.agents/scripts/AgentScriptCommon.psm1`) lists in
   every configuration the project hubs map, rather than the brief's, so no
   lock format change is needed. Recording project and configuration in the
   lock record instead would change `AgentHarness.exe` and `Tools/ToolCommon`
   (Tier 3) and is not recommended.
4. After step 46 releases the lock, re-invoke the claim per step 5.
5. Keep the mechanism in the worker prose and existing helpers; the author
   recommends adding no script mode, parameter, or result code, since the
   backed-out script mode is where the identity mismatches accumulated.

## Critical files

- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/agent-harness/SKILL.md`

## In scope

- worker.md step 7's `claim.own-session-stranded` route, and step 11 only
  where it names that code.
- worker.md `#### Release-only recovery`: the opening paragraph and steps
  43-46, only to let them run in-run for an admitted stranded result with an
  expected owner token and the step 45 executable set above.
- SKILL.md `## When to use` and the user-stop paragraph that covers
  `claim.own-session-stranded`, only where they describe this route.

## Out of scope

- `Invoke-HarnessClaim.ps1`, `Invoke-HarnessRelease.ps1`, and every claim
  result code.
- `AgentHarness.exe`, `Tools/ToolCommon`, and the lock record format.
- `launch.md` `## Normal launch`, whose stranded route stays a user stop.
- A stranded holder from another worktree or labeled `normal-launch`.

## Risk tier and invariants

Tier 2, trigger: one subsystem's tool behavior (agent-harness worker routing
and recovery prose); no determinism, wire, serialization, threading, or
trust-boundary surface.

Invariants: automatic recovery touches only a holder whose agent CLI is this
run's own, whose worktree is the adopted worktree, whose label is not
`normal-launch`, and whose owner is the stranded result's `currentOwner.owner`;
every process stop is by exact PID and of a process bound to that owner; a
Normal-launch holder, a foreign holder, a holder whose owner changed, and a
claim not bound to that owner are never touched.

## Acceptance criteria

- A stranded result meeting step 1's admission is recovered and re-claimed
  with no user stop.
- A stranded result from another worktree, labeled `normal-launch`, or whose
  holder's owner changed before step 44 frees nothing and stops for the user
  as today.
- A claim process this agent CLI started that is not bound to
  `currentOwner.owner`, such as a replacement claim begun during recovery,
  is not stopped.
- A stranded holder launched in a configuration other than the brief's has its
  listening and not-yet-listening game processes shut down before release.
- Live verification setup: the supplied evidence records none.

## Notes

- The dependency on the recovery-identity Plan keeps this route from
  re-adding recovery on top of step 43's command-line match and step 44's
  worktree-only holder test.
- The stop-binding requirement in Design step 2 came from the originating
  change's round 4 adversarial review of this Plan's text, deferred at its
  wrap-up; this Plan was unexecuted, so it is no runtime regression.
