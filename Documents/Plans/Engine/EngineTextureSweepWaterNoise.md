<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-09T20:01:29.703Z","dependsOn":[],"tier":3,"agentCli":"agy"} -->
# Engine Texture Quality Sweep: Water and Noise Shared Pools

## Context

The engine texture quality sweep replaces obsolete unselected texture
alternatives under `Engine/Data/Textures/` with curated alternatives generated
via Antigravity's `image-generator` subagents while keeping every active
picker's static default texture unchanged byte-for-byte. During the initial
sweep, the user approved combining shared-pool catalog reuse with reshaping the
water shader's fixed-size Set 1 sampler arrays into single-slot
`TexturePickerSlot` bindings, and chose to split execution into four stages.
This Plan covers Stage 2: water normals, water foam, water depth LUT, unified
noise/breakup textures, and the Water Set 1 single-slot rebinding refactor.

Current source state verified across the water and noise catalogs:

- `kpWaterNormalCrcs`
  (`Engine/Source/Graphics/Managers/TextureManager.h:99-126`) holds 17 entries
  (`shaders::kiWaterNormalCount = 17` at
  `Engine/Data/Shaders/ShaderLayoutsBase.h:208`), serving three pickers with
  distinct static defaults:
  - `gWaterNormalIndexOne` (`Engine/Source/Ui/WaterWrappersBase.h:19`, default
    `12`): `Water/[BC5]SeaWavesB.jpg`.
  - `gWaterNormalIndexTwo` (`Engine/Source/Ui/WaterWrappersBase.h:28`, default
    `15`): `Water/[BC5]StonesAndRipples.jpg`.
  - `gWaterNormalIndexThree` (`Engine/Source/Ui/WaterWrappersBase.h:37`,
    default `4`): `Water/[BC5]GreenCalm.jpg`.
- `kpWaterFoamCrcs` (`Engine/Source/Graphics/Managers/TextureManager.h:129-146`)
  holds 8 entries (`shaders::kiWaterFoamTextureCount = 8` at
  `Engine/Data/Shaders/ShaderLayoutsBase.h:140`), serving two pickers with
  distinct static defaults:
  - `gWaterFoamLowTextureIndex` (`Engine/Source/Ui/WaterWrappersBase.h:203`,
    default `5`): `Water/[BC7]FoamMultiscaleFroth.png`.
  - `gWaterFoamHighTextureIndex` (`Engine/Source/Ui/WaterWrappersBase.h:223`,
    default `1`): `Water/[BC7]FoamWindStreaks.png`.
- `kpWaterFoamBreakupCrcs`
  (`Engine/Source/Graphics/Managers/TextureManager.h:149-157`,
  `shaders::kiWaterFoamBreakupTextureCount = 3` at `ShaderLayoutsBase.h:147`)
  duplicates `kpNoiseTextureCrcs` (`TextureManager.h:203-211`), serving 8
  pickers across water, terrain, smoke, and wind with 3 distinct defaults:
  - `gWaterFoamLowBreakupTextureIndex` (`WaterWrappersBase.h:210`, default `0`),
    `gWaterFoamHighBreakupTextureIndex` (`WaterWrappersBase.h:230`, default
    `0`), `gTerrainMacroBreakupNoiseTexture`
    (`Engine/Source/Ui/TerrainWrappersBase.h:57`, default `0`), and
    `gWaterColorNoiseTexture` (`WaterWrappersBase.h:147`, default `0`):
    `Water/[BC4]Noise.png`.
  - `gWaterFoamSpawnNoiseTexture` (`WaterWrappersBase.h:191`, default `1`) and
    `gSmokeSpreadNoiseTwoTexture` (`Engine/Source/Ui/SmokeWrappersBase.h:21`,
    default `1`): `Smoke/[BC4]tex_glass_0001_MK.jpg`.
  - `gSmokeSpreadNoiseOneTexture` (`SmokeWrappersBase.h:20`, default `2`) and
    `gWindSpreadNoiseTexture` (`Engine/Source/Ui/WindWrappersBase.h:32`,
    default `2`): `Smoke/[BC4]tex_swirl_0002_MK.jpg`.
- `kpWaterDepthLutCrcs` (`TextureManager.h:213-217`) holds 1 entry:
  `gWaterDepthLookupTableTexture` (`WaterWrappersBase.h:137`, default `0`):
  `Water/DepthLut.png`.
