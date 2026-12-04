<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-03T22:52:54.284Z","dependsOn":[]} -->
# Investigate higher early-pass lighting spread resolution for hue symmetry

## Context

On the current lighting spread pipeline at `1600x904`, Pass 0 runs on a coarse
`140x79` grid (roughly 2.87 m/texel). The width comes from
`RenderTargetTextures::CreateLightingTextures`
(`Engine/Source/Graphics/Managers/RenderTargetTextures.cpp:505-524,641-681`),
which sizes Pass 0 via `TextureManager::ExtraAreaDetailTextureSize`
(`Engine/Source/Graphics/Managers/TextureManager.cpp:31-42`) using
`gSpreadTextureMultiplierStart` (`Engine/Source/Ui/LightingWrappersBase.h:28`).
`TextureManager::DetailTextureSize`
(`Engine/Source/Graphics/Managers/TextureManager.cpp:22-29`) clamps the base
width to at least 128 px before `gExtraArea` scaling. Deposit textures are sized
to an exact `2^k` multiple of Pass 0 with `k + 1` mip levels
(`RenderTargetTextures.cpp:516-519`), and `RecordLightingDeposit`
(`Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp:145-160`) halves
dimensions at each blit step so only the final deposit mip (`mip k`) matches
Pass 0 1:1. `RenderTargetTextures.cpp:782,800-808` also sizes
`mpCombineTextures`, `mpLightingHistoryTextures`, and `mAmbientCombineTexture`
from `std::max(fSpreadMultiplierStart, fSpreadMultiplierEnd)`, so raising
`gSpreadTextureMultiplierStart` resizes Combine, History, and Ambient whenever
it changes the computed `ExtraAreaDetailTextureSize` extent, unless decoupled.

At the quarter-texel offset `(103.25, 57.75)` on the `140x79` Pass-0 grid (the
phase with the largest Green and Blue `|S/N - 1|` errors among the four
captured phases) with 16 stacked radially color-graded blaster lights
(`Projects/BrokenEngineSandbox/Data/Textures/Blaster/[BC7]4.png`, which has a
narrow Green core with G/B = 0.499 and a wider Blue halo with G/B = 0.177):

- Total RGB directional symmetry `|S/N - 1|` on Spread pass 63 is `0.00166414`
  (0.17%), and `max|NS/EW - 1|` is `0.00470392` (0.47%).
- Individual color channels split in opposite directions: Green (ch1) S/N =
  `1.07238` (`|S/N - 1| = 0.07238`, +7.24%) and Blue (ch2) S/N = `0.97124`
  (`|S/N - 1| = 0.02876`, -2.88%, exceeding a `0.015` per-channel target).

Working hypotheses: the captures establish the opposite-direction Green/Blue
split while total RGB stays symmetric. Two distinct mechanisms may contribute:
(1) coarse-grid sampling imbalance on the `140x79` Pass-0 grid, where a
0.25-texel offset places the narrow Green-rich core and wider Blue outer halo
asymmetrically across neighboring Pass-0 texels; and (2) downstream
`CompressHuePreserving`
(`Engine/Data/Shaders/Lighting/LightingSpread.frag:36-44`, applied at line 212
with `fOutputCompress` interpolating between `gSpreadOutputCompress` and
`gSpreadOutputCompressEnd` in `Engine/Source/Ui/LightingWrappersBase.h:54-55`),
which attenuates all three RGB channels in a texel by the same scalar factor
derived from total RGB energy (`fAverageLobe`). Both deposit compression and
Pass-0 output compression are 0 at defaults
(`Engine/Source/Ui/LightingWrappersBase.h:18,54-55`,
`Engine/Data/Shaders/Lighting/LightingSpread.frag:117,137-139,211-212`), so any
compression effect acts on passes `>= 1` rather than Pass 0. Existing captures
do not isolate coarse-grid sampling or mip-reduction from downstream
compression; the uniform-color control tests dependence on radial hue variation
and leaves both coarse-grid sampling and downstream compression open.

