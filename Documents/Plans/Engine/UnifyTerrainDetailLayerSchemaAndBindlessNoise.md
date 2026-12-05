<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T20:34:01.301Z","dependsOn":[],"tier":3} -->
# Unify Terrain Detail Layer Schema and Move Terrain Noise to Set-0 Bindless

## Context

Terrain material detail configuration and sampling currently duplicate parallel
tables, flat uniform fields, and per-material shader code across four layers
(rock, beach, grass, and soil), while `kPipelineTerrain` retains one legacy
Set-1 tiled-texture binding:

- `Engine/Source/Graphics/Managers/TextureManager.h:142-267` defines four
  parallel catalog groups (`kpTerrainRock*`, `kpTerrainBeach*`,
  `kpTerrainGrass*`, `kpTerrainSoil*`), each repeating separate arrays for
  albedo CRCs, normal CRCs, UI display names, and mean color or luminance, plus
  12 `static_assert` size checks and 8 separate `std::ranges::copy` calls in
  `kPriorityTextures` (`TextureManager.h:294-312`).
- `Engine/Data/Shaders/ShaderGlobalLayout.h:373-385,403-424` and
  `Engine/Source/Graphics/Render/GlobalUniforms.cpp:543-635` expose and
  populate flat per-material terrain detail uniform fields alongside the binary
  `uiTerrainPatchBlendMask` (`ShaderGlobalLayout.h:402`).
  `Engine/Data/Shaders/ShaderLayoutsBase.h:89` already declares
  `layout(scalar) uniform;`, and `ShaderGlobalLayout.h:8-30` already uses
  embedded sub-structs (`PatchLatticeLayout`, `AreaToUvLayout`,
  `SpreadPassNormalizationLayout`) inside `GlobalLayout`.
- `Engine/Data/Shaders/Terrain/Terrain.frag:185-285` repeats the same
  patch-triangle, centered albedo modulation, BC5 detail-normal decoding, and
  `TiltNormal` weighting pattern across rock, beach, grass, and soil.
- `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp:272`,
  `Engine/Data/Shaders/ShaderLayoutsBase.h:178`, and
  `Engine/Data/Shaders/Terrain/Terrain.frag:39,131-132` bind and read
  `data::kTexturesWaterBC4NoisepngCrc` through Set-1 `kiTerrainBindingNoise`
  (`noiseTextureSampler`), making it the sole remaining Set-1 tiled-texture
  sampler on `kPipelineTerrain`. That asset is already priority-preloaded at
  boot in `TextureManager::kpWaterFoamBreakupCrcs` (`TextureManager.h:134,300`),
  so its Set-0 bindless descriptor index is valid on the first rendered frame.

This follow-up was requested as a structural cleanup after landing the biome
detail pickers and binary anti-repetition controls, keeping the binary
`uiTerrainPatchBlendMask` and UV-derived patch scales intact.

## Design

This change is a behavior-preserving refactor of terrain detail catalogs,
`GlobalLayout` terrain detail uniforms, `Terrain.frag` detail sampling, and
`kPipelineTerrain`'s noise descriptor:

1. **Unified terrain style catalog (`TextureManager.h`):**
   - Introduce `struct TerrainStyleEntry` holding `albedoCrc`, `normalCrc`,
     `name`, and `XMFLOAT3A f3MeanColor`. For beach entries, populate
     `f3MeanColor` with `{fMeanLuminance, fMeanLuminance, fMeanLuminance}` using
     the existing Rec.709 mean luminance values from
     `kpfTerrainBeachMeanLuminances` (`TextureManager.h:196-202`) so beach
     modulation in `Terrain.frag:220` preserves the exact existing luminance
     values bit-for-bit.
   - Replace the four parallel array groups (`kpTerrainRock*`,
     `kpTerrainBeach*`, `kpTerrainGrass*`, `kpTerrainSoil*`) with four
     `TerrainStyleEntry` arrays, keeping `kiTerrain*TextureCount` derived from
     each table's size so `Engine/Source/Ui/TerrainWrappersBase.h:24,32,42,46`
     continues to compile unchanged.
   - Project `kpTerrain*Names` via a `consteval` helper into
     `std::array<std::string_view, N>` so `TweaksScreen::ChevronIndexSelector`
     calls in `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenTerrain.cpp`
     (`29,38,49,53`) need no signature or call-site changes.
   - Copy both `albedoCrc` and `normalCrc` from each table into
     `kPriorityTextures` (`TextureManager.h:294-312`) using a helper loop over
     the unified tables.

