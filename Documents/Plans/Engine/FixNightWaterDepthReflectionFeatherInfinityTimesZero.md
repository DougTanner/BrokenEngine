<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T00:27:40.003Z","dependsOn":[],"tier":2} -->
# Fix Night Water Depth Reflection Feather Infinity Times Zero

## Context

`PopulateWaterParameters` in `Engine/Source/Graphics/Render/WaterUniforms.cpp`
uploads `water.fWaterDepthReflectionFeatherInverse` as
`1.0f / (fDayPercent * gWaterDepthReflectionFeather.mfCurrent)` with the
trailing comment "unguarded: night dayPercent=0 -> +inf absorbed by the shader
clamp". The field's comment in `Engine/Data/Shaders/ShaderWaterLayout.h`
repeats that claim.

`PopulateDayCycleFeatherWindows` in
`Engine/Source/Graphics/Render/GlobalUniforms.cpp` leaves `rfDayPercent` at
`0.0f` whenever `fSunAngle` lies outside `[0, XM_PI]`, and it computes exactly
`0.0f` at `fSunAngle == 0` and `fSunAngle == XM_PI`. At those times the field is
`+inf`.

The field has two consumers. Each one multiplies it by the sampled terrain
elevation and clamps the result:

- `Engine/Data/Shaders/Water/Water.frag`: `fDepthAttenuation =
  clamp(-fTerrainElevation * globalLayout.water.fWaterDepthReflectionFeatherInverse, 0.0f, 1.0f)`.
- `Engine/Data/Shaders/Water/WaterSpecular.h` `ComposeWaterSpecular`:
  `result.fReflectionTerrainMultiplier = clamp(-fTerrainElevation * ...)`.
  `Water.frag` then multiplies `fReflectionTerrainMultiplier` into
  `f3WaterLightingMults`, and `WaterSpecular.h` multiplies it into
  `result.fReflection`.

The clamp absorbs the infinite product only while `fTerrainElevation` is
nonzero. `Water.frag` samples `fTerrainElevation` from `elevationTextureSampler`
(`f4ElevationSample.x`) and discards only when `fTerrainElevation > 0.0f`, so a
fragment whose sampled elevation is exactly zero (or negative zero) reaches both
clamps with `-0 * +inf`, which is NaN. GLSL leaves `clamp` (`min`/`max`) with a
NaN operand undefined, so the result may stay NaN and reach `f4OutColor`. The
elevation comes from `Engine/Data/Shaders/Terrain/TerrainElevation.frag`. Its
comment says DataPacker shifts heightmaps so that zero is beach. Values at or
above zero are written unchanged (`fElevation = fRaw`). Below zero it writes
`pow(fT, fWaterUnderseaCompressionInverse) * fSeaFloorElevation`.

Origin: `/comment-review` finding F3 (Medium, class false) on the session that
completed the extraction of the water fields from `GlobalLayout` into
`WaterLayout`. That session only added the `water.` prefix to these lines. The
behavior and both comments existed before it. An earlier finding on the same
review, F2, called the comment wording speculative. F2 was not acted on there
because the text was pre-existing.

Not confirmed: whether a fragment ever samples exactly zero elevation while
`fDayPercent` is zero (beach texels, bilinear filtering of the RGBA16F elevation
target, or the undersea curve underflowing to zero), and whether a resulting
NaN produces a visible defect at night or near the `fSunAngle` 0 and `XM_PI`
boundaries. No harness or visual run has reproduced a symptom; the supplied
evidence records no reproduction setup.

## Design

1. Confirm reachability first with `/external-diagnose-bug`. Find out whether
   the multiplier `-fTerrainElevation` can be exactly zero in a non-discarded
   `Water.frag` fragment while `fWaterDepthReflectionFeatherInverse` is `+inf`.
   Then find out whether the NaN survives the two `clamp` calls and changes the
   rendered output. For the visual side, follow
   `.agents/references/visual-verification.md`.
2. If the NaN is reachable, the author recommends the smallest guard inside the
   In-scope region. Two candidates: guard the CPU upload so the field stays
   finite when `fDayPercent` is zero, or guard the two shader consumers against
   zero elevation. The diagnosis should choose whichever keeps the night result
   the clamp was meant to produce (attenuation of 1 for any submerged
   fragment). Present the choice at plan approval.
3. If it is proven unreachable, change only the two comments so that they state
   why the zero-elevation case cannot occur.
4. In either case, rewrite both comments so that they state the actual
   behavior plainly (the F2 wording concern) and drop the unqualified
   "absorbed by the shader clamp" claim.

If the fix needs to go outside the In-scope region (for example, a change to
`PopulateDayCycleFeatherWindows` or to `TerrainElevation.frag` output), do not
widen this Plan. Report it for re-planning instead.

Risk trigger: Tier 2. This is client-only water rendering behavior inside one
subsystem. `GlobalLayout` and `WaterLayout` are client render uniforms outside
the PostRender CRC. The change touches no determinism, wire, serialization,
`.pack`, or layout surface. A shader edit needs a shader rebuild through
`/compile`; no layout field is added or reordered.

## Critical files

- `Engine/Source/Graphics/Render/WaterUniforms.cpp`
- `Engine/Data/Shaders/ShaderWaterLayout.h`
- `Engine/Data/Shaders/Water/Water.frag`
- `Engine/Data/Shaders/Water/WaterSpecular.h`
- `Engine/Source/Graphics/Render/GlobalUniforms.cpp` (read only: the
  `fDayPercent` source)
- `Engine/Data/Shaders/Terrain/TerrainElevation.frag` (read only: the elevation
  source)

## In scope

- Root-cause investigation of the reachability question in `## Context`.
- `PopulateWaterParameters` in `WaterUniforms.cpp`: the
  `water.fWaterDepthReflectionFeatherInverse` assignment and its comment.
- The `fWaterDepthReflectionFeatherInverse` member comment in
  `ShaderWaterLayout.h`.
- The `fDepthAttenuation` line in `Water.frag` and the
  `result.fReflectionTerrainMultiplier` line in `WaterSpecular.h`
  `ComposeWaterSpecular`.

## Out of scope

- `PopulateDayCycleFeatherWindows`, `fDayPercent` semantics, and other
  day-cycle values.
- Other unguarded reciprocals in `PopulateWaterParameters` (for example
  `fWaterTerrainFadeInverse`, `fWaterUnderseaCompressionInverse`).
- `TerrainElevation.frag` output and the DataPacker heightmap shift.
- Any `WaterLayout` or `GlobalLayout` field addition, removal, or reordering.

## Acceptance criteria

- The diagnosis records whether the zero-elevation NaN is reachable and cites
  its evidence.
- If it is reachable, the night water render no longer produces the recorded
  NaN symptom, verified per `.agents/references/visual-verification.md` at a
  night `fSunAngle` and at the `0`/`XM_PI` boundaries.
- Both comments state the actual behavior with no speculative or false claim.

## Notes

- The diagnosis may show that the fix is only a comment correction. In that case
  the realized change is the two comment edits.
