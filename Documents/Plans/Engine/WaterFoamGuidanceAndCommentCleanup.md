<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T15:13:56.206Z","dependsOn":[],"tier":1} -->
# Remove duplicated water foam guidance and fix four inaccurate comments

## Context

The change that moved retained water foam onto fixed world-space tiles left
documentation and comment defects. Its final review round accepted them as
Medium findings and deferred them to this Plan as separable cleanup that
changes no behavior. Line numbers below are as of that change; locate each site
by its quoted text if lines have moved.

Duplicated guidance (root `AGENTS.md` progressive-disclosure directive: each
fact lives once at its owning layer and is referenced elsewhere):

1. Footprint cap. `Engine/Data/Shaders/Water/AGENTS.md` `## Retained Foam`,
   presentation bullet (about lines 148-152), says presentation "caps the
   sampling footprint at the layer border width so that, at each mip the
   footprint can select, a bilinear read at a tile edge reaches the simulated
   border instead of clamping at the layer edge". The comment above
   `fBorderUv` in `EvaluateWaterFoamPresentation`
   (`Engine/Data/Shaders/Water/WaterFoamPresentation.h`, about lines 56-59)
   already owns that cap and its bilinear rationale.
2. Mip recording sequence. `Engine/Source/Graphics/Managers/AGENTS.md`
   `### TextureManager`, water foam paragraph (about lines 332-336, from "After
   displacement, active Main recordings transition mip 0" to "Presentation
   samples the completed mip chain."), restates the recording sequence that
   `### CommandBufferManager` already states (about lines 159-162: inactive
   recordings omit every foam transition, dispatch, and mip blit; Compute
   includes mip 0's transition and the indirect dispatch; History includes the
   per-layer mip chain and final transitions). `## Retained Foam` in the Water
   guide repeats it a third time (about line 138: "`RecordWaterFoam` then
   regenerates every layer's mips").
3. Empty-on-entry rule. `Engine/Source/Graphics/Render/AGENTS.md`
   `## Precision and History` (about lines 190-193) states twice that a newly
   kept tile starts empty ("and a tile kept later starts empty" and "and a newly
   kept tile starts empty"). `## Retained Foam` in the Water guide (about lines
   124-127) owns when a tile starts empty, as `WaterFoam.comp` implements it.
4. Tile margin width. Render `## Area Roles` (about line 225) says the kept
   tiles are those overlapping the visible area "plus one ring". The one-tile
   width is owned by `PopulateWaterFoam`
   (`Engine/Source/Graphics/Render/WaterFoamUniforms.cpp`, comment "Tiles
   overlapping the visible area, grown by one tile on every side.").
5. Storage sizing. Render `## Area Roles` (about lines 230-234, "Storage counts
   are sized at creation for the widest gameplay view ... never recreate
   storage") restates the ceiling-based sizing, the stale visible-area latch
   exception, and the recreation rule that Managers `### TextureManager`
   (about lines 311-329) owns.
6. Outer-ring fade. Render `## Area Roles` (about lines 236-238, "presentation
   fades coverage to zero across the kept rectangle's outer tile ring, leaving
   none outside it") and Managers `### TextureManager` (about lines 325-326,
   "presentation's fade across the clamped kept rectangle's outer tile ring
   covers it") restate the presentation rule that the Water guide's
   `## Retained Foam` presentation bullet owns (about lines 151-154: no foam
   outside the kept rectangle, fade across its outer tile ring).

Comment defects (`Documents/C++StyleGuide.txt` rule 64):

7. False claim and restatement. The block above `main()` in
   `Engine/Data/Shaders/Water/WaterDisplacement.comp` (about lines 68-72) says
   "Water.vert clamps sampling with those same dimensions". `Water.vert` has no
   clamp: it maps `f2InTexcoord` onto the same rectangle with
   `round(f2InTexcoord * vec2(iWaterActiveQuadX, iWaterActiveQuadY))` (about
   line 66). The same block's sentence "Water.frag composes per-pixel FFT
   normals and applies fWaterWaveNormalBlend once." restates a comment later in
   the same `main()` (about line 235).
8. Copied value. The comment above `kfLevelOfDetailHysteresisFraction` in
   `Engine/Source/Graphics/CameraBase.cpp` (about lines 112-113) says "5% band",
   copying that constant's value.
9. Coined term. The comment in the tile-grid fitting loop of
   `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp` (about lines
   166-167) says "the square root of the excess ratio". "Excess ratio" appears
   nowhere else; the next line scales by
   `sqrt(iLayerLimit / (iTilesX * iTilesY))`.
10. Coined term. The comment above `gWaterFoamTileSize` in
    `Engine/Source/Ui/WaterWrappersBase.h` (about lines 187-188) says "twice the
    mip-aligned border (std::bit_floor of the density)". The code names that
    border `RenderTargetTextures::WaterFoamTileBorder`.

## Design

Documentation and comment text only; no code statement changes. The author
recommends the following edits; each keeps the rule at the owner named in the
finding and replaces the copy with a link or identifier.

1. Water `## Retained Foam` presentation bullet: keep the tile-local sampling
   invariant (presentation derives the kept tile, its layer, and the layer UV
   and reads only within that layer) and replace the footprint-cap clause with
   a citation of `EvaluateWaterFoamPresentation` (`WaterFoamPresentation.h`) as
   the owner of the footprint cap.
2. Keep the foam dispatch, mip blits, and barriers under Managers
   `### CommandBufferManager`. Move into its foam bullet only the rule it does
   not yet carry: local per-mip barriers return every level to shader-read, and
   no whole-image transition substitutes for them during the mip chain. Replace
   the `### TextureManager` recording sentences with a link to
   `### CommandBufferManager`. In the Water guide, keep the simulated-border
   requirement (each layer simulates a `uiWaterFoamTileBorder` border at its own
   world positions so no filtered read crosses a layer) and replace
   "`RecordWaterFoam` then regenerates every layer's mips" with a link to
   `[CommandBufferManager](../../../Source/Graphics/Managers/AGENTS.md#commandbuffermanager)`.
3. Render `## Precision and History`: keep the reset triggers and timing, drop
   both empty-tile restatements, and link once to the Water guide's
   `[Retained Foam](../../../Data/Shaders/Water/AGENTS.md#retained-foam)` for
   tile initialization.
4. Render `## Area Roles`: describe the kept set as the overlapping tiles plus
   a tile margin and cite `PopulateWaterFoam` for its width, without a number.
5. Render `## Area Roles`: keep the
   `[TextureManager](../Managers/AGENTS.md#texturemanager)` link, drop the
   restated sizing, stale-latch, and recreation sentences, and say only how
   residency uses the allocated counts (it clamps the kept rectangle to them).
6. Render `## Area Roles` and Managers `### TextureManager`: replace the
   outer-ring fade and no-foam-outside clauses with a link to the Water guide's
   `## Retained Foam` presentation rule
   (`../../../Data/Shaders/Water/AGENTS.md#retained-foam` from both
   directories).
7. `WaterDisplacement.comp`: replace the block with "Compute camera-relative
   wave displacement (dx, dy, dz, fMediumWeight) and unblended combined beach +
   low-wave unit normal (xyz) for Water.vert. The output grid matches the active
   mesh LOD 1:1: only the top-left (iWaterActiveQuadX+1) by
   (iWaterActiveQuadY+1) rectangle is written. Water.vert maps its vertices onto
   that same rectangle, so prior-LOD texels outside it remain unused."
8. `CameraBase.cpp`: replace "5% band" with "the
   kfLevelOfDetailHysteresisFraction band".
9. `RenderTargetTextures.cpp`: replace "the square root of the excess ratio"
   with "the square root of iLayerLimit / (iTilesX * iTilesY)".
10. `WaterWrappersBase.h`: replace "twice the mip-aligned border
    (std::bit_floor of the density)" with "twice WaterFoamTileBorder(density)".

Rewrap only the edited Markdown paragraphs at about 80 columns and keep C++ and
GLSL comment wrapping per the style guide. Before deleting a duplicated clause,
confirm its owner still states it; if an owner has lost the fact, keep it at the
owner rather than deleting the last copy.

Risk trigger: Tier 1 — documentation and comment text only
(`.agents/references/risk-tiers.md`). No code, layout, binding,
determinism/CRC, `.pack` format, replay, wire, threading, allocation, or shader
behavior changes, and no live or visual verification applies.

## Critical files

- `Engine/Data/Shaders/Water/AGENTS.md`
- `Engine/Source/Graphics/Managers/AGENTS.md`
- `Engine/Source/Graphics/Render/AGENTS.md`
- `Engine/Data/Shaders/Water/WaterDisplacement.comp`
- `Engine/Source/Graphics/CameraBase.cpp`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp`
- `Engine/Source/Ui/WaterWrappersBase.h`

## In scope

- Water `AGENTS.md` `## Retained Foam`: the presentation bullet's footprint-cap
  clause and the "`RecordWaterFoam` then regenerates every layer's mips" clause.
- Managers `AGENTS.md`: the `### CommandBufferManager` foam bullet (adding only
  the per-mip barrier rule), and the `### TextureManager` water foam
  paragraph's outer-ring fade clause and recording sentences.
- Render `AGENTS.md`: the empty-tile clauses in the `## Precision and History`
  foam bullet, and the foam sentences of `## Area Roles` (tile margin, storage
  sizing, outer-ring fade).
- The four `//` comments named in Context items 7-10.

## Out of scope

- Every code or GLSL statement, including the commented lines' code.
- Any fact not listed in Context, and any other paragraph of the three guides.
- `Engine/Data/Shaders/Water/Water.vert`, `WaterFoamPresentation.h`,
  `WaterFoamUniforms.cpp`, and every other file.
- The visible-area latch key, foam storage sizing, and foam presentation
  behavior.

## Acceptance criteria

- The diff settles this: each fact in Context items 1-6 is stated once, at the
  owner named there, and each former copy links or cites that owner; the
  per-mip barrier rule survives in `### CommandBufferManager`; links resolve.
- The diff settles this: the four comments read as Design items 7-10 describe,
  and the change touches only Markdown prose and comment text.

## Notes

- Origin: accepted Medium findings from the final review round of the water
  foam world-tile-grid change — progressive-disclosure findings on the three
  guides (six, three also raised by the adversarial review and one by the
  coherence review) and comment-review findings on the four comments.
- `Documents/Plans/Engine/WaterVertDisplacementNormalComment.md` fixes a
  separate `Water.vert` comment and shares no file with this Plan.
