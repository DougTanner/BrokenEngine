<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T20:53:15.084Z","dependsOn":[]} -->
# Add Terrain Anti-Repetition Sliders and Live Terrain Texture Picker

## Context

Visual inspection of island terrain in
`Engine/Data/Shaders/Terrain/Terrain.frag` identified two remaining gaps:

1. **Visible tiling and limited anti-repetition controls:** Only rock
   (`rockSampler`, `rockNormalsSampler0..2`) and beach (`sandSampler`,
   `sandNormalsSampler0..2`) currently route through `TextureGradPatched`
   (`Engine/Data/Shaders/ShaderPatchBlending.h`). Both share one
   `gTerrainPatchBlendStrength` slider, one hardcoded
   `kfTerrainPatchWeightThreshold` (`Terrain.frag`), and fixed default lattice
   frequencies (`gTerrainRockSize.mfDefault` and
   `gTerrainBeachSandSize.mfDefault` with fixed seeds in
   `PopulateTerrainParameters`,
   `Engine/Source/Graphics/Render/GlobalUniforms.cpp`). Grass detail, soil
   detail, grass/soil detail normals, and macro breakup in `Terrain.frag` still
   use plain `textureGrad` with no patch blending.
2. **Fixed terrain detail textures with no live picker:** `kPipelineTerrain`
   (`Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp:259-266`)
   binds single fixed textures (`[BC7]Rock0.jpg`, `[BC7]Sand.png`, and three
   fixed BC5 normal maps each) with hardcoded mean constants
   (`kf3RockMeanColor` at `Terrain.frag:195` and `kfBeachMeanLuminance` at
   `Terrain.frag:217`). Water already implements a live catalog-backed chevron
   picker (`TextureManager::kpWaterNormalCrcs`/`kpWaterFoamCrcs` in
   `TextureManager.h`, `PipelineManager::mppWaterNormalTextures`/
   `mppWaterFoamTextures` in `PipelineManager.h`, `TextureIndices(...)` in
   `WaterWrappersBase.h`, `ChevronIndexSelector(...)` in
   `TweaksScreenWater.cpp`, and dynamically uniform sampler-array indexing in
   `Water.frag`).

The user requested: (1) adding anti-repetition sliders because tiling is still
visible, and (2) generating 7 new terrain textures in various styles via
imagegen and adding a live texture picker in Tweaks -> Terrain modeled on the
existing water texture picker.

## Design

Change Workflow risk tier: **Tier 3** (invariant/integration — modifies shared
CPU/GPU `GlobalLayout` and descriptor layouts and spans independently owned
subsystems: DataPacker assets, shaders, Vulkan pipelines/renderer, Tweaks UI,
and the Agent continuity probe; no simulation determinism/CRC, wire/protocol,
save/replay, threading, or trust-boundary changes).

The author recommends implementing both parts together so the new textures and
anti-repetition tuning can be evaluated live in one visual verification pass:

1. **Terrain anti-repetition sliders and shader controls:**
   - Replace the single hardcoded `kfTerrainPatchWeightThreshold` in
     `Terrain.frag` with a live uniform driven by a new wrapper in
     `Engine/Source/Ui/TerrainWrappersBase.h` (clamped to keep
     `MakePatchTriangle` transitions smooth).
   - Expose per-material patch blend strength and lattice scale/frequency
     sliders in `TerrainWrappersBase.h` and `TweaksScreenTerrain.cpp` (following
     the wrapper-to-label naming rule in `Engine/Source/Ui/AGENTS.md`) covering
     rock, beach, and vegetation/noise layers, still gated CPU-side by
     `gBreakRepetition` in `PopulateTerrainParameters` (`GlobalUniforms.cpp`).
   - Add a vegetation/noise `PatchLatticeLayout` (with a disjoint seed) in
     `ShaderGlobalLayout.h`, store the `LatticeReport` returned by
     `PopulatePatchLattice` on `PresentationContinuitySnapshot` (`Render.h`,
     `terrainVegetationLattice`), serialize it via `LatticeJson` under
     `rResult["lattices"]` (`"terrainVegetation"`) in
     `CommandPresentationContinuityProbe`
     (`Engine/Source/Agent/Commands/PresentationContinuityProbe.cpp`), and add
     `terrainVegetation` to the `presentation_continuity_probe` `lattices` key
     list in `.agents/skills/agent-harness/references/command-reference.md`.
     Route grass detail, soil detail, grass/soil detail normals, and macro
     breakup in `Terrain.frag` through `TextureGradPatched` when their blend
     strength is positive.
