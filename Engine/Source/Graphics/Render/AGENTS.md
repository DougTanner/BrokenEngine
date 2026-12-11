# Render - Per-Frame GPU Data

Client-only population of mapped Global and Main layouts before their
record-once command buffers submit. Each render subsystem owns its layout
region; tunable-dependent staging remains separate from per-frame phase state.

Render free-runs between simulation ticks and sits outside the CRC (the per-tick
checksum that keeps client and server bit-identical), so nothing computed here
may feed simulation state.

## Ordering and Publication

- Main publishes water source dimensions, wave parameters, and displacement work
  and all Main lighting data even when the camera interpolate is absent; water
  drawing still requires it. Main lighting publication runs every rendered
  frame independently of lighting and smoke refresh cadence.
- Global population precedes Main. Global is submitted, possibly on a worker
  thread, before `RenderFrameMain` runs, so nothing in Main's call tree writes
  GlobalLayout: a value Main produces for a shader, such as the water band
  counts and active quad dimensions, is published in MainLayout. Within Global,
  Smoke precedes Wind because wind consumes smoke's current and previous world
  areas.
- Gameplay main rendering runs collection `BeginRender` and per-coord `Render`
  over the `renderInterpolates` span (`RenderInterpolation::mRenderInterpolates`
  in `../../RenderInterpolation.h` owns its order), then collection `EndRender`
  once, on one path every frame, followed once by lighting-spread gate
  publication and then debug publication (`DebugRender*` consumes
  `rActiveCoordinates` and `cameraCoordinate`). When `renderInterpolates` is
  empty (including an empty active set), `RenderFrameMain` zeroes the water
  indirect draw, skips per-coord `Render`, and still runs collection begin/end
  publication to zero every collection indirect count and per-render profile
  counter instead of ghost-drawing or reporting prior-frame instances; the
  `MainLayout` camera block is written from the camera's held state and the
  hex-shield fields from the current hex-shield settings (`PopulateHexShield`).
- `CommandBufferRecordMain::Record` includes the lighting deposit and spread
  passes only when `gLightingEnabled` is on; those recorded passes clear their
  respective attachments by load op on each world frame with `gLightingEnabled`
  on (including frames that skip a lighting refresh), so no clear pass is
  recorded.
- World lighting has one layer at the base height, keeping its combine outputs,
  history, area latch, and reset flag; one deposit-to-history-copy chain
  refreshes it on scheduled or forced frames (`gbLightingRefreshFrame`,
  `Render.h`). A refresh advances its areas; `RenderLightingSpreadIndirect`
  (`LightingUniforms.cpp`) gates spread indirect draws on
  `DynamicPipelines::HasLightingDeposits()` while still publishing the
  post-spread compute chain on empty refreshes so history updates, preserving
  temporal fading and honoring any pending reset; a skipped enabled frame keeps
  its held areas and publishes zero work (load clears above still run).
  Published UVs stay finite across reset-pending and disabled frames
  (`PopulateLightingParameters` in `LightingUniforms.cpp` owns snapped-area
  fallback and pending-reset handling). Lighting
  (`../../../Data/Shaders/Lighting/AGENTS.md` `## Pipeline Contracts`) owns the
  post-spread pass sequence, whole-texture dispatch extent, and reset behavior.
- The terrain shadow elevation, source, blur, temporal, and history-copy chain
  shares one update interval, using the same current/previous area latch as
  lighting (`TemporalAreaLatch`, `Render.h`). A refresh runs on the cadence, on
  reset or first use, or on a teleport; it advances both areas and publishes
  full-texture indirect work from `RenderFrameGlobal`. A skipped frame
  republishes the held area pair and blend and writes zero indirect work; the
  elevation render-pass clear and every layout transition still run.
- The object shadow raster and its two blur passes share one update interval,
  `gObjectShadowCadence`, and one held area, with no temporal pass. A
  refresh runs on the cadence, on first use, object-shadow texture recreation,
  or the world's return from hiding (`gbObjectShadowsReset`, `Render.h`), or on
  a teleport; it sets the held area to the live visible area scaled about its
  center by `gExtraArea`. Global publishes the held area's mapping as
  `objectShadowsAreaToUv` and the decision as `gbObjectShadowsRefreshFrame`
  (`Render.h`), which Main's model shadow draw counts read. A skipped frame
  writes zero shadow draw and blur dispatch work; the raster pass still clears
  the unblurred texture, and the blurred texture consumers read keeps its last
  refresh.