- `Engine/Data/Shaders/Water/Water.frag:24,29,30` binds three fixed-size Set 1
  sampler arrays (`pWaterNormalSamplers[kiWaterNormalCount]`,
  `pFoamColorTextureSamplers[kiWaterFoamTextureCount]`,
  `pFoamBreakupTextureSamplers[kiWaterFoamBreakupTextureCount]`) populated via
  `PipelineManager::mppWaterNormalTextures`, `mppWaterFoamTextures`, and
  `mppWaterFoamBreakupTextures` (`PipelineManager.h:83-85`,
  `WorldLightingShadowPipelines.cpp:223-234,396,406,407`) and indexed by 7
  uniform fields (`ShaderMainLayout.h:75-77`, `ShaderWaterLayout.h:19-20,32-33`,
  written in `LightingUniforms.cpp:195-197` and `WaterUniforms.cpp:324-325,
  337-338`, read in `WaterNormalSampling.h:75-77,88-90,101-103` and
  `WaterFoamPresentation.h:40,51`).

## Design

### Worktree Preparation

Session worktrees omit `Engine/Data/Textures/` via Git sparse checkout. Run
`git sparse-checkout disable` before inspecting, adding, or deleting files
under `Engine/Data/Textures/` (root `AGENTS.md` `## Environment`).

### Shared-Pool Asset Generation

Reuse `TextureManager`'s shared semantic pools, keeping every active static
default unchanged byte-for-byte plus all `LICENSE.md` / attribution files
(`Engine/Data/AGENTS.md`), deleting obsolete unselected alternatives and their
unreferenced `.txt` sidecars, and authoring 7 new alternatives per pool via
Antigravity's `image-generator` subagent:

1. **Water normals (`kpWaterNormalCrcs`, 10 entries)**: Keep the 3 static
   defaults (`Water/[BC5]SeaWavesB.jpg`, `Water/[BC5]StonesAndRipples.jpg`,
   `Water/[BC5]GreenCalm.jpg`) at indices `0..2` and add 7 seamless tileable
   `[BC5]` tangent-space wave normal maps at `3..9` spanning distinct frequency,
   chop, swell, and wind-ripple axes. Delete the 14 obsolete unselected water
   normal files under `Engine/Data/Textures/Water/`.
2. **Water foam (`kpWaterFoamCrcs`, 9 entries)**: Keep the 2 static defaults
   (`Water/[BC7]FoamMultiscaleFroth.png`, `Water/[BC7]FoamWindStreaks.png`) at
   indices `0..1` and add 7 seamless RGBA `[BC7]` foam textures at `2..8` whose
   RGB encodes albedo and linear alpha encodes an erosion heightfield per
   `Engine/Data/Shaders/Water/AGENTS.md` `## Retained Foam`. Delete the 6
   obsolete unselected foam files under `Engine/Data/Textures/Water/`.
3. **Water depth LUT (`kpWaterDepthLutCrcs`, 8 entries)**: Keep
   `Water/DepthLut.png` at index `0` and add 7 uncompressed 1D/strip depth
   color lookup gradients at `1..7` spanning shallow-to-deep absorption and
   scattering axes.
4. **Unified noise/breakup (`kpNoiseTextureCrcs`, 10 entries)**: Retire the
   duplicate `kpWaterFoamBreakupCrcs` / `kpWaterFoamBreakupNames` /
   `kiWaterFoamBreakupTextureCount` catalog in `TextureManager.h:148-157`. Keep
   the 3 static defaults (`Water/[BC4]Noise.png`,
   `Smoke/[BC4]tex_glass_0001_MK.jpg`, `Smoke/[BC4]tex_swirl_0002_MK.jpg`) at
   indices `0..2` and add 7 seamless single-channel linear `[BC4]` noise masks
   at `3..9` spanning cellular, wispy, turbulent, ridged, curled, layered, and
   fine-grain frequency axes.

Follow `DataPacker/Source/ExportJobs/AGENTS.md` filename tags (`[BC4]`,
`[BC5]`, `[BC7]`), power-of-two sizing, and sidecar rules. Recommend placing
static defaults at the lowest indices (`0..N-1`) and updating each wrapper's
default index accordingly so every picker's default texture CRC matches its
pre-sweep default.

### Water Single-Slot Set 1 Rebinding Refactor

Replace the 3 fixed-size Water Set 1 sampler arrays with 7 single-sampler
`TexturePickerSlot` bindings so Water pickers use the same lazy-rebind path as
other Set 1 pickers:

- Add 7 enum values to `TexturePickerSlot`
  (`Engine/Source/Graphics/Objects/Pipeline.h:49`) for water normal 1/2/3,
  water foam low/high, and water foam breakup low/high.
