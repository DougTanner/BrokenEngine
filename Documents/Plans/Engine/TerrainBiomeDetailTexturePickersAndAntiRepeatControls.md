<!-- broken-engine-plan/v2 {"agentCli":"agy","createdUtc":"2026-12-05T16:50:37.943Z","dependsOn":[]} -->
# Terrain Biome Detail Texture Pickers and Per-Material Anti-Repeat Controls

## Context

In `Engine/Data/Shaders/Terrain/Terrain.frag`, rock and beach detail materials
already sample dedicated seamless texture pairs via Set-0 bindless catalogs
(`TextureManager::kpTerrainRockCrcs` and `TextureManager::kpTerrainBeachCrcs`
in `Engine/Source/Graphics/Managers/TextureManager.h`) with live chevron
pickers in `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenTerrain.cpp`.
Biome Detail (Grass and Soil) lacks both dedicated textures and pickers, and
terrain anti-repetition controls are incomplete compared to Water:

1. **No dedicated Grass/Soil textures or pickers:**
   `Engine/Data/Shaders/Terrain/Terrain.frag:254,260` samples
   `noiseTextureSampler` (`[BC4]Noise.png`) for Grass detail albedo and
   `sandNormalsSampler0` (Set-1 binding 10, `SandNormal0.jpg`) for Grass detail
   normals; `Terrain.frag:270,276` samples `noiseTextureSampler` for Soil
   detail albedo and `rockNormalsSampler2` (Set-1 binding 11, bound to
   `data::kTexturesTerrainBC5RockNormal4jpgCrc` in
   `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp:261`) for
   Soil detail normals. `TweaksScreenTerrain.cpp:50-66` exposes blend and scale
   sliders under `Biome Detail` but no Grass or Soil texture pickers.
2. **Incomplete per-material anti-repeat controls:**
   `Engine/Source/Ui/TerrainWrappersBase.h:33-34,43-44,63-64` shares one
   `gTerrainVegetationPatchBlendStrength` / `gTerrainVegetationPatchScale` pair
   across Macro Breakup, Grass, and Soil, and exposes no per-material enable
   checkboxes. By contrast, Water
   (`Engine/Source/Ui/WaterWrappersBase.h:232-239`,
   `gWaterNormalPatchBlendOneEnabled`..`gWaterNormalExtraSamplePatchBlendEnabled`;
   `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenWater.cpp:301-308`;
   `Engine/Source/Graphics/Render/WaterUniforms.cpp:260-265,345-368`) provides
   a per-layer patch blend slider and a per-layer `WrapperToggle` checkbox
   under `Break Repetition`, each gated CPU-side by
   `gBreakRepetition.Get<bool>() && <layerEnabled>.Get<bool>()`.

At landing review, the user directed filing a follow-up Plan to add proper
Biome Detail (Grass and Soil) texture pairs and live chevron pickers alongside
per-material anti-repeat sliders and checkboxes for all five terrain texture
groups (Rock, Beach, Grass, Soil, and Macro Breakup).

## Design

1. **Seamless Grass and Soil texture pairs (`Engine/Data/Textures/Terrain/`):**
   - Run `git sparse-checkout disable` before adding assets under
     `Engine/Data/Textures/Terrain/`.
   - Add dedicated seamless CC0 `[BC7]` albedo and `[BC5]` normal texture pairs
     (with matching `.txt` license/attribution sidecars per
     `Engine/Data/AGENTS.md`) for Grass (3-4 distinct styles, e.g., meadow
     grass, lush grass, dry grass, moss/clover) and Soil (3-4 distinct styles,
     e.g., rich loam, forest floor, dry earth, muddy dirt).
   - Every catalog entry `0..N` (including index `0` as the default dedicated
     style) is a dedicated seamless `[BC7]` albedo + `[BC5]` normal pair,
     removing the generic `[BC4]Noise.png` and borrowed
     `sandNormalsSampler0`/`rockNormalsSampler2` reads from Grass and Soil so
     `Terrain.frag` uses a single branchless RGB+normal sampling path with no
     legacy-noise fallback.
   - Measure and record exact UNORM mean RGB values for each new `[BC7]` albedo
     so centered modulation in `Terrain.frag` stays neutral around `1.0` per
     channel.