The phase-skew fix (per-lobe directional weighting plus deposit mip-chain
alignment) reduced the 4K GPU sum of stage cohort medians across Lighting
Deposit, Lighting Spread, and Lighting Combine by `1,403.0 us` (`2,660.5 us`
down to `1,257.5 us`: Deposit `7.0 -> 15.0 us` [+8.0 us], Spread
`2,629.0 -> 1,214.5 us` [-1,414.5 us], Combine `24.5 -> 28.0 us` [+3.5 us]).
This leaves GPU headroom to benchmark whether raising early-pass spread
resolution is worth the VRAM and fill-rate cost.

## Design

Produce a decision-ready benchmark and investigation report at
`Documents/Investigations/Engine/EarlyPassLightingSpreadResolution.md`. During
the investigation, apply temporary measurement edits (`// TEMP START` /
`// TEMP END`) locally to benchmark candidate early-pass spread resolution
configurations, then revert all temporary engine edits before review and landing
so the investigation report is the sole tracked deliverable.

Benchmark these fixed early-pass spread resolution profiles against the
unmodified baseline (`fSpreadMultiplierStart = 0.05f`, linear taper `p = 1.0f`,
coupled Combine/History/Ambient sizing):

1. **Decoupled higher early-pass spread resolution with nonlinear taper** (6
   profiles): test `fSpreadMultiplierStart` in `{0.10f, 0.15f, 0.20f}` paired
   with power-law taper `fMultiplier = fSpreadMultiplierEnd +
   (fSpreadMultiplierStart - fSpreadMultiplierEnd) * std::pow(1.0f -
   fInterpolationFraction, p)` for `p` in `{2.0f, 4.0f}` across the 64 passes
   (`RenderTargetTextures.cpp:641-645`), while decoupling `mpCombineTextures`,
   `mpLightingHistoryTextures`, and `mAmbientCombineTexture` at
   `RenderTargetTextures.cpp:782,800-808` to remain at the baseline `0.05f`
   sizing.
2. **Coupled `gSpreadTextureMultiplierStart` increase** (2 profiles): test
   `fSpreadMultiplierStart` in `{0.10f, 0.15f}` with the existing linear taper
   (`p = 1.0f`) and coupled `std::max(fSpreadMultiplierStart,
   fSpreadMultiplierEnd)` sizing at `RenderTargetTextures.cpp:782,800-808`
   (measuring how the 128 px floor in `TextureManager::DetailTextureSize`
   interacts with `1600x904` vs. 4K, and measuring the coupled
   Combine/History/Ambient resize and temporal pass cost).

Benchmark methodology (texel-phase-aligned across Pass-0 extents):

- For every measured configuration (baseline and each candidate), dump `Spread`
  (`index: 0, channel: 2, raw: true`) to read that configuration's actual Pass-0
  extent `(W0, H0)`.
- Never reuse fixed world-space coordinates across different Pass-0 extents: at
  2x resolution with identical framing, `(103.25, 57.75)` on `140x79` lands at
  `(206.5, 115.5)` — a texel center — which would falsely credit a phase shift
  as a symmetry improvement. Instead, place the OffCenter rosette at exact
  fractional Pass-0 phase `(0.25, 0.75)` in each measured grid:
  `gx = floor(W0 * 103.25 / 140.0) + 0.25`,
  `gy = floor(H0 * 57.75 / 79.0) + 0.75`, and place the Texel-Centered control
  at `gx = floor(W0 * 102.5 / 140.0) + 0.5`,
  `gy = floor(H0 * 58.5 / 79.0) + 0.5`. Convert `(gx, gy)` to cell-local meters
  using `presentation_continuity_probe` `lighting.currentArea = [minX, maxY,
  maxX, minY]` (`Engine/Source/Graphics/Render/Render.h:97,129,139-144`, where
  `x = left`, `y = top (maxY)`, `z = right`, `w = bottom (minY)`) with inverted
  Y (`px = minX + (gx / W0) * (maxX - minX)`,
  `py = maxY - (gy / H0) * (maxY - minY)`). Before dumping, verify against the
  capture's published `lighting.currentArea` that the placed `(px, py)` maps
  back within `<= 0.01` Pass-0 texel phase on both axes of `(0.25, 0.75)` (and
  `(0.5, 0.5)` for Texel-Centered), accounting for float32 `SpawnBlaster`
  coordinates and `<= 0.001` m adoption drift
  (`((px - minX) / (maxX - minX)) * W0`, `((maxY - py) / (maxY - minY)) * H0`).
