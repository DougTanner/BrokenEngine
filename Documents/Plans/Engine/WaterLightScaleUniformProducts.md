<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T02:43:33.646Z","dependsOn":[],"tier":3} -->
# Publish finished water light scales from the CPU

## Context

`Engine/Data/Shaders/AGENTS.md` `## Shared Contract` requires products whose
every operand is invocation-invariant to be computed by the Render populators
and read as finished layout fields. The water shaders multiply the
`GlobalLayout` field `fLightingTimeOfDayMultiplier` by a `MainLayout` setting in
two places, per fragment, and no field comment records either as a deliberate
exception:

- `Engine/Data/Shaders/Water/WaterReflectionProjection.h:62` multiplies it first
  by `fReflectedAmount`, a local alias (line 20) of
  `fLightingWaterReflectedAmount`. The function returns early when that amount
  is 0 or less (line 21).
- `Engine/Data/Shaders/Water/Water.frag:272` multiplies it by
  `fLightingWaterIntensity`, after the per-fragment `fDepthAttenuation`.

No other shader line reads either setting field. `RenderLightingMain`
(`Engine/Source/Graphics/Render/LightingUniforms.cpp:261`, `:269`) writes them
and publishes 0 when `gCombineAmbientEnabled` or `gCombineDirectionalEnabled`,
respectively, is off. The multiplier is computed in the Global pass, by
`PopulateSunAndLighting`
(`Engine/Source/Graphics/Render/GlobalUniforms.cpp:240`), which already
publishes the equivalent gated smoke product,
`fSmokeLightingCombinedMultiplier`.

A third reader, `Water.frag:280`, multiplies the raw multiplier by a
per-fragment result, so it has no product to fold.

The finding is the unmet contract; no GPU cost was measured and none is claimed.

## Design

Recommended, because the multiplier is a local in `PopulateSunAndLighting` and
the smoke product there has the same shape:

1. Move `fLightingWaterReflectedAmount` and `fLightingWaterIntensity` from
   `MainLayout` to `GlobalLayout`, beside `fSmokeLightingCombinedMultiplier`,
   with a comment naming each product, its gate, and its reader.
2. In `PopulateSunAndLighting`, write each as its setting times the local
   multiplier, or 0 when its gate is off. Delete the two writes in
   `RenderLightingMain`.
3. In `WaterReflectionProjection.h`, read the finished amount, keep the early
   return, and drop the multiplier. Both final multiplier settings and the
   amount have a minimum of 0, so the folded value is 0 only where the result
   was already 0.
4. In `Water.frag`, multiply `fDepthAttenuation` by the finished intensity.

Alternative: keep both fields in `MainLayout` and compute the multiplier again
in `RenderLightingMain`. That gives the day-cycle multiplier two owners, so it
is not recommended.

`fLightingTimeOfDayMultiplier` stays published unchanged for `Water.frag:280`.

## Critical files

- `Engine/Data/Shaders/Water/Water.frag`
- `Engine/Data/Shaders/Water/WaterReflectionProjection.h`
- `Engine/Data/Shaders/ShaderMainLayout.h`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Source/Graphics/Render/LightingUniforms.cpp`
- `Engine/Source/Graphics/Render/GlobalUniforms.cpp`

## In scope

- The fields `fLightingWaterReflectedAmount` and `fLightingWaterIntensity`: the
  layout that holds them, their meaning, comments, and writes.
- `fReflectedAmount` and the final return in `ProjectWaterReflection`.
- The `f3WaterLightingScaled` initializer in `Water.frag`.

## Out of scope

- `fLightingTimeOfDayMultiplier` and the `f3WaterAmbient` line that reads it.
- `fDepthAttenuation`, including its duplicate computation of the depth factor
  that `ComposeWaterSpecular` returns.
- Every other water lighting setting, and the wrappers, ranges, and sliders.

## Acceptance criteria

- `WaterReflectionProjection.h` no longer reads `fLightingTimeOfDayMultiplier`,
  and `Water.frag` reads it only for `f3WaterAmbient`.
- Each of the two fields has one writer, which publishes 0 when its gate is off,
  and `ProjectWaterReflection` still returns early at 0.
- The shader export and the client, server, and ModelViewer builds succeed.
- Lights on water and their reflections look unchanged by day and by night, with
  the day and night final multipliers set to different values, and each still
  disappears when its combine setting is off, checked through
  `.agents/references/visual-verification.md`.

## Notes

- Tier 3, trigger: data layout. The change alters the shared CPU/GLSL
  `MainLayout` and `GlobalLayout`.
- The intensity product changes the multiplication order, so its last bits can
  differ. The reflected product keeps its order.
- The hash of the shared layout headers is part of the expected shader pack
  version (`ExpectedShaderManifestVersion`, `Common/DataFile.h`), so shader
  packs must be re-exported; no version constant needs a manual bump.
- Mapped layouts are write-only, and nothing in the Main pass may write
  `GlobalLayout` (`Engine/Source/Graphics/Render/AGENTS.md`
  `## Ordering and Publication`).
- Client rendering only; no simulation, CRC, wire, save, or replay exposure.
