<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:16:09.761Z","dependsOn":[],"tier":1} -->
# State the primary-cell exception in the wreck removal descriptions

## Context

`WrecksPostRender::Destroy` in
`Projects/BrokenEngineSandbox/Source/Frame/Collections/Wrecks/Wrecks.cpp`
(lines 80-92) removes a sinking wreck once its hull top is below the water, and
removes every wreck of a cell that is outside the retained area. The primary
subscribed cell is always retained: `mClientGridCoordinate` when a client entity
is focused, otherwise the origin cell. The comment at lines 82-83 says so.

Two descriptions leave that exception out, and say a cell loses its wrecks
whenever it overlaps neither the camera's cell loaded area nor, during a camera
jump, the previous one:

- the comment above the `WrecksPostRender::Destroy` declaration in `Wrecks.h`
  (lines 39-40);
- the bullet starting "Its PostRender Destroy marks" in
  `Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/AGENTS.md`
  `## Wreck Invariants` (lines 79-85).

Root cause, confirmed from history: commit `ae681f034` added the removal and
both descriptions, and commit `81c17f92c` later added the primary-cell exception
to the code without updating them. The exception is deliberate, because client
subscriptions stay anchored to the flagship's cell while the camera pans
(`Projects/BrokenEngineSandbox/Source/AGENTS.md` `## Architecture`).

Documentation outranks code in this repository, so the outdated sentences could
lead a session to remove the exception.

## Design

Recommended: trust the code, and limit the removal clause in both descriptions
to cells other than the primary subscribed cell. Keep the rest of each
description as it is.

Tier 1 trigger: documentation and comment wording with no change to behavior,
signatures, or invariants.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Wrecks/Wrecks.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/AGENTS.md`

## In scope

- The comment above the `WrecksPostRender::Destroy` declaration in `Wrecks.h`.
- The first sentence of the "Its PostRender Destroy marks" bullet in
  `Battleships/AGENTS.md` `## Wreck Invariants`.

## Out of scope

- `Wrecks.cpp` and every other code change.
- Every other comment in `Wrecks.h` and every other sentence in
  `Battleships/AGENTS.md`.

## Acceptance criteria

1. Both descriptions say the primary subscribed cell keeps its wrecks when it
   overlaps neither loaded area, and that a sunk wreck is removed in any cell.
2. No code changes.

## Notes

- No live `/agent-harness` run is needed; the diff settles the change.
