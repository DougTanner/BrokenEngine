<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-03T14:15:12.643Z","dependsOn":[]} -->
# Add Shore-Directed Beach Waves, Swash Foam, Wet Sand, and Tweaks UI

## Context

Open-ocean medium waves run on multi-cascade GPU FFT and low-directional swells
travel in global directions, so around islands they run parallel to or away
from leeward and side coasts instead of refracting toward the beach. Today,
`WaterDisplacement.comp` fades waves near shore, leaving a flat depth-alpha
edge with no shore-directed breaking waves, swash cycle, surf-zone foam mats,
or wet-sand darkening and sheen.

This Plan is Stage 2 of BeachWavesAndShoreFoam, deferred from Stage 1 (Q2).
Stage 1 landed on `main` with the pre-baked signed island shore distance field
(`common::kfShoreSdfMaxMeters` offshore and `common::kfShoreSdfMinInlandMeters`
inland in `Common/DataFile.h`, stored negated in `RG16` island heightmaps and
composited under `VK_BLEND_OP_MAX` into `RG16F` `mTerrainElevationTexture`).
From Broken Engine's top-down RTS camera (defaults owned by `gFieldOfView` and
`gCameraTilt` in `Engine/Source/Ui/GraphicsSettingsWrappersBase.h`; framing
bounds owned by `CameraBase::kfFramingMinimum` and
`CameraBase::kfFramingMaximum` in `Engine/Source/Graphics/CameraBase.h`),
displacing shore-directed shoaling waves on the ocean grid and pairing them
with per-pixel coastal foam and terrain wet sand reads clearly across the
requested visual review interval (`framing = 100..600`) without ribbon meshes
or extra geometry passes.

Recorded Stage 2 choices:

- **Q1:** Target `main` directly via the standard Change Workflow. For visual
  review, hand the user the executing worktree's absolute path to
  `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/BrokenEngineSandbox.sln`
  instead of launching solutions with `Start-Process`.
- **Q2:** Stage 2 is deferred from Stage 1 and builds on Stage 1's shore SDF
  and `mTerrainElevationTexture` compositing on `main`.
- **Q3 Option 1:** Fade beach displacement smoothly to zero before the island
  crop-edge taper margin, cap beach steepness on CPU, and narrow the
  non-folding guarantee to self-non-folding beach waves with bounded
  displacement and convex open-ocean handoff so open-ocean FFT steepness stays
  governed by existing FFT choppiness controls.

## Design

1. **Double-precision render clock, periodic phases, distant-cell noise origin,
   and continuity probe (`GameBase.cpp`, `Main.cpp`,
   `ModelViewerApplication.cpp`, `Graphics.{h,cpp}`, `Render.h`,
   `GlobalUniforms.cpp`, `WaterUniforms.cpp`,
   `PresentationContinuityProbe.cpp`, `ShaderGlobalLayout.h`,
   `ShaderMainLayout.h`):**
   - Thread `std::chrono::duration<double>` elapsed time from `GameBase.cpp`,
     `Main.cpp`, and `ModelViewerApplication.cpp` through
     `Graphics::RenderGlobal` and `RenderFrameGlobal` into
     `PopulateWaterParameters`.
   - Promote `sPreviousElapsedTime` in `WaterUniforms.cpp` to
     `std::chrono::duration<double>` so normal scrolling and persistent
     double-precision periodic beach wave, set, and swash phase accumulators
     share one monotonic high-water-mark elapsed interval across bounded
     sub-tick clock corrections (preventing phase snaps and recovery
     double-counting). On a true rewind exceeding `kWaterFoamRewindThreshold`,
     rebase the shared high-water-mark clock to the rewound elapsed time with
     zero delta on the rewind frame, holding accumulated normal-scroll offsets
     and resetting beach phases so both beach phases and normal scrolling
     resume advancing on the next forward step. Preserve existing first-frame
     normal-scroll advance (including positive initial elapsed time in
     `ModelViewer`), rewind hold on accumulated normal-scroll offsets, and the
     pinned normal-scroll offset reset to zero while `gbGraphicsPinned` is set
     (only beach phases reset on first frame or true rewind; both beach phases
     and normal-scroll offsets reset while `gbGraphicsPinned` is set).
   - Reduce the camera-cell beach noise origin from axial `(iQ, iR)` basis
     steps (`CellCenterOffsetDouble`) via bounded modular arithmetic modulo an
     integer lattice wrap period so distant camera cells retain precision
     across cell crossings without float32 wrap jumps.
   - Publish beach uniforms, per-axis active quad spacing
     (`mf2VisibleAreaQuadSize`), active quad counts, reduced noise origin,
     noise frequency, wrap period, and shared beach clock/phase/rate state into
     `GlobalLayout`, `MainLayout`, and `gPresentationContinuity`, serialize
     them in `CommandPresentationContinuityProbe`
     (`PresentationContinuityProbe.cpp`), and publish
     `fWaterFoamTextureStrength` outside `if (WaterFoamActive())` in
     `WaterUniforms.cpp` so direct breaker/swash foam stays separate from
     history-dependent foam (`iWaterFoamEnabled`).

