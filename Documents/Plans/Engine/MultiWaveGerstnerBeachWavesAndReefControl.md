<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-05T18:12:11.554Z","dependsOn":[]} -->
# Multi-Wave Gerstner Beach Train, Reef Controls, and Direct Low Blending

## Context

Live in-game testing of the initial in-game beach wave controls (single
shoaling sine/cosine wave in `Engine/Data/Shaders/Water/WaterBeach.h` and
`Engine/Data/Shaders/Water/WaterDisplacement.comp`, plus `WaterUniforms.cpp`,
`WaterWrappersBase.h`, and `TweaksScreenWater.cpp`) surfaced five limitations
that fall outside that change's bounded 7-slider core:

1. **Single-wave shape and narrow ranges:** `EvaluateBeachDisplacement`
   (`Engine/Data/Shaders/Water/WaterDisplacement.comp`) drives a single
   shoaling sine/cosine component whose horizontal displacement is
   `fSteepness * fAmp` (clamped by `fSteepness / k` and
   `MainLayout.fWaterBeachMaximumHorizontalDisplacement`). It lacks
   multi-amplitude wave-train variation, true Gerstner choppiness (`Q / k`
   horizontal travel), crest sharpness / trochoidal peaking, and wider tuning
   ranges for amplitude, wavelengths, choppiness, and noise frequency.
2. **Shallow-water / reef coupling:** `EvaluateBeachDisplacement` currently
   derives `fReefEnvelope` from `1.0f - ComputeLowBreakWeight(fTapDepth)`
   using `gWaterBreakStartDepth` / `gWaterBreakEndDepth` (default `0.1 m`),
   which is too shallow for submerged reefs and sandbars and provides no
   dedicated control over reef depth range, reef wave strength, or extra
   reef breaker/surf foam in `Water.frag` and `WaterDisplacement.comp`.
3. **Amplitude-coupled Low-to-Beach handoff:** `PopulateWaterParameters`
   (`Engine/Source/Graphics/Render/WaterUniforms.cpp`) scales
   `fWaterBeachLowSuppression` and `fWaterBeachMediumSuppression` by
   `clamp(gWaterBeachWaveAmplitude / kfBeachHandoffReferenceAmplitude, 0, 1)`
   (`kfBeachHandoffReferenceAmplitude = 0.18f`), coupling Low-band blending
   to beach amplitude instead of exposing independent Low-to-Beach blend
   start/end, curve, and overlap controls.
4. **Baked shore-SDF ceiling:** `common::kfShoreSdfMaxMeters` in
   `Common/DataFile.h` is `60.0f`, bounding `ComputeSignedShoreDistance`
   (`DataPacker/Source/ExportJobs/Island/BeachPass.cpp`),
   `NegateAndTaperShoreDistanceEdges`
   (`DataPacker/Source/ExportJobs/ExportIsland.cpp`), and
   `IslandTerrain.cpp`. Raising it (for example to `120.0f`) doubles the
   offshore runway for gradual beach-wave fade-in and offshore reefs.
5. **Backed-out Low Phase/Amplitude Modulation sub-part:** During Change
   Workflow Step 6 (`favor wrap-up`), Low Phase/Amplitude Modulation
   (`gWaterBeachLowPhaseModulation`, `gWaterBeachLowAmplitudeModulation`,
   and the `pf4LowWavesOne.z` / `fLowHeight` / `f2LowGrad` path in
   `WaterUniforms.cpp` and `WaterDisplacement.comp`) was backed out after
   repeated review findings (`GLSL001`/`ADV013`, `CXX002`/`GLSL009`/`ADV014`,
   `GLSL007`/`ADV016`) and live testing showed the sliders had no visible
   effect. Two concrete lessons from that investigation must be preserved:
   - Open-ocean Low-band wavelengths are `0.6–3.5 m`, so strict
     Carson/Nyquist sideband filtering zeroes their modulation contribution
     at RTS camera altitudes.
   - Overlapping island crop edges can produce `|grad(shoreSdf)| > 1`, so
     any future Low-to-Beach modulation must account for local SDF gradient
     magnitude or be superseded by the multi-wave Gerstner beach train.

## Design

### 1. Raise `common::kfShoreSdfMaxMeters` and re-export island chunks

- Raise `common::kfShoreSdfMaxMeters` in `Common/DataFile.h` (author
  recommendation: `120.0f`; confirm exact value during Tier-3 grill/plan
  review, verifying RG16 half-float precision at `120.0f` is `0.0625 m`,
  well below heightmap texel spacing).
- Bump `ExportIsland::kiVersion` in
  `DataPacker/Source/ExportJobs/ExportIsland.h` and `DataHeader::kiVersion`
  in `Common/DataFile.h` so stale `.pack` island chunks are rejected cleanly
  with no backward-compatibility path.
