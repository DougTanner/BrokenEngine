<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T00:04:53.917Z","dependsOn":[],"tier":1} -->
# Fix Stale Water Skybox Sun Bias Comments

## Context

Three comments describe how `GlobalLayout.f4WaterBiasedSunNormal` is built, and
all three name an operand `fLightingWaterSkyboxSunBias` that exists nowhere in
the repository (no layout field, tunable, or local carries that name):

- `Engine/Data/Shaders/ShaderGlobalLayout.h` — the `f4WaterBiasedSunNormal`
  field comment: `normalize((0,0,fLightingWaterSkyboxSunBias) + f4SunMoonNormal)
  (Water.frag skybox specular); w unused`.
- `Engine/Data/Shaders/Water/WaterSpecular.h` — the comment above
  `vec3 f3BiasedSunNormal = globalLayout.f4WaterBiasedSunNormal.xyz;`:
  `f4WaterBiasedSunNormal = normalize((0,0,fLightingWaterSkyboxSunBias) +
  f4SunMoonNormal), folded CPU-side.`
- `Engine/Source/Graphics/Render/LightingUniforms.cpp` — the comment above the
  `rMainLayout.fLightingWaterSkyboxNormalBlendWave` store in
  `RenderLightingMain`: `GlobalUniforms folds
  fLightingWaterSkyboxSunBias into globalLayout.f4WaterBiasedSunNormal.`

The populator is `PopulateSunMoonDirection` in
`Engine/Source/Graphics/Render/GlobalUniforms.cpp`. It computes a local
`fSunBias` as the noon-percent blend of two tunables,
`gLightingWaterSkyboxSunBiasSunrise` and `gLightingWaterSkyboxSunBiasNoon`
(`Engine/Source/Ui/WaterWrappersBase.h`), then stores
`common::LerpDirection(vecSunMoonNormal, +Z, fSunBias / (1.0f + fSunBias))`.
So the comments name a single bias value that is really a time-of-day blend of
two tunables, and none of them points at the code that computes it.

The math in the comments is not wrong: `common::LerpDirection`
(`Common/Math/MathUtils.cpp`) is a normalized linear interpolation, so with
`t = b / (1 + b)` it gives `normalize(n / (1 + b) + b * up / (1 + b))`, which
is `normalize(n + b * up)` for every `b > -1`; both tunables have a minimum of
0. The defect is only the nonexistent operand name and the missing
time-of-day blend.

Origin: found during `/plan-alternatives` research for the water-layout
extraction out of `ShaderGlobalLayout.h`. All three comments read the same at
commit `db57c4e30b677a26eb97c861e1e5ee8e8d114956`, before that change, so this
is pre-existing debt that change did not touch. That change was limited to the
layout move by user choice, and the comment fix was filed here as a follow-up.

## Design

Rewrite the three comments so the operand names match the populator code. Keep
the `Engine/Data/Shaders/AGENTS.md` `## Shared Contract` rule that shared
layout field comments explain why a term was merged CPU-side. This Plan fixes
only the drifted text, not that rule.

Recommendation (the author's, not a binding decision): make the
`ShaderGlobalLayout.h` field comment the single place that states the formula,
in the populator's form, for example
`LerpDirection(f4SunMoonNormal, +Z, b / (1 + b)), b = noon-percent blend of the
Sunrise/Noon water skybox sun-bias tunables (PopulateSunMoonDirection); Water.frag
skybox specular; w unused`. Then cut the other two comments down to pointers
without a formula: `WaterSpecular.h` says the value is folded CPU-side by
`PopulateSunMoonDirection`, and `LightingUniforms.cpp` says the water skybox
sun bias is folded into `globalLayout.f4WaterBiasedSunNormal` by
`GlobalUniforms.cpp`. Rationale: stating the formula once means a later
populator change can make at most one comment stale. Removing the
`LightingUniforms.cpp` comment altogether is a reasonable alternative, because
nothing near it reads the sun bias. Comment wording must follow
`Documents/C++StyleGuide.txt` rule 64.

## Critical files

- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Data/Shaders/Water/WaterSpecular.h`
- `Engine/Source/Graphics/Render/LightingUniforms.cpp`
- `Engine/Source/Graphics/Render/GlobalUniforms.cpp` (read only: the populator)

## In scope

- The `f4WaterBiasedSunNormal` field comment in
  `Engine/Data/Shaders/ShaderGlobalLayout.h`.
- The `f4WaterBiasedSunNormal` comment above `f3BiasedSunNormal` in
  `Engine/Data/Shaders/Water/WaterSpecular.h`.
- The `fLightingWaterSkyboxSunBias` comment in `RenderLightingMain`'s water
  skybox block in `Engine/Source/Graphics/Render/LightingUniforms.cpp`.

## Out of scope

- Any code, field, type, order, or layout change; `PopulateSunMoonDirection`
  and `common::LerpDirection` stay as they are.
- Changing the `Engine/Data/Shaders/AGENTS.md` field-comment rule.
- Other layout field comments, including
  `GlobalLayout.water.fWaterFoamJInverseRange` in
  `Engine/Data/Shaders/ShaderWaterLayout.h`. Its comment
  `1 / (Jstart - min(Jfull, Jstart-0.001))` matches `PopulateWaterFoam`
  (`WaterUniforms.cpp`), which applies the `std::min(..., fJStart - 0.001f)`
  clamp when it computes `fJFull`, before the reciprocal store.
- A repository-wide sweep for other drifted formula comments.

## Acceptance criteria

The diff settles this Plan:

- None of the three comments names `fLightingWaterSkyboxSunBias`, and a
  search of `Engine/` and `Common/` for `fLightingWaterSkyboxSunBias` finds
  nothing.
- Every formula or operand a rewritten comment states matches
  `PopulateSunMoonDirection` in `GlobalUniforms.cpp`.
- Only comment text changes: no change outside `//` comments in the three files.

## Notes

- Risk tier 1, trigger: documentation only. The changes are comments with no
  code, layout, CRC, serialization, shader-binary-semantic, or affinity effect.
- Shader exposure: a comment edit in `ShaderGlobalLayout.h` and
  `WaterSpecular.h` changes shader source bytes only. The SPIR-V and the
  CPU/GLSL layout stay the same. A shader recompile can happen but needs no
  live or visual verification.
- `/next-plan` may claim this Plan before or after the water-layout extraction
  lands. The comment stays in `ShaderGlobalLayout.h` either way, because
  `f4WaterBiasedSunNormal` is not a water-layout field.
