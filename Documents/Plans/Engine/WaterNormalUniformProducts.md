<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T15:33:27.715Z","dependsOn":[],"tier":3} -->
# Publish finished water normal map UV terms from the CPU

## Context

`Engine/Data/Shaders/AGENTS.md` `## Shared Contract` requires products whose
every operand is invocation-invariant to be computed by the Render populators
and read as finished layout fields. The `SAMPLE_NORMAL_PRECISE` macro in
`Engine/Data/Shaders/Water/WaterNormalSampling.h:57-67` computes such terms
itself. It runs for three octaves in each of three normal bands, and each octave
computes:

- a UV scale, `fCallSize` (line 59): a constant octave size multiplier times the
  `MainLayout` size of its band;
- a UV phase (lines 60-63): a constant offset, plus the size multiplier times
  the band's reduced camera origin, plus a constant speed multiplier times the
  band's reduced scroll time. Every operand is a constant or a `WaterLayout`
  field.

`Water.frag:128` calls `SampleWaterNormals` for a fragment whose medium normal
blend is below 1, and `WaterSpecular.h:90` calls it again for each extra
Skybox One sample that takes this path. Only the position and its derivatives
differ between fragments.

The operands come from two places. `PopulateWaterReducedUv`
(`Engine/Source/Graphics/Render/WaterUniforms.cpp:175-186`) writes the origins
and times, each reduced modulo 10. `RenderLightingMain`
(`Engine/Source/Graphics/Render/LightingUniforms.cpp:190-192`) writes the band
sizes. No other shader line reads any of these fields.

Existing comments explain why the multipliers are in tenths: a wrap by 10 is
then a whole UV shift (`ShaderLayoutsBase.h:210-212`,
`WaterUniforms.cpp:173-174`). None records a reason to keep the products in the
shader.

The two color noise octaves of `Water.frag` already use the finished form. The
`PublishNoiseOctave` lambda in `PopulateWaterReducedUv` publishes one frequency
and one origin per octave, and reduces the origin with that same `float`.

The finding is the unmet contract; no GPU cost was measured and none is claimed.

## Design

Recommended if the decision below is to make the change, because it follows the
color noise form:

1. In `WaterLayout`, publish one `float` UV scale and one `vec2` UV phase for
   each of the nine octaves, as arrays in band order and then octave order.
   Delete the six reduced origin fields and six reduced time fields there, and
   the three `fLightingSampledNormals...Size` fields of `MainLayout` with their
   writes.
2. In `PopulateWaterReducedUv`, compute each octave's size multiplier times its
   band's size setting in `double` and cast it once to `float`. Publish that
   `float`, and pass the same `float` to `ReduceWaterOrigin` with the band's
   rotated camera position and period 1.0. Add the offset and the speed
   multiplier times the band's scroll accumulator in `double`, reduce the sum
   modulo 1, and publish it as the phase.
3. Keep the scroll accumulators as they are, including the wrap at 10. The speed
   multipliers must therefore stay in tenths. The size multipliers no longer
   need to, because each octave reduces its own origin.
4. In `SAMPLE_NORMAL_PRECISE`, the UV becomes the finished scale times the
   rotated position, plus the finished phase. The gradients use the same scale.
5. Move the nine size multipliers from `ShaderLayoutsBase.h` to
   `WaterUniforms.cpp`, beside the speed multipliers and offsets that leave the
   shader, because no shader reads them any more.
6. Keep the `double` expression each normal patch lattice receives today
   (`WaterUniforms.cpp:264-271`). A rounded value can cross a lattice exponent
   boundary and reseed the pattern.
7. `Engine/Source/Graphics/Render/AGENTS.md` `## Precision and History` says a
   new reduced value that a continuity guarantee covers joins
   `PresentationContinuitySnapshot`. Record the nine published scales and phases
   there, from CPU locals, and report them from `presentation_continuity_probe`,
   as the color noise octaves are.
8. Correct the comments and `AGENTS.md` sentences that describe the shader
   multiplying the normal-map origins or times.

## Unresolved decisions

Whether the change is worth making:

- Make it. The water normal reads then follow the shader contract and match
  color noise, and the tenths rule no longer covers the size multipliers. The
  cost is a wider layout (27 floats replace 15), nine more values in the
  continuity probe, and one small move of the pattern.
