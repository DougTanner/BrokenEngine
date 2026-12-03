<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-03T00:40:54.620Z","dependsOn":["Documents/Plans/Engine/CollapseZeroRadiusLightingSpread.md"]} -->
# Downsample Pass-0 lighting deposit instead of point-sampling

## Context

In the dynamic lighting pipeline (`deposit -> spread -> combine -> temporal`),
the deposit texture is allocated at `gLightingDepositTextureMultiplier`
(`Engine/Source/Ui/LightingWrappersBase.h:18`) while Pass 0 of the spread chain
is allocated at `gSpreadTextureMultiplierStart`
(`Engine/Source/Ui/LightingWrappersBase.h:29`), both sized through
`TextureManager::ExtraAreaDetailTextureSize`
(`Engine/Source/Graphics/Managers/RenderTargetTextures.cpp:497, 617`;
`Engine/Source/Graphics/Managers/TextureManager.cpp:26, 31-42`). Whenever the
deposit multiplier exceeds Pass 0's multiplier (including at their defaults)
and the resulting extents stay distinct after `DetailTextureSize`'s minimum
width floor and `ExtraAreaDetailTextureSize`'s integer and even-width rounding,
the deposit texture is finer than Pass 0 (`~2.41x` per axis, `338x191` deposit
to `140x79` Pass 0, at the `1600x904` capture viewport). When `gSpreadDistance`
(`Engine/Source/Ui/LightingWrappersBase.h:42`) is at its default,
`fSpreadDistance` in `Engine/Data/Shaders/Lighting/LightingSpread.frag:142`
evaluates to zero on Pass 0 (`fPassIndex == 0`). In the current shader
(`LightingSpread.frag:172-199`), every tap in the ring and direction loops
repeats the same bilinear lookup at `f2Coord = f2InTexcoord`; prerequisite
`CollapseZeroRadiusLightingSpread.md` collapses those repeated lookups into a
single zero-radius branch with one bilinear lookup per color per coarse Pass-0
spread texel, still point-sampling `f2InTexcoord` without downsampling the
deposit footprint.

When an unaligned ~1-texel multicolored emitter (such as `SpawnBlaster`
`iTypeIndex=0`, which uses `[BC7]4.png`, white core with blue outer fringe,
registered at
`Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/Omnis.cpp:52-63`)
lands at an asymmetric sub-texel phase (`(105.0004, 59.1600)` on a `140x79`
spread target with square texels, `|dy/dx - 1| = 0.001266`), that point-sampled
bilinear lookup aliases the emitter's core and blue outer fringe unevenly
across adjacent coarse texels. Measured on `140x79` square texels at `r = 50m`,
the asymmetric live capture yields `S=115.46 > avgEW=111.83 > N=111.04` on
`Spread[63][2]` (`S/N = 1.0398`, `nsToEwRatio = 1.012753`), while `Combine[2]`
measures `nsToEwRatio = 1.05481`; `Combine[2]` reflects both multi-pass
curve-weighted summation
(`Engine/Data/Shaders/Lighting/LightCombine.comp:29-48`) and Uchimura
tone-mapping (`Engine/Data/Shaders/Lighting/LightCombine.comp:68`), so that
capture does not isolate the Uchimura toe's individual contribution. A
3-channel CPU simulation on `140x79` reproduced the phase dependence: a
texel-centered emitter at `(70.5, 39.5)` yields `S/N = 1.0000` and
`NS/EW = 1.0040` at `r = 50m`, a uniform-color emitter yields `NS/EW = 0.9948`,
and an X-boundary/Y-center phase `(105.00, 59.50)` yields `NS/EW = 1.5568`.
Separate from that measured point-sampling alias, `CompressHuePreserving`
(`LightingSpread.frag:36-44`, called on Pass-0 deposit samples at lines 196-199
and per pass with `fOutputCompress` at line 221) applies one scalar gain to all
three color channels and all four EWNS lobes at a sample based on their summed
energy. Both `gLightingDepositCompress` (`LightingWrappersBase.h:19`) and
Pass-0's `gSpreadOutputCompress` (`LightingWrappersBase.h:61`) leave both
Pass-0 compression calls identity at their defaults; only when either strength
is nonzero does a coarse texel landing in the dimmer blue outer fringe receive
less Pass-0 compression than one landing on the brighter white core.
Separately, on Pass 1+, `fOutputCompress` interpolates toward
`gSpreadOutputCompressEnd` (`LightingWrappersBase.h:62`), so later-pass
compression can compound energy asymmetry already introduced at Pass 0.

