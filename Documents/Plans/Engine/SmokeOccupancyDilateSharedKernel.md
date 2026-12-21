<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:40:23.582Z","dependsOn":[],"tier":2} -->
# Share one smoke occupancy dilation kernel between both dilate passes

## Context

`Engine/Data/Shaders/Smoke/SmokeOccupancyDilate.comp:48-74` and
`Engine/Data/Shaders/Smoke/SmokeOccupancyDilateRemap.comp:61-88` each implement
the same algorithm: atomically retire the output tile's own occupancy bit, test
the radius-2 neighborhood with packed word masks, and append an active tile to
the indirect list. Apart from comments, they differ only in:

- the lookup center: the output tile itself, or that tile mapped into the
  previous area's grid;
- the remap loop's extra `iMinX <= iMaxX` condition, because a mapped center can
  lie far enough outside the grid to leave an empty span.

`Engine/Data/Shaders/Smoke/AGENTS.md` `## Frame and Remap Contract` requires the
two lookup policies to differ and both passes to union existing output
occupancy. It gives no reason for two copies of the algorithm, and a change to
the masks or the bit retirement currently has to be made in both.

## Design

Recommended, because it follows the `SmokeSpreadCommon.h` precedent of one
helper shared by two entry points:

1. Add `SmokeOccupancyDilateCommon.h` in the same directory with one function
   taking the output tile index, the signed lookup center, and the grid
   dimensions. It holds the retirement, the scan, and the append, with the
   empty-span condition kept; that condition is always true for the direct
   pass, whose center is inside the grid.
2. Include it in each `.comp` after its storage block declarations, so the
   function uses `occupancy`, `ownOccupancy`, `uiDispatchX`, and `activeTiles`
   directly. `SmokeSpreadCommon.h` takes everything it uses as parameters, so it
   does not show that this form compiles; let the shader export settle it before
   finishing the change. If it is rejected, move the identical storage block
   declarations into the header above the function.
3. Each `main` keeps its bounds check and its own lookup center, then calls the
   function.

## Critical files

- `Engine/Data/Shaders/Smoke/SmokeOccupancyDilate.comp`
- `Engine/Data/Shaders/Smoke/SmokeOccupancyDilateRemap.comp`
- `Engine/Data/Shaders/Smoke/SmokeOccupancyDilateCommon.h` (new)

## In scope

- `main` of both dilate shaders, from the own-bit retirement to the active-list
  append, and the comments that describe that region.
- The new header, and the storage block declarations of both shaders only if
  step 2's fallback is needed.
- Project and filter membership of the new header through `/update-vcxproj`.

## Out of scope

- The direct and remapped lookup centers, the dilate radius, bindings, and
  workgroup size.
- `Engine/Data/Shaders/Wind/WindOccupancyDilate.comp`, which scans neighbors one
  by one and does not retire output bits.
- Pipelines, command recording, and the smoke spread passes.

## Acceptance criteria

- The bit retirement, word-mask scan, and active-list append are each defined
  once for the two smoke dilate passes, with the empty-span condition present.
- An output tile whose own bit was set is still appended when no input tile
  overlaps its neighborhood.
- The shader export and the client build succeed.
- Smoke looks unchanged while the camera pans and zooms, with no smoke left
  behind or cut at tile edges, checked through
  `.agents/references/visual-verification.md`.

## Notes

- Tier 2, trigger: scoped behavior in one client rendering subsystem. The
  refactor touches the sparse-dispatch and stale-tile clearing invariants
  (`Engine/Data/Shaders/Smoke/AGENTS.md` `## Sparse Dispatch Invariants`), so it
  is not Tier 1; no shared layout, simulation, CRC, or wire exposure.
- No GPU cost was measured; the gain is one definition of the algorithm.