- The lighting, terrain shadow, object shadow, and smoke schedules read
  `Graphics::miFrameCounter`, which the residency step
  (`Graphics::UpdateFrameResidency`) advances once per frame, before
  `RenderFrameGlobal` on a world frame. `PopulateLightingParameters`
  (`LightingUniforms.cpp`) computes the scheduled lighting refresh from
  `miFrameCounter` and `gLightingUpdateCadence`, and `RenderSmokeGlobal`
  (`SmokeUniforms.cpp`) computes the scheduled smoke refresh from
  `miFrameCounter` and `gSmokeUpdateCadence`. In `ShadowUniforms.cpp`, terrain
  shadows refresh when `(miFrameCounter + 1) % shadowCadence == 0` and object
  shadows when `miFrameCounter % objectShadowCadence` equals
  `1 % objectShadowCadence`. Forced refreshes — resets, first use, and a
  teleport — stay outside the schedule. A teleport is the live visible area's
  center lying outside the area a chain's retained texture was last written for,
  tested after the `RetainedAreaBasis` shift; a view edge that only pans past
  that area samples outside it until the next refresh.
- `Graphics::Refresh` is the sole caller of `gLightingEnabled.Changed<bool>()`.
  With Lighting off, `CommandBufferRecordMain::Record` omits lighting passes
  (visible sprites and shields still render) and frames clear
  `gbLightingRefreshFrame`. `RenderTargetTextures::ClearLightingTextures()`
  (`../Managers/RenderTargetTextures.h`), called from `CreateLightingTextures()`
  and `Graphics::Create()` on a surviving-texture disable, owns target clear
  coverage, values, and `gbLightingTemporalReset` rearming.
- Downstream thresholds that the amplitude must cross before the effect applies
  may clear an upstream count only when they also skip the corresponding array
  write. Keep count and data publication paired.
- Write-combined mapped layouts are write-only. Compute dependent values in CPU
  staging state and copy each populated region once.