## Design

Replace Pass 0's single-point deposit sample on the zero-radius branch with a
bounded area downsample over the Pass-0 spread texel's footprint in the finer
deposit texture when `fPassIndex < 0.5f` and the deposit target is finer than
the Pass-0 target.

Mechanics (kept inside `LightingSpread.frag` to avoid a `GlobalLayout` or
descriptor-layout change):

- **Branch scope (zero-radius Pass 0 only)**: Apply the area downsample only
  when `fPassIndex < 0.5f` and effective `fSpreadDistance <= 0.0f` (the single
  zero-radius Pass-0 branch established by prerequisite
  `CollapseZeroRadiusLightingSpread.md`). When `fSpreadDistance > 0.0f` on Pass
  0, keep the existing multi-ring/multi-direction loop with single bilinear
  `texture()` taps per ring tap so ring sampling cost is not multiplied by a
  per-tap box filter. Keep later passes (`fPassIndex >= 0.5f`) and non-Pass-0
  zero-radius passes unchanged.
- **Footprint derivation and live-ratio coverage**: Compute the Pass-0 output
  texel footprint in deposit-texel units from
  `f2DepositSize = vec2(textureSize(redSampler, 0))` and
  `f2Footprint = abs(vec2(dFdx(f2InTexcoord.x), dFdy(f2InTexcoord.y)))`
  multiplied by `f2DepositSize` (exact on the fullscreen lighting quad; `abs`
  accounts for UV Y-orientation).
  - If `f2Footprint.x <= 1.0f && f2Footprint.y <= 1.0f` (deposit not finer than
    Pass 0), keep the single bilinear `texture()` sample.
  - If either axis has `f2Footprint > 1.0f` and both axes are `<= 8.0f` deposit
    texels (covering both the live `1600x904` `~2.41x` ratio and the default
    `gLightingDepositTextureMultiplier` / `gSpreadTextureMultiplierStart` ratio
    from `LightingWrappersBase.h:18, 29` without skipping texels at any
    sub-texel phase),
    integrate the exact Pass-0 texel box
    `[f2Min, f2Max] = f2InTexcoord * f2DepositSize +/- 0.5f * f2Footprint` over
    every overlapping deposit texel
    `[ivec2(floor(f2Min)), ivec2(floor(f2Max))]` using `texelFetch` with
    integer coordinates clamped to `[ivec2(0), i2DepositSize - 1]` (matching
    the existing `LinearClamp` address mode). Weight each fetched deposit texel
    by its exact 2D overlap area `wx * wy`, where
    `wx = max(0.0f, min(float(ix + 1), f2Max.x) - max(float(ix), f2Min.x))`
    and `wy` is the matching Y overlap, and divide the accumulated
    `(f4Red, f4Green, f4Blue)` by `f2Footprint.x * f2Footprint.y`.
  - If either axis exceeds `8.0f` deposit texels (extreme runtime slider
    ratios), fall back to a symmetric capped 8x8 bilinear `texture()` box grid
    uniformly spaced across `[-0.5f, +0.5f]` Pass-0 texels with equal weights
    to bound worst-case fragment cost.
- **Compression order**: Apply `CompressHuePreserving`
  (`LightingSpread.frag:36-44`) once **after** integrating the deposit
  footprint into `(f4Red, f4Green, f4Blue)`, using
  `globalLayout.fLightingDepositCompress`, before decay, `fOutputCompress`, and
  `pfCombineCurvePoints` snapshot outputs. Compressing post-integration keeps
  one compression call per Pass-0 fragment, remains an exact identity when
  `gLightingDepositCompress` is `0.0f`, and applies one consistent scalar gain
  to the resolved Pass-0 texel when deposit compression is nonzero.

## Critical files

- `Engine/Data/Shaders/Lighting/LightingSpread.frag` — Pass-0 deposit sampling
  (`main`, lines 133-236) and `CompressHuePreserving` (lines 36-44).
- `Engine/Source/Ui/LightingWrappersBase.h` — read-only reference for
  `gLightingDepositTextureMultiplier` (line 18),
  `gSpreadTextureMultiplierStart` (line 29), and `gSpreadDistance` (line 42).
- `Engine/Data/Shaders/Lighting/AGENTS.md` — update if Pass-0 downsampling
  adds a pipeline contract.

