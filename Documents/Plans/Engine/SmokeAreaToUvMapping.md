<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T00:54:28.934Z","dependsOn":[],"tier":3} -->
# Map world positions to smoke UV with the published area mapping

## Context

`Engine/Data/Shaders/AGENTS.md` `## Shared Contract` requires uniform-only terms,
reciprocals included, to be computed by the Render populators and read as
finished layout fields. `WorldToSmokeTexcoord`
(`Engine/Data/Shaders/ShaderFunctions.h:213-217`) instead subtracts and divides
by the extents of a `GlobalLayout` rectangle on every invocation. No comment
records this as a deliberate exception. Its callers are:

- With `f4PreviousSmokeArea`: `Smoke/SmokeSpreadOne.comp:54`,
  `Wind/WindSpreadOne.comp:56`, and `Wind/WindSpreadTwo.comp:57`.
- With `f4SmokeArea`: `Smoke/SmokeSpreadTwo.comp:69` and `ReadSmoke`
  (`ShaderFunctions.h:228`), which the model, terrain, and water fragment
  shaders and `SmokeShadow` use.

The same mapping already exists in two other forms:

- `f2PreviousSmokeAreaSizeInverse`, written by
  `PopulatePreviousSmokeAreaSizeInverse`
  (`Engine/Source/Graphics/Render/SmokeUniforms.cpp`) and read only by
  `Smoke/SmokeOccupancyDilateRemap.comp` and `Wind/WindOccupancyDilate.comp`,
  which each repeat the subtract-and-multiply by hand. The current rectangle has
  no published reciprocal.
- `AreaToUvLayout`, filled by `PopulateAreaToUv`
  (`Engine/Source/Graphics/Render/Render.h`) and applied by `WorldToVisibleArea`
  (`ShaderFunctions.h:21`). The visible, shadow, object-shadow, and lighting
  areas use it. Smoke rectangles have the same component order (left, top,
  right, bottom), so it gives the same UV, Y flip included.

The finding is the unmet contract; no GPU cost was measured and none is claimed.

## Design

Recommended: put smoke on the mapping the other areas use, which leaves one form
instead of three.

1. In `ShaderGlobalLayout.h`, replace `f2PreviousSmokeAreaSizeInverse` with two
   `AreaToUvLayout` fields, `smokeAreaToUv` and `smokeAreaPreviousToUv`, named
   like the lighting pair and commented the same way.
2. In `PublishSmoke`, which every exit of `RenderSmokeGlobal` reaches, fill them
   with `PopulateAreaToUv` from the current and previous rectangles. Delete
   `PopulatePreviousSmokeAreaSizeInverse`, and make the `sf4PreviousSmokeArea`
   comment name `PopulateAreaToUv`: a zero-sized rectangle must still not reach
   it.
3. Replace the five `WorldToSmokeTexcoord` calls and the two hand-written dilate
   remaps with `WorldToVisibleArea` and the matching field. Delete
   `WorldToSmokeTexcoord` and the comments on the removed reciprocal.

Alternative: only pass the existing reciprocal to the three previous-area
callers. That is a smaller Tier 2 change with no layout edit, but it leaves the
other two callers breaking the contract, including the only one that runs per
fragment, and needs a second helper. It is not recommended.

## Critical files

- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Data/Shaders/ShaderFunctions.h`
- `Engine/Data/Shaders/Smoke/SmokeSpreadOne.comp`
- `Engine/Data/Shaders/Smoke/SmokeSpreadTwo.comp`
- `Engine/Data/Shaders/Smoke/SmokeOccupancyDilateRemap.comp`
- `Engine/Data/Shaders/Wind/WindSpreadOne.comp`
- `Engine/Data/Shaders/Wind/WindSpreadTwo.comp`
- `Engine/Data/Shaders/Wind/WindOccupancyDilate.comp`
- `Engine/Source/Graphics/Render/SmokeUniforms.cpp`

## In scope

- The `GlobalLayout` field `f2PreviousSmokeAreaSizeInverse` and its two
  replacements.
- `WorldToSmokeTexcoord`, its five calls, and the previous-area UV expression in
  the two dilate shaders. If the two wind spread shaders have been merged into
  one file, the one call there.
- `PublishSmoke`, `PopulatePreviousSmokeAreaSizeInverse`, and the
  `sf4PreviousSmokeArea` comment.
- Mentions of the deleted names in `Documents/Features/Engine/GrassRendering.md`
  and, while that Plan is live,
  `Documents/Plans/Engine/KeepWindMappingOnSmokeClear.md`.

## Out of scope

- `f4SmokeArea` and `f4PreviousSmokeArea`, which stay published:
  `VisibleAreaToWorld` and the visible-area quad shaders read them.
- `VisibleAreaToWorld`, and the divisions by `imageSize` or tile counts.
- Which rectangles each exit of `RenderSmokeGlobal` publishes, the smoke
  cadence, and every spread, dilation, and decay term.

## Acceptance criteria

- `WorldToSmokeTexcoord`, `f2PreviousSmokeAreaSizeInverse`, and
  `PopulatePreviousSmokeAreaSizeInverse` no longer appear under `Engine/` or
  `Documents/`, apart from this Plan.
- No smoke or wind shader divides by, or subtracts to get, a smoke rectangle's
  extent in order to map a world position to UV.
- The shader export and the client, server, and ModelViewer builds succeed.
- Smoke and wind-driven smoke look unchanged with the camera still, panning, and
  zooming, at a smoke update cadence of 1 and above 1, checked through
  `.agents/references/visual-verification.md`. Smoke must not drift or blur
  while the camera is still, and wind must survive a pause and resume.

## Notes

- Tier 3, trigger: data layout. The change alters the shared CPU/GLSL
  `GlobalLayout`.
- Scale-and-offset rounds differently from subtract-and-divide, so results are
  not bit-identical. Two places are the most sensitive: the spread passes sample
  the previous result at the remapped UV on every refresh, and `WindSpread`
  floors that UV to a texel while time is stopped. Both start from texel
  centers, half a texel from the nearest boundary.
- The hash of `ShaderGlobalLayout.h` is part of the expected shader pack version
  (`ExpectedShaderManifestVersion`, `Common/DataFile.h`), so shader packs must
  be re-exported; no version constant needs a manual bump.
- Mapped layouts are write-only (`Engine/Source/Graphics/Render/AGENTS.md`
  `## Ordering and Publication`); `PopulateAreaToUv` only writes.
- Client rendering only; no simulation, CRC, wire, save, or replay exposure.
