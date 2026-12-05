<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T20:38:22.458Z","dependsOn":[]} -->
# Ocean Foam High-Altitude Tweaks and Low/High Controls

## Context

The retained ocean foam simulation (`Engine/Data/Shaders/Water/WaterFoam.comp`
and `Engine/Data/Shaders/Water/Water.frag`, populated by `PopulateWaterFoam`
and `PopulateWaterReducedUv` in
`Engine/Source/Graphics/Render/WaterUniforms.cpp`) currently exposes a single
set of `gWaterFoam*` Tweaks wrappers (`Engine/Source/Ui/WaterWrappersBase.h`,
rendered in the Water -> Foam subtab of
`Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenWater.cpp`).

Because one parameter set drives both close-up and zoomed-out views, tuning
foam for close-up readability leaves high-altitude ocean views either washed
out, overly noisy, or faded out once `gWaterFoamGenerationFadeStart` and
`gWaterFoamGenerationFadeEnd` suppress emission.

The user explicitly requested a new Plan to:

1. Add high-altitude tweaks (such as wind-aligned streaks) directly into the
   existing retained ocean foam simulation rather than replacing it with a
   separate disconnected macro sheet.
2. Duplicate the foam Tweaks sliders into separate low-level (close-up) and
   high-level (zoomed-out) sets so zoomed-out foam can be tweaked independently
   from close-up foam.

## Design

### 1. Camera-framing altitude blend

- Add a framing transition pair (`gWaterFoamAltitudeBlendStart` and
  `gWaterFoamAltitudeBlendEnd` in `Engine/Source/Ui/WaterWrappersBase.h`) and
  evaluate `fAltitudeBlend` via `engine::LerpAtHeight` on
  `engine::gpCamera->RenderFraming()` over `[start, end] -> [0.0f, 1.0f]`
  CPU-side in `WaterUniforms.cpp` (`0.0` at low-level close-up framing, `1.0`
  at high-level zoomed-out framing).
- Author recommendation: fold continuous simulation parameters CPU-side in
  `PopulateWaterFoam` and `PopulateWaterReducedUv` so `WaterFoam.comp` and
  `Water.frag` read pre-computed uniforms, matching the CPU-folding contract in
  `Engine/Data/Shaders/AGENTS.md`.

### 2. Duplicated low-level and high-level foam controls

- Keep system-wide controls single-sourced: `gWaterFoamEnabled`,
  `gWaterFoamTextureSize`, and the altitude blend start/end range.
- Duplicate the per-altitude tunable `gWaterFoam*` wrappers in
  `Engine/Source/Ui/WaterWrappersBase.h` into paired low-level (close-up) and
  high-level (zoomed-out) sets:
  - **Simulation parameters (`PopulateWaterFoam` -> `WaterFoam.comp`):**
    emission rate, `J Start`, `J Full`, half-life, spawn noise amount, spawn
    noise tile size, and spawn noise patch blend.
  - **Presentation parameters (`PopulateWaterReducedUv` -> `Water.frag`):**
    texture index, texture tile size, texture strength, texture patch blend,
    edge softness, erosion curve, distance soften, breakup texture index,
    breakup tile size, breakup amount, and breakup patch blend.
- Author recommendation for tile sizes and discrete texture indices: cross-fade
  the low-level and high-level material evaluations in `Water.frag` by
  `fAltitudeBlend` during the transition band (`0 < t < 1`) and skip the
  inactive set at `t == 0` or `t == 1`, rather than linearly interpolating tile
  size in a single UV. Rationale: interpolating tile size directly causes UV
  swimming during zoom, while a cross-fade keeps both stationary patch lattices
  stable and allows low-level and high-level to pick different textures from
  `TextureManager::kpWaterFoamCrcs` (for example, `Multiscale Froth` close-up
  and `Wind Streaks` at high altitude). For `WaterFoam.comp` spawn noise tile
  size, either cross-fade or hold discrete low/high spawn-noise evaluation in
  the same way to avoid spawn-pattern swimming.
- Keep `ComputeWaterFoamEmissionRate` and `PopulateWaves`
  (`bKeepUnfadedForFoam` at `WaterUniforms.cpp:539`) driven by the effective
  blended emission rate so low-frequency Gerstner Jacobian foam input remains
  active whenever high-altitude foam emission is non-zero.
- Reorganize the `Foam` subtab in
  `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenWater.cpp` into shared
  controls at top followed by distinct Low-Level and High-Level groups (for
  example, a two-column table mirroring the Specular subtab at
  `TweaksScreenWater.cpp:26`) so close-up and zoomed-out sliders are easy to
  compare and tune live.

### 3. High-altitude wind-aligned streaks in the existing foam simulation

- Integrate high-altitude wind-aligned streaks directly into the retained foam
  simulation and presentation (`WaterFoam.comp` and `Water.frag`), reusing the
  existing boot-priority mirrored textures already bound in
  `pFoamColorTextureSamplers` (`TextureManager::kpWaterFoamCrcs`, which already
  includes `data::kTexturesWaterBC7FoamWindStreakspngCrc` at index 1) and
  `pFoamBreakupTextureSamplers` (`BC4Noise`, `Glass`, `Swirl`) without adding
  new offline textures or a separate render pass.
- Author recommendation: precompute the 2D wind-direction rotation basis
  CPU-side in `WaterUniforms.cpp` from the active wind/wave direction
  (`gWaterMediumWindDirectionDegrees` or `gWaterLowDirectionDegrees`) and
  pre-rotate the camera origin before modulo-2 reduction, matching the
  precision-safe mirrored-sampler contract in `PopulateWaterReducedUv`. Expose
  concise high-altitude streak tuning wrappers (streak strength, along-wind
  stretch/scale, and cross-wind breakup/alignment) in the High-Level section of
  the Foam subtab, gated by `fAltitudeBlend` so close-up foam is unaffected
  when `fAltitudeBlend == 0`.