2. **Shore-normal shoaling beach waves and pre-taper crop-border exclusion
   (`Common/DataFile.h`, `ExportIsland.cpp`, `WaterBeach.h`,
   `WaterDisplacement.comp`, `Water.vert`, `PipelineManager.cpp`,
   `RenderTargetTextures.cpp`, `ShaderLayoutsBase.h`, `Screenshot.cpp`,
   `TerrainElevation.{vert,frag}`):**
   - Add shared GLSL include `Engine/Data/Shaders/Water/WaterBeach.h` (included
     by `WaterDisplacement.comp`, `Water.frag`, and `Terrain.frag`, not
     `WaterFoam.comp`) for periodic wave/set/swash/wetness curves, wrapped
     periodic-lattice noise via `ShaderRandom.h`, bounded shoaling, and the
     offshore breaker envelope.
   - Hoist `kfShoreDistanceEdgeTaperMeters` from `ExportIsland.cpp` into
     `Common/DataFile.h` as `common::kfShoreDistanceEdgeTaperMeters` (leaving
     its value and packed island formats unchanged).
   - Under Q3 Option 1, fade beach displacement smoothly to zero before the
     crop-edge taper margin across all crop edges and corners while keeping
     pending placeholder heightmaps neutral. Leave `kPipelineShadowElevation`,
     `QuadsAxisAlignedVisibleArea.vert`, `Terrain.vert`, and `Islands.cpp`
     untouched, preserve the matched vertex and fragment shader interface on
     `kPipelineShadowElevation`, and update `Screenshot.cpp` grayscale
     R-channel readback if `mTerrainElevationTexture` widens.
   - In `WaterDisplacement.comp`, sample the shore SDF, guard shore-gradient
     normalization on flat open ocean, Nyquist-filter shoaled geometry and
     analytical normal derivatives by active quad spacing, enforce
     self-non-folding beach displacement (CPU steepness caps, SDF gradient and
     curvature clamping, convex open/beach handoff, and per-vertex bounds
     relative to quad spacing), preserve the `displacementImage` /
     `normalImage` slope-addition contract with `Water.vert` and `Water.frag`,
     and restore the existing depth-based coast fade (with zero beach
     displacement and no new beach foam emission) when
     `gWaterDisableBeachWaves` is enabled.
   - Zero `fWaterBeachAmplitudeScale` on CPU when beach waves are off
     (`gWaterDisableBeachWaves`), water quality is Low
     (`GraphicsQualityLevel::kLow`), framing fades beach displacement out, or
     the longest offshore beach wavelength falls below twice the active quad
     spacing, and gate `Water.vert` displacement fetch on
     `fWaterBeachAmplitudeScale > 0` alongside low/medium scales. Zeroing
     `fWaterBeachAmplitudeScale` performs zero beach displacement work,
     preserves existing low/medium wave bands when Beach is off, and bypasses
     the `Water.vert` displacement fetch when all three wave-band amplitudes
     (low, medium, beach) are zero.