- Do nothing. This is an acceptable result: the water already looks right, the
  products are a few multiplications beside each texture read, and nobody has
  shown a gain. The Plan then completes with no edit.

Recommendation: make the change if preparation confirms that it stays as small
as `## Design` describes; otherwise do nothing. Do not justify it by speed
without a GPU measurement of the water pass before and after.

## Critical files

- `Engine/Data/Shaders/Water/WaterNormalSampling.h`
- `Engine/Data/Shaders/ShaderWaterLayout.h`
- `Engine/Data/Shaders/ShaderMainLayout.h`
- `Engine/Data/Shaders/ShaderLayoutsBase.h`
- `Engine/Source/Graphics/Render/WaterUniforms.cpp`
- `Engine/Source/Graphics/Render/LightingUniforms.cpp`
- `Engine/Source/Graphics/Render/Render.h`
- `Engine/Source/Agent/Commands/PresentationContinuityProbe.cpp`

## In scope

Nothing, if the decision is to do nothing. Otherwise:

- The `WaterLayout` fields whose names start with `fWaterReducedNormalOrigin` or
  `fWaterReducedNormalTime`, the three `fLightingSampledNormals...Size` fields
  of `MainLayout`, their writes, and the per-octave fields that replace them.
- In `SampleWaterNormals`, the locals that read those fields,
  `SAMPLE_NORMAL_PRECISE` with its nine uses, and the comment above it.
- The nine `kfWaterNormal...SizeMultiplier` constants and their comment, and the
  place where `PopulateWaterReducedUv` reads them for the patch lattices.
- New normal octave members of `PresentationContinuitySnapshot`, their report in
  `CommandPresentationContinuityProbe`, and the matching shape and sentence in
  the `presentation_continuity_probe` entry of
  `.agents/skills/agent-harness/references/command-reference.md`.
- The sentences about normal-map origins, times, and multipliers in the comments
  of `WaterUniforms.cpp`, in `Engine/Source/Graphics/Render/AGENTS.md`, and in
  `Engine/Data/Shaders/Water/AGENTS.md`.

## Out of scope

- The values of the size multipliers, speed multipliers, and offsets, and every
  settings wrapper, range, and slider.
- The scroll integration, its clock, its wrap at 10, and the pinned state.
- The band rotations, band weights, patch triangles, patch blend strengths, and
  the zero-weight skips.
- The body and signature of `ReduceWaterOrigin` and `PopulatePatchLattice`.
- Color noise, foam, FFT, and beach noise.

## Acceptance criteria

If the change is made:

- `SAMPLE_NORMAL_PRECISE` and its uses hold no product or sum whose operands are
  all constants or layout fields.
- The replaced fields no longer appear under `Engine/` or `Projects/`.
- Each octave's origin is reduced with the exact `float` the shader multiplies
  by, and its size multiplier, speed multiplier, and offset are unchanged.
- Each normal patch lattice receives the same `double` expression as before.
- The shader export and the client, server, and ModelViewer builds succeed.
- The water looks the same, still and scrolling, with no jump while the camera
  moves or changes cell, checked through
  `.agents/references/visual-verification.md`. The finding came from reading
  code, so no harness setup is recorded for it.

If the decision is to do nothing, the realized change is empty and the reason is
reported.

## Notes

- Tier 3, trigger: data layout. The change alters the shared CPU/GLSL
  `WaterLayout` and `MainLayout`.
- Today the shader scales the origin and the local position separately, so
  rounding differs slightly from the finished form. The pattern moves once, by
  an amount that grows with distance from the world origin. Judge sameness by
  the look, not by identical pixels.
- The CPU already rotates the camera position before reduction and the scroll
  before accumulation. Do not rotate either again.
- The hash of the shared layout headers is part of the expected shader pack
  version (`ExpectedShaderManifestVersion`, `Common/DataFile.h`), so shader
  packs must be re-exported; no version constant needs a manual bump.
- Mapped layouts are write-only (`Engine/Source/Graphics/Render/AGENTS.md`
  `## Ordering and Publication`): compute each value from the wrappers and CPU
  locals, never by reading a published field back.
- Client rendering only; no simulation, CRC, wire, save, or replay exposure.