2. **Seven new imagegen terrain textures and live texture picker:**
   - Run `git sparse-checkout disable` in the worktree before adding files
     under `Engine/Data/Textures/Terrain/` (per root `AGENTS.md`).
   - Generate 7 new seamless tileable terrain texture styles via imagegen under
     `Engine/Data/Textures/Terrain/` — 4 rock/stone styles (`Basalt`,
     `Granite`, `Slate`, `Sedimentary`) and 3 beach/ground styles (`FineSand`,
     `CoarsePebble`, `VolcanicSand`) — each authored as a `[BC7]` albedo
     texture paired with a matching `[BC5]` tangent-space normal map derived
     from the same tileable source, with tags per
     `DataPacker/Source/ExportJobs/AGENTS.md` and `.txt` sidecars matching
     existing terrain texture sidecars. Run a Local DataPacker export build via
     `/compile` to generate `Common/DataFile.h` CRCs and pack the textures.
   - Mirror the water texture picker architecture with two paired
     albedo/normal material catalogs:
     - **Rock catalog (`kiTerrainRockTextureCount` = 5):** index `0` (default)
       is existing `[BC7]Rock0.jpg` paired with its existing 3-octave normal
       set (`[BC5]RockNormal1.jpg`, `[BC5]RockNormal2.jpg`,
       `[BC5]RockNormal4.jpg`); indices `1..4` are `Basalt`, `Granite`,
       `Slate`, and `Sedimentary`, each pairing its `[BC7]` albedo with its
       matching `[BC5]` normal map.
     - **Beach catalog (`kiTerrainBeachTextureCount` = 4):** index `0`
       (default) is existing `[BC7]Sand.png` paired with its existing 3-octave
       normal set (`[BC5]SandNormal0.jpg`, `[BC5]SandNormal1.png`,
       `[BC5]SandNormal2.png`); indices `1..3` are `FineSand`, `CoarsePebble`,
       and `VolcanicSand`, each pairing its `[BC7]` albedo with its matching
       `[BC5]` normal map.
     - Declare `kiTerrainRockTextureCount`, `kiTerrainBeachTextureCount`, and
       any new explicit Set-1 binding constants in
       `Engine/Data/Shaders/ShaderLayoutsBase.h`.
     - Add rock and beach albedo/normal CRC tables, display-name tables, and
       per-texture mean RGB/luminance tables in
       `Engine/Source/Graphics/Managers/TextureManager.h`, folding every
       catalog CRC into `kPriorityTextures` so live chevron switches never show
       a placeholder.
     - Store resolved `Texture*` arrays on `PipelineManager`
       (`Engine/Source/Graphics/Managers/PipelineManager.h`), populate them in
       `WorldLightingShadowPipelines::CreateLightingShadowDependentPipelines`,
       and bind them as fixed-size sampler arrays on `kPipelineTerrain`
       (`WorldLightingShadowPipelines.cpp`).
     - Add discrete index `Wrapper`s (`Rock Texture` and `Beach Texture`,
       default `0`) in `Engine/Source/Ui/TerrainWrappersBase.h` using
       `TextureIndices(...)` matching `WaterWrappersBase.h`, and expose
       `rScreen.ChevronIndexSelector(...)` controls in
       `TweaksScreenTerrain.cpp`.
     - Publish the selected `uint32_t` rock and beach indices and their
       CPU-looked-up mean color/luminance in `PopulateTerrainParameters`
       (`GlobalUniforms.cpp`) into `ShaderGlobalLayout.h`. In `Terrain.frag`,
       each picker drives its material's albedo and normal sampling together
       via dynamically uniform sampler-array indexing (replacing hardcoded
       `kf3RockMeanColor` and `kfBeachMeanLuminance`): index `0` keeps the
       existing 3-octave normal textures unchanged, while indices `> 0` sample
       the selected entry's paired `[BC5]` normal map across the existing
       3-octave normal scale/weight stack.

## Critical files

- `Engine/Data/Textures/Terrain/` — 7 new imagegen seamless terrain textures
  plus sidecar `.txt` files.
- `Engine/Data/Shaders/ShaderLayoutsBase.h`,
  `Engine/Data/Shaders/ShaderGlobalLayout.h` — terrain texture catalog counts,
  bindings, selected texture indices, active mean color/luminance, and
  anti-repetition uniform fields.