2. **Texture catalogs and boot preloading
   (`Engine/Source/Graphics/Managers/TextureManager.h`):**
   - Mirror the Rock/Beach catalog declarations (`TextureManager.h:142-205`):
     add `kpTerrainGrassCrcs`, `kiTerrainGrassTextureCount =
     std::ssize(kpTerrainGrassCrcs)`, `kpTerrainGrassNormalCrcs`,
     `kpTerrainGrassNames`, and `kpf3TerrainGrassMeanColors` (with matching
     `static_assert`s), plus the parallel `kpTerrainSoil*` arrays.
   - Extend `kPriorityTextures` (`TextureManager.h:232-246`) to preload every
     new Grass and Soil albedo and normal CRC at boot without duplicates so
     live chevron switches never display a placeholder
     (`Engine/Source/Graphics/Managers/AGENTS.md` `### TextureManager`).

3. **Per-material anti-repeat wrappers, pickers, and Tweaks UI
   (`Engine/Source/Ui/TerrainWrappersBase.h`,
   `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenTerrain.cpp`):**
   - Add `gTerrainGrassTexture(0i64,
     TextureIndices(TextureManager::kiTerrainGrassTextureCount))` and
     `gTerrainSoilTexture(0i64,
     TextureIndices(TextureManager::kiTerrainSoilTextureCount))`.
   - Mirror the Water anti-repetition pattern (`WaterWrappersBase.h:232-239`,
     `TweaksScreenWater.cpp:301-308`): replace the shared
     `gTerrainVegetationPatchBlendStrength` and
     `gTerrainVegetationPatchScale` with independent strength (`[0.0f, 1.0f]`),
     scale (`[0.01f, 1.0f]`), and boolean enable wrappers for all five terrain
     texture groups:
     - Rock: existing `gTerrainRockPatchBlendStrength` /
       `gTerrainRockPatchScale` + `gTerrainRockPatchBlendEnabled(true)`
     - Beach: existing `gTerrainBeachPatchBlendStrength` /
       `gTerrainBeachPatchScale` + `gTerrainBeachPatchBlendEnabled(true)`
     - Grass: `gTerrainGrassPatchBlendStrength`, `gTerrainGrassPatchScale`,
       `gTerrainGrassPatchBlendEnabled(true)`
     - Soil: `gTerrainSoilPatchBlendStrength`, `gTerrainSoilPatchScale`,
       `gTerrainSoilPatchBlendEnabled(true)`
     - Macro Breakup: `gTerrainMacroBreakupPatchBlendStrength`,
       `gTerrainMacroBreakupPatchScale`,
       `gTerrainMacroBreakupPatchBlendEnabled(true)`
   - In `RenderTerrainSection` (`TweaksScreenTerrain.cpp`):
     - Under `Biome Detail`, add `ChevronIndexSelector` rows for
       `Terrain Grass Texture` (`TextureManager::kpTerrainGrassNames`) and
       `Terrain Soil Texture` (`TextureManager::kpTerrainSoilNames`), and place
       the Grass, Soil, and Macro Breakup patch blend strength and scale
       sliders alongside their material sliders.
     - Add a `Break Repetition` separator section holding
       `gTerrainPatchWeightThreshold` and the five `WrapperToggle` checkboxes
       named from their wrapper identifiers per `Engine/Source/Ui/AGENTS.md`
       `## Wrapper Contracts`.

