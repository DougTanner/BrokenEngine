<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T13:25:39.454Z","dependsOn":[],"tier":2} -->
# Keep the wind thresholds apart by slider range instead of a floor

## Context

`RenderWindGlobal` publishes the reciprocal of the wind threshold range as
`1.0f / std::max(gWindThresholdHigh.mfCurrent - gWindThresholdLow.mfCurrent, 0.001f)`
(`Engine/Source/Graphics/Render/WindUniforms.cpp:34`). The 0.001 floor is needed
only because the slider ranges touch: `gWindThresholdLow` has a maximum of 0.05
and `gWindThresholdHigh` a minimum of 0.05
(`Engine/Source/Ui/WindWrappersBase.h:11-12`), so both can be set to 0.05 and
the range becomes zero. This was found by an over-engineering review of that
line. Nothing renders wrongly today.

The UI wrappers already prevent such cases by range, with a comment saying the
bound is load-bearing: `gWindDecayLow` and `gWindDecayHigh`
(`WindWrappersBase.h:25-26`), and `gObjectShadowsTerrainShadowFade`
(`Engine/Source/Ui/ShadowWrappersBase.h:36`), which keeps another published
reciprocal finite.

The range is a sufficient guarantee. The only writers of the two thresholds are
their initializers and the two Tweaks sliders
(`Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenWind.cpp:19-20`), whose
continuous branch in `TweaksScreen::WrapperSlider` writes through
`Wrapper::Set`, which clamps to the wrapper's range.

## Design

Recommended:

1. Lower the maximum of `gWindThresholdLow` from 0.05 to 0.049. Keep its default
   and every value of `gWindThresholdHigh`. As floats, 0.05 minus 0.049 is
   slightly above 0.001, so the floor can no longer change any result.
2. Comment both wrappers, in the style of the decay pair, that the gap between
   the low maximum and the high minimum is load-bearing because it keeps
   `fWindThresholdRangeInverse` finite.
3. Remove the `std::max` floor in `RenderWindGlobal`.
4. Remove "floored in RenderWindGlobal" from the
   `fWindThresholdRangeInverse` comment in `ShaderGlobalLayout.h`, which the
   removal makes false.

Lowering the low maximum is preferred to raising the high minimum because the
default of `gWindThresholdHigh` equals its minimum. Raising that minimum would
put the default out of range, which the `Wrapper` constructor reports with
`DEBUG_BREAK`, or force a new default that changes how wind and smoke look.

## Critical files

- `Engine/Source/Ui/WindWrappersBase.h`
- `Engine/Source/Graphics/Render/WindUniforms.cpp`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`

## In scope

- The `gWindThresholdLow` maximum, and one comment on each of
  `gWindThresholdLow` and `gWindThresholdHigh`.
- The `fWindThresholdRangeInverse` assignment in `RenderWindGlobal`.
- The comment on the `fWindThresholdRangeInverse` field.

## Out of scope

- The defaults of both thresholds, and the range of `gWindThresholdHigh`.
- `WindMagnitudeFactor`, its clamp, and every other shader expression.
- The fields of `GlobalLayout`, their order, and their types.
- Every other wrapper, and the `Wrapper` class.

## Acceptance criteria

- The `gWindThresholdLow` maximum is below the `gWindThresholdHigh` minimum by
  at least 0.001 as floats, and both defaults are unchanged.
- `RenderWindGlobal` computes the reciprocal with no floor.
- The client and ModelViewer builds and the shader export succeed.

## Notes

- Tier 2, trigger: scoped behavior in one subsystem. The change narrows a
  runtime tuning range, and the wrapper bounds take over keeping the reciprocal
  finite. No data layout changes.
- The only setting lost is a low threshold above 0.049. Every other combination
  of values publishes the same reciprocal as before, so no visual check is
  needed.
- `ShaderGlobalLayout.h` is hashed into the expected shader pack version
  (`ExpectedShaderManifestVersion`, `Common/DataFile.h`), so even the comment
  edit requires shader packs to be re-exported. No version constant needs a
  manual bump.
- Client rendering only; no simulation, CRC, wire, save, or replay exposure.
