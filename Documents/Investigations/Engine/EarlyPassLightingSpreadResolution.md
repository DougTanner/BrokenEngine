# Early-Pass Lighting Spread Resolution Investigation

## Summary and Recommendation

**Recommendation: NO-GO — retain the current `fSpreadMultiplierStart = 0.05f`
baseline (`140x79` Pass 0 at `1600x904`, `196x110` Pass 0 at `3840x2160`).**

Across all eight benchmarked candidate profiles (six decoupled nonlinear-taper
profiles and two coupled linear-taper profiles), **zero candidates pass all
five governing symmetry and uniform-color control thresholds simultaneously**:

- Every higher-resolution candidate cuts the single-channel Green (`7.20%`)
  OffCenter hue split by 74%–94% and Blue (`2.89%`) by 64%–93%, easily clearing
  the 50% reduction target (`<= 3.60%` Green, `<= 1.44%` Blue).
- However, raising `fSpreadMultiplierStart` above the 128 px floor in
  `TextureManager::DetailTextureSize` causes the 64-pass spread chain to step
  down through multiple non-integer intermediate resolutions instead of staying
  1:1 texel-aligned (`140x79` across all 64 passes on the `1600x904` baseline).
  Those non-integer inter-pass downsampling steps introduce directional phase
  drift that degrades the uniform-color `AreaLight.frag` control from
  `0.000763` (baseline) up to `0.000910–0.008030` and degrades Texel-Centered
  `(0.5, 0.5)` Total RGB `|S/N - 1|` by 10x–80x (`0.000106` ->
  `0.001143–0.008465`).
- The two closest near-misses — `d015p2` (`0.15`, `p = 2.0`, decoupled) and
  `d020p4` (`0.20`, `p = 4.0`, decoupled) — pass all four chromatic OffCenter
  criteria and stay within the 4K GPU headroom ceiling, yet still fail the
  uniform-color control (`0.002028` and `0.002117` vs. `<= 0.002000`) while
  nearly tripling 4K lighting-pipeline VRAM (`+94.675 MiB` and `+105.748 MiB`
  over the `48.737 MiB` baseline).

No production C++ or GLSL change is recommended from this sweep. Any future
attempt to reduce single-channel hue splitting should avoid non-integer
inter-pass resolution steps (for example, power-of-two pass-resolution steps or
investigating downstream `CompressHuePreserving` interaction) rather than
raising `gSpreadTextureMultiplierStart` with a continuous per-pass taper.

## Methodology and Profiles

All measurements were taken on `TestGame` `Debug|x64`
(`kbDebugInput = true`, `kbProfiling = true`, `Engine/Source/EngineSwitches.h`)
at baseline commit `d53bac223f38cacd98ce6699feb47d03b6ee1ede`. Temporary
`// TEMP START` / `// TEMP END` edits were applied locally to
`Engine/Source/Graphics/Managers/RenderTargetTextures.cpp` (profile sweep) and
`Engine/Data/Shaders/Lighting/AreaLight.frag` (uniform-color control, built in
`Local` data mode so DataPacker re-exported the shader) and completely reverted
before review.

### Benchmarked Profiles

| Profile | `start` | Taper `p` | Combine / History / Ambient sizing |
| --- | --- | --- | --- |
| `baseline` | `0.05` | `1.0` (linear) | Coupled (`std::max(start, end)` = `0.05`) |
| `d010p2` | `0.10` | `2.0` | Decoupled (`0.05`) |
| `d010p4` | `0.10` | `4.0` | Decoupled (`0.05`) |
| `d015p2` | `0.15` | `2.0` | Decoupled (`0.05`) |
| `d015p4` | `0.15` | `4.0` | Decoupled (`0.05`) |
| `d020p2` | `0.20` | `2.0` | Decoupled (`0.05`) |
| `d020p4` | `0.20` | `4.0` | Decoupled (`0.05`) |
| `c010p1` | `0.10` | `1.0` (linear) | Coupled (`0.10`) |
| `c015p1` | `0.15` | `1.0` (linear) | Coupled (`0.15`) |

