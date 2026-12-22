<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:13:21.367Z","dependsOn":[],"tier":1} -->
# Correct the dying Omni pusher push statement

## Context

`Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/AGENTS.md`
`## Ship Invariants` (lines 183-184) says dying Omnis take terrain push, pusher
push, and `ResolveTerrainContact`. They take no pusher push. The same section
(lines 31-37) says a ship releases and clears its pusher when its explosion
begins and that zero handles skip push queries, so the document contradicts
itself.

The code agrees with the second statement, confirmed at commit `e0a538d43`:

- `OmnisPostRender::BeginExplosion` (`Omnis/OmnisCombat.cpp:90-104`) marks the
  row dying and clears its pusher handle through
  `engine::ReleaseIndexableElementAndClearHandle`. Combat death and the
  `kDestroyShip` status change (`Ships/ShipStatusChanges.cpp:100-103`) both use
  it.
- `OmnisPostRender::Update` (`Omnis/OmnisUpdate.cpp:386`) calls
  `ApplyPusherPush` for every row, and `ApplyPusherPush`
  (`Ships/ShipBehaviours.cpp:581-586`) returns at once for a zero handle. The
  sentence describes the call, not its effect.

The mismatch predates the analysis session that found it. Documentation outranks
code in this repository, so the wrong sentence could lead a session to keep a
dying Omni's pusher.

## Design

Recommended: trust the code and the death rule, and drop pusher push from the
dying Omni clause, leaving terrain push and `ResolveTerrainContact`. Keep the
live Omni clause and the rest of the bullet as they are.

Tier 1 trigger: documentation wording with no change to behavior, signatures, or
invariants.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/AGENTS.md`

## In scope

- The "dying Omnis take" clause in the `## Ship Invariants` bullet that starts
  "Ships taking horizontal terrain contact", and rewrapping that bullet.

## Out of scope

- Every code change, including the `ApplyPusherPush` call in
  `OmnisPostRender::Update`.
- Every other sentence in the file.

## Acceptance criteria

1. The clause says dying Omnis take terrain push and `ResolveTerrainContact`
   (sliding once), and no longer says they take pusher push.
2. No code changes.

## Notes

- No live `/agent-harness` run is needed; the diff settles the change.