## In scope

- Pass-0 deposit sampling in `Engine/Data/Shaders/Lighting/LightingSpread.frag`
  (`main`, `fPassIndex < 0.5f` path) to area-downsample the finer deposit
  texture into the Pass-0 spread target.
- Updating `Engine/Data/Shaders/Lighting/AGENTS.md` if the Pass-0 sampling
  contract changes.

## Out of scope

- Changing `GlobalLayout`, `ShaderLayoutsBase.h`, Vulkan descriptor sets,
  command-buffer recording, or render-target allocation and sizing.
- Changing `LightCombine.comp`, `LightingTemporal.comp`,
  `LightingHistoryCopy.comp`, deposit shaders, or `gSpreadDistance` /
  multiplier defaults in `LightingWrappersBase.h`.
- Changing Pass 1+ spread math or `DirectionalSpreadWeight` normalization.
- Changing game-side emitter definitions (`Omnis.cpp` `[BC7]4.png`).

## Risk triggers and invariants

- **Change Workflow tier**: Tier 2 (scoped client-only lighting shader
  behavior inside one subsystem; no determinism/CRC, wire/protocol,
  serialization or CPU/GPU data-layout, save/replay, threading, or
  trust-boundary exposure). Escalate to Tier 3 if implementation requires a
  new `GlobalLayout` field or descriptor binding.
- **Invariants**:
  - Client-only rendering path; stays outside Frame/PostRender CRC and
    simulation determinism.
  - Preserve EWNS `cos^2` lobe encoding, non-negative outputs,
    `CompressHuePreserving` hue/lobe invariance, height-fade decay, and the six
    color/snapshot outputs of `LightingSpread.frag`.
  - Preserve the existing `LinearClamp` (`VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE`
    from `Engine/Source/Graphics/Managers/TextureManager.cpp:334-336, 428` via
    unflagged `kCombinedSamplers` in
    `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp:37-39`)
    boundary behavior on `LightingSpread.frag`'s internal deposit/spread inputs
    by clamping `texelFetch` coordinates to `[0, textureSize - 1]`, without
    altering pipeline sampler flags or downstream consumer border-sampler
    contracts.
  - Do not introduce `inverse()` on `mat3`/`mat4` or break scalar-layout
    contracts.

## Acceptance criteria