- Hold the scene fixture identical across runs: once per session, launch each
  benchmarked profile with a fresh per-scenario app-data root per
  `.agents/skills/agent-harness/references/launch.md` `## Launch` so
  `ClientState.bin` never reloads a prior zoom target, configure windowed
  `1600x904` (`window_state {"minimized":false}`, `resize` `1600x904`),
  `pause` and confirm client `kPaused` (`describe_scene` `gameFlags`) before
  calling `pin_graphics`, apply one-time `wheel -6` and settle from initial
  framing, and set Tweaks `"Lighting Update Cadence"` = `1` (so no cadence skip
  clears `Spread`), preserving that setup across resets. Before each capture
  (OffCenter, Texel-Centered, uniform-color control), run `reset`, settle, and
  `pause`, spawn 16 stacked `SpawnBlaster` payloads (`iTypeIndex: 0`,
  `alignment: "fleet"`, 16-spoke rosette velocity `0.001` m/s at `[px, py]`),
  unpause until client adopts all 16 blasters then re-pause, wait `>= 2`
  rendered frames, and dump `Spread` (`index: 63, channel: 0..2, raw: true`) and
  `Combine` (`index: 0..2, raw: true`). Evaluate each dumped texture of extent
  `(Wt, Ht)` by bilinear sampling at cardinal positions `E`/`W`/`N`/`S` at
  `r = 30, 35, 40, 45, 50` m (`u = ((x - minX) / (maxX - minX)) * Wt - 0.5`,
  `v = ((maxY - y) / (maxY - minY)) * Ht - 0.5`), summing the four RGBA lobes
  at each position (`Combine` decoded to `[0, 1]`), verifying positive finite
  denominators (`N > 0`, `E + W > 0`), and computing `S/N` and
  `NS/EW = (N + S) / (E + W)`.
- Run a reproducible uniform-color control on the unmodified baseline and each
  candidate at the same `(0.25, 0.75)` fractional Pass-0 phase: reuse the exact
  16-blaster `SpawnBlaster` (`iTypeIndex: 0`) rosette fixture above with a
  temporary (`// TEMP START` / `// TEMP END`) uniform-chromaticity override in
  `Engine/Data/Shaders/Lighting/AreaLight.frag:87-89` that replaces
  `f4Texture.r`, `f4Texture.g`, and `f4Texture.b` with their scalar mean
  `(f4Texture.r + f4Texture.g + f4Texture.b) / 3.0f` across all three outputs
  (preserving total deposited RGB energy and footprint while removing radial
  hue variation). Measure a fresh baseline value for this control rather than
  relying on an unrecorded prior number.
- For 4K GPU timings, switch to fullscreen `3840x2160` first, run `reset`,
  settle, and `pause`, then place the Texel-Centered 16-blaster scene at the 4K
  Pass-0 `(0.5, 0.5)` center with `"Lighting Update Cadence"` = `1` and default
  `"Lighting Deposit Texture Multiplier"` (`0.2`), discard 1 warm-up cohort,
  and record 5 timed `query_profile` cohorts (10 samples/cohort, reading each
  stage's `currentUs` field after `presentation_continuity_probe`
  `publishedFrames` advances between samples, discarding all-zero cohorts) for
  `"    Lighting Deposit"`, `"    Lighting Spread"`, `"    Lighting Combine"`,
  and `"    Lighting Temporal"`
  (`CommandBufferRecordMain.cpp:87-172,188-232,235-241,246-267`,
  `Engine/Source/Profile/ProfileManager.h:253-256`).

