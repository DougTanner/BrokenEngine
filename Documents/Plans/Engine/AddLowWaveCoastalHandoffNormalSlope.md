<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T19:12:48.893Z","dependsOn":[]} -->
# Add Low-Wave Coastal Handoff Normal Slope

## Context

In `Engine/Data/Shaders/Water/WaterDisplacement.comp`, low-frequency Gerstner
displacement is scaled by the spatially varying product
`fLowVisualWeight = fLowWeight * fOpenOceanVisualWeight *
mainLayout.fWaterLowAmplitudeScale` (line 201), where `fLowWeight` ramps across
the breaker depth band (`fWaterBreakBlendStart` and
`fWaterBreakBlendInverseRange` in `Engine/Data/Shaders/ShaderGlobalLayout.h`,
derived from `gWaterBreakStartDepth` and `gWaterBreakEndDepth`) and
`fOpenOceanVisualWeight` fades open-ocean waves down as coastal beach waves take
over (`1.0 - clamp(fBeachWeight * fWaterBeachHandoffWeight, 0.0, 1.0)`).

When accumulating the low-wave visual Jacobian (`fA`, `fBx`, `fBy`, `fD`, `fG`,
`fE`, lines 260-269), the shader multiplies the analytic band derivatives
(`fBandA`..`fBandE`) by `fLowVisualWeight`, omitting the product-rule gradient
terms `grad(fLowVisualWeight) * f3BandDisplacement`. At a low-wave crest, the
analytic height slope (`fBandG`, `fBandE`) is zero while `f3BandDisplacement.z`
is nonzero; a spatially varying `fOpenOceanVisualWeight` changes the blended
surface height without appearing in `fG` or `fE`, leaving the stored low-wave
normal inconsistent with the displaced geometry.

This issue was raised as Review and resolve correctness Round 4 finding
`GLSL021` (reviewed source revision `fff1317421b8b47449b25a69c2adead599e42810`)
and deferred under wrap-up diagnosis because naively adding the unbounded
horizontal product-rule terms `grad(w) * f3BandDisplacement.xy` to
`fA`/`fBx`/`fBy`/`fD` can invert `cross(f3Tangent, f3Bitangent).z < 0` when a
long low wave (`|f3BandDisplacement.xy| ~ 1.5 m`) crosses a sharp 1-quad
handoff drop (`|grad(w)| ~ 2 / m`, pushing `1 - fA` negative).

## Design

Extend `main()` in `Engine/Data/Shaders/Water/WaterDisplacement.comp` to account
for the spatial gradient of the coastal handoff weight
(`fOpenOceanVisualWeight`) in the low-wave vertical slope while keeping
`fLowWeight` (Beach-Off) behavior and horizontal Jacobian entries unchanged:

1. **Reuse stencil weight taps under the existing stencil gate (handoff weight
   only):** When beach waves are active and the existing 4-tap stencil gate
   runs (`fCropWeight > 0.0f`, `fCropShoreSdf < fWaterBeachShoreSdfMax -
   1.0e-3f`, `mainLayout.fWaterBeachAmplitudeScale > 0.0f`, and
   `fBeachWeight > 0.0f`), the central finite-difference stencil around the
   active vertex already evaluates `EvaluateBeachDisplacement` at `+X`, `-X`,
   `+Y`, `-Y`, returning each tap's `fBeachWeight`. Capture those four
   `fBeachWeight` outputs, convert each tap to `fOpenOceanVisualWeight = 1.0 -
   clamp(fTapBeachWeight * globalLayout.fWaterBeachHandoffWeight, 0.0, 1.0)`,
   and compute `f2OpenOceanVisualWeightGrad` using the existing precomputed
   world-space inverse span `mainLayout.f2WaterBeachNormalSpanInverse` with no
   extra beach-displacement evaluations. Leave zero-`fBeachWeight` boundary
   centers (where the existing stencil does not run) and `fLowWeight`
   un-differentiated so Beach-Off behavior remains bit-identical to current
   behavior and no extra beach evaluations are added.
2. **Evaluate band height when the slope term is needed; add vertical slope
   only and preserve `cross.z` bit-identically:**
   - Track `bNeedLowHandoffSlope = (f2OpenOceanVisualWeightGrad != vec2(0.0f))
     && (fLowWeight * mainLayout.fWaterLowAmplitudeScale > 0.0f)` so full
     handoff centers (`fOpenOceanVisualWeight == 0.0f`) whose stencil crosses
     into partial handoff still compute the slope term. Enter the low-wave band
     loop when `bComputeFoam || bLowVisual || bNeedLowHandoffSlope`, evaluate
     `f3BandDisplacement.z` (`fAmplitude * fSin`) whenever
     `(bLowVisual || bNeedLowHandoffSlope) && fAmplitude > 0.0f`, and keep the
     existing horizontal displacement and analytic derivative gates
     (`bLowVisual && fAmplitude > 0.0f`) unchanged.
   - Under `if (bNeedLowHandoffSlope)`, add only the vertical product-rule
     slope term `f2OpenOceanVisualWeightGrad * (fLowWeight *
     mainLayout.fWaterLowAmplitudeScale * f3BandDisplacement.z)` to `fG` (`.x`)
     and `fE` (`.y`).
   - Omit the horizontal product-rule terms (`grad(w) * f3BandDisplacement.xy`
     into `fA`, `fBx`, `fBy`, `fD`) by design. Because
     `f3Tangent = vec3(1.0 - fA, -fBx, fG)` and
     `f3Bitangent = vec3(-fBy, 1.0 - fD, fE)`,
     `cross(f3Tangent, f3Bitangent).z = (1.0 - fA) * (1.0 - fD) - fBx * fBy`
     depends exclusively on `(fA, fBx, fBy, fD)` and is independent of `fG` and
     `fE`. Leaving `(fA, fBx, fBy, fD)` untouched guarantees
     `cross(f3Tangent, f3Bitangent).z` is bit-identical to the pre-change
     combined beach + low-wave Jacobian at every vertex, preserving its
     baseline sign and introducing zero new folding or normal-inversion risk
     while fixing the crest height-slope mismatch.
   - Document this vertical-only coastal handoff slope contract concisely in
     `WaterDisplacement.comp` and `Engine/Data/Shaders/Water/AGENTS.md`.