- Re-pack island data via DataPacker and verify `IslandTerrain.cpp`,
  `TerrainElevation.frag`, `WaterUniforms.cpp`, and `WaterWrappersBase.h`
  bounds (which already reference `common::kfShoreSdfMaxMeters`).

### 2. Multi-wave Gerstner beach train and true choppiness / sharpness

- Replace the single shoaling sine/cosine component in
  `Engine/Data/Shaders/Water/WaterBeach.h` and
  `Engine/Data/Shaders/Water/WaterDisplacement.comp` with 3–4 overlapping
  shoaling Gerstner wave components with spread wavelengths, speeds,
  amplitudes, and slight propagation-angle offsets relative to
  `f2OffshoreDir`.
- Author recommendation: store per-component ratios (wavelength, speed,
  amplitude weight, angle offset) as compile-time constants or precomputed
  `GlobalLayout` vectors in `WaterUniforms.cpp`, and advance each
  component's phase via `AdvanceWaterBeachTime` so tunable edits stay
  continuous without phase jumps.
- Compute horizontal displacement from true Gerstner choppiness (`Q / k`
  form bounded so summed `sum(Q_i * k_i * A_i)` and
  `MainLayout.fWaterBeachMaximumHorizontalDisplacement` cannot fold
  vertices) plus a crest sharpness / trochoidal peaking shaping term that
  preserves `C1` continuity for the 4-tap finite-difference normal stencil.
- Widen `WaterWrappersBase.h` slider ranges for beach amplitude, offshore
  and nearshore wavelengths, choppiness/sharpness, and noise frequency,
  keeping wrapper bounds aligned with shader folding/Nyquist invariants.
- This multi-wave beach train supersedes the backed-out Low Phase/Amplitude
  Modulation controls; do not reintroduce `gWaterBeachLowPhaseModulation` or
  `gWaterBeachLowAmplitudeModulation` unless explicitly requested after
  accounting for the Nyquist and `|grad(SDF)| > 1` constraints above.

### 3. Dedicated shallow-water / reef controls (shape, normals, and foam)

- Decouple shallow-water reef triggering from `gWaterBreakStartDepth` and
  `gWaterBreakEndDepth` by adding dedicated reef depth range wrappers
  (`0–10 m`), reef wave strength, and reef breaker/surf foam strength in
  `WaterWrappersBase.h`, `TweaksScreenWater.cpp`, `ShaderGlobalLayout.h`,
  and `WaterUniforms.cpp`.
- Drive reef wave displacement and normal stencil contributions in
  `WaterDisplacement.comp` from the dedicated reef depth ramp, and drive
  extra reef breaker/surf foam in `Water.frag` (and surf emission in
  `WaterDisplacement.comp`) from the dedicated reef foam strength so
  submerged reefs produce visible shape, normals, and foam independently of
  `Water Break Start/End Depth`.

### 4. Direct Low-to-Beach blending controls

- Remove the `gWaterBeachWaveAmplitude / kfBeachHandoffReferenceAmplitude`
  (`0.18f`) coupling in `PopulateWaterParameters`
  (`Engine/Source/Graphics/Render/WaterUniforms.cpp`).
- Expose explicit Low-to-Beach blend start/end distance (or depth/SDF
  band), blend curve, and overlap controls in `WaterWrappersBase.h`,
  `TweaksScreenWater.cpp`, `ShaderGlobalLayout.h`, and `WaterUniforms.cpp`,
  consumed directly by `WaterDisplacement.comp` for both Low displacement
  and its product-rule normal-slope term.

## Critical files

- `Common/DataFile.h` — `kfShoreSdfMaxMeters`, `DataHeader::kiVersion`.
- `DataPacker/Source/ExportJobs/ExportIsland.h` — `ExportIsland::kiVersion`.
- `DataPacker/Source/ExportJobs/ExportIsland.cpp` and
  `DataPacker/Source/ExportJobs/Island/BeachPass.cpp` — shore-SDF baking
  and edge tapering.
- `Engine/Source/Frame/IslandTerrain.cpp` — quantized minimum negated shore
  distance check.
- `Engine/Data/Shaders/ShaderGlobalLayout.h` — new and updated beach, reef,
  and Low-blend uniforms (preserving scalar layout and CPU/GLSL parity).
- `Engine/Data/Shaders/Water/WaterBeach.h` — multi-wave shoaling state,
  breaker foam, and reef foam helpers.
- `Engine/Data/Shaders/Water/WaterDisplacement.comp` — multi-wave Gerstner
  displacement, choppiness/sharpness, reef envelope, Low-to-Beach blend,
  and surf foam emission.
- `Engine/Data/Shaders/Water/Water.frag` — breaker and reef foam coverage
  composition.
- `Engine/Source/Graphics/Render/WaterUniforms.cpp` — CPU precomputation,
  multi-component phase integration, decoupled Low-blend uniforms, and reef
  uniforms.
