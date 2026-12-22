<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T18:04:46.211Z","dependsOn":[],"tier":2} -->
# Remove the unreachable rectangle test from the veer-off side test

## Context

When a Fighter starts a veer-off, `AttackOrStartVeerOff`
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/FleetCoordination.cpp:81-105`)
tests its left and right side so it can turn to the clear one. Both tests call
`IsSegmentBlocked` (`Ships/ShipBehaviours.cpp:649-669`), which first asks
`engine::NavQuerySegmentBlocked` about terrain and then clips the segment
against a span of ship rectangles.

That span is always empty, so the rectangle loop never runs:

- The two calls in `AttackOrStartVeerOff` are the only callers of
  `IsSegmentBlocked`.
- `AttackOrStartVeerOff` is reached only through `ChooseFighterFleetTactic` and
  `ChooseAttackTactic`, and only `FightersPostRender::Update` starts either,
  passing the board it builds with `ShipType::kFighter`
  (`Fighters/Fighters.cpp:539`).
- `NavRectangleBoard`'s ship-type constructor sets `miRectangleCount` to zero
  for `ShipType::kFighter` (`Ships/ShipBehaviours.cpp:176-185`), so `Select`
  returns an empty span. This is intended: Fighters climb over large ships
  instead of steering round them (`Fighters/AGENTS.md`
  `## Behavior Invariants`).

The comment above `AttackOrStartVeerOff` and `Ships/AGENTS.md`
`## Ship Invariants` (lines 156-158) both say the side test reads the board's
rectangles. A reader has to trace three files to learn that only terrain counts.

Confirmed at commit `04be8517b`. The code predates the analysis session that
found it.

## Design

Recommended: call the engine query directly and delete the wrapper.

- In `AttackOrStartVeerOff`, delete the `Select` call and the span-lifetime
  comment above it, and change both side tests to
  `engine::NavQuerySegmentBlocked` with the same start, end, and `rNavData`.
  `FleetCoordination.cpp` already includes `Frame/NavQuery.h`.
- Correct the last sentence of the comment above that function: a side is
  tested, unsnapped, against only the terrain of the graph the veer-off route
  reads.
- Delete the `IsSegmentBlocked` declaration with its comment, and its
  definition.
- In `Ships/AGENTS.md`, make the sentence name only the path queries as readers
  of the type's `NavRectangleBoard`, and say the veer-off side test
  (`AttackOrStartVeerOff`) reads terrain only. Add it to the bullet's existing
  list of what ignores rectangles if that is the shortest true wording.

`AttackOrStartVeerOff` keeps its `rNavRectangleBoard` parameter, because
`VeerOffTactic` passes it to the route call.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/FleetCoordination.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipBehaviours.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipBehaviours.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/AGENTS.md`

## In scope

- `FleetCoordination.cpp`: `AttackOrStartVeerOff`'s `Select` call with its
  comment, its two side tests, and the comment above the function.
- `ShipBehaviours.h` and `ShipBehaviours.cpp`: `IsSegmentBlocked` and its
  comment.
- `Ships/AGENTS.md` `## Ship Invariants`: the bullet that starts "Only path
  queries", and rewrapping it.

## Out of scope

- `NavRectangleBoard`, including the empty Fighter board, both constructors,
  and `Select`.
- Every route call and its board parameter (`FleeRouteWaypoint`,
  `NextRouteWaypoint`, `ComputeReturnDestination`, `ComputeNavigation`).
- `HasLineOfSight`, `HasShipLineOfSight`, and
  `engine::NavQuerySegmentBlocked`.
- Any change to when a veer-off starts, where it points, or what blocks a side.

## Acceptance criteria

1. A search of the C++ source finds no `IsSegmentBlocked`, and both side tests
   call `engine::NavQuerySegmentBlocked` with the start, end, and graph they
   pass today.
2. The probe offset, the left and right comparison, the veer-off point shift,
   and the `VeerOffTactic` call are unchanged.
3. The comment above `AttackOrStartVeerOff` and `Ships/AGENTS.md` say the side
   test reads terrain only.
4. The BrokenEngineSandbox client and server compile and link.

## Notes

- Tier 2: behavior is unchanged, but the change removes a function declared in
  a shared header, a public signature change that Tier 1 excludes.
- Fighter steering feeds the CRC-checked simulation. It stays bit-identical:
  with an empty span, `IsSegmentBlocked` returns exactly what the engine query
  returns for the same arguments, and `Select` on the empty board changes no
  simulation state.
- The removed `Select` call also drops one
  `kCpuTimerPostRenderUpdateNavigationRectangles` profile scope per veer-off
  start.
- No layout, wire, save, or replay format change.
- No live `/agent-harness` run is needed; the diff settles the steering
  criteria.
