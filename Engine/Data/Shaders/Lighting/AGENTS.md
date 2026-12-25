# Lighting Shaders - Dynamic Light Deposit and Spread

Dynamic lights follow `deposit -> spread -> combine -> temporal`. Deposit
shaders write three EWNS targets (EWNS is defined in the shader hub);
visible-light billboards instead render directly into the main framebuffer. Hex
shields provide an additional surface-normal depositor from Objects
(`../Objects/AGENTS.md`), and flipbook particles provide an additional
depositor from Particles (`../Particles/AGENTS.md`).

## Pipeline Contracts

- Readers sample the single lighting layer through `lightingAreaToUv`;
  `f4LightingArea` holds its world area. The spread's terrain height fade
  applies unconditionally at `fBaseHeight`. Render
  (`../../../Source/Graphics/Render/AGENTS.md` `## Ordering and Publication`)
  owns the refresh schedule, targets, and per-frame attachment load clears.
- Area and point deposits fade against the padded lighting-texture boundary, not
  the visible-area edge. Rotation can move point-light texture coordinates
  outside `[0,1]`, so that path uses clamped sampling.
- Each spread pass outputs only a blur of the pass before it, dimmed by the
  height fade, and never adds light; pass 0 reads the deposit and also deepens
  each light's color. `kRingConstants` in `LightingSpread.frag` and
  `SpreadPassNormalizationLayout::f2WeightSumInverse` in `LightingUniforms.cpp`
  must stay paired on per-ring normalization of the directional lobes. The
  shader ring loop's derived per-ring tap count at both interpolation endpoints
  (`gSpreadDirectionCount`/`gSpreadRingCount` and
  `gSpreadDirectionCountEnd`/`gSpreadRingCountEnd` in `LightingWrappersBase.h`)
  must not exceed `kuiMaxRingDirectionCount` without updating
  `kuiMaxRingDirectionCount` and `kRingConstants` together in
  `LightingSpread.frag`.
- `gSpreadPassCount` mainly sets smoothness; brightness and reach stay about the
  same only at counts near `kiSpreadReferencePassCount`. `RenderLightingGlobal`
  (`LightingUniforms.cpp`) converts the spread distance, directionality, height
  fade, and combine curve weights from `kiSpreadReferencePassCount` passes to
  the active count, so a new per-pass effect that compounds along the chain
  needs its own conversion there.
- Combine (`LightCombine.comp`) alone applies each pass's combine curve weight,
  then sums the passes, scales the sum by `gSpreadBrightness` over
  `kiSpreadReferencePassCount`, and tone maps it into the directional combine
  targets (`RenderTargetTextures::mpCombineTextures`); `f3MaxCap` in
  `LightCombine.comp` owns the directional gain-cap and headroom contract.
  `LightingTemporal.comp` owns the directional temporal blend, rejecting history
  whose reprojected coordinate leaves `[0, 1]`; reset uses current data only.
  History copy then reads the resolved directional outputs to publish history
  and derive the precomputed ambient target, so ambient matches those clamped
  outputs with no separate ambient history. That ambient target holds the
  average of the stored EWNS values (formula at `combineImageAmbient` in
  `LightingHistoryCopy.comp`), so a consumer reads ambient in one texture sample
  instead of sampling the directional targets. Combine, temporal, and history
  copy dispatch over the whole combine texture.
- Light-type textures are pre-blurred for deposits. Visible sprites continue
  sampling the original textures.

Lighting coverage past the view follows `engine::gExtraArea`
(`../../../Source/Graphics/AGENTS.md` `## World and Camera Contracts`).
Consumers sample the lighting textures through the border sampler, whose
outside-the-texture color is transparent black, so a sample past the texture
edge reads as no light. Switching that sampler to clamp-to-edge — the more
common default — would instead smear the outermost lit texels across the whole
off-texture margin.

The renderer's Graphics documentation (`../../../Source/Graphics/AGENTS.md`)
owns the framing texel references, world-sized texels, zoom rescaling, and
recreation behavior.