2. **Structured terrain detail uniforms (`ShaderGlobalLayout.h`,
   `GlobalUniforms.cpp`):**
   - Add two concrete embedded structs in `ShaderGlobalLayout.h` under the
     existing `layout(scalar) uniform;` contract, replacing the flat
     per-material terrain detail fields in `GlobalLayout`:
     - `struct TerrainDetailLayerLayout` (for `terrainGrassDetail` and
       `terrainSoilDetail`): `vec3 f3MeanColor`, `uint32_t uiAlbedoTextureIndex`,
       `uint32_t uiNormalTextureIndex`, `float fDetailScale`,
       `float fDetailBlend`, and `float fNormalBlend`.
     - `struct TerrainMultiNormalDetailLayerLayout` (for `terrainRockDetail`
       and `terrainBeachDetail`): `vec3 f3MeanColor`,
       `uint32_t uiAlbedoTextureIndex`,
       `uint32_t puiNormalTextureIndices[3]`, `float fAlbedoScale`,
       `float fAlbedoBlend`, `float pfNormalScales[3]`, and
       `float fNormalBlend`.
   - In `PopulateTerrainParameters` (`GlobalUniforms.cpp:531-636`), populate
     `terrainRockDetail`, `terrainBeachDetail`, `terrainGrassDetail`, and
     `terrainSoilDetail` from the unified `TerrainStyleEntry` tables; beach
     writes `entry.f3MeanColor` (all three components equal to the existing
     Rec.709 mean luminance) and `Terrain.frag` reads
     `terrainBeachDetail.f3MeanColor.x` so luminance-only beach modulation stays
     identical.
   - Add `uint32_t uiTerrainNoiseTextureIndex` to `GlobalLayout` and populate
     it in `PopulateTerrainParameters` via
     `gpTextureManager->mTextureDescriptors.CrcToIndex(data::kTexturesWaterBC4NoisepngCrc)`.
   - Keep `uiTerrainPatchBlendMask`, `fTerrainPatchWeightThreshold`, the five
     `kuiTerrainPatchBlend*Bit` constants (`ShaderLayoutsBase.h:180-184`), the
     five Break Repetition checkboxes, and UV-derived patch scales unchanged.

3. **Shared `Terrain.frag` detail helpers and Set-0 bindless noise
   (`Terrain.frag`, `WorldLightingShadowPipelines.cpp`,
   `ShaderLayoutsBase.h`):**
   - Remove `kiTerrainBindingNoise` from `ShaderLayoutsBase.h:178`, its Set-1
     descriptor entry from `kPipelineTerrain` in
     `WorldLightingShadowPipelines.cpp:272`, and `noiseTextureSampler` from
     `Terrain.frag:39`.
   - Update macro-breakup noise reads (`Terrain.frag:131-132`) to call the
     Set-0 bindless `TextureGradPatched` overload
     (`Engine/Data/Shaders/ShaderPatchBlending.h:116`) with
     `pTextures[nonuniformEXT(globalLayout.uiTerrainNoiseTextureIndex)]`,
     `samplerRepeat`, and `bool bMacroBreakupPatchEnabled`, preserving the
     existing gating (`bHasVegetation && (bNeedsMacroBreakup || bNeedsSharpVegetation)`)
     so the sharpening-only path (`fTerrainMacroBreakupBlend == 0`) still
     samples noise.
   - Extract `ApplyWeightedTerrainNormal` in `Terrain.frag` for the shared
     weighted-`TiltNormal` step across rock, beach, grass, and soil, and extract
     `ApplyTerrainDetailLayer` in `Terrain.frag` to collapse the duplicated
     grass and soil detail blocks (`Terrain.frag:236-284`), keeping every
     formula, threshold, and framing-fade gate identical.

4. **Documentation (`Engine/Data/Shaders/Terrain/AGENTS.md`):**
   - Update `## Island and Material Invariants` to name
     `TerrainDetailLayerLayout`, `TerrainMultiNormalDetailLayerLayout`, and
     `uiTerrainNoiseTextureIndex` Set-0 bindless noise sampling, removing
     references to `noiseTextureSampler` and `kiTerrainBindingNoise`.

## Critical files

