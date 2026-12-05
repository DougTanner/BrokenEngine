<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T13:01:25.698Z","dependsOn":["Documents/Plans/Engine/IslandTerrainDetailAndBiomeModulation.md"]} -->
# Add High-Altitude Forest Canopy Shading and Close-Zoom Micro-Relief

## Context

Even with patch-blended rock and beach detail textures on islands in
`Engine/Data/Shaders/Terrain/Terrain.frag`, flat diffuse terrain shading has
two remaining visual gaps from Broken Engine's top-down RTS camera:
1. **High-altitude canopy flatness:** From mid-to-far framing (toward
   `CameraBase::kfFramingMaximum` in `Engine/Source/Graphics/CameraBase.h`),
   real forested slopes do not shade like matte Lambertian surfaces—they show
   directional self-shadowing and view-light backscatter (opposition surge:
   canopies read brighter when looking with the sun and deeper/richer when
   looking toward the sun, as modelled in Bruneton & Neyret, *"Real-time
   Realistic Rendering and Lighting of Forests"*, Eurographics 2012).
2. **Close-zoom surface flatness:** At closest zoom (approaching
   `CameraBase::kfFramingMinimum`) and tilted camera angles (`gCameraTilt` in
   `Engine/Source/Ui/GraphicsSettingsWrappersBase.h`), rocky crevices and
   grassy ground still read as a flat surface without parallax or depth.

The author recommends adding both enhancements on top of the automatic
vegetation/grass mask and detail height signal in
`Engine/Data/Shaders/Terrain/Terrain.frag`, with independent live Tweaks
sliders so the user can A/B test analytical canopy shading, short-ray Parallax
Occlusion Mapping (POM), and multi-layer grass shell texturing in the executing
worktree before deciding defaults and merging to `main`.

## Design

1. **High-altitude analytical canopy shading in `Terrain.frag`
   (`Engine/Data/Shaders/Terrain/Terrain.frag`):**
   - Using the automatic grass weight (`fGrassWeight`, derived from
     `fVegetationArea`) in `Engine/Data/Shaders/Terrain/Terrain.frag`, add a
     cheap view-and-sun-dependent canopy lighting modifier:
     - **View-light backscatter (hotspot):** Modulate diffuse sun lighting by a
       tunable function of `dot(viewDir, sunDir)` so canopies brighten subtly
       when backlit by the viewer's sun alignment.
     - **Directional canopy micro-shadowing:** Darken crevices and sun-facing
       micro-occlusions using `fVegetationHeight` (ensuring active canopy
       micro-shadowing requests the `fVegetationHeight` noise sample even when
       macro breakup has faded out at far framing) and macro `AO` so vegetated
       hillsides read as textured volumetric cover at mid-to-far framing.
   - Fade smoothly by framing (`HeightLerpWrapperQuartet`) and expose separate
     backscatter and micro-shadow strength sliders.

2. **Close-zoom short-ray Parallax Occlusion Mapping (POM) in `Terrain.frag`
   (`Engine/Data/Shaders/Terrain/Terrain.frag`):**
   - When `fTerrainPomStrength > 0.001` (driven by a close-zoom framing
     `HeightLerpWrapperQuartet` that evaluates to `0.0` outside close zoom, so
     mid/far frames pay zero raymarch cost), perform a bounded 4–8 step
     tangent-space raymarch against the combined rock/soil/grass detail height
     signal before sampling final micro-detail albedo and normals.
   - Include a cheap 1-tap directional self-shadow offset toward the sun vector
     for crisp micro-crevice shadows on rock ledges and clumpy terrain.

3. **Close-zoom grass/scrub shell texturing pass
   (`Engine/Source/Graphics/Managers/PipelineManager.h`,
   `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp`,
   `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp`,
   `Engine/Source/Graphics/Islands.{h,cpp}`,
   `Engine/Data/Shaders/Terrain/TerrainGrassShells.{vert,frag}`):**
   - Add `kPipelineTerrainGrassShells` to `Pipelines` in `PipelineManager.h`
     and create a lightweight client-only instanced shell pass that reuses each
     visible island's existing mesh and `AxisAlignedQuadLayout` buffer to draw
     `N` thin extruded shells (`4` layers by default, tunable `0..8` via Tweaks
     slider). Because main command buffers are recorded once,
     `CommandBufferRecordMain.cpp` always records the
     `kPipelineTerrainGrassShells` indirect draw call, `Islands.h` declares the
     separate per-frame grass-shell indirect buffer, and `Islands.cpp` writes
     zero indirect instance count (`instanceCount = 0`) per frame when shell
     count is `0` or camera framing exceeds the close-zoom fade threshold.
   - In `TerrainGrassShells.vert`: displace each shell layer along `+Z` by
     `(layerIndex / layerCount) * fTerrainGrassShellHeight` (masked to zero on
     underwater vertices).
   - In `TerrainGrassShells.frag`: discard non-grass pixels using the same
     automatic grass mask (`1 - rock - sand - snow` + greenness/slope), test a
     tapered procedural blade/tuft density field against the normalized shell
     height, tint directly from the island's baked `Color` + `AO` texture with
     base-to-tip ambient darkening (darker at roots, brighter at tips), and
     light with `SunLighting` + `AmbientLightingPrecomputed`.
   - Across `gCameraTilt`'s supported top-down RTS range, horizontal shells
     never expose edge-on slice gaps and blend seamlessly with the underlying
     terrain colour.

4. **Live Tweaks sliders (`Engine/Source/Ui/TerrainWrappersBase.h`,
   `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenTerrain.cpp`,
   `Engine/Source/Graphics/Render/GlobalUniforms.cpp`,
   `Engine/Data/Shaders/ShaderGlobalLayout.h`):**
   - Add client-only `Wrapper` and `HeightLerpWrapperQuartet` controls in
     `TerrainWrappersBase.h` and expose them in `RenderTerrainSection`:
     - Canopy backscatter strength & micro-shadowing strength
     - POM height scale, step count (clamped `0..8`), self-shadow strength, and
       close-zoom fade quartet
     - Grass shell layer count (`0..8`), shell height, blade density/scale,
       root AO darkening, and close-zoom fade quartet
   - Publish all values in `PopulateTerrainParameters` (`GlobalUniforms.cpp`)
     into `shaders::GlobalLayout`.

## Critical files

- `Engine/Data/Shaders/Terrain/Terrain.frag` — analytical canopy shading and
  close-zoom short-ray POM.
- `Engine/Data/Shaders/Terrain/TerrainGrassShells.{vert,frag}` — extruded
  close-zoom grass shell pass.
- `Engine/Source/Graphics/Managers/PipelineManager.h`,
  `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp`,
  `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp`,
  `Engine/Source/Graphics/Islands.{h,cpp}` — `kPipelineTerrainGrassShells` enum
  entry, pipeline creation, one-time indirect draw recording, separate
  per-frame grass-shell indirect buffer declaration, and per-frame
  `instanceCount = 0` gating when disabled or zoomed out.
- `Engine/Data/Shaders/ShaderGlobalLayout.h`,
  `Engine/Source/Ui/TerrainWrappersBase.h`,
  `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenTerrain.cpp`,
  `Engine/Source/Graphics/Render/GlobalUniforms.cpp` — Tweaks sliders and UBO
  publication.
- `Engine/Data/Shaders/Terrain/AGENTS.md` — document canopy shading, POM, and
  grass-shell pass contracts.

## In scope

- `Engine/Data/Shaders/Terrain/Terrain.frag`: add analytical canopy shading
  and framing-gated short-ray POM.
- `Engine/Data/Shaders/Terrain/TerrainGrassShells.{vert,frag}`: add close-zoom
  extruded grass shell shaders.
- `Engine/Source/Graphics/Managers/PipelineManager.h`,
  `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp`,
  `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp`,
  `Engine/Source/Graphics/Islands.{h,cpp}`: add `kPipelineTerrainGrassShells`,
  create the pipeline, declare the separate per-frame grass-shell indirect
  buffer, always record the indirect draw once in the main command buffer, and
  write `instanceCount = 0` per frame when shell count is `0` or framing
  exceeds the close-zoom fade threshold.
- `Engine/Data/Shaders/ShaderGlobalLayout.h`,
  `Engine/Source/Ui/TerrainWrappersBase.h`,
  `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenTerrain.cpp`,
  `Engine/Source/Graphics/Render/GlobalUniforms.cpp`: add sliders and UBO
  fields for canopy shading, POM, and grass shells.
- Visual Studio `.vcxproj` / `.vcxproj.filters` updates via `/update-vcxproj`
  for the new shader files.
- `Engine/Data/Shaders/Terrain/AGENTS.md`: synchronize terrain shader
  documentation.

## Out of scope

- Changes to `Common/DataFile.h`, `DataPacker/`, island `.pack` formats, or
  `kIsland` chunk versions.
- Adding new binary texture assets.
- Tree/bush impostors or offline scatter (deferred to
  `Documents/Features/Graphics/IslandOctahedralImpostorForests.md`).
- Changes to simulation state, `BT_SERVER` behavior, or deterministic CRC.

## Risk triggers and invariants

- **Risk tier:** Tier 2 (scoped client rendering shader/pipeline, uniform
  layout, and Tweaks UI behavior; no determinism/CRC, wire, serialization,
  save/replay, threading, or trust-boundary changes).
- **Zero cost when zoomed out:** POM raymarching must early-out and
  `Islands.cpp` must write `instanceCount = 0` for the grass-shell indirect
  draw when camera framing exceeds their close-zoom fade thresholds (or when
  disabled via sliders), preserving frame time at default and far RTS framing.
- **No silhouette/depth artifacts:** Grass shells must respect the terrain
  depth buffer and never extrude underwater vertices, rocks, beaches, or snow.
- **Client-only visual state:** All new wrappers, uniforms, and passes stay
  strictly client-side (`BT_CLIENT`) and out of simulation state and CRC.

## Acceptance criteria

1. **Build and shader compilation:** Client, Server, and DataPacker (shader
   re-export) build cleanly via `/compile` with zero warnings/errors.
2. **Human visual verification in worktree before merge
   (`.agents/references/visual-verification.md`):**
   - Open the executing worktree's `BrokenEngineSandbox.sln` and
     `BrokenEngineSandboxServer.sln` via PowerShell `Start-Process` per
     `.agents/references/visual-verification.md` and pause for user feedback
     before landing on `main`.
   - Inspect islands across `kfFramingMinimum`, `kfCameraFramingDefault`, and
     `kfFramingMaximum` and across `gCameraTilt` angles:
     - From mid/far framing, vegetated slopes exhibit realistic directional
       canopy shading as camera/sun alignment changes.
     - At close zoom, toggling/adjusting POM and grass shell sliders lets the
       user compare rock/grass micro-relief and extruded grass depth cleanly
       with no edge-on slicing gaps or underwater extrusion.
     - Zooming past the fade framing smoothly removes POM and shells with no
       popping.
   - Verify every new slider in `Tweaks -> Terrain` responds live; apply any
     user-requested default tuning (including which close-zoom relief mode is
     enabled by default) before proceeding to `/finalize-changes`.