- Preserve all existing `Water.frag` foam contracts: capture `f2InitialDx` and
  `f2InitialDy` before terrain discard for RTS-altitude mip safety, omit
  `fract()` on mirrored foam UVs, keep separate water/foam lighting and skybox
  specular suppression `(1.0f - fFoamShade)`, and keep `WaterFoamActive()`,
  `gWaterFoamEnabled`, and `gbGraphicsPinned` gating all foam reads and writes.
- Update `gPresentationContinuity` in `Engine/Source/Graphics/Render/Render.h`
  if additional patch lattices are published so cell-crossing continuity
  reporting stays complete.

## Critical files

- `Engine/Source/Ui/WaterWrappersBase.h`
- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenWater.cpp`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Source/Graphics/Render/WaterUniforms.cpp`
- `Engine/Source/Graphics/Render/Render.h`
- `Engine/Data/Shaders/Water/WaterFoam.comp`
- `Engine/Data/Shaders/Water/Water.frag`
- `Engine/Source/Graphics/Managers/TextureManager.h` (read-only reference for
  existing `kpWaterFoamCrcs` and `kpWaterFoamBreakupCrcs`)

## In scope

- Duplicating per-altitude `gWaterFoam*` wrappers in
  `Engine/Source/Ui/WaterWrappersBase.h` into low-level and high-level sets,
  plus altitude blend range and high-altitude streak wrappers.
- Updating `RenderWaterSection` (`Foam` subtab) in
  `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenWater.cpp` to organize
  shared, low-level, and high-level foam controls.
- Updating `shaders::GlobalLayout` in `Engine/Data/Shaders/ShaderGlobalLayout.h`
  and `PopulateWaterFoam`, `PopulateWaterReducedUv`,
  `ComputeWaterFoamEmissionRate`, and `PopulateWaves` in
  `Engine/Source/Graphics/Render/WaterUniforms.cpp` (and `Render.h` if patch
  lattices expand) to blend low/high parameters by `RenderFraming()` and
  publish precomputed wind-aligned streak uniforms.
- Integrating blended low/high parameters and high-altitude wind-aligned streak
  tweaks into `Engine/Data/Shaders/Water/WaterFoam.comp` and
  `Engine/Data/Shaders/Water/Water.frag`.
- Updating `Engine/Data/Shaders/Water/AGENTS.md` and
  `Engine/Source/Graphics/Render/AGENTS.md` to match changed foam contracts.

## Out of scope

- Replacing the retained foam simulation with a separate macro-only sheet,
  adding new render targets or compute passes, or altering the foam history
  reprojection and mip-chain lifecycle.
- Authoring or packing new offline textures or changing `.pack` formats or
  `TextureManager::kpWaterFoamCrcs` / `kpWaterFoamBreakupCrcs` catalog sizes.
- Changing wave physics (`WaterDisplacement.comp`, FFT spectrum/cascades),
  `WaterSpecular.h`, server code, simulation determinism/CRC, network protocol,
  or save/replay formats.
- Automated visual `/agent-harness` checks (visual acceptance uses human
  visual verification).

## Acceptance criteria

1. **Build and shader export:** DataPacker exports updated shaders cleanly and
   the client builds with zero errors via `/compile`.
2. **Independent low-level and high-level controls:** In Tweaks -> Water ->
   Foam, adjusting high-level sliders changes zoomed-out foam without altering
   close-up foam at low framing, and adjusting low-level sliders changes
   close-up foam without altering zoomed-out foam at high framing.
3. **Continuous altitude transition:** Zooming smoothly between low-level and
   high-level framing transitions foam appearance and simulation parameters
   without pops, tile-size swimming, or NaN artifacts.
4. **High-altitude wind-aligned streaks in retained foam:** At high-altitude
   framing, wind-aligned streak tweaks modulate the retained ocean foam
   simulation, respect terrain masking and `WaterFoamActive()` /
   `gWaterFoamEnabled` / `gbGraphicsPinned` gates, and preserve pre-discard UV
   derivatives in `Water.frag`.
5. **Human-in-the-loop visual verification:** Follow
   `.agents/references/visual-verification.md` to open the Visual Studio
   solution files so the user can inspect close-up, transition, and
   high-altitude ocean views and tune the low-level and high-level Foam Tweaks
   controls; finalize only after explicit user visual sign-off.

## Notes

- **Change Workflow tier:** Tier 2 — scoped behavior (client-only water foam
  shaders, uniform population, and Tweaks UI within one rendering subsystem; no
  determinism/CRC, wire/protocol, `.pack`/save/replay serialization, threading,
  or trust-boundary changes).
- **Invariants and exposure:**
  - Client-only (`BT_CLIENT`-guarded C++ and water shaders); zero simulation
    determinism or CRC exposure.
  - Keep `shaders::GlobalLayout` scalar-layout CPU/GLSL alignment and field
    order identical across `ShaderGlobalLayout.h` and `WaterUniforms.cpp`, and
    fold uniform-only math CPU-side.
  - Preserve pre-discard derivative capture (`f2InitialDx`, `f2InitialDy`) and
    unwrapped mirrored-sampler UVs in `Water.frag` for RTS-altitude mip safety.
  - Keep `bKeepUnfadedForFoam` in `PopulateWaves` (`WaterUniforms.cpp:539`)
    active whenever blended foam emission is positive, and preserve full foam
    disable when `WaterFoamActive()` is false, `gWaterFoamEnabled` is false, or
    `gbGraphicsPinned` is true.