- In `Engine/Data/Shaders/Water/Water.frag:24,29,30`, replace
  `pWaterNormalSamplers[]`, `pFoamColorTextureSamplers[]`, and
  `pFoamBreakupTextureSamplers[]` with 7 single `sampler2D` bindings (assigning
  explicit binding constants in `ShaderLayoutsBase.h` where needed so Set 1
  bindings stay disjoint). Update `WaterNormalSampling.h:75-77,88-90,101-103`
  and `WaterFoamPresentation.h:40,51` to sample those 7 samplers directly.
- Delete `kiWaterNormalCount`, `kiWaterFoamTextureCount`, and
  `kiWaterFoamBreakupTextureCount` from `ShaderLayoutsBase.h:140,147,208`.
- Delete `mppWaterNormalTextures`, `mppWaterFoamTextures`, and
  `mppWaterFoamBreakupTextures` from `PipelineManager.h:83-85` and their
  population loops in `WorldLightingShadowPipelines.cpp:223-234`. Update
  `kPipelineWater` (`WorldLightingShadowPipelines.cpp:396,406,407`) to bind
  the 7 single samplers using `.textureCrc` and `.ePickerSlot` with
  `DescriptorFlags::kSamplerMirroredRepeat`.
- Register all 7 Water pickers in `kpSet1TexturePickers` in
  `Engine/Source/Graphics/Graphics.cpp:176-192` so runtime picker changes call
  `TextureDescriptors::RebindTextureSlot` and request lazy chunk loads.
- Delete the 7 unused uniform fields (`uiWaterNormalIndexOne/Two/Three` in
  `ShaderMainLayout.h:75-77`; `uiWaterFoamLow/HighTextureIndex` and
  `uiWaterFoamLow/HighBreakupTextureIndex` in `ShaderWaterLayout.h:19-20,32-33`)
  and their CPU writes in `LightingUniforms.cpp:195-197` and
  `WaterUniforms.cpp:324-325,337-338`, preserving std140/C++ struct alignment
  and layout `static_assert`s.
- Update `WaterWrappersBase.h` (`19,28,37,137,147,191,203,210,223,230`),
  `TerrainWrappersBase.h:57`, `SmokeWrappersBase.h:20-21`, and
  `WindWrappersBase.h:32` so every wrapper uses `TextureManager::ki*Count` and
  its static default's new index.

### Risk Tier and Invariants

- **Tier 3**: spans independently owned subsystems (`Engine/Data/Textures/`,
  `Engine/Data/Shaders/`, `Engine/Source/Graphics/`, `Engine/Source/Ui/`),
  modifies shared CPU/GPU uniform and descriptor layouts
  (`ShaderLayoutsBase.h`, `ShaderMainLayout.h`, `ShaderWaterLayout.h`,
  `Water.frag`), and regenerates `Textures.h`, `Data.h`, `Textures.pack`, and
  `Textures.manifest` under
  `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/Output/Data/` via
  Local `DataPacker` export.
- **Invariants**:
  - Every water and noise picker binds the exact same default texture CRC (and
    byte-for-byte identical file) at its default index as before the change.
  - No texture catalog or UI wrapper feeds simulation state or Frame CRC.
  - All 4 excluded unused asset groups (`Ui/[BC7]CheckboxChecked.tga`,
    `Ui/[BC7]CheckboxUnchecked.tga`, `[BC4]Target.png`,
    `Particles/[BC4]Short/0.png`..`7.png`) and all `LICENSE.md` files remain
    untouched.
  - Switching any of the 7 refactored Water pickers or noise/depth LUT pickers
    rebinds Set 1 cleanly with zero descriptor staleness or Vulkan validation
    errors.

## Critical files

- `Engine/Data/Textures/Water/`
- `Engine/Data/Textures/Smoke/` (preserved `tex_glass_0001_MK.jpg` and
  `tex_swirl_0002_MK.jpg` defaults)
