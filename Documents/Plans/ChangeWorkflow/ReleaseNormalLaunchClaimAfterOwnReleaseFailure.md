<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T19:47:18.567Z","dependsOn":[],"tier":2} -->
# Fix: Normal launch leaves its own claim held when the claim script fails to release it

## Context

`.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`, wait loop:
after a successful `lock claim`, the script lists project servers started
without `--agent-port` a second time; when one appeared between the two
listings it releases its own just-taken claim and keeps waiting. When that
`lock release` fails, it ends with `claim.own-release-failed` (exit `1`) and
the lock still held under the result's top-level `owner`.

`.agents/skills/agent-harness/references/worker.md` step 7 routes that code:
first run `lock release --key default --owner '<result owner>'` with the
result's `agentHarness`, then report both results.
`.agents/skills/agent-harness/references/launch.md` `## Normal launch` has no
route for it, so its "Any other non-zero exit" bullet applies: report the
claim result and launch nothing. The lock then stays held under an owner token
no process heartbeats, and the next claim waits on it until its heartbeat is
stale.

Originating gap: Change Workflow Review and resolve correctness, round 3
coherence review of the harness-claim live-owner change. Pre-existing: at
baseline `ac45fe3bb10745228af685ef65db878fbae0e962` the same branch of
`Invoke-HarnessClaim.ps1` returned `claim.failed` with the lock held, and
`## Normal launch` likewise reported it and launched nothing, so it was
outside that change's approved scope.

## Design

Add a `claim.own-release-failed` bullet to `## Normal launch`'s claim-result
routes. The author recommends that it point to worker step 7's
`claim.own-release-failed` handling (release under the result's `owner` with
its `agentHarness`, then report both results to the user) rather than copy the
release command, and launch nothing.

## Critical files

- `.agents/skills/agent-harness/references/launch.md`

## In scope

- `launch.md` `## Normal launch`: the claim-result route bullets after the
  claim command.

## Out of scope

- `Invoke-HarnessClaim.ps1` and its result codes.
- worker.md step 7, already correct for harness runs.
- The Normal-launch pair start and its release block.

## Risk tier and invariants

Tier 2, trigger: one subsystem's tool behavior (the Normal-launch routing of a
harness lock result); no determinism, wire, serialization, threading, or
trust-boundary surface.

Invariant: the release names only the failed result's own `owner` token, so a
lock another owner took is never released.

## Acceptance criteria

- `## Normal launch` routes `claim.own-release-failed` to a release under the
  result's `owner`, reports both results, and launches nothing.
- Live verification setup: the supplied evidence records none (found by code
  review).
