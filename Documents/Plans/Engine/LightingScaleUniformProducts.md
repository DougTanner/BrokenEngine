<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T00:54:24.599Z","dependsOn":[],"tier":3} -->
# Publish finished terrain and object lighting scales from the CPU

## Context

`Engine/Data/Shaders/AGENTS.md` `## Shared Contract` requires products whose
every operand is invocation-invariant to be computed by the Render populators
and read as finished layout fields. Two fragment shaders each compute one such
product per fragment, and no field comment records either as a deliberate
exception:

- `Engine/Data/Shaders/Model/Model.frag:313` —
  `fLightingObjects * fLightingTimeOfDayMultiplier`.
- `Engine/Data/Shaders/Terrain/Terrain.frag:189` —
  `fLightingTerrain * fLightingTimeOfDayMultiplier`.

All three are `GlobalLayout` fields, and each product is the first
multiplication of its expression, so nothing needs reordering.
`fLightingObjects` and `fLightingTerrain` have no other shader reader.
`fLightingTimeOfDayMultiplier` also has readers in the water shaders.

`RenderLightingGlobal`
(`Engine/Source/Graphics/Render/LightingUniforms.cpp:161-162`) writes the two
raw settings. The multiplier is computed later in the same frame, in
`PopulateSunAndLighting`
(`Engine/Source/Graphics/Render/GlobalUniforms.cpp:240`), which already
publishes the equivalent smoke product, `fSmokeLightingCombinedMultiplier`.
`RenderFrameGlobal` calls both functions unconditionally, and is the only caller
of each.

The finding is the unmet contract; no GPU cost was measured and none is claimed.

## Design

Recommended, because it adds no field and follows the smoke product beside it:

1. In `PopulateSunAndLighting`, write `fLightingTerrain` and `fLightingObjects`
   as `gLightingTerrain` and `gLightingObjects` times the local
   `fLightingTimeOfDayMultiplier`. Delete the two writes in
   `RenderLightingGlobal`.
2. In `ShaderGlobalLayout.h`, comment both fields with their product and
   reader. Keep the names: the raw settings are no longer published, so there is
   nothing to tell them apart from.
3. In each shader, drop the `fLightingTimeOfDayMultiplier` factor.

## Critical files

- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Data/Shaders/Model/Model.frag`
- `Engine/Data/Shaders/Terrain/Terrain.frag`
- `Engine/Source/Graphics/Render/GlobalUniforms.cpp`
- `Engine/Source/Graphics/Render/LightingUniforms.cpp`

## In scope

- The meaning and comments of the `GlobalLayout` fields `fLightingTerrain` and
  `fLightingObjects`.
- Their writes in `RenderLightingGlobal` and `PopulateSunAndLighting`.
- The `f3Lighting` initializers at the two shader lines above.

## Out of scope

- `fLightingTimeOfDayMultiplier` itself and its water readers, where it
  multiplies per-fragment values.
- `fLightingObjectsAdd`, `fLightingAddTerrain`, and every other lighting
  expression.
- Settings wrappers, their ranges, and the Tweaks sliders.

## Acceptance criteria

- `Model.frag` and `Terrain.frag` no longer read
  `fLightingTimeOfDayMultiplier`, and each of the two fields has one writer.
- The shader export and the client, server, and ModelViewer builds succeed.
- Light deposits on terrain and on models look unchanged by day and by night,
  with `Lighting Day Final Multiplier` and its night counterpart set to
  different values, checked through
  `.agents/references/visual-verification.md`.

## Notes

- Tier 3, trigger: data layout. The change alters what two fields of the shared
  CPU/GLSL `GlobalLayout` carry.
- The hash of `ShaderGlobalLayout.h` is part of the expected shader pack version
  (`ExpectedShaderManifestVersion`, `Common/DataFile.h`), so shader packs must
  be re-exported; no version constant needs a manual bump.
- Mapped layouts are write-only (`Engine/Source/Graphics/Render/AGENTS.md`
  `## Ordering and Publication`): compute each product from the wrapper and the
  local multiplier, never by reading a published field back.
- Client rendering only; no simulation, CRC, wire, save, or replay exposure.