In all profiles, `fSpreadMultiplierEnd = 0.01f`, `iPassCount = 64`,
`gExtraArea = 1.1f`, and `gLightingDepositTextureMultiplier = 0.2f`. Deposit
extents remain an exact `2^k` multiple of Pass 0 with `k + 1` mip levels
(`RenderTargetTextures.cpp:516-519`).

### Scene Fixture and Phase Verification

Each profile launched with a fresh per-scenario app-data directory (confirmed
absent before launch), windowed `1600x904` (`window_state`, `resize`), server
`pause` + client `pin_graphics`, `wheel -6` settled, and Tweaks
`"Lighting Update Cadence"` set to `1`. For every capture (`OffCenter`,
`TexelCentered`, and `UniformControl`), the server ran `reset`, settled, and
paused; 16 stacked `SpawnBlaster` payloads (`iTypeIndex: 0`,
`alignment: "fleet"`, 16-spoke `0.001` m/s rosette) were placed at exact
Pass-0 fractional phase `(0.25, 0.75)` (OffCenter and UniformControl) or
`(0.5, 0.5)` (TexelCentered) using each profile's actual dumped Pass-0 extent
`(W0, H0)` and `presentation_continuity_probe` `lighting.currentArea`.

- **Phase accuracy**: every capture mapped back within `<= 0.000010` Pass-0
  texels on both axes (requirement: `<= 0.01`).
- **Texel validity**: every dumped `Spread[63]` (`R16G16B16A16_SFLOAT`) and
  `Combine[0..2]` (`R8G8B8A8_UNORM`) texture across all 27 captures had **0
  NaN, 0 Inf, and 0 negative texels**, with strictly positive finite
  denominators (`N > 0`, `E + W > 0`) at all five sampled radii
  `r = 30, 35, 40, 45, 50` m.

## Governing Symmetry and Control Evaluation

Governing thresholds apply to `max_r` (`r = 30..50` m) on OffCenter
`(0.25, 0.75)` `Spread[63]` against the freshly measured baseline (prior
reference values in parentheses):

- **Total RGB `|S/N - 1|`**: `<= baseline + 0.0005` = `<= 0.002258` (fresh
  baseline `0.001758`; prior reference `0.00166414`).
- **Total RGB `|NS/EW - 1|`**: `<= baseline + 0.0005` = `<= 0.006121` (fresh
  baseline `0.005621`; prior reference `0.00470392`).
- **Green `|S/N - 1|`**: `<= 0.5 * baseline` = `<= 0.036001` (fresh baseline
  `0.072003`, worst `S/N = 1.07200`; prior reference `0.07238`).
- **Blue `|S/N - 1|`**: `<= 0.5 * baseline` = `<= 0.014434` (fresh baseline
  `0.028869`, worst `S/N = 0.97113`; prior reference `0.02876`).
- **Uniform-color control `|S/N - 1|`** (each of R, G, B on `AreaLight.frag`
  scalar-mean RGB override at `(0.25, 0.75)`): `<= 0.002000` (fresh baseline
  control `0.000763` across R, G, and B).