## Critical files

- `Documents/Investigations/Engine/EarlyPassLightingSpreadResolution.md`
  (tracked benchmark and investigation report deliverable)
- `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp`
  (`CreateLightingTextures`, lines 505-524, 641-681, and 780-810 — temporary
  measurement edits only, reverted before completion)
- `Engine/Source/Graphics/Managers/TextureManager.cpp`
  (`DetailTextureSize` and `ExtraAreaDetailTextureSize`, lines 22-42 — read-only
  reference for sizing floor and `gExtraArea` behavior)
- `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp`
  (`RecordLightingDeposit`, lines 145-160, and `Lighting Combine` /
  `Lighting Temporal` timers, lines 235-267 — read-only reference)
- `Engine/Source/Ui/LightingWrappersBase.h`
  (`gSpreadTextureMultiplierStart`, `gSpreadTextureMultiplierEnd`, lines 28-29 —
  temporary measurement edits only if needed, reverted before completion)
- `Engine/Data/Shaders/Lighting/AreaLight.frag`
  (lines 87-89 — temporary uniform-color control override only, reverted before
  completion)

## In scope

- Authoring `Documents/Investigations/Engine/EarlyPassLightingSpreadResolution.md`
  with measured before/after symmetry, 4K GPU stage timings (including
  `"    Lighting Temporal"`), Pass-0 / Deposit / Spread / Combine / History /
  Ambient extents, VRAM payloads, and a clear go/no-go recommendation.
- Temporary local measurement edits (`// TEMP START` / `// TEMP END`) in
  `RenderTargetTextures.cpp`, `LightingWrappersBase.h` (for higher multiplier
  bounds), and `AreaLight.frag` (for the uniform-color control) to benchmark
  the decoupled and coupled early-pass spread resolution profiles while
  preserving the `2^k` deposit-to-Pass-0 mip ratio, reverting every temporary
  engine edit before review and landing.

## Out of scope

- Landing any production C++ or GLSL changes in this Plan (if the report
  recommends a candidate that meets the quantitative targets, file a separate
  implementation Plan for user approval).
- Changing `LightingSpread.frag` or early-pass output compression
  (`gSpreadOutputCompress` / `gSpreadOutputCompressEnd`).
- Changing `TextureManager::DetailTextureSize` behavior for non-lighting
  render targets (terrain elevation, shadows, object shadows, water).
- Changing `kiMaxSpreadPasses`, inactive pass allocation, lighting texture
  format, temporal history reprojection, or `LightCombine.comp` descriptor
  array layout.
- Editing gameplay assets such as `Blaster/[BC7]4.png`.
- Adding unit tests.

## Risk triggers and invariants

Change Workflow Tier: **Tier 1** (documentation-only landed deliverable in
`Documents/Investigations/Engine/EarlyPassLightingSpreadResolution.md`; all
temporary benchmark edits in `Engine/` are reverted before review and landing).
No determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire, threading,
or trust-boundary exposure.

Invariants (for every benchmarked configuration):
- Deposit texture dimensions remain an exact `2^k` multiple of Pass-0 spread
  dimensions (bounded by `maxImageDimension2D`) with `k + 1` mip levels
  (`RenderTargetTextures.cpp:516-519`); each intermediate blit
  (`CommandBufferRecordMain.cpp:145-160`) halves dimensions as a 2:1 box
  average, and only the final deposit mip (`mip k`) matches Pass 0 1:1.
- Combine, History, and Ambient (`mAmbientCombineTexture`) texture extents
  (`RenderTargetTextures.cpp:782,800-808`) are explicitly accounted for and
  reported for every candidate (held constant in the decoupled profiles,
  measured in the coupled profiles).