1. **Sub-texel phase symmetry**: Run five `/agent-harness` captures from
   identical initial camera framing against a `1600x904` windowed
   `BrokenEngineSandbox` client (`338x191` deposit, `140x79` Pass 0) launched
   with default graphics settings (isolated `--app-data-directory` with no
   saved `GraphicsSettings.bin` so `gSpreadPassCount` and lighting texture
   multipliers stay at defaults): two pre-change captures (asymmetric and
   X-boundary/Y-center) on the unedited tree after
   `CollapseZeroRadiusLightingSpread.md`, and three post-change captures
   (texel-centered, asymmetric, and X-boundary/Y-center) after the shader edit.

   One-time fresh-client setup (execute once per fresh client before the
   per-capture `reset` loop; never repeat relative `wheel` input on the same
   client because camera zoom survives server `reset` per
   `ClientSessionBase.cpp:81-99` and `CameraBase.cpp:577-592`):
   1. Restore window (`window_state` `minimized=false`), wait for auto-connect
      (`status` `clientCount >= 1` and `describe_scene`
      `cellStates[0].confirmedTick >= 0`), and `resize` to `1600x904`.
   2. Server `pause` (`paused=true`) and wait for client `kPaused`, then client
      `pin_graphics`; send a single client `wheel` `notches=-6` and wait until
      `presentation_continuity_probe` `lighting.currentArea` stabilizes; dump
      `Spread[0][2]` (`raw=true`) to confirm `140x79`.

   Per-capture loop (run for the two pre-change phases on the pre-change client
   and the three post-change phases on the post-change client):
   1. Server `reset` and wait for settle; server `pause` (`paused=true`) and
      wait for client `kPaused`; record `presentation_continuity_probe`
      `lighting.currentArea` and confirm it matches the settled framing.
   2. Inject 16 `SpawnBlaster` entries (`iTypeIndex=0`, `[BC7]4.png`,
      `alignment='fleet'`, 16 velocities `0.1 * (cos(k*pi/8), sin(k*pi/8))` for
      `k = 0..15`) at the capture's phase position converted into the chosen
      active cell's local coordinates via axial offset from `basisCoord`:
      - *Asymmetric phase* (pre-change and post-change; pre-prerequisite
        reference at `r = 50m`: `Spread[63][2]` `S/N = 1.0398`,
        `NS/EW = 1.012753`; `Combine[2]` `NS/EW = 1.05481`): local
        `(269.36, -220.01)` in `activeCoords[0]` (texel `(105.0004, 59.1600)`
        on `140x79`).
      - *Texel-centered phase* (post-change): nearest `140x79` Pass-0 texel
        center `(k + 0.5, m + 0.5)` to `(269.36, -220.01)` in `basisCoord`.
      - *X-boundary/Y-center phase* (pre-change and post-change; CPU-simulation
        reference `NS/EW = 1.5568` at `r = 50m`): `(k, m + 0.5)` on the same
        `140x79` grid.
   3. Advance 4 ticks via `pause_at_tick`, wait for client `kPaused` with
      `counts.blasters >= 16` plus lighting settle, then `dump_render_target`
      (`raw=true`) on `Spread[63][2]` and `Combine[2]`. Because skipped
      lighting-refresh frames clear `Spread` by load op
      (`Engine/Source/Graphics/Render/AGENTS.md` `## Ordering and Publication`),
      retry blank `Spread[63][2]` dumps until a populated refresh frame is
      captured.
   4. Confirm `lighting.currentArea` and the emitter's Pass-0 texel phase match
      between the pre-change and post-change captures before scoring each pair.
      Bilinearly sample summed EWNS channels at cardinal offsets
      `(+r, 0), (-r, 0), (0, +r), (0, -r)` from the emitter's `basisCoord`
      center for `r in {30, 35, 40, 45, 50}` m, requiring `N > 0` and
      `E + W > 0` at every radius before scoring unrounded double-precision
      `S/N = S / N` and `NS/EW = (N + S) / (E + W)`.

   Pass thresholds (all five radii `30..50` m, zero NaN/Inf/negative values;
   strict-improvement checks compare unrounded post-change values against the
   matched unedited-tree live pre-change baselines captured after
   `CollapseZeroRadiusLightingSpread.md`):
   - Texel-centered: `|S/N - 1.0| <= 0.01` and `|NS/EW - 1.0| <= 0.02` on
     `Spread[63][2]`; `|S/N - 1.0| <= 0.02` and `|NS/EW - 1.0| <= 0.03` on
     `Combine[2]`.
   - Asymmetric: on `Spread[63][2]`, `|S/N - 1.0| <= 0.015` and
     `|NS/EW - 1.0| <= 0.02` across `30..50` m, and at `r = 50m` unrounded
     `|S/N - 1.0|` and `|NS/EW - 1.0|` strictly smaller than the matched live
     pre-change baseline; on `Combine[2]`, `|NS/EW - 1.0| <= 0.03` across
     `30..50` m, and at `r = 50m` unrounded `|NS/EW - 1.0|` strictly smaller
     than the matched live pre-change baseline.
   - X-boundary/Y-center: `|S/N - 1.0| <= 0.015` and `|NS/EW - 1.0| <= 0.03` on
     `Spread[63][2]` and `|NS/EW - 1.0| <= 0.04` on `Combine[2]` across
     `30..50` m, with unrounded `|NS/EW - 1.0|` strictly smaller than the
     matched live pre-change baseline on both `Spread[63][2]` and `Combine[2]`
     at every radius `r in {30, 35, 40, 45, 50}` m.
2. **Non-regression on preserved paths and visual parity**: Follow
   `.agents/references/visual-verification.md` to confirm that lit scenes with
   point lights, area lights, and hex shields preserve expected brightness,
   hue, and falloff without blocky or blurred artifacts. Separately verify by
   diff inspection (or against identical shader inputs) that the nonzero-radius
   Pass-0 path (`fPassIndex < 0.5f && fSpreadDistance > 0.0f`), Pass 1+ spread,
   and non-Pass-0 zero-radius passes are unchanged.
3. **Build and shader compilation**: `/compile` builds the BrokenEngineSandbox
   client and ModelViewer (including DataPacker shader compilation) cleanly
   with zero errors.
4. **Vulkan validation**: Run a Debug BrokenEngineSandbox client (Vulkan
   validation layers enabled) via `/agent-harness` through a lit scene reaching
   Pass 0 and Pass 1+ of the lighting spread chain and confirm zero Vulkan
   validation errors in the client log.