4. **Uniform layout, CPU publication, pipeline cleanup, and shader
   (`Engine/Data/Shaders/ShaderGlobalLayout.h`,
   `Engine/Source/Graphics/Render/GlobalUniforms.cpp`,
   `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp`,
   `Engine/Data/Shaders/Terrain/Terrain.frag`):**
   - In `ShaderGlobalLayout.h`: replace `fTerrainVegetationPatchBlendStrength`
     and `fTerrainVegetationPatchScale` with independent Grass, Soil, and Macro
     Breakup patch blend strength and scale fields, and add Grass and Soil
     Set-0 bindless albedo/normal texture indices and mean colors.
   - In `GlobalUniforms.cpp::PopulateTerrainParameters`:
     - Gate all five patch blend strengths CPU-side via
       `bBreakRepetition && gTerrain<Material>PatchBlendEnabled.Get<bool>() ?
       gTerrain<Material>PatchBlendStrength.mfCurrent : 0.0f` (mirroring
       `WaterUniforms.cpp:260-265`).
     - Resolve and publish Grass and Soil Set-0 bindless indices via
       `gpTextureManager->mTextureDescriptors.CrcToIndex(...)` and their
       catalog mean colors.
   - In `WorldLightingShadowPipelines.cpp:260-261` and `Terrain.frag:32-33`:
     remove the now-unused Set-1 bindings 10 (`sandNormalsSampler0`) and 11
     (`rockNormalsSampler2`) once Grass and Soil normals read through Set-0
     bindless `pTextures[]` + `samplerRepeat`.
   - In `Terrain.frag`:
     - Sample Grass and Soil albedo and normal through
       `pTextures[nonuniformEXT(...)]` + `samplerRepeat` with
       `TextureGradPatched` and centered RGB modulation around their catalog
       mean colors (removing `noiseTextureSampler` reads from Grass and Soil;
       `noiseTextureSampler` remains only for Macro Breakup).
     - Use separate island-local `PatchTriangle` instances for Macro Breakup
       (seed `102u`), Grass (seed `103u`), and Soil (seed `104u`): construct
       the Macro Breakup `PatchTriangle` whenever
       `bHasVegetation && (bNeedsMacroBreakup || bNeedsSharpVegetation)` and
       its effective patch blend strength is positive (so height-lerp mask
       sharpening still uses the patch triangle when
       `fTerrainMacroBreakupBlend == 0.0f`), and construct the Grass and Soil
       `PatchTriangle` instances only when each material is active and its
       effective patch blend strength is positive.
     - Preserve `fGrassFraction` classification before rock/beach modulation,
       `fLandWeight` submerged-skirt gating, and CPU framing-fade gating in
       `PopulateTerrainParameters`.

5. **Documentation (`Engine/Data/Shaders/Terrain/AGENTS.md`):**
   - Update `## Island and Material Invariants` to document Grass and Soil
     Set-0 bindless catalogs, removal of Set-1 bindings 10/11, and independent
     per-material patch triangles and anti-repeat controls.

## Critical files

- `Engine/Data/Textures/Terrain/[BC7]*.png`, `[BC5]*Normal.png`, `*.txt` —
  new seamless Grass and Soil albedo/normal pairs and CC0 sidecars.
- Generated `Data/Texture.h` (e.g.,
  `Projects/<Project>/Platforms/VisualStudio2026/Output/Data/Texture.h`) —
  regenerated by DataPacker export with new texture CRCs.
- `Engine/Source/Graphics/Managers/TextureManager.h` — Grass and Soil catalogs,
  mean colors, and `kPriorityTextures` entries.
- `Engine/Data/Shaders/ShaderGlobalLayout.h` — Grass/Soil bindless indices,
  mean colors, and per-material patch blend/scale fields.
- `Engine/Source/Graphics/Render/GlobalUniforms.cpp` —
  `PopulateTerrainParameters` CPU gating and Set-0 bindless index publication.
- `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp` — remove
  obsolete Set-1 bindings 10 and 11 on `kPipelineTerrain`.
- `Engine/Data/Shaders/Terrain/Terrain.frag` — Set-0 bindless Grass/Soil
  sampling and independent Macro Breakup / Grass / Soil patch triangles.
- `Engine/Source/Ui/TerrainWrappersBase.h` — Grass/Soil texture pickers and
  per-material anti-repeat strength, scale, and enable wrappers.
- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenTerrain.cpp` —
  `ChevronIndexSelector` rows under `Biome Detail`, per-material patch sliders,
  and `Break Repetition` toggle section.
- `Engine/Data/Shaders/Terrain/AGENTS.md` — synchronize terrain shader
  invariants.

## In scope

- Adding seamless CC0 `[BC7]` albedo + `[BC5]` normal Grass and Soil texture
  pairs and `.txt` sidecars under `Engine/Data/Textures/Terrain/` and running
  DataPacker `Local` export so generated `Data/Texture.h` and `.pack` data
  include them.
- `TextureManager.h`: Grass and Soil catalogs, measured UNORM mean colors, and
  boot priority preloading.
- `TerrainWrappersBase.h` and `TweaksScreenTerrain.cpp`: Grass/Soil chevron
  pickers, independent patch blend/scale sliders, and per-material
  `Break Repetition` enable checkboxes for Rock, Beach, Grass, Soil, and Macro
  Breakup.
- `ShaderGlobalLayout.h`, `GlobalUniforms.cpp`,
  `WorldLightingShadowPipelines.cpp`, and `Terrain.frag`: Set-0 bindless
  Grass/Soil sampling, Set-1 binding 10/11 removal, and independent
  per-material patch-blend gating and triangle construction.
- `Engine/Data/Shaders/Terrain/AGENTS.md`: update terrain material and patch
  documentation.

## Out of scope

- Changes to island `.pack` formats, `common::IslandHeader`, or Gaea baking.
- Changes to simulation state, `BT_SERVER` behavior, or deterministic CRC.
- Persisting Tweaks picker or anti-repeat slider values in
  `GraphicsSettings.bin` (global `gBreakRepetition` remains the sole persisted
  user toggle).
- Canopy shading, POM, or grass-shell passes (owned by
  `Documents/Plans/Engine/IslandCanopyShadingAndCloseZoomRelief.md`).

## Risk triggers and invariants

- **Risk tier:** Tier 3 (cross-subsystem change spanning asset pipeline /
  DataPacker texture export and generated `Data/Texture.h` regeneration,
  Graphics texture catalogs/pipelines/uniform layout, Terrain GLSL shader, and
  Tweaks UI).
- **Client-only visual state:** All new wrappers, catalog indices, and uniforms
  stay strictly `BT_CLIENT` and outside simulation state and CRC.
- **Zero placeholder flashes:** Every selectable Grass and Soil albedo/normal
  CRC must appear in `TextureManager::kPriorityTextures` without duplicates.
- **Global `gBreakRepetition` precedence:** Disabling `gBreakRepetition` in
  Graphics Settings must still force all five terrain patch blend strengths to
  `0.0f` CPU-side regardless of individual Tweaks checkboxes.
- **No camera-cell seam shifts:** Macro Breakup, Grass, and Soil patch
  triangles must use `f2InIslandLocalPosition` via `MakeLocalPatchTriangle` so
  patterns remain invariant across camera-cell crossings.

## Acceptance criteria

1. **Build and asset export:** DataPacker (`Local` export), Client, and Server
   build cleanly via `/compile` with zero warnings/errors, and generated
   `Data/Texture.h` includes all new Grass and Soil texture CRCs.
2. **Human visual verification in worktree before merge
   (`.agents/references/visual-verification.md`):**
   - Open the executing worktree's `BrokenEngineSandbox.sln` and
     `BrokenEngineSandboxServer.sln` via PowerShell `Start-Process` and pause
     for user inspection before landing.
   - In `Tweaks -> Terrain -> Biome Detail`, cycle `Terrain Grass Texture` and
     `Terrain Soil Texture` chevrons and confirm each style switches live with
     no placeholder flash, neutral color balance (no sudden darkening/tint
     shift), and matching detail normals.
   - In `Tweaks -> Terrain -> Break Repetition`, toggle each of the five
     per-material enable checkboxes (Rock, Beach, Grass, Soil, Macro Breakup)
     and adjust each material's patch blend strength and scale sliders to
     confirm independent anti-repetition control, and confirm toggling global
     `Break Repetition` off in Graphics Settings disables all five.
   - Apply any user-requested default style or tuning adjustments before
     proceeding to `/finalize-changes`.

## Notes

- Because `WorldLightingShadowPipelines.cpp` uses implicit binding increments
  for entries without `.iExplicitBinding`, removing the two Set-1 entries at
  lines 260-261 (`sandNormalsSampler0`, `rockNormalsSampler2`) shifts
  subsequent implicit bindings unless `ambientLightingSampler` (currently
  binding 12) keeps an explicit `.iExplicitBinding = 12` or `Terrain.frag`
  updates its binding number to match; verify every Set-1 binding index in
  `kPipelineTerrain` and `Terrain.frag` stays aligned.
