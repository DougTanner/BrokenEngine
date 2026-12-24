<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T17:57:24.570Z","dependsOn":[],"tier":2} -->
# End a harness run when a running game server blocks its claim

## Context

A harness run can wait forever on a game server the user has open, and nobody
tells the user. `.agents/skills/agent-harness/references/worker.md` step 7, in
its exit `2` bullet (lines 161-166), re-invokes the claim after every
`claim.wait-timeout` "with no limit".

`.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1` returns that one
code for two different blockers, told apart by `message`:

- **A game server started without `--agent-port`** (the `$null -eq $record`
  branch after the wait loop). The message gives `(PID ...)` and
  `currentOwner` is not filled in. Such a server is normally one the user is
  playing on, so it can stay open for hours. No harness server can start beside
  it, because every game's server shares one single-instance mutex.
- **A lock another session holds** (the `$budgetEnded` branch). The message
  gives an owner token. That session releases the lock when it finishes, so
  waiting again is right.

Root cause: the step 7 rule does not tell these apart. A harness `runner` cannot
ask the user anything, so in the first case it keeps waiting while the only
person who can clear the blocker does not know about it.

This was found by reading, not by a run that got stuck. The unlimited rule is
older than the change that found it. That change made the claim wait on every
game project's servers (`Get-NonAgentGameServers`) instead of only the claimed
game's, so the case is now easier to reach. The same change corrected the
`claim.wait-timeout` bullet of
`.agents/skills/agent-harness/references/launch.md` `## Normal launch`: when the
message gives a server PID, the user is asked to close that process before the
claim is re-invoked. The harness run was left as it was, as out of scope.

## Design

These are the author's recommendations, not user decisions.

- In step 7, split `claim.wait-timeout` by `message`. When it gives a server
  PID, first run the result's `agentHarness` with
  `lock release --key default --owner '<owner token>'`, using the run's own
  step 5 token, then end the attempt and return `BLOCKED` with one `Residuals`
  row naming the code and the PIDs. Exit `0` or `2` from the release both mean
  this run holds no lock; the row also reports any other exit. When the message
  gives an owner token instead, re-invoke step 5 with no limit, as today.
  Rationale: ending the run is the only way a `runner` can reach the user. A
  claim with no lost result holds no lock at that point, but one re-invoked
  after a lost result (step 5's `-LostClaim` recovery) may: the lost call may
  have taken the lock under the same token, and the wait loop of
  `Invoke-HarnessClaim.ps1` lists game servers first, so while one runs it
  neither claims nor releases. Without the release, that lock would stay held
  after the run ends. Exit `2` means the lock is absent or held by another
  token, as the comment beside that script's own `lock release` call says, so
  the release is safe in both cases. Calling AgentHarness directly is
  recommended over `Invoke-HarnessRelease.ps1`, which first sends quits to both
  ports and reports an absent lock as an error.
- Correct step 7's "Done when" sentence, which says every
  `claim.wait-timeout` re-invokes step 5.
- In `.agents/skills/agent-harness/SKILL.md` `## Handoff`, beside the
  `claim.owner-unverifiable` user stop, say what main does with that row: ask
  the user to close the named process, then send a new dispatch after their
  reply. Rationale: without it, main could redispatch at once and wait again.

Reading `message` matches how `launch.md` already tells the cases apart, so no
new result code is needed. A limit on the number of re-invokes was considered
and not recommended: it would also end the correct wait on another session's
lock, and would only delay telling the user about the server.

## Critical files

- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/agent-harness/SKILL.md`

## In scope

- `worker.md` step 7: the `claim.wait-timeout` clause of the exit `2` bullet and
  the step's "Done when" sentence
- `SKILL.md` `## Handoff`: the paragraph that says how main handles claim
  residuals, for the server-blocked timeout only

## Out of scope

- `Invoke-HarnessClaim.ps1`: its codes, messages, wait budget and the servers it
  waits on
- `launch.md` `## Normal launch`, already corrected
- The wait on a lock another session holds, and the takeover steps
- Closing or probing the user's server from a harness run

## Risk tier and invariants

Expected Tier 2: an instruction edit that changes agent behavior. A harness run
still never touches a process it does not own, and a wait on another session's
lock still has no limit.

## Acceptance criteria

- Following step 7 with a `claim.wait-timeout` whose message gives a server PID
  releases the lock under the run's own `-Owner` token, accepting exit `2`, then
  ends the run `BLOCKED`, with the PID in `Residuals` and no further claim.
- Following step 7 with a `claim.wait-timeout` whose message gives an owner
  token re-invokes step 5 with no limit.
- `SKILL.md` has main ask the user to close the named process before it
  dispatches the harness again.

The diff settles all three; no build or live run is needed.

## Notes

The supplied evidence records no command sequence that reproduced a stuck run.
