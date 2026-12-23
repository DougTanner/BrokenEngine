<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T02:43:30.028Z","dependsOn":[],"tier":3} -->
# Publish finished model lighting products from the CPU

## Context

`Engine/Data/Shaders/AGENTS.md` `## Shared Contract` requires products whose
every operand is invocation-invariant to be computed by the Render populators
and read as finished layout fields. `Engine/Data/Shaders/Model/Model.frag`
computes two such products per fragment, and no field comment records either as
a deliberate exception:

- Line 340 multiplies `mainLayout.fPbrLighting` by
  `mainLayout.fPbrDayBrightness`. No other shader line reads either field.
- Line 295 multiplies `mainLayout.fPbrAmbient` by `f3AmbientColor`, a local
  alias (line 257) of `globalLayout.f4AmbientColor.rgb`, before the per-fragment
  shadow term. No other shader line reads `fPbrAmbient` or uses the alias.

Each product is the first multiplication of its expression, so nothing needs
reordering.

`RenderLightingMain`
(`Engine/Source/Graphics/Render/LightingUniforms.cpp:298-299`, `:312`) writes
the three `MainLayout` fields from `gPbrDayBrightness`, `gPbrIblAmbient`, and
`gPbrLighting`. `PopulateDayCycleColors`
(`Engine/Source/Graphics/Render/GlobalUniforms.cpp:154`) writes
`f4AmbientColor`, and already folds other model lighting settings into
`GlobalLayout` products there.

The finding is the unmet contract; no GPU cost was measured and none is claimed.

## Design

Recommended, because each product then has one writer beside its operands:

1. In `RenderLightingMain`, write `fPbrLighting` as `gPbrLighting` times
   `gPbrDayBrightness`. Delete the `fPbrDayBrightness` field and its write.
   Keep the `fPbrLighting` name: ModelViewer sets that field to 0 after
   `RenderLightingMain` when it draws models over the world
   (`Projects/ModelViewer/Source/ModelViewerApplication.cpp:501`), which still
   turns the term off.
2. In `PopulateDayCycleColors`, beside `f4WaterAmbientFloor`, publish one new
   `GlobalLayout` `vec4`, the local ambient color scaled by `gPbrIblAmbient`.
   Delete the `MainLayout` field `fPbrAmbient` and its write. The product goes
   in Global because the ambient color is computed there.
3. In `Model.frag`, read the finished fields and delete the `f3AmbientColor`
   alias.
4. Comment both product fields with their operands and reader. Three comments
   name the deleted `fPbrDayBrightness` field: `Model.frag:254`,
   `ShaderGlobalLayout.h:106-107`, and `GlobalUniforms.cpp:190`. Name the
   `gPbrDayBrightness` setting there instead.

`f4AmbientColor` stays published unchanged, because `Water.frag:198` reads it on
its own.

## Critical files

- `Engine/Data/Shaders/Model/Model.frag`
- `Engine/Data/Shaders/ShaderMainLayout.h`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Source/Graphics/Render/LightingUniforms.cpp`
- `Engine/Source/Graphics/Render/GlobalUniforms.cpp`

## In scope

- The `MainLayout` fields `fPbrLighting`, `fPbrDayBrightness`, and
  `fPbrAmbient`, and their writes in `RenderLightingMain`.
- One new `GlobalLayout` field and its write in `PopulateDayCycleColors`.
- In `Model.frag`, the `f3AmbientColor` alias, the `f3IblDiffuse` scale, and the
  directional lighting term.
- The comments that name `fPbrDayBrightness`.

## Out of scope

- `f4AmbientColor` and its water reader.
- The other model lighting settings and the powers applied to them.
- ModelViewer's overrides of `MainLayout`.
- Settings wrappers, their ranges, and the Tweaks and ModelViewer sliders.

## Acceptance criteria

- `Model.frag` holds neither product, and `fPbrDayBrightness` and `fPbrAmbient`
  no longer appear under `Engine/` or `Projects/`.
- `Water.frag` still reads `f4AmbientColor`, whose write is unchanged.
- The shader export and the client, server, and ModelViewer builds succeed.
- Models look unchanged by day and by night, and in ModelViewer with and without
  the world shown, checked through
  `.agents/references/visual-verification.md`.

## Notes

- Tier 3, trigger: data layout. The change alters the shared CPU/GLSL
  `MainLayout` and `GlobalLayout`.
- The hash of the shared layout headers is part of the expected shader pack
  version (`ExpectedShaderManifestVersion`, `Common/DataFile.h`), so shader
  packs must be re-exported; no version constant needs a manual bump.
- Mapped layouts are write-only (`Engine/Source/Graphics/Render/AGENTS.md`
  `## Ordering and Publication`): compute each product from the wrappers and CPU
  locals, never by reading a published field back.
- Client rendering only; no simulation, CRC, wire, save, or replay exposure.
