<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:40:19.140Z","dependsOn":[],"tier":3} -->
# Publish the smoke spread's uniform-only products from the CPU

## Context

`Engine/Data/Shaders/AGENTS.md` `## Shared Contract` requires products whose
every operand is invocation-invariant to be computed by the Render populators
and read as finished layout fields, with field comments naming operands left
raw on purpose. `SmokeSpread`
(`Engine/Data/Shaders/Smoke/SmokeSpreadCommon.h`), which both smoke spread
passes call, computes two such products per invocation:

- `:16` — `fSmokeWindNoiseScale * fNoiseScale`. The callers pass only
  `fSmokeNoiseScaleOne` (`SmokeSpreadOne.comp:65`) or `fSmokeNoiseScaleTwo`
  (`SmokeSpreadTwo.comp:74`).
- `:37` — `fStepCount * fWindDisplacementNoiseScale`, both `GlobalLayout`
  fields.

No field comment in `ShaderGlobalLayout.h` and no smoke document records either
as a deliberate exception. `fSmokeWindNoiseScale` and
`fWindDisplacementNoiseScale` have no other shader reader. The finding is the
unmet contract; no GPU cost was measured and none is claimed.

## Design

Recommended, because it replaces two raw scalars with three finished ones and
needs no new CPU state:

1. In `ShaderGlobalLayout.h`, replace `fSmokeWindNoiseScale` with one finished
   wind-noise scale per pass, and `fWindDisplacementNoiseScale` with the
   displacement scale already multiplied by the step count, placed beside
   `fSmokeStepCount` because the smoke populator writes it. Comment each with
   its product.
2. In `RenderSmokeGlobal`, publish the two wind-noise products from the settings
   wrappers. In `PublishSmokeStep`, publish the displacement product from
   `iStepCount` and `gWindDisplacementNoiseScale`; every exit of
   `RenderSmokeGlobal` reaches it through `PublishSmoke`. Remove the
   `fWindDisplacementNoiseScale` write from `RenderWindGlobal`.
3. Pass each caller's finished wind-noise scale to `SmokeSpread` as a new
   parameter, and read the finished displacement scale there.

## Critical files

- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Data/Shaders/Smoke/SmokeSpreadCommon.h`
- `Engine/Data/Shaders/Smoke/SmokeSpreadOne.comp`
- `Engine/Data/Shaders/Smoke/SmokeSpreadTwo.comp`
- `Engine/Source/Graphics/Render/SmokeUniforms.cpp`
- `Engine/Source/Graphics/Render/WindUniforms.cpp`

## In scope

- The `GlobalLayout` fields `fSmokeWindNoiseScale` and
  `fWindDisplacementNoiseScale` and their three replacements.
- `SmokeSpread`'s signature, its wind-noise sample coordinate, and its
  `f2WindDisplacement` expression; the `SmokeSpread` call in each spread shader.
- The writes of those fields in `RenderSmokeGlobal`, `PublishSmokeStep`, and
  `RenderWindGlobal`.

## Out of scope

- `fSmokeNoiseScaleOne`, `fSmokeNoiseScaleTwo`, and `fSmokeStepCount`, which
  stay raw: they also multiply per-invocation values (swirl noise, advection,
  curl) or bound the edge-decay loop.
- Any other smoke or wind expression, including ones that would need their
  multiplications reordered to expose a uniform product.
- Settings wrappers, their ranges, and the Tweaks sliders.

## Acceptance criteria

- `SmokeSpread` and both spread shaders contain no product whose operands are
  all `GlobalLayout` fields.
- The identifiers `fSmokeWindNoiseScale` and `fWindDisplacementNoiseScale` no
  longer appear under `Engine/`.
- The shader export and the client, server, and ModelViewer builds succeed.
- Smoke looks unchanged in wind, at an update cadence of 1 and above 1, checked
  through `.agents/references/visual-verification.md`.

## Notes

- Tier 3, trigger: data layout. The change alters the shared CPU/GLSL
  `GlobalLayout`.
- The hash of `ShaderGlobalLayout.h` is part of the expected shader pack
  version (`ExpectedShaderManifestVersion`, `Common/DataFile.h`), so shader
  packs must be re-exported; no version constant needs a manual bump.
- Mapped layouts are write-only
  (`Engine/Source/Graphics/Render/AGENTS.md` `## Ordering and Publication`):
  compute each product from the wrappers and `iStepCount`, never by reading a
  published field back.
- Client rendering only; no simulation, CRC, wire, save, or replay exposure.