- No NaN, Inf, or negative values appear in Spread or Combine outputs.
- All temporary measurement edits are reverted before review and landing so
  `git diff` touches only the investigation report.

## Acceptance criteria

1. `Documents/Investigations/Engine/EarlyPassLightingSpreadResolution.md` exists
   and records baseline and candidate measurements on the texel-phase-aligned
   OffCenter (`(0.25, 0.75)` fractional Pass-0 phase), Texel-Centered
   (`(0.5, 0.5)` fractional Pass-0 phase), and uniform-color control scenes
   (`1600x904`, `wheel -6`, `"Lighting Update Cadence"` = `1`, `Spread[63]`
   channels 0-2 and `Combine[0..2]` over `r = 30..50` m), with actual Pass-0
   extents `(W, H)` and zero NaN/Inf/negative texels confirmed per run.
2. The report evaluates every candidate against one unambiguous governing rule
   per metric, aggregating each metric as the worst-case maximum across the
   five sampled radii `r = 30, 35, 40, 45, 50` m (`max_r`). Governing pass/fail
   thresholds apply to OffCenter `(0.25, 0.75)` `Spread[63]` (with
   Texel-Centered `(0.5, 0.5)` and `Combine` reported as diagnostic-only):
   - Total RGB non-regression: candidate `max_r |S/N - 1| <=
     baseline_max_r + 0.0005` and `max_r |NS/EW - 1| <=
     baseline_max_r + 0.0005` against the freshly measured baseline (prior
     reference values `0.00166414` and `0.00470392`).
   - Quantified single-channel hue target: both Green
     `max_r |S/N - 1| <= 0.5 * baseline_green_max_r` and Blue
     `max_r |S/N - 1| <= 0.5 * baseline_blue_max_r` (at least a 50% reduction
     from the freshly measured baseline; prior reference values `0.07238` and
     `0.02876`, which also brings Blue below `0.015`).
   - Uniform-color control symmetry: on the uniform-color `AreaLight.frag`
     control at `(0.25, 0.75)`, `max_r |S/N - 1| <= 0.0020` for each of Red,
     Green, and Blue (reported alongside the freshly measured baseline
     control).
3. The report records 4K (`3840x2160`) GPU stage medians and min-max ranges for
   `"    Lighting Deposit"`, `"    Lighting Spread"`, `"    Lighting Combine"`,
   and `"    Lighting Temporal"`, retains the 3-stage
   (`Deposit + Spread + Combine`) sum of stage cohort medians and delta against
   the `1,257.5 us` post-fix baseline (budget ceiling: the `1,403.0 us` net
   headroom across those three stages), separately reports the
   `"    Lighting Temporal"` delta and 4-stage sum of stage cohort medians and
   delta against the freshly measured baseline, and reports total Deposit +
   Spread (`mSpreadTextures` and `mSpreadOnlyTextures`) + Combine + History +
   Ambient (`mAmbientCombineTexture`) VRAM payload for both decoupled and
   coupled sizing.
4. The report concludes with an explicit go/no-go recommendation (either naming
   a qualifying candidate for a separate implementation Plan or recommending
   retaining the current resolution with evidence), and all temporary engine
   measurement edits are reverted before landing.

## Notes

- Originating finding: Review and resolve correctness Check 2 OffCenter phase
  (`HARNESS-F-001` / `CXX001`, reviewed revision
  `05622a228e27754ddb06699f3987cfd1d72bdd0b`), where total RGB directional
  symmetry passed at 0.17% (`0.00166414`) while Green (+7.24%) and Blue
  (-2.88%) split in opposite directions on the coarse `140x79` Pass-0 grid.
- Fixed user decision preserved: the phase-skew fix (per-lobe directional
  weighting plus deposit mip-chain alignment) was accepted at 0.17% total RGB
  directional symmetry, with this follow-up filed specifically to investigate
  raising early-pass spread resolution and its GPU/VRAM trade-offs.
