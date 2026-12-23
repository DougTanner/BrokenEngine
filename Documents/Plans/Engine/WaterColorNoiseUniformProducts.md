<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T02:43:37.667Z","dependsOn":[],"tier":3} -->
# Publish finished water color noise terms from the CPU

## Context

`Engine/Data/Shaders/AGENTS.md` `## Shared Contract` requires products whose
every operand is invocation-invariant to be computed by the Render populators
and read as finished layout fields. The color noise block of
`Engine/Data/Shaders/Water/Water.frag` (lines 134-159) computes three such
products per fragment for each of its two octaves, and no comment records them
as a deliberate exception:

- The weight: `fWaterColorNoiseWeightOne` or `fWaterColorNoiseWeightTwo` times
  `fWaterColorNoiseAmount` (lines 144 and 152).
- The scale: `fWaterColorNoiseMultiplierOne` or `fWaterColorNoiseMultiplierTwo`
  times `fWaterColorNoiseFrequency` (lines 148 and 156).
- The origin: the same multiplier times the reduced camera origin,
  `fWaterReducedNoiseOriginX` and `fWaterReducedNoiseOriginY` (lines 149 and
  157).

No other shader line reads any of these fields. `PopulateWaterParameters`
(`Engine/Source/Graphics/Render/WaterUniforms.cpp:346`, `:353-357`) writes the
settings, and `PopulateWaterReducedUv` (`WaterUniforms.cpp:189-194`) reduces and
writes the origin.

The finding is the unmet contract; no GPU cost was measured and none is claimed.

## Design

Recommended, because the shader then reads only finished values and the raw
fields go away:

1. In the shared layout, replace the amount, frequency, multiplier, and origin
   fields with a scale and a `vec2` reduced origin for each octave. Keep the two
   weight fields, now carrying weight times amount. Comment each with its
   product.
2. In `PopulateWaterParameters`, write each weight and each scale as the product
   of the two 32-bit settings, in the shader's current order.
3. In `PopulateWaterReducedUv`, keep reducing the camera origin with the
   unscaled frequency, then publish that 32-bit result times each octave's
   multiplier. Keep `gPresentationContinuity` recording the unscaled origin and
   frequency, which its probe reads.
4. In `Water.frag`, read the finished fields. Keep the skip at zero weight.
   Update the precision comment at lines 134-139 so it states where the
   multiplier is now applied.
5. Two documentation sites require each origin reduction to use the exact
   published float: the `ReduceWaterOrigin` bullet of
   `Engine/Source/Graphics/Render/AGENTS.md` `## Precision and History`, and the
   comment above `ReduceWaterOrigin` in `WaterUniformsInternal.h:18-19`. Step 1
   stops publishing the unscaled frequency, so state the color noise exception
   in both: its origin is reduced with the unscaled frequency, and that same
   32-bit frequency and the reduced origin are each multiplied by the octave's
   multiplier before publication. The rule stays as it is for every other
   origin.

Do not reduce the origin with the scaled frequency instead. The wrap at 10 stays
seamless only because each multiplier is a multiple of 0.1
(`Engine/Source/Ui/WaterWrappersBase.h:154`) and is applied after the reduction,
as the shader does today. The pattern does not drift as the camera moves,
because the published scale and the published origin come from the same unscaled
frequency and multiplier.

## Critical files

- `Engine/Data/Shaders/Water/Water.frag`
- `Engine/Data/Shaders/ShaderWaterLayout.h`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Source/Graphics/Render/WaterUniforms.cpp`
- `Engine/Source/Graphics/Render/WaterUniformsInternal.h` (comment only)
- `Engine/Source/Graphics/Render/AGENTS.md`
- `Engine/Source/Ui/WaterWrappersBase.h` (comment only, if the change makes it
  false)

## In scope

- The `WaterLayout` fields `fWaterColorNoiseFrequency`,
  `fWaterColorNoiseAmount`, and the two weights and two multipliers; the
  `GlobalLayout` fields `fWaterReducedNoiseOriginX` and
  `fWaterReducedNoiseOriginY`; and their replacements.
- Their writes in `PopulateWaterParameters` and `PopulateWaterReducedUv`.
- The color noise block of `Water.frag` and its comment, and the slider comment
  at `WaterWrappersBase.h:154` if the change makes it false.
- The comment above `ReduceWaterOrigin` in `WaterUniformsInternal.h` and the
  `ReduceWaterOrigin` bullet of `Engine/Source/Graphics/Render/AGENTS.md`
  `## Precision and History`, for the color noise exception only.

## Out of scope

- The signature and body of `ReduceWaterOrigin`, the wrap value, and the
  multiplier step.
- The color noise patch lattices, the patch blend, and
  `gPresentationContinuity`.
- The normal map, foam, and beach noise origins.
- Settings wrappers, their ranges, and the Tweaks sliders.

## Acceptance criteria

- `Water.frag` multiplies no two color noise layout fields together, and the
  replaced fields no longer appear under `Engine/`.
- The CPU still reduces the camera origin with the unscaled frequency and
  applies the multiplier afterwards.
- The `ReduceWaterOrigin` comment and the `## Precision and History` bullet both
  state the color noise exception and keep the published-float rule for every
  other origin.
- The shader export and the client, server, and ModelViewer builds succeed.
- The water color pattern looks unchanged, and does not drift, jump, or show a
  seam while the camera pans across cell borders and zooms, checked through
  `.agents/references/visual-verification.md`.

## Notes

- Tier 3, trigger: data layout. The change alters the shared CPU/GLSL
  `WaterLayout` and `GlobalLayout`.
- A shader compiler may combine the scale and origin multiplications with the
  addition differently after the change, so the last bits of the UV can differ.
- The hash of the shared layout headers is part of the expected shader pack
  version (`ExpectedShaderManifestVersion`, `Common/DataFile.h`), so shader
  packs must be re-exported; no version constant needs a manual bump.
- Mapped layouts are write-only (`Engine/Source/Graphics/Render/AGENTS.md`
  `## Ordering and Publication`): compute each product from the wrappers and CPU
  locals.
- Client rendering only; no simulation, CRC, wire, save, or replay exposure.
