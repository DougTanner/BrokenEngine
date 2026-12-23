<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T02:43:45.421Z","dependsOn":[],"tier":2} -->
# Map terrain vertices to visible-area UV with the published mapping

## Context

`Engine/Data/Shaders/AGENTS.md` `## Shared Contract` requires uniform-only
terms, reciprocals included, to be computed by the Render populators and read as
finished layout fields. `Engine/Data/Shaders/Terrain/Terrain.vert:102-105`
instead subtracts and divides by the extents of `f4VisibleArea` for every vertex
to get `f2OutTexcoord`. No comment records this as a deliberate exception.

The same mapping is already published. `RenderFrameGlobal`
(`Engine/Source/Graphics/Render/GlobalUniforms.cpp:435-436`) fills
`visibleAreaToUv` from the same rectangle, and `WorldToVisibleArea`
(`Engine/Data/Shaders/ShaderFunctions.h:21`, already included by `Terrain.vert`)
applies it with the same Y flip. `Water.frag:96` uses it to sample the same
elevation texture.

The UV matters twice: `Terrain.vert:110` samples the vertex height with it,
which lines the shore up with the water, and `Terrain.frag:55-56` turns it back
into a world position and samples the elevation again.

The finding is the unmet contract; no GPU cost was measured and none is claimed.

## Design

Recommended: assign `f2OutTexcoord` from `WorldToVisibleArea` with the vertex's
world XY and `globalLayout.visibleAreaToUv`, and shorten the comment above it to
what the call does not already say. No layout or CPU change is needed.

## Critical files

- `Engine/Data/Shaders/Terrain/Terrain.vert`

## In scope

- The `f2OutTexcoord` assignment in `Terrain.vert` `main` and the comment
  directly above it.

## Out of scope

- `f4VisibleArea`, which other shaders read.
- The divisions in `QuadsAxisAlignedVisibleArea.vert` and
  `QuadsVisibleArea.vert`, which map to clip space and select one of four areas.
- `f2OutIslandTexcoord`, whose divisor differs per island.
- `Terrain.frag` and every other terrain term.

## Acceptance criteria

- `Terrain.vert` no longer reads `f4VisibleArea`.
- The shader export and the client and ModelViewer builds succeed.
- Shorelines look unchanged, with no new gap, shimmer, or height step between
  terrain and water while the camera is still, panning, and zooming, checked
  through `.agents/references/visual-verification.md`.

## Notes

- Tier 2, trigger: scoped behavior in one client rendering subsystem. The UV
  rounds differently, which can move the sampled vertex height slightly. No
  shared CPU/GLSL layout changes.
- Client rendering only; no simulation, CRC, wire, save, or replay exposure.
