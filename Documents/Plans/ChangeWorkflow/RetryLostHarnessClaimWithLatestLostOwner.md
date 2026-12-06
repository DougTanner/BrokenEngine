<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T20:37:41.462Z","dependsOn":[],"tier":2} -->
# Fix: a second lost harness claim receipt retries with the first lost invocation's owner

## Context

`.agents/skills/agent-harness/references/worker.md` step 5, the lost-claim
recovery bullet, has the worker re-invoke a claim whose receipt was lost with
"the identical command, adding each switch it lacks": `-LostClaim`,
`-LostOwner '<token>'` only when captured output of the original invocation
shows `<token>` as its result's top-level `owner`, and `-LastHolder '<token>'`
from this run's latest claim result's `currentOwner.owner`.
`.agents/skills/agent-harness/references/launch.md` `## Normal launch` follows
the same bullet with label `normal-launch`.

Observed gap (coherence review, confirmed by a read-only probe of the
predicate): when the recovery invocation also loses its receipt after
acquiring the lock under a new token and printing that token as its top-level
`owner`, the next retry already carries `-LostOwner`, so "adding each switch it
lacks" keeps the first invocation's token. `Invoke-HarnessClaim.ps1`'s
`-LostClaim` path releases a holder of this worktree and label only when its
`owner` equals `-LostOwner`; otherwise it ends with `claim.lost-uncertain`
(exit `2`, `currentOwner` set) and leaves the lock held. The worker returns
`BLOCKED`; the held claim later goes stale under this agent CLI and ends at
`claim.own-session-stranded`, a user stop. Nothing foreign is released.

The same bullet also restates which results supply each token, which the
`-LostClaim`, `-LostOwner`, and `-LastHolder` parameter comment in
`.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1` already states
(progressive-disclosure review, duplication).

Originating gap: Change Workflow Review and resolve correctness, round 4
coherence and progressive-disclosure reviews of the harness-claim live-owner
change, deferred at its wrap-up. Not a regression: baseline
`d2d7902ff23735ca1cbc7a22a6ad7bc5f5322f2f` had no lost-receipt handling, and a
lost call was re-invoked and took over its own leftover claim once that claim
went stale.

## Design

The author recommends:

1. State the token rule once, in the `Invoke-HarnessClaim.ps1` parameter
   comment: `-LostOwner` is the top-level `owner` printed by the latest
   invocation whose result was lost, replacing any earlier value, and is kept
   unchanged when that latest invocation printed none (it may not have
   released the earlier holder). A retry where the latest invocation released
   the earlier holder and took a new one without printing it still ends with
   `claim.lost-uncertain`, which stays safe.
2. Rewrite worker.md step 5's lost-claim bullet to re-invoke with
   `-LostClaim`, `-LostOwner`, and `-LastHolder` set as that parameter comment
   directs, citing it instead of restating which output supplies each token;
   keep the "never from its `message` or `currentOwner`" guard if the comment
   does not carry it.

## Critical files

- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`

## In scope

- worker.md step 5: the "Lost-claim recovery after a host timeout" bullet's
  re-invocation sentence.
- `Invoke-HarnessClaim.ps1`: the parameter comment above `-LostClaim`,
  `-LostOwner`, and `-LastHolder`.

## Out of scope

- `Invoke-HarnessClaim.ps1` code, including the `-LostClaim` release and
  `claim.lost-uncertain` tests.
- `Get-AgentHarnessClaimProcesses` and its decoding.
- `launch.md` `## Normal launch`, which already defers to worker step 5.

## Risk tier and invariants

Tier 2, trigger: one subsystem's tool behavior (which token the harness
lost-claim retry passes); no determinism, wire, serialization, threading, or
trust-boundary surface.

Invariants: `-LostOwner` names only a token a lost invocation of this run
printed as its top-level `owner`, never one from `message` or `currentOwner`;
`-LostClaim` never releases a holder whose owner differs from `-LostOwner`.

## Acceptance criteria

- After two consecutive lost receipts where the second invocation printed a
  new top-level `owner` and holds the lock, the next retry passes that token
  as `-LostOwner`, releases that claim, and claims again instead of ending
  with `claim.lost-uncertain`.
- worker.md step 5 names no result field that supplies a token beyond citing
  the parameter comment.
- Live verification setup: the supplied evidence records none (found by code
  review and a read-only predicate probe).