| Profile | Pass-0 (`1600x904`) | RGB `|S/N-1|` (`<=0.002258`) | RGB `|NS/EW-1|` (`<=0.006121`) | Green `|S/N-1|` (`<=0.036001`) | Blue `|S/N-1|` (`<=0.014434`) | Uniform R=G=B `|S/N-1|` (`<=0.002000`) | Verdict |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `baseline` | `140x79` | `0.001758` | `0.005621` | `0.072003` | `0.028869` | `0.000763` | Baseline |
| `d010p2` | `168x95` | `0.003248` FAIL | `0.008009` FAIL | `0.013378` PASS | `0.002763` PASS | `0.003227` FAIL | **FAIL** |
| `d010p4` | `168x95` | `0.002060` PASS | `0.008059` FAIL | `0.004214` PASS | `0.004869` PASS | `0.001876` PASS | **FAIL** |
| `d015p2` | `252x142` | `0.001849` PASS | `0.001978` PASS | `0.015551` PASS | `0.004575` PASS | `0.002028` FAIL | **FAIL** |
| `d015p4` | `252x142` | `0.003826` FAIL | `0.002767` PASS | `0.017565` PASS | `0.002453` PASS | `0.003439` FAIL | **FAIL** |
| `d020p2` | `338x191` | `0.002217` PASS | `0.006269` FAIL | `0.017858` PASS | `0.009420` PASS | `0.000910` PASS | **FAIL** |
| `d020p4` | `338x191` | `0.001078` PASS | `0.004504` PASS | `0.018867` PASS | `0.007007` PASS | `0.002117` FAIL | **FAIL** |
| `c010p1` | `168x95` | `0.007830` FAIL | `0.002772` PASS | `0.005722` PASS | `0.010416` PASS | `0.008030` FAIL | **FAIL** |
| `c015p1` | `252x142` | `0.005210` FAIL | `0.012555` FAIL | `0.018449` PASS | `0.001892` PASS | `0.005873` FAIL | **FAIL** |

On the uniform-color control, Red, Green, and Blue matched to 6 decimal places
within every profile (confirming the scalar-mean `AreaLight.frag` override
removed all radial hue variation while preserving total deposited energy). The
baseline's `0.000763` uniform-color result confirms that its `+7.20%` Green /
`-2.89%` Blue split is caused by radial chromaticity variation in
`Blaster/[BC7]4.png`, whereas the candidates' elevated uniform-color error
(`0.000910–0.008030`) is geometric phase drift from non-integer inter-pass
downsampling steps across the 64-pass taper.

## Diagnostic-Only Symmetry Results

### Texel-Centered `(0.5, 0.5)` `Spread[63]` (Diagnostic)

| Profile | RGB `|S/N-1|` | RGB `|NS/EW-1|` | Red `|S/N-1|` | Green `|S/N-1|` | Blue `|S/N-1|` |
| --- | --- | --- | --- | --- | --- |
| `baseline` | `0.000106` | `0.003408` | `0.000358` | `0.000444` | `0.000001` |
| `d010p2` | `0.001143` | `0.007787` | `0.001947` | `0.001371` | `0.001002` |
| `d010p4` | `0.002441` | `0.007068` | `0.002984` | `0.002782` | `0.002234` |
| `d015p2` | `0.001458` | `0.002362` | `0.002665` | `0.003501` | `0.001674` |
| `d015p4` | `0.001753` | `0.002691` | `0.001930` | `0.002048` | `0.002799` |
| `d020p2` | `0.001585` | `0.006500` | `0.001776` | `0.001710` | `0.001695` |
| `d020p4` | `0.002512` | `0.003674` | `0.002830` | `0.002753` | `0.002505` |
| `c010p1` | `0.008465` | `0.002885` | `0.008763` | `0.008306` | `0.008669` |
| `c015p1` | `0.003513` | `0.012154` | `0.002859` | `0.002836` | `0.004506` |

Even at exact Texel-Centered `(0.5, 0.5)` placement, every tapered candidate
introduces 10x–80x more `|S/N - 1|` asymmetry than baseline (`0.000106`),
corroborating that non-integer inter-pass resolution transitions are the source
of the uniform-color regression.

### OffCenter `(0.25, 0.75)` `Combine[0..2]` (Diagnostic)

`Combine` is now `VK_FORMAT_R16G16B16A16_SFLOAT`, but these captures used
`VK_FORMAT_R8G8B8A8_UNORM` (8-bit quantized after tone mapping), so their
outer-radius `r = 50` m values on the weak Red channel quantized to a few LSBs
(`1/255`). Values are reported for diagnostic reference only:

| Profile | Combine Extent | RGB `|S/N-1|` | RGB `|NS/EW-1|` | Red `|S/N-1|` | Green `|S/N-1|` | Blue `|S/N-1|` |
| --- | --- | --- | --- | --- | --- | --- |
| `baseline` | `140x79` | `0.118512` | `0.027879` | `0.268024` | `0.575054` | `0.102360` |
| `d010p2` | `140x79` | `0.017876` | `0.050720` | `0.124909` | `0.003964` | `0.003279` |
| `d010p4` | `140x79` | `0.056203` | `0.044046` | `0.226249` | `0.003964` | `0.037625` |
| `d015p2` | `140x79` | `0.016933` | `0.030176` | `0.057643` | `0.120824` | `0.020282` |
| `d015p4` | `140x79` | `0.024061` | `0.017836` | `0.105517` | `0.120824` | `0.014445` |
| `d020p2` | `140x79` | `0.038003` | `0.023761` | `0.096236` | `0.221011` | `0.038378` |
| `d020p4` | `140x79` | `0.027731` | `0.022005` | `0.072034` | `0.099418` | `0.022536` |
| `c010p1` | `168x95` | `0.068170` | `0.018456` | `0.149942` | `0.242822` | `0.059991` |
| `c015p1` | `252x142` | `0.021759` | `0.054158` | `0.051854` | `0.335071` | `0.025026` |

## 4K (`3840x2160`) GPU Stage Timings

Measured in fullscreen `3840x2160` on the Texel-Centered 16-blaster scene with
`"Lighting Update Cadence"` = `1` and default
`"Lighting Deposit Texture Multiplier"` (`0.2`). Each entry reports the median
and min–max range across 5 timed `query_profile` cohorts (10 samples/cohort
after `publishedFrames` advances; 1 warm-up cohort discarded; 0 all-zero
cohorts encountered). All values are in microseconds (`us`).

| Profile | Deposit (med, range) | Spread (med, range) | Combine (med, range) | Temporal (med, range) | 3-Stage Sum | d3 vs. `1257.5` (`<=1403.0`) | d3 vs. Fresh Base | dTemp vs. Fresh Base | 4-Stage Sum (d4 vs. Base) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `baseline` | `17.0` (`16.0–17.0`) | `1460.5` (`1425.5–1504.0`) | `32.5` (`32.0–33.0`) | `14.0` (`14.0–14.0`) | `1510.0` | `+252.5` | `0.0` | `0.0` | `1524.0` (`0.0`) |
| `d010p2` | `11.0` (`10.0–11.5`) | `1309.5` (`1192.0–1468.5`) | `23.5` (`22.5–27.0`) | `8.5` (`8.0–10.5`) | `1344.0` | `+86.5` | `-166.0` | `-5.5` | `1352.5` (`-171.5`) |
| `d010p4` | `11.5` (`11.0–15.0`) | `1240.5` (`1149.5–1689.5`) | `26.5` (`24.5–34.0`) | `10.5` (`9.5–14.0`) | `1278.5` | `+21.0` | `-231.5` | `-3.5` | `1289.0` (`-235.0`) |
| `d015p2` | `5.0` (`5.0–5.5`) | `1579.5` (`1537.5–1783.0`) | `29.0` (`28.5–30.5`) | `8.5` (`8.0–9.5`) | `1613.5` | `+356.0` | `+103.5` | `-5.5` | `1622.0` (`+98.0`) |
| `d015p4` | `5.5` (`5.0–5.5`) | `1321.5` (`1224.0–1607.0`) | `26.0` (`25.0–29.5`) | `8.5` (`8.0–11.0`) | `1353.0` | `+95.5` | `-157.0` | `-5.5` | `1361.5` (`-162.5`) |
| `d020p2` | `5.0` (`5.0–5.0`) | `2261.5` (`2214.0–2321.0`) | `40.0` (`40.0–40.5`) | `8.0` (`8.0–9.0`) | `2306.5` | `+1049.0` | `+796.5` | `-6.0` | `2314.5` (`+790.5`) |
| `d020p4` | `5.5` (`5.0–6.0`) | `1812.0` (`1591.0–2264.5`) | `31.5` (`30.5–34.5`) | `8.5` (`8.0–10.5`) | `1849.0` | `+591.5` | `+339.0` | `-5.5` | `1857.5` (`+333.5`) |
| `c010p1` | `11.0` (`10.0–12.5`) | `1662.5` (`1458.5–1956.0`) | `44.0` (`40.0–55.5`) | `12.0` (`11.0–14.5`) | `1717.5` | `+460.0` | `+207.5` | `-2.0` | `1729.5` (`+205.5`) |
| `c015p1` | `5.0` (`5.0–5.0`) | `2066.5` (`1968.0–2097.5`) | `68.0` (`67.5–73.0`) | `13.5` (`13.5–14.5`) | `2139.5` | `+882.0` | `+629.5` | `-0.5` | `2153.0` (`+629.0`) |