- State that crosses files, or that something outside this directory resets,
  lives as `inline` globals in `Render.h`. Single-file edge detectors and
  latches (the statics that remember the previous frame's value) stay
  function-local or file-static — do not promote them, because a promoted latch
  looks externally resettable and invites a second writer.
- Every latch assumes its entry point runs exactly once per frame. Hosts invoke
  `RenderWaterMain` in `WaterMainUniforms.cpp` once per frame from their
  water-rendering path to publish Main water data (with `PopulateWaves` owning
  wave parameters). Main low-wave phases use the supplied double-precision
  elapsed time; normal-map reduced-time scrolling stays on the Global
  publication path (`PopulateWaterReducedUv`). `GameBase::Render` advances both
  `AdvanceWaterFftTime` and `AdvanceWaterBeachTime` before world-render skips
  (`AdvanceWaterBeachTime` in `WaterUniforms.cpp` owns the rewind-on-skip
  rationale), and `PopulateWaterReducedUv` also calls `AdvanceWaterBeachTime`
  (when not yet advanced this frame) and `AdvanceWaterFftTime` during Global
  publication for hosts such as ModelViewer.
- The whole day cycle resolves on the CPU in `GlobalUniforms.cpp`: sun and moon
  angle and direction, the piecewise color and ambient ramps, the moon envelope,
  and every product of those that more than one shader reads; the separate
  shadow night-gate envelope is published in `ShadowUniforms.cpp` (sharing
  `ComputeNightEnvelope` from `GlobalUniforms.cpp`). Shaders only read the
  finished uniform values, so a new day-cycle term belongs here rather than
  recomputed per pixel.

- Water skybox intensities and normal-soften terms resolve on the CPU from their
  independent time-of-day inputs in `GlobalUniforms.cpp` and
  `LightingUniforms.cpp`.

## Precision and History

- Water phase and camera-relative UV origins are computed in `double`, reduced
  with `std::fmod`, then cast to float. Normal-map scrolling, beach wave and set
  phases (`AdvanceWaterBeachTime`), and medium-frequency FFT time
  (`AdvanceWaterFftTime`, scaled by `gWaterMediumTimeScale`) share
  `AdvanceHighWaterClock` (`Render.h`, bounded by `kWaterFoamRewindThreshold`,
  owning step, backstep-hold, and rewind semantics) over
  `std::chrono::duration<double>` elapsed time, with rewinds also resetting
  beach phases. All three integrate delta time so tunable changes do not jump;
  while `gbGraphicsPinned` (`Render.h`) is set, normal-scroll, beach, and FFT
  phases are pinned (`PopulateWaterReducedUv`, `AdvanceWaterBeachTime`, and
  `AdvanceWaterFftTime` own the pinned values) and `PopulateWaterReducedUv`
  hides foam presentation. Low-frequency Gerstner phase (`PopulateGerstnerBand`,
  scaled by `gWaterLowTimeScale`) is not integrated, so a tunable change may
  jump it. `PopulateWaterFft` owns H0 dirty tracking, uses the allocated FFT
  sizing in [TextureManager](../Managers/AGENTS.md#texturemanager), publishes
  inactive cascades under the `MainLayout.pfWaterFftCascadeWeight` contract
  (`ShaderMainLayout.h`) without ordinary per-frame indirect dispatches, and
  when `WaterMediumAmplitudeFade` returns zero (including zero amplitude scale
  or all-zero active cascade weights) publishes zero
  `fWaterMediumAmplitudeScale`, clears indirect dispatches only for active
  cascades, and preserves pending H0 regeneration; in `LightingUniforms.cpp`,
  that zero fade publishes zero `fWaterMediumNormalBlend`, leaving normal maps
  active when normal textures are enabled with positive weights. The camera
  reductions consume the absolute camera position, rebuilt as a `double` from
  the camera cell and the camera's local position, so patterns stay continuous
  when the camera changes cell. Beach noise instead reduces only the axial cell
  basis terms in `PopulateWaterReducedUv` (with integer/fraction split) while
  `WaterBeach.h` adds each shader sample's cell-local position.
- Rotate normal-map camera origins into the shader's pattern space before
  reduction, and preserve integral shader-side wrap multipliers.
  `ReduceFoamOrigin` (`WaterUniforms.cpp`) alone owns the foam material UV
  origin reductions. These CPU reductions are the precision owner for
  distant-world water sampling; each origin reduction must use the exact
  published float components (size, frequency, or inverse tile size), or the
  pattern drifts as the camera moves.
- Every retained world rectangle is expressed in the camera cell's frame and
  carries it through `RetainedAreaBasis` (`Render.h`), whose comment lists
  them. Water foam is the exception: it retains its previous kept rectangle as
  int64 lattice bounds, which are independent of the camera cell, so it needs
  no basis shift (`## Area Roles`).
- Lighting snaps its footprint to the light-deposit grid; shadow snaps to its
  own world-sized texel grid. Both publish current and previous areas for
  temporal sampling, and recreation reseeds history from the current area for
  one frame.
- Water owns foam tile residency, time, controls, and reset publication.
  Graphics Water Foam activates retained foam only above Low water quality.
  Inactive retained foam skips CPU tile residency and all foam UV preparation
  (`PopulateWaterReducedUv` in `WaterUniforms.cpp`); reactivation resets every
  tile with zero delta instead of advancing across the disabled interval. The
  Tweaks foam checkbox controls presentation only, so retained coverage
  continues updating while that checkbox hides it. `PopulateWaterFoam`
  (`WaterFoamUniforms.cpp`) owns tile residency (`## Area Roles`). Active foam
  delta uses `steady_clock` between published updates, including render gaps;
  it is zero on the reset publication (writing empty coverage before subsequent
  advancing updates accumulate) and, as with wind, while gameplay is paused
  (keeping reset tiles and newly kept tiles empty until resume). First use,
  recreation ([TextureManager](../Managers/AGENTS.md#texturemanager)),
  explicit reset (`gbWaterFoamReset`), simulation-time rewinds more than
  `kWaterFoamRewindThreshold` below the highest elapsed time observed since the
  last reset, and toggling `gWaterDisableBeachWaves` on after an advancing frame
  could have emitted beach surf foam discard all prior coverage (including
  retained open-ocean coverage): that publication writes zero to every kept
  tile with zero delta, and a tile kept later starts empty. Zoom and pan never
  move or resample stored coverage, changing only which tiles are kept and the
  presentation weight, and a newly kept tile starts empty.
  `PopulateWaterReducedUv` still publishes `fWaterFoamTextureStrength`
  (`ShaderWaterLayout.h`) while retained foam is inactive, and
  `PopulateWaterFoam` folds the active simulation parameters. Threshold
  resolution preserves a positive J range.
- Each frame that publishes also copies the values
  `PresentationContinuitySnapshot` (`Render.h`) lists into the
  `gPresentationContinuity` snapshot, which only the agent probe reads
  (`../../Agent/AGENTS.md`). A new retained or reduced value that a continuity
  guarantee covers joins it; a frame that skips rendering leaves it untouched.
- Smoke and wind spread remap through current and previous world areas. Their
  enable, disable, recreate, and occupancy paths must clear or drain stale tiles
  without relying on command-buffer re-recording.
- GameBase publishes gameplay pause before Global. Paused smoke skips cadence
  and teleport refreshes while retaining its pending steps; its held area still
  follows camera-cell basis shifts. Clear, disable, and recreation paths retain
  precedence. Wind publishes zero delta and holds its accumulated time, but
  keeps ping-pong and occupancy rebuilding active. All smoke and wind producers
  publish zero deposit counts. Resume excludes paused frames and time.
- Smoke keeps one held area, step count, and decay for its single field. A
  scheduled frame (`## Ordering and Publication`) or teleport refreshes the
  field, stepping by the unpaused frames since its last refresh; a smoke clear
  and the disabled path also refresh it. A skipped frame publishes the held
  area as both current and previous and zeroes the dilate dispatch, so the next
  refresh remaps held to current (`RenderSmokeGlobal` in `SmokeUniforms.cpp`;
  see `../../../Data/Shaders/Wind/AGENTS.md` for wind's use of the pair).

## Area Roles

The visible area anchors water and geometry coverage; water foam uses fixed
world-space tiles on one global square lattice, keyed in int64 from the absolute
position and independent of framing and `gExtraArea`. It keeps the tiles that
overlap the visible area plus one ring, clamped per axis to the allocated
storage counts around the view centre. Above the gameplay framing ceiling,
when the view reaches or passes that clamped rectangle's edge (a nonpositive
margin), it publishes the previous rectangle instead, except after a reset,
when the rectangle follows the view until gameplay framing chooses it again.
Storage counts are sized at creation for the widest gameplay view with the
look-at at sea level, though a stale visible-area latch after a combined tilt
and field-of-view change can exceed them until the next re-latch; pan and zoom
never recreate storage ([TextureManager](../Managers/AGENTS.md#texturemanager)
owns the sizing and when it is recreated). A view needing more tiles than
storage holds, such as one above the ceiling, a raised look-at, a stale latch,
or storage the layer limit cut, keeps the clamped rectangle, or the previous
one under that hold, and presentation fades coverage to zero across the kept
rectangle's outer tile ring, leaving none outside it (`PopulateWaterFoam` in
`WaterFoamUniforms.cpp` owns residency and the clamp to allocated storage).
Shadow uses a sunward-expanded, texel-snapped footprint; lighting uses the
light-deposit grid shared by spread, combine, and temporal passes. Grid
snapping and camera-height policy belong to Graphics.

## See Also

- Water shaders (`../../../Data/Shaders/Water/AGENTS.md`) - Shader-side phase
  and sampling constraints
- Smoke shaders (`../../../Data/Shaders/Smoke/AGENTS.md`) and Wind shaders
  (`../../../Data/Shaders/Wind/AGENTS.md`) - Temporal remapping