- `Engine/Source/Ui/WaterWrappersBase.h` — updated ranges and new reef and
  Low-blend wrappers.
- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenWater.cpp` — Tweaks UI
  registration following the wrapper-label naming rule.

## In scope

- Raising `common::kfShoreSdfMaxMeters` in `Common/DataFile.h`, bumping the
  owning `.pack` / `ExportIsland` versions, and re-exporting island data.
- Replacing the single-wave beach displacement in `WaterBeach.h` and
  `WaterDisplacement.comp` with a 3–4 component shoaling Gerstner train
  with true choppiness, crest sharpness, and wider slider ranges.
- Adding dedicated shallow-water reef depth (`0–10 m`), wave strength, and
  foam strength controls across `WaterWrappersBase.h`,
  `TweaksScreenWater.cpp`, `ShaderGlobalLayout.h`, `WaterUniforms.cpp`,
  `WaterDisplacement.comp`, and `Water.frag`.
- Replacing the amplitude-coupled Low suppression in `WaterUniforms.cpp`
  and `WaterDisplacement.comp` with explicit Low-to-Beach blend start/end,
  curve, and overlap controls.
- Updating `Engine/Data/Shaders/Water/AGENTS.md` and
  `Engine/Source/Graphics/Render/AGENTS.md` (and `Common/AGENTS.md` if
  needed) for any changed uniform or shore-SDF contracts.

## Out of scope

- Reintroducing Low Phase/Amplitude Modulation without a separate design
  addressing RTS-altitude Nyquist filtering and `|grad(shoreSdf)| > 1`.
- Open-ocean 4-tap stencil read optimization (tracked separately in
  `Documents/Plans/Engine/OptimizeOpenOceanBeachNormalStencilReads.md`).
- Changing open-ocean Low-band or Medium FFT wave counts, simulation
  determinism/CRC state, or terrain geometry/collision meshes.

## Risk triggers and invariants

- **Derived Change Workflow tier:** Tier 3 — modifies `Common/DataFile.h`
  (`kfShoreSdfMaxMeters` and `DataHeader::kiVersion`), `ExportIsland`
  payload semantics, and `.pack` island data across DataPacker and Engine
  (serialization/data layout and cross-subsystem integration).
- **No simulation/CRC exposure:** beach waves, reef controls, and Low-blend
  uniforms remain client-render-only outside `PostRender` and the sim CRC;
  verify `IslandTerrain.cpp` collision/simulation behavior is unchanged by
  the raised offshore shore-SDF ceiling.
- **No backward compatibility:** bump `DataHeader::kiVersion` and
  `ExportIsland::kiVersion` so older `.pack` files are rejected cleanly.
- **No vertex folding or normal inversion:** summed multi-wave horizontal
  displacement must stay bounded by
  `MainLayout.fWaterBeachMaximumHorizontalDisplacement` and per-component
  choppiness caps so `det(I + M) > 0` holds across all water mesh LODs.
- **Continuous cell-crossing and phase integration:** all multi-wave beach
  phases integrate delta time in `double` via `AdvanceWaterBeachTime` and
  preserve `PresentationContinuitySnapshot` / `gbGraphicsPinned` contracts.
- **Tweaks naming rule:** every new Tweaks slider label matches its
  `WaterWrappersBase.h` identifier words in order without the `g` prefix.

## Acceptance criteria

1. `DataPacker`, `BrokenEngineSandbox` client, and `BrokenEngineSandbox`
   server build cleanly with updated `kfShoreSdfMaxMeters`, bumped versions,
   and re-exported island `.pack` files; no Vulkan validation errors occur.
2. Live visual verification per `.agents/references/visual-verification.md`
   confirms:
   - Beach waves exhibit visible multi-wave variation, Gerstner choppiness,
     and crest sharpness across close and zoomed-out RTS camera altitudes
     with no mesh folding, normal seams, or crop-edge discontinuities out
     to the raised shore-SDF ceiling.
   - Adjusting the dedicated reef depth (`0–10 m`), reef wave strength, and
     reef foam strength visibly drives wave shape, normals, and extra foam
     over submerged reefs/bars independently of `Water Break Start/End Depth`.
   - Adjusting the Low-to-Beach blend start/end, curve, and overlap controls
     smoothly transitions between open-ocean Low waves and beach waves
     independently of `gWaterBeachWaveAmplitude`.

## Notes

- No `dependsOn` edges are required. This Plan overlaps
  `Documents/Plans/Engine/OptimizeOpenOceanBeachNormalStencilReads.md` in
  `WaterDisplacement.comp`, but neither blocks the other because both read
  `globalLayout.fWaterBeachShoreSdfMax`.
- Because raising `kfShoreSdfMaxMeters` requires re-packing islands under
  `Engine/Data/Islands`, remember to run `git sparse-checkout disable` (or
  use a Local generation build through `/compile`) in the executing
  worktree.