3. **Multi-stage coastal foam and terrain wet sand (`WaterDisplacement.comp`,
   `Water.frag`, `Terrain.frag`):**
   - Feed native beach surf-zone compression from `WaterDisplacement.comp` into
     the existing Jacobian foam output so `WaterFoam.comp` accumulates and
     decays stationary surf-zone foam mats without editing `WaterFoam.comp`,
     decoupled from visual framing fade.
   - Render per-pixel breaker crest foam in `Water.frag` within the offshore
     shore-SDF band ending by `common::kfShoreSdfMaxMeters`.
   - Render continuous swash foam and wet-sand darkening plus shadow-attenuated
     sun/moon specular sheen across the waterline and wave troughs—using
     complementary zero-elevation predicates on the same filtered, compressed
     `elevationTextureSampler.x` sample at `f3InPosition.xy` (`<= 0` for
     `Water.frag`, `> 0` for `Terrain.frag`)—without seams, wet-sand jumps
     across the waterline, rock/snow bleed, or visibility pops when wave
     troughs cross underwater terrain depth.
   - In `Water.frag` and `Terrain.frag`, suppress all new beach effects
     (breaker/swash foam and wet sand) when `gWaterDisableBeachWaves` is
     enabled (leaving existing foam history to decay). Keep `iWaterFoamEnabled`
     gating only history-dependent foam (`WaterFoamActive()`) and gate direct
     breaker/swash foam on `fWaterFoamTextureStrength > 0` (published outside
     `if (WaterFoamActive())` in `WaterUniforms.cpp`), so
     `GraphicsQualityLevel::kLow` keeps direct breaker/swash foam visible when
     Beach and Foam are enabled while skipping foam history. The Tweaks
     Foam-Off toggle (`gWaterFoamEnabled`) and `gbGraphicsPinned` hide foam
     presentation while retaining foam history, and the Graphics Water Foam
     setting (`gWaterFoamSystemEnabled`) suspends foam history
     (`iWaterFoamEnabled = 0`) while keeping direct breaker/swash foam visible
     (provided Tweaks Foam is on and graphics are unpinned); none of them
     suppresses wet sand.

4. **Tweaks Water Beach controls (`WaterWrappersBase.h`,
   `TweaksScreenWater.cpp`):**
   - Add `gWaterDisableBeachWaves` under `"Isolation"` (supporting beach-only
     isolation) and beach-wave, swash, surf-emission, and wet-sand controls in
     the `"Beach"` subtab, with inland controls bounded by
     `-common::kfShoreSdfMinInlandMeters` and offshore effects ending by
     `common::kfShoreSdfMaxMeters`.

Exact shader math, blend/mask equations, crop-border fade channel mechanics,
and numeric test fixtures are finalized during Stage 2's own Tier-3
`/prepare-change`, `/plan-alternatives`, `/plan-audit`, and
`/external-grill-plan`.

## Critical files

- `Common/DataFile.h`, `DataPacker/Source/ExportJobs/ExportIsland.cpp`
- `Engine/Data/Shaders/Shader{LayoutsBase,GlobalLayout,MainLayout}.h`
- `Engine/Data/Shaders/Terrain/{TerrainElevation.frag,Terrain.frag}`,
  `Engine/Data/Shaders/Terrain/TerrainElevation.vert` (planned addition)
- `Engine/Data/Shaders/Water/{WaterBeach.h,Water.vert,Water.frag,WaterDisplacement.comp}`
- `Engine/Source/{GameBase.cpp,Main.cpp}`,
  `Projects/ModelViewer/Source/ModelViewerApplication.cpp`
- `Engine/Source/Graphics/{Graphics.h,Graphics.cpp,Screenshot.cpp}`
- `Engine/Source/Graphics/Managers/{PipelineManager.cpp,RenderTargetTextures.cpp}`
- `Engine/Source/Graphics/Render/{Render.h,GlobalUniforms.cpp,WaterUniforms.cpp}`
- `Engine/Source/Agent/Commands/PresentationContinuityProbe.cpp`
- `Engine/Source/Ui/{WaterWrappersBase.h,Screens/TweaksScreen/TweaksScreenWater.cpp}`
- `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/BrokenEngineSandbox.{vcxproj,vcxproj.filters}`

## In scope

- Hoisting `kfShoreDistanceEdgeTaperMeters` into `Common/DataFile.h` without
  changing its value or packed island formats.
- Double-precision render-clock threading, shared monotonic high-water-mark
  step, periodic beach phases, bounded modular noise-origin reduction, uniform
  updates, and `presentation_continuity_probe` publication.