- `Engine/Source/Graphics/Managers/TextureManager.h`
- `Engine/Data/Shaders/ShaderLayoutsBase.h`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Source/Graphics/Render/GlobalUniforms.cpp`
- `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp`
- `Engine/Data/Shaders/Terrain/Terrain.frag`
- `Engine/Data/Shaders/Terrain/AGENTS.md`

## In scope

- `Engine/Source/Graphics/Managers/TextureManager.h`: replace parallel rock,
  beach, grass, and soil catalog arrays with `TerrainStyleEntry` tables,
  `consteval` name-array projections, and unified `kPriorityTextures` assembly.
- `Engine/Data/Shaders/ShaderGlobalLayout.h` and
  `Engine/Source/Graphics/Render/GlobalUniforms.cpp`: replace flat per-material
  terrain detail fields with `TerrainDetailLayerLayout` (`terrainGrassDetail`,
  `terrainSoilDetail`) and `TerrainMultiNormalDetailLayerLayout`
  (`terrainRockDetail`, `terrainBeachDetail`), and add
  `uiTerrainNoiseTextureIndex` populated from
  `data::kTexturesWaterBC4NoisepngCrc`.
- `Engine/Data/Shaders/ShaderLayoutsBase.h` and
  `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp`: remove
  `kiTerrainBindingNoise` and its Set-1 descriptor entry on `kPipelineTerrain`.
- `Engine/Data/Shaders/Terrain/Terrain.frag`: switch macro-breakup noise reads
  to Set-0 bindless `pTextures[]` + `samplerRepeat` and extract
  `ApplyWeightedTerrainNormal` and `ApplyTerrainDetailLayer` preserving
  existing shading math and sharpening-only noise gating.
- `Engine/Data/Shaders/Terrain/AGENTS.md`: update binding and uniform notes in
  `## Island and Material Invariants`.
- `Engine/Source/Ui/TerrainWrappersBase.h` and
  `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenTerrain.cpp`: untouched
  unless a projected name-array or count symbol requires a mechanical update.

## Out of scope

- Reintroducing per-material `PatchBlendStrength` or `PatchScale` sliders, or
  changing `uiTerrainPatchBlendMask`, `kuiTerrainPatchBlend*Bit`, the five
  Break Repetition checkboxes, or UV-derived patch scales.
- Changing terrain shading math, material masks, mean color/luminance values,
  texture assets, or Tweaks control labels and defaults.
- Refactoring water texture catalogs (`kpWater*`) or other pipelines' Set-1
  bindings (for example `WorldLightingShadowPipelines.cpp:395`).
- Changes to simulation state, `BT_SERVER`, deterministic CRC, `.pack` formats,
  or `kiVersion` constants.

## Acceptance criteria

1. **Build and shader compilation:** Client, Server, and DataPacker (shader
   re-export) build cleanly via `/compile` with zero errors or warnings.
2. **No legacy Set-1 noise binding:** `kiTerrainBindingNoise` and
   `noiseTextureSampler` no longer appear in `ShaderLayoutsBase.h`,
   `WorldLightingShadowPipelines.cpp`, `Terrain.frag`, or
   `Engine/Data/Shaders/Terrain/AGENTS.md`.
3. **CPU/GLSL layout and noise-descriptor agreement:** Packed `Terrain.frag`
   SPIR-V passes `spirv-val` under Vulkan 1.2 scalar layout with every member
   offset and array stride of `TerrainDetailLayerLayout`,
   `TerrainMultiNormalDetailLayerLayout`, and `uiTerrainNoiseTextureIndex`
   matching C++ `GlobalLayout`; `uiTerrainNoiseTextureIndex` resolves to
   `data::kTexturesWaterBC4NoisepngCrc` sampled with `samplerRepeat`; and both
   noise reads in `Terrain.frag:120-133` remain active, including the
   sharpening-only branch on mixed vegetation and rock/beach fragments
   (`bHasVegetation` and active rock or beach) when
   `fTerrainMacroBreakupBlend == 0` and `fTerrainMaskHeightSharpness > 0`.
4. **Runtime validation:** Launching the client via `/agent-harness` renders
   terrain cleanly with zero Vulkan validation errors on `kPipelineTerrain`,
   exercises both macro breakup and the sharpening-only branch on a mixed
   vegetation and rock/beach fixture (macro breakup blend at zero with mask
   height sharpness positive), and records evidence that both noise reads
   execute in the sharpening-only case. Visual parity checks follow
   `.agents/references/visual-verification.md`.

## Notes

- **Change Workflow tier:** Tier 3 — changes the shared CPU/GLSL `GlobalLayout`
  uniform buffer data layout (`ShaderGlobalLayout.h`, consumed by
  `BufferManager.cpp` and terrain shaders), a Tier 3 data-layout trigger under
  `.agents/references/risk-tiers.md`. No determinism/CRC, wire/protocol,
  serialization/`.pack`/`kiVersion`, save/replay, threading, or trust-boundary
  exposure.
- **Preserved user direction:** Keep the binary `uiTerrainPatchBlendMask` and
  five Break Repetition checkboxes with UV-derived patch scales intact.
- **No `dependsOn` edges:** Independent of other active Engine plans (minor
  file overlap in `Terrain.frag`, `ShaderGlobalLayout.h`, and
  `GlobalUniforms.cpp` is accepted per `Documents/Plans/AGENTS.md`).