Notes on 4K GPU timings:

- Every candidate stays within the `1,403.0 us` 3-stage headroom ceiling
  (`2,660.5 us` total against the `1,257.5 us` prior post-fix baseline).
- Raising Pass 0 from `196x110` to `394x222` (`0.10`) reduces Deposit mip
  levels from 3 (`784x440`) to 2 (`788x444`), cutting `"    Lighting Deposit"`
  from `17.0 us` to `11.0–11.5 us`; raising Pass 0 to `590x332` (`0.15`) or
  `788x443` (`0.20`) reduces Deposit to 1 mip (`k = 0`, no mip blits), cutting
  Deposit to `5.0–5.5 us`.
- Coupling Combine/History/Ambient (`c010p1`, `c015p1`) raises
  `"    Lighting Combine"` from `23.5–40.0 us` to `44.0–68.0 us` and keeps
  `"    Lighting Temporal"` higher (`12.0–13.5 us` vs. `8.0–10.5 us` for
  decoupled profiles).
- Runs execute under default FIFO present mode, where GPU clock boosting can
  shift baseline vs. candidate medians by ~100–200 us; `d010p2`, `d010p4`, and
  `d015p4` also benefit from the steeper `p = 2` / `p = 4` taper reaching the
  128 px floor earlier in the 64-pass chain.

## Texture Extents and VRAM Payloads

Computed from `TextureManager::DetailTextureSize`,
`TextureManager::ExtraAreaDetailTextureSize`, and
`RenderTargetTextures::CreateLightingTextures` (`gExtraArea = 1.1f`,
`FullDetail()` base width `1536` at `1600x904` and `3584` at `3840x2160`) and
verified against runtime dumped Pass-0, Deposit, and Combine extents:

- `mpLightingTextures[0..2]` (Deposit, `k + 1` mips), `mSpreadTextures` (64 x
  3), and `mSpreadOnlyTextures` (64 x 3): `shaders::kVkFormatLighting`
  (`VK_FORMAT_R16G16B16A16_SFLOAT`, 8 B/texel).
- `mpCombineTextures[0..2]` (3), `mpLightingHistoryTextures[0..2]` (3), and
  `mAmbientCombineTexture` (1): `shaders::kVkFormatCombine`
  (now `VK_FORMAT_R16G16B16A16_SFLOAT`, 8 B/texel; the tables below record the
  `VK_FORMAT_R8G8B8A8_UNORM`, 4 B/texel, it had when measured).

### Windowed `1600x904` Extents and VRAM