- `Engine/Data/Shaders/Terrain/Terrain.frag` — dynamically uniform sampler
  array reads, CPU-supplied mean modulation, tunable patch weight threshold,
  and patched sampling for vegetation/noise detail layers.
- `Engine/Source/Graphics/Managers/TextureManager.h`,
  `Engine/Source/Graphics/Managers/PipelineManager.h`,
  `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp` — terrain
  texture catalogs, boot priority preloading, `Texture*` arrays, and
  `kPipelineTerrain` descriptor bindings.
- `Engine/Source/Graphics/Render/GlobalUniforms.cpp`,
  `Engine/Source/Graphics/Render/Render.h`,
  `Engine/Source/Agent/Commands/PresentationContinuityProbe.cpp` —
  `PopulateTerrainParameters` publication, the `PresentationContinuitySnapshot`
  `LatticeReport` entry, and `CommandPresentationContinuityProbe` serialization.
- `Engine/Source/Ui/TerrainWrappersBase.h`,
  `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenTerrain.cpp` — live
  anti-repetition sliders and chevron texture pickers.
- `Engine/Data/Shaders/Terrain/AGENTS.md` — document the terrain texture
  catalog bindings and anti-repetition patch controls.
- `.agents/skills/agent-harness/references/command-reference.md` — add
  `terrainVegetation` to the `presentation_continuity_probe` `lattices` schema.

## In scope

- Generating and packing 7 new seamless tileable terrain texture styles (4
  rock/stone + 3 beach/ground, each a paired `[BC7]` albedo and `[BC5]` normal
  map) under `Engine/Data/Textures/Terrain/` with sidecars.
- Adding paired rock (5-entry) and beach (4-entry) terrain texture catalogs,
  priority preloading, `kPipelineTerrain` sampler-array bindings, paired
  `ChevronIndexSelector` pickers (`Rock Texture` and `Beach Texture`) in
  `Tweaks -> Terrain`, and CPU-published per-texture mean color/luminance for
  centered modulation.
- Adding live terrain anti-repetition sliders (per-material patch blend
  strength, patch weight threshold, lattice scale/frequency), extending
  `TextureGradPatched` to vegetation/noise detail reads in `Terrain.frag`, and
  exposing the vegetation `LatticeReport` in `PresentationContinuitySnapshot`
  and `CommandPresentationContinuityProbe`.
- Updating `Engine/Data/Shaders/Terrain/AGENTS.md` for the new shader contracts
  and `.agents/skills/agent-harness/references/command-reference.md` for the
  `terrainVegetation` key in the `presentation_continuity_probe` schema.

## Out of scope

- Water shader, water texture catalogs, or `TweaksScreenWater.cpp` behavior
  changes (only reuse or mirror the existing pattern).
- Island heightmap/mask baking, Gaea authoring, or `Terrain.vert` geometry.
- Canopy shading, Parallax Occlusion Mapping, grass shells, or impostor trees.
- Persisting Tweaks terrain slider or texture-picker values into
  `GraphicsSettings.bin`.
- Simulation, Frame, CRC, or server-side behavior.

## Acceptance criteria

- `BrokenEngineSandbox` Client and Server build cleanly after a Local
  DataPacker export build packs the 7 new terrain textures and updates
  `Common/DataFile.h`.
- `Tweaks -> Terrain` exposes the anti-repetition sliders (per-material patch
  blend, weight threshold, lattice scale) and live `ChevronIndexSelector`
  texture pickers covering the existing and 7 new terrain textures.
- Cycling every entry in the terrain texture picker and sweeping the
  anti-repetition sliders updates island terrain live with no placeholder
  textures, no brightening/darkening shift from mismatched texture means, no
  NaNs, and no Vulkan validation errors.
- Visual verification follows `.agents/references/visual-verification.md`: the
  user confirms that visible tiling can be tuned away and selects preferred
  default terrain textures and slider defaults before landing.

## Notes

- Worktrees skip `Engine/Data/Textures` via Git sparse checkout; run
  `git sparse-checkout disable` before adding textures under
  `Engine/Data/Textures/Terrain/`, and use a Local export build via `/compile`.
- Keep all new `TerrainWrappersBase.h` controls client-only (`BT_CLIENT`) and
  outside `Engine.h` per `Engine/Source/Ui/AGENTS.md`.
- Keep sampler-array indexing in `Terrain.frag` dynamically uniform (driven by
  `GlobalLayout` uniform indices, matching `Water.frag`), which relies on
  `shaderSampledImageArrayDynamicIndexing` without needing `nonuniformEXT()`.
