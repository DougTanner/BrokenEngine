<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:15:15.312Z","dependsOn":[],"tier":2} -->
# Stop copying smoke trail history into received full states

## Context

`ClientSession::HydrateReceivedFullState` (`ClientSession.cpp:245-264`) creates
the client-only objects of a received full state, then copies the smoothed trail
positions of the cell's newest ring frame into it by row index. Rows do not
correspond between the two frames:

- The ring frame holds explosion and missile trails in the order they were added
  (`ExplosionsSpawn.cpp:127`, `Missiles.cpp`), later reordered by removals.
- The received frame holds only trails for its live, non-falling missiles
  (`MissilesInterpolate::ClientInitialize`).

Trail ids are client-local, so no stable key can match the rows across frames.
A missile can therefore take an explosion's smoothed position, and
`SmokeTrailsRender.cpp` draws a brief, faint streak between the two.

The copy only runs with a source frame when the cell already has one, because
resync and overflow resets empty the ring first. One reachable case: a new
subscription's full state is in flight when another cell's update buffer
overflows. That state arrives after the reset and seeds the ring, the client
simulates ahead, and the requested resync state then arrives for the same cell.

This was found by source tracing; no live reproduction is recorded. The effect
is visual only and outside the CRC.

## Design

Recommended: delete the copy instead of matching rows. A hydrated trail then
keeps its zeroed smoothed position, and the first
`SmokeTrailsInterpolate::Update` starts it at its owner. The cost is a briefly
shorter trail when the rows did happen to match, only in this rare case.

`HydrateReceivedFullState` then no longer needs its `pRingTail` parameter.
Remove it from the declaration, the definition, and the engine call in
`ClientSessionRuntime::AdoptFullState`. The engine calls this function by name
in whichever game project it is compiled into. In tracked files only
BrokenEngineSandbox supplies it; before editing, search every game project
present under `Projects/` and update any other definition the same way.

Keep `Cell::TailFrame`, which has other callers.

Tier 2 trigger: client visual behavior on the full-state receive path, with no
CRC, wire, or save change.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Network/Client/ClientSession.cpp`
- `Projects/BrokenEngineSandbox/Source/Network/Client/ClientSession.h`
- `Engine/Source/Network/Client/ClientSessionRuntime.cpp`
- `Engine/Source/Frame/Collections/SmokeTrails/AGENTS.md`
- `Engine/Source/Network/Client/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Network/Client/AGENTS.md`
- `Documents/Architecture/Network.md`

## In scope

- The smoke copy and the `pRingTail` parameter of `HydrateReceivedFullState`,
  and its call in `ClientSessionRuntime::AdoptFullState`.
- The same parameter in any other game project's definition of that function.
- `SmokeTrails/AGENTS.md`: the sentence saying full-state reception patches
  smoothed positions from the previous ring frame.
- The "smoke continuity" words in both `Network/Client/AGENTS.md` files and in
  the `game::ClientSession` ownership text of `Network.md`.

## Out of scope

- `Cell::TailFrame` and its other callers.
- Smoothed positions carried by ordinary frame copies, and trail smoothing and
  rendering.
- The four `ClientInitializeAll` calls, and the resync and overflow resets.

## Acceptance criteria

1. `HydrateReceivedFullState` takes only the received frame and writes no
   smoothed trail position.
2. No game project under `Projects/` defines or calls it with the old signature.
3. No document says full-state reception preserves smoke history; the
   `SmokeTrails/AGENTS.md` statement about frame copies stays.
4. The client builds for BrokenEngineSandbox and for any other game project
   whose definition changed.

## Notes

- The diff, the project search, and the builds settle the change; no
  `/agent-harness` run is needed.