- Shared `WaterBeach.h`, Nyquist-filtered shoaling displacement, `Water.vert`
  fetch gating, native surf-zone Jacobian emission, Q3 Option 1 pre-taper
  crop-border exclusion (including `Screenshot.cpp` readback if
  `mTerrainElevationTexture` widens), and project/filter registration.
- Breaker crest foam in `Water.frag`, continuous swash foam and wet-sand
  shading across `Water.frag` and `Terrain.frag`, and Tweaks Water isolation
  and Beach controls.

## Out of scope

- Pre-baked shore SDF export, `Common/DataFile.h` format/version bumps, and
  per-island `RG16` heightmap stride changes (already on `main`).
- `WaterFoam.comp`, `Islands.cpp`, `Terrain.vert`,
  `QuadsAxisAlignedVisibleArea.vert`, and `kPipelineShadowElevation`.
- Shoreline ribbon meshes, 3D curling-barrel geometry, runtime GPU Jump
  Flooding, and open-ocean FFT/directional wave math beyond coastal handoff.
- Gameplay collision, buoyancy, simulation determinism/CRC, and unit tests.

## Risk triggers and invariants

Tier 3: spans independently owned subsystems (`Graphics`/`Water`, `Terrain`,
`Ui`, `Agent`, and `ModelViewer`).

- **Non-folding beach displacement and pre-taper exclusion (Q3 Option 1):**
  NaN-free beach displacement fades smoothly to zero before the crop-edge taper
  margin, keeps the beach wave contribution itself self-non-folding under CPU
  steepness caps, SDF gradient and curvature clamping, and per-vertex
  quad-spacing bounds, uses convex open/beach blending, and leaves open-ocean
  FFT steepness governed by existing FFT choppiness controls.
- **Distant-cell and sub-tick clock continuity:** Shared double-precision
  monotonic high-water-mark time, true-rewind high-water-mark rebasing on
  rewinds exceeding `kWaterFoamRewindThreshold` (so both beach phases and
  normal scrolling resume advancing on the next forward step), periodic beach
  phases, and bounded modular noise origins prevent phase snaps, post-rewind
  stalls, recovery double-counting, and distant-cell precision loss.
- **Seamless waterline and trough swash and wet sand:** `Water.frag` (`<= 0`)
  and `Terrain.frag` (`> 0`) classify the waterline using complementary
  predicates on the same filtered, compressed `elevationTextureSampler.x`
  sample at `f3InPosition.xy`; composited swash foam and wet-sand shading stay
  continuous across both sides of the waterline and across wave troughs that
  cross underwater terrain depth, with no waterline seam, wet-sand jump,
  trough-rejection pop, or rock/snow bleed.
- **Paired beach, foam, pinned-graphics, and quality gates:** Beach-Off
  (`gWaterDisableBeachWaves`) suppresses all new beach effects (displacement,
  breaker/swash foam, wet sand, and new beach foam emission while existing
  foam history decays) and restores the `WaterDisplacement.comp` depth-based
  coast fade. History-dependent foam stays gated by `iWaterFoamEnabled`
  (`WaterFoamActive()`), while direct breaker/swash foam is gated by
  `fWaterFoamTextureStrength > 0` (published outside `if (WaterFoamActive())`
  in `WaterUniforms.cpp`), so `GraphicsQualityLevel::kLow` does zero beach
  displacement work and suspends foam history while keeping direct
  breaker/swash foam visible when Beach and Foam are enabled. Tweaks Foam-Off
  (`gWaterFoamEnabled`) and Pinned (`gbGraphicsPinned`) hide foam presentation
  while retaining foam history; Graphics Water Foam off
  (`gWaterFoamSystemEnabled`) suspends foam history (`iWaterFoamEnabled = 0`)
  while keeping direct breaker/swash foam visible (provided Tweaks Foam is on
  and graphics are unpinned); all preserve wet sand.
- **Validation, interface parity, and determinism:** Zero Vulkan validation
  errors, matched vertex/fragment interfaces across `kPipelineTerrainElevation`
  and `kPipelineShadowElevation`, and bit-identical CPU terrain and simulation
  CRC.

