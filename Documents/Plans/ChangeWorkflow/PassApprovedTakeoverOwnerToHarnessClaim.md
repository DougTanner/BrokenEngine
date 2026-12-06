<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T19:47:28.862Z","dependsOn":[],"tier":2} -->
# Pass the user-approved takeover owner to the harness claim script

## Context

A takeover of a holder the claim script cannot clear on its own is decided in
instruction text today:

- `.agents/skills/agent-harness/references/worker.md` step 11 admits takeover
  steps 12-15 for a fresh `claim.foreign-owner` result, or for a fresh
  `claim.owner-unverifiable` or `claim.own-session-stranded` result only when
  its `currentOwner.owner` equals the owner token the brief records the user
  directing this run to take over.
- `.agents/skills/agent-harness/references/launch.md` `## Normal launch`
  re-invokes the claim on that direction and runs the `claim.foreign-owner`
  route on a result step 11 admits.

`.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1` already
classifies those holders at the end of its wait (`$ownerUnverifiable`,
`$ownSessionStranded`) and holds the holder's `owner`, so the comparison step
11 makes by hand is one a program can decide.

Originating gap: Change Workflow Review and resolve correctness, round 3
progressive-disclosure review of the harness-claim live-owner change (an
instruction-change finding, Medium), accepted as a separable deferral.

## Design

The author recommends:

1. Add an optional `-TakeoverOwner '<token>'` parameter to
   `Invoke-HarnessClaim.ps1`. When the wait would end with
   `claim.owner-unverifiable` or `claim.own-session-stranded` and the holder's
   `owner` equals it, end with `claim.foreign-owner` instead, the result step
   11 already admits, with a message naming the user-approved takeover. Adding
   no new code keeps one takeover route.
2. worker.md step 11 then admits only `claim.foreign-owner`; the brief's
   user-approved token is passed as `-TakeoverOwner`; step 7's routes and
   `## Normal launch`'s re-invocation bullet name the parameter instead of the
   comparison.

## Critical files

- `.agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1`
- `.agents/skills/agent-harness/references/worker.md`
- `.agents/skills/agent-harness/references/launch.md`

## In scope

- `Invoke-HarnessClaim.ps1`: the parameter block, header comment, and the
  final result selection after the wait loop.
- worker.md steps 5 (claim command line), 7 (routes for the two codes), and
  11.
- `launch.md` `## Normal launch`: the `claim.owner-unverifiable` or
  `claim.own-session-stranded` bullet.

## Out of scope

- The wait loop's staleness and liveness tests, `-LostClaim`, and every other
  result code.
- Takeover steps 12-15 and release-only recovery steps 43-46.
- `AgentHarness.exe` and the lock record format.

## Risk tier and invariants

Tier 2, trigger: one subsystem's tool behavior (harness claim result
selection and its routing prose); no determinism, wire, serialization,
threading, or trust-boundary surface.

Invariants: without `-TakeoverOwner`, or with a token that does not equal the
holder's `owner`, every result is unchanged; the script still never steals
and never touches a holder's processes.

## Acceptance criteria

- A claim run with `-TakeoverOwner` equal to an unverifiable or own-session
  stranded holder's `owner` returns `claim.foreign-owner`; with any other
  token, or none, it returns the code it returns today.
- worker.md step 11 contains no hand comparison of `currentOwner.owner`.
- Live verification setup: the supplied evidence records none.
