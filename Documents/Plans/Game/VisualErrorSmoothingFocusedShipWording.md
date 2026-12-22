<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:13:10.770Z","dependsOn":[],"tier":1} -->
# Name the focused ship in the visual error smoothing description

## Context

`Documents/Architecture/Network.md:286-289` says that after a full replay the
flagship's position change is added to the camera's visual error offset. The
code uses the focused ship, which can be another member of the fleet:

- `GetClientSnapshotPosition` and `GetClientReplayedPosition`
  (`Projects/BrokenEngineSandbox/Source/Network/Client/ClientReconciler.cpp:26-77`)
  look up `Game::ClientOwnedEntityIdentifier`, the focused live member, in that
  ship's own cell.
- `Camera::PullTarget` tracks the same ship.

With a wingman selected, the document sends a reader to the wrong ship and
possibly the wrong cell's replay.

## Design

Recommended: trust the code. The camera follows the focused ship while
subscriptions stay anchored to the flagship, as
`Projects/BrokenEngineSandbox/Source/Graphics/AGENTS.md` describes. Reword the
bullet to name the focused owned entity, and say the offset is added when that
entity's cell replays and both positions are available.

Tier 1 trigger: documentation wording with no behavior change.

## Critical files

- `Documents/Architecture/Network.md`

## In scope

- The "Visual error offset smoothing" bullet.

## Out of scope

- Every other statement in `Network.md`, including the flagship subscription
  rule, and all code.

## Acceptance criteria

1. The bullet names the focused owned entity and both conditions.
2. No other line changes.

## Notes

- No live `/agent-harness` run is needed; the diff settles the change.