- `Engine/Data/Shaders/ShaderLayoutsBase.h`
- `Engine/Data/Shaders/ShaderMainLayout.h`
- `Engine/Data/Shaders/ShaderWaterLayout.h`
- `Engine/Data/Shaders/Water/Water.frag`
- `Engine/Data/Shaders/Water/WaterNormalSampling.h`
- `Engine/Data/Shaders/Water/WaterFoamPresentation.h`
- `Engine/Source/Graphics/Objects/Pipeline.h`
- `Engine/Source/Graphics/Managers/PipelineManager.h`
- `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp`
- `Engine/Source/Graphics/Managers/TextureManager.h`
- `Engine/Source/Graphics/Graphics.cpp`
- `Engine/Source/Graphics/Render/LightingUniforms.cpp`
- `Engine/Source/Graphics/Render/WaterUniforms.cpp`
- `Engine/Source/Ui/WaterWrappersBase.h`
- `Engine/Source/Ui/TerrainWrappersBase.h`
- `Engine/Source/Ui/SmokeWrappersBase.h`
- `Engine/Source/Ui/WindWrappersBase.h`

## In scope

- Disable sparse checkout and replace obsolete unselected water normal, water
  foam, water depth LUT, and shared noise/breakup textures with 7 newly
  generated alternatives per shared pool while preserving all active static
  defaults and `LICENSE.md` files byte-for-byte.
- Retire `kpWaterFoamBreakupCrcs` and unify all breakup/noise pickers onto
  `kpNoiseTextureCrcs` in `TextureManager.h`; update `kpWaterNormalCrcs`,
  `kpWaterFoamCrcs`, `kpWaterDepthLutCrcs`, and `kpNoiseTextureCrcs` plus
  their name arrays, counts, and `static_assert`s.
- Refactor Water shader Set 1 bindings from 3 fixed-size sampler arrays to 7
  single-sampler `TexturePickerSlot` bindings across `Pipeline.h`,
  `PipelineManager.h`, `WorldLightingShadowPipelines.cpp`, `Graphics.cpp`,
  `ShaderLayoutsBase.h`, `ShaderMainLayout.h`, `ShaderWaterLayout.h`,
  `Water.frag`, `WaterNormalSampling.h`, `WaterFoamPresentation.h`,
  `LightingUniforms.cpp`, and `WaterUniforms.cpp`.
- Update wrapper counts and default indices in `WaterWrappersBase.h`,
  `TerrainWrappersBase.h`, `SmokeWrappersBase.h`, and `WindWrappersBase.h`.
- Run `DataPacker` Local export and verify builds, runtime stability, and
  visual quality.

## Out of scope

- Terrain detail pairs, smoke puff, wind trail, explosion light, particle
  catalogs, cubemaps/IBL, and the `WaterSpecular.h:41` comment.
- Adding consumers, pickers, or alternatives for the 4 excluded unused asset
  groups.
- Changing Tweaks screen layouts or simulation / Frame CRC / network / save /
  replay formats.
- Modifying game-private assets under `Projects/`.

## Acceptance criteria

- AC-1: `DataPacker` Local export succeeds with 0 errors/warnings and
  regenerates `Textures.h`, `Data.h`, `Textures.pack`, and `Textures.manifest`
  under `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/Output/Data/`;
  `BrokenEngineSandbox` (Client + Server, `Debug|x64` and `Release|x64`) and
  `ModelViewer` (`Debug|x64` and `Release|x64`) compile and link cleanly via
  `/compile` with 0 errors and 0 warnings.
- AC-2: Every water and noise catalog keeps all active static default textures
  unchanged byte-for-byte at each picker's default index and adds 7 generated
  alternatives per shared pool; `kpWaterFoamBreakupCrcs`,
  `kiWaterNormalCount`, `kiWaterFoamTextureCount`,
  `kiWaterFoamBreakupTextureCount`, `mppWater*Textures[]`, the 3 Water sampler
  arrays, and the 7 `uiWater*Index*` uniform fields are removed; all 7 Water
  pickers are registered in `kpSet1TexturePickers`; the 4 excluded unused asset
  groups remain untouched.
- AC-3: Via `/agent-harness` against `BrokenEngineSandbox` Debug client (Local
  data), open Tweaks and cycle every water normal, water foam, water foam
  breakup, water depth LUT, water color noise, and foam spawn noise picker
  through all entries, confirming 0 assertions, 0 crashes, 0 Vulkan validation
  errors, and 0 missing-chunk errors in `get_logs`; run
  `Invoke-ModelViewerCapture.ps1` against `ModelViewer` Debug (Local data) and
  confirm `code: ok`, `exitCode: 0`, and empty `crashReports`.
- AC-4: Visual quality verification follows
  `.agents/references/visual-verification.md` (user live inspection and
  sign-off on water wave normals, foam alpha erosion, depth LUT gradients,
  breakup noise tileability, seams, and visual variety across all entries).

## Notes

- Locked to `agentCli: agy` because texture generation requires Antigravity's
  `image-generator` subagent.