## Acceptance criteria

1. **AC-1 (Builds):** `/compile` builds `DataPacker` (`Release|x64`),
   `BrokenEngineSandbox` client and server (`Debug|x64` and `Release|x64`), and
   `ModelViewer` (`Debug|x64`) cleanly with zero errors.
2. **AC-2 (Validation, readback, toggle state, and code checks):**
   `/agent-harness` runs `BrokenEngineSandbox` client (`Debug|x64`, Vulkan
   validation layers enabled) with zero validation errors across Normal, Low
   water quality (`GraphicsQualityLevel::kLow`), Beach-Off
   (`gWaterDisableBeachWaves`), Tweaks Foam-Off (`gWaterFoamEnabled`,
   presentation hidden with foam history retained), Graphics Water Foam off
   (`gWaterFoamSystemEnabled`, foam history suspended), Pinned
   (`gbGraphicsPinned`), and beach-only isolation modes; verifies
   `TerrainElevation` grayscale PNG readback decodes the R channel cleanly if
   `mTerrainElevationTexture` widens; verifies each toggle and setting updates
   its expected mode state cleanly (including foam-history suspension under
   `gWaterFoamSystemEnabled = false`); and verifies by code check zero
   Low-quality beach displacement dispatch, the `Water.vert` vertex-fetch gate
   on `fWaterBeachAmplitudeScale > 0`, and the Beach-Off depth-based coast-fade
   fallback branch in `WaterDisplacement.comp`.
3. **AC-3 (Continuity probe and clock code trace):** `/agent-harness`
   `presentation_continuity_probe` on `BrokenEngineSandbox` verifies monotonic
   beach phase advance (accounting for phase wrap) across forward steps,
   high-water-mark phase hold during a bounded sub-tick clock backstep and
   recovery to the prior maximum followed by resumed advance (accounting for
   phase wrap) without frozen phases, snaps, or recovery double-counting,
   true-rewind beach-phase reset and shared high-water-mark clock rebase on a
   rewind exceeding `kWaterFoamRewindThreshold` followed by resumed beach-phase
   advance on the next forward sample, wrapped camera-cell noise-origin
   continuity across distant camera-cell crossings, and matching wrapped shader
   lattice coordinates at the same world point on both sides of a distant
   camera-cell crossing. Code trace on `WaterUniforms.cpp` and
   `ModelViewerApplication.cpp` verifies `ModelViewer` positive initial elapsed
   time and normal-scroll first-frame advance, rewind hold on a true rewind
   exceeding `kWaterFoamRewindThreshold`, pinned reset of both beach phases and
   normal-scroll offsets to zero while `gbGraphicsPinned` is set (while only
   beach phases reset on first frame or true rewind), and post-rewind resume of
   normal scrolling on the next forward step.
4. **AC-4 (Visual sign-off):** Visual verification follows
   `.agents/references/visual-verification.md` with the Q1 override — hand the
   user the executing worktree's absolute path to
   `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/BrokenEngineSandbox.sln`
   so the user can build and run visual review personally (without invoking
   `Start-Process`) — and receives explicit user sign-off across
   `framing = 100..600` confirming 360-degree shore-normal shoaling waves,
   self-non-folding beach-wave crests (with open-ocean FFT steepness governed
   by existing FFT choppiness controls), smooth open-ocean handoff, breaker
   crest foam, stationary decaying surf-zone foam mats, seamless swash foam and
   wet-sand darkening/specular across full crest-to-trough cycles (including
   where troughs cross underwater terrain without seams, depth-fighting, or
   visibility pops), untouched rock and snow masks, and rendered mode outcomes:
   Beach-Off restores the depth-based coast fade and suppresses all new beach
   effects while existing foam history decays; Tweaks Foam-Off and Pinned hide
   foam presentation while preserving wet sand; Graphics Water Foam off keeps
   direct breaker/swash foam visible (provided Tweaks Foam is on and graphics
   are unpinned) and preserves wet sand; Low water quality shows zero beach
   displacement while keeping direct breaker/swash foam visible when Beach and
   Foam are enabled; and beach-only isolation shows nonzero shore-directed
   beach displacement with self-non-folding beach crests and zero displacement
   inside the pre-taper crop-border margin.
