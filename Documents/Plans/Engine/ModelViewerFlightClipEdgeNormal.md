<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T18:30:09.021Z","dependsOn":[],"tier":2} -->
# Nudge the ModelViewer flight clip along the edge that clipped it

## Context

`ModelViewerApplication::UpdateFlight`
(`Projects/ModelViewer/Source/ModelViewerApplication.cpp`) clips each flight
step against the flight inset hexagon (`kFlightCell`, the cell apothem less
`kfFlightRadius` and 0.01 m). When `common::TraceHexExit` returns a clip time,
it takes the edge normal from `common::HexExitDirection(vecNext, kFlightCell)`,
moves the clipped point 1 mm inward along that normal, and later reflects the
body's velocity and heading about the same normal when the terrain sweep
reports no contact. After the terrain sweep, the step is kept only when the
resolved position passes `common::IsInsideHex(..., kFlightCell, 0.0f)`;
otherwise the body keeps its clear pre-step position.

Root cause (confirmed from `Common/Math/MathUtils.cpp`): `TraceHexExit` returns
the smallest crossing time over every edge the unclipped endpoint fails, while
`HexExitDirection` picks, among those failed edges, the one with the largest
`dot(position, offset)` of the unclipped endpoint. On a step that fails two
edges near a corner, those can be different edges. The nudge and reflection
then use the wrong edge's normal, and the nudged clip point can end outside
the edge that actually clipped it, so the zero-inset gate holds the update.

Observed (binary32 fixture from the deferred correctness review of the
ModelViewer base-height flight change): a clear-water body at XY
(-258.9361572, -448.4893494) with an unclipped endpoint at
(707.4127197, -1176.6855469) crosses the south edge first, but the nudge uses
the southeast normal; the nudged point's southwest-edge dot is 402286.625
against a limit of 402286.53125, so the gate keeps the old position. Nudging
along the south edge's inward normal passes. A step that long needs a
multi-second frame: `ModelViewerApplication::Render` passes the display
timer's elapsed time to the flight update with no clamp (the reviewer's trace
used an ~11 s render stall). Outcome: one held update after such a stall; the
gate still keeps the body inside the inset and clear of terrain. A binary32
sample of 9,799 clipped steps up to 4 m long near the six corners accepted
every one.

This was a separable finding deferred at that change's Review and resolve
correctness wrap-up; that change landed without it.

## Design

Recommended: make the nudge and the no-contact reflection use the inward
normal of the edge whose crossing supplied `TraceHexExit`'s time.

- Have `common::TraceHexExit` also report the index of the edge that supplied
  the returned time (the edge whose crossing is the minimum; on an exact time
  tie, the edge the existing `std::min` already keeps, so the returned time is
  unchanged). The form of the extra output (a small result struct or an out
  parameter) is a trivial choice for the implementing session. Rationale:
  `TraceHexExit` already computes this minimum, and its edge tests
  (`HexEdgeThreshold`, `PassesHexEdge`) are file-local to `MathUtils.cpp`, so
  recomputing the edge in ModelViewer would duplicate the hex edge rules.
- `UpdateFlight` takes `vecEdgeNormal` from that index instead of calling
  `HexExitDirection` on the unclipped endpoint, and rewrites the nudge comment,
  whose corner clause describes the current edge choice.
- `engine::TracePointToCellExit` (`Engine/Source/Frame/FrameUtils.h`), the
  other `TraceHexExit` caller, adapts to the new output only as far as it must
  compile, ignoring the index. Its returned time and position stay
  bit-identical.

Exposure:

- Determinism / CRC: `TracePointToCellExit` feeds simulation
  (`Engine/Source/Frame/Collision.cpp`), so the time `TraceHexExit` computes
  must not change by a bit; the change only adds an output. The ModelViewer
  flight body never enters deterministic game state.
- Serialization, saves, replays, wire, threading, allocation, shaders: none.
- Build: Common's header change rebuilds every project's PCH; build ModelViewer
  and the BrokenEngineSandbox client and server.

## Critical files

- `Common/Math/MathUtils.h`
- `Common/Math/MathUtils.cpp`
- `Engine/Source/Frame/FrameUtils.h`
- `Projects/ModelViewer/Source/ModelViewerApplication.cpp`

## In scope

- `common::TraceHexExit`: its declaration, its declaration comment, and its
  definition, to also report the clipping edge's index.
- `engine::TracePointToCellExit`: only the adaptation to the new output.
- `ModelViewerApplication::UpdateFlight`: the edge-normal choice in the clip
  branch and the nudge comment above it.

## Out of scope

- `common::HexExitDirection` and `engine::CellExitDirection`, which keep their
  largest-dot rule for cell transfer.
- The time `TraceHexExit` computes, and every result field
  `TracePointToCellExit` returns.
- The flight inset, the 1 mm nudge distance, the zero-inset gate, the terrain
  sweep, destination selection, and clamping the flight update's elapsed time.
- Every other `TraceHexExit` or `TracePointToCellExit` behavior and caller.

## Acceptance criteria

- `UpdateFlight` derives both the nudge and the no-contact reflection normal
  from the edge `TraceHexExit` reports, and no longer calls
  `HexExitDirection`.
- `TraceHexExit`'s returned time is unchanged for every input (the diff keeps
  the time computation and its `std::min` selection as they are).
- ModelViewer and the BrokenEngineSandbox client and server build.

## Notes

- Tier 2: the trigger is scoped ModelViewer runtime behavior; the Common helper
  gains an output while every existing caller's computed values stay
  bit-identical, so no determinism/CRC surface changes
  (`.agents/references/risk-tiers.md`). A design that changes the computed
  time would touch simulation-fed cell transfer and is Tier 3.
- The supplied evidence records no live `/agent-harness` setup; the failure was
  reproduced with the binary32 numerical fixture above.