| Profile | Pass 0 | Deposit (`k+1` mips) | Combine / Hist / Amb | Deposit MiB | Spread + SpreadOnly MiB | Comb + Hist + Amb MiB | Total MiB | Delta MiB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `baseline` | `140x79` | `280x158` (2) | `140x79` | `1.266` | `32.402` (`16.201` + `16.201`) | `0.296` | `33.963` | `0.000` |
| `d010p2` | `168x95` | `336x190` (2) | `140x79` | `1.826` | `33.168` (`16.584` + `16.584`) | `0.296` | `35.290` | `+1.326` |
| `d010p4` | `168x95` | `336x190` (2) | `140x79` | `1.826` | `32.871` (`16.435` + `16.435`) | `0.296` | `34.992` | `+1.029` |
| `d015p2` | `252x142` | `252x142` (1) | `140x79` | `0.819` | `41.415` (`20.707` + `20.707`) | `0.296` | `42.530` | `+8.566` |
| `d015p4` | `252x142` | `252x142` (1) | `140x79` | `0.819` | `37.419` (`18.709` + `18.709`) | `0.296` | `38.533` | `+4.570` |
| `d020p2` | `338x191` | `338x191` (1) | `140x79` | `1.478` | `56.421` (`28.210` + `28.210`) | `0.296` | `58.194` | `+24.230` |
| `d020p4` | `338x191` | `338x191` (1) | `140x79` | `1.478` | `45.755` (`22.877` + `22.877`) | `0.296` | `47.528` | `+13.565` |
| `c010p1` | `168x95` | `336x190` (2) | `168x95` | `1.826` | `33.822` (`16.911` + `16.911`) | `0.427` | `36.074` | `+2.111` |
| `c015p1` | `252x142` | `252x142` (1) | `252x142` | `0.819` | `48.438` (`24.219` + `24.219`) | `0.957` | `50.213` | `+16.250` |

### Fullscreen 4K (`3840x2160`) Extents and VRAM

| Profile | Pass 0 | Deposit (`k+1` mips) | Combine / Hist / Amb | Deposit MiB | Spread + SpreadOnly MiB | Comb + Hist + Amb MiB | Total MiB | Delta MiB |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `baseline` | `196x110` | `784x440` (3) | `196x110` | `10.363` | `37.798` (`18.899` + `18.899`) | `0.576` | `48.737` | `0.000` |
| `d010p2` | `394x222` | `788x444` (2) | `196x110` | `10.010` | `72.031` (`36.015` + `36.015`) | `0.576` | `82.617` | `+33.880` |
| `d010p4` | `394x222` | `788x444` (2) | `196x110` | `10.010` | `54.561` (`27.280` + `27.280`) | `0.576` | `65.147` | `+16.410` |
| `d015p2` | `590x332` | `590x332` (1) | `196x110` | `4.483` | `138.353` (`69.176` + `69.176`) | `0.576` | `143.412` | `+94.675` |
| `d015p4` | `590x332` | `590x332` (1) | `196x110` | `4.483` | `92.371` (`46.185` + `46.185`) | `0.576` | `97.430` | `+48.693` |
| `d020p2` | `788x443` | `788x443` (1) | `196x110` | `7.990` | `231.983` (`115.991` + `115.991`) | `0.576` | `240.549` | `+191.812` |
| `d020p4` | `788x443` | `788x443` (1) | `196x110` | `7.990` | `145.920` (`72.960` + `72.960`) | `0.576` | `154.485` | `+105.748` |
| `c010p1` | `394x222` | `788x444` (2) | `394x222` | `10.010` | `99.962` (`49.981` + `49.981`) | `2.336` | `112.307` | `+63.570` |
| `c015p1` | `590x332` | `590x332` (1) | `590x332` | `4.483` | `209.494` (`104.747` + `104.747`) | `5.231` | `219.208` | `+170.471` |

Because `TextureManager::DetailTextureSize` clamps base width to at least 128
px, `1600x904` baseline sits at the floor (`0.05 * 1536 = 76.8 -> 128`, yielding
`140x79` for all 64 passes), whereas `3840x2160` (`0.05 * 3584 = 179.2 ->
196x110`) scales linearly above the floor. Consequently, raising
`fSpreadMultiplierStart` increases 4K spread VRAM much more sharply than at
`1600x904`: `+94.7 MiB` for `d015p2`, `+105.7 MiB` for `d020p4`, and
`+170.5 MiB` for `c015p1`.

## Conclusion

Retain the current `fSpreadMultiplierStart = 0.05f` baseline. No tested
higher-resolution early-pass spread profile satisfies all five governing
symmetry and uniform-color control criteria: non-integer inter-pass resolution
transitions introduce directional phase drift on uniform-color and
texel-centered inputs, and the two closest decoupled candidates (`d015p2`,
`d020p4`) triple 4K lighting-pipeline VRAM (`+94.7 MiB` to `+105.7 MiB`) while
still missing the uniform-color control threshold.