3. **Keep foam and flat-normal contracts unchanged:** Leave `fFoamA`, `fFoamB`,
   `fFoamD`, `fBeachFoamCompress`, `normalImage.w`, and the unblended unit
   normal contract (`Water.frag` applies `fWaterWaveNormalBlend` once)
   unchanged.

## Critical files

- `Engine/Data/Shaders/Water/WaterDisplacement.comp`
- `Engine/Data/Shaders/Water/AGENTS.md`

## In scope

- `main()` in `Engine/Data/Shaders/Water/WaterDisplacement.comp`:
  - capturing `fBeachWeight` at the four existing finite-difference stencil taps
    under the existing `fBeachWeight > 0.0f` stencil gate and computing
    `f2OpenOceanVisualWeightGrad`;
  - evaluating `f3BandDisplacement.z` whenever `bLowVisual` or
    `bNeedLowHandoffSlope` holds (including full-handoff centers whose stencil
    crosses into partial handoff) while keeping horizontal displacement and
    analytic derivative gates on `bLowVisual`;
  - adding the vertical coastal-handoff product-rule slope
    `f2OpenOceanVisualWeightGrad * (fLowWeight *
    mainLayout.fWaterLowAmplitudeScale * f3BandDisplacement.z)` to `fG` and `fE`
    while leaving `fA`, `fBx`, `fBy`, and `fD` unchanged;
  - documenting the vertical-only handoff-slope contract in
    `WaterDisplacement.comp` and `Engine/Data/Shaders/Water/AGENTS.md`.

## Out of scope

- Foam Jacobian accumulation (`fFoamA`, `fFoamB`, `fFoamD`,
  `fBeachFoamCompress`) and `WaterFoam.comp`.
- Vertex bed clearance or displacement sampling in `Water.vert`.
- Fragment normal composition or lighting in `Water.frag`.
- Elevation composite or island-taper logic in `TerrainElevation.frag`.
- CPU shader layouts and uniform populators (`ShaderMainLayout.h`,
  `ShaderGlobalLayout.h`, `WaterUniforms.cpp`).
- Medium-frequency FFT displacement or normal reconstruction.

## Risk tier and invariants

- **Change Workflow tier:** Tier 2 — scoped rendering shader behavior in one
  subsystem (`Engine/Data/Shaders/Water/WaterDisplacement.comp`).
- **Trigger:** Modifies runtime GPU wave-normal calculation without altering
  simulation determinism/CRC, wire protocol, serialization/pack formats
  (`kiVersion`), save/replay compatibility, threading, CPU/GPU layout structs,
  or trust boundaries.
- **Invariants:**
  - `cross(f3Tangent, f3Bitangent).z` is bit-identical to the pre-change
    combined beach + low-wave Jacobian at every active water vertex (because
    `fA`, `fBx`, `fBy`, and `fD` are unchanged), preserving the baseline sign
    of `cross.z` with no new folding, normal inversion, or NaN across steep
    coastal handoff transitions.
  - Where `fOpenOceanVisualWeight` is spatially constant (open ocean or beach
    waves disabled, including across `fLowWeight` breaker-depth transitions),
    `f3LowWaveNormal` is bit-identical to current behavior.
  - `normalImage.xyz` remains an unblended unit normal and `normalImage.w`
    (`fJacobianDet`) is unchanged.
  - No uniform-only math is recomputed per invocation
    (`Engine/Data/Shaders/AGENTS.md` Shared Contract).

## Acceptance criteria

- At a low-wave crest (zero analytic low-wave height gradient, such as
  `cos(fRadians) == 0` with `f3BandDisplacement.z != 0`) inside the existing
  `fBeachWeight > 0.0f` stencil gate where
  `f2OpenOceanVisualWeightGrad != vec2(0.0f)` (including full-handoff centers
  whose stencil crosses into partial handoff), `fG` and `fE` include the
  `fOpenOceanVisualWeight` gradient height slope so `f3LowWaveNormal` tilts
  consistently with the blended water height.
- Across sharp coastal handoff transitions, `fA`, `fBx`, `fBy`, and `fD` are
  unchanged so `cross(f3Tangent, f3Bitangent).z` remains bit-identical to the
  pre-change shader, preserving its baseline sign without introducing new
  normal inversions or NaN, and Beach-Off behavior stays bit-identical.
- DataPacker compiles the updated SPIR-V cleanly, `/glsl-review` passes with no
  open defects, and visual verification per
  `.agents/references/visual-verification.md` confirms smooth coastal wave
  shading with no dark or inverted-normal bands along the handoff zone.

## Notes

- Originated from Review and resolve correctness Round 4 wrap-up deferral of
  finding `GLSL021`.
- No live executable Plan dependencies; independent of other water Plans.
