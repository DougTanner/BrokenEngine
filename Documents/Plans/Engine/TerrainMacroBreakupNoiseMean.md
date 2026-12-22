<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:07:35.732Z","dependsOn":[],"tier":3} -->
# Center terrain macro breakup on the selected noise texture's mean

## Context

Terrain macro breakup varies the baked vegetation color with a noise texture.
The comment in `ApplyTerrainVegetationDetail`
(`Engine/Data/Shaders/Terrain/TerrainMaterial.h:109`) says it modulates around
1.0 without darkening the baked color. That holds only for the default texture:

- `TerrainMaterial.h:110` fixes `kfNoiseMean` at `0.29446f`, the mean of
  `[BC4]Noise.png`, and line 113 subtracts it from the noise height.
- The Tweaks picker "Terrain Macro Breakup Noise Texture"
  (`TweaksScreenTerrain.cpp:61`) offers all ten entries of
  `TextureManager::kpNoiseTextureNames`, and `PopulateTerrainParameters`
  (`GlobalUniforms.cpp:349`) publishes the index of whichever is selected.
- The other nine textures have higher means, so selecting one brightens the
  vegetation overall instead of only varying it.

Full-image means of the source textures (0 to 1, R = G = B), in
`TextureManager::kpNoiseTextureCrcs` order:

| Picker name | Source texture | Mean |
|---|---|---|
| Noise | `[BC4]Noise.png` | 0.29431 |
| Glass | `[BC4]tex_glass_0001_MK.jpg` | 0.48392 |
| Swirl | `[BC4]tex_swirl_0002_MK.jpg` | 0.49124 |
| Cellular | `[BC4]NoiseCellular.png` | 0.47688 |
| Wispy | `[BC4]NoiseWispy.png` | 0.37464 |
| Turbulent | `[BC4]NoiseTurbulent.png` | 0.47489 |
| Ridged | `[BC4]NoiseRidged.png` | 0.34756 |
| Curled | `[BC4]NoiseCurled.png` | 0.34466 |
| Layered | `[BC4]NoiseLayered.png` | 0.44019 |
| Fine Grain | `[BC4]NoiseFineGrain.png` | 0.46453 |

With line 113's formula, the default `gTerrainMacroBreakupBlend`, and full
vegetation coverage, these means give an average brightening from about 4.5%
(Curled) to 17.5% (Swirl) where the framing multiplier is 1, and from about 1.2%
to 4.6% at its default low end. These figures are computed from the means, not
measured on screen.

The four terrain detail layers already avoid this: each picker entry carries its
own mean (`TerrainStyleEntry::f3MeanColor`), which `PopulateTerrainParameters`
publishes with the texture index.

The fault was found by a review of `Engine/Data/Shaders/Terrain` that changed no
files, and predates it.

## Design

Recommended, because it follows the detail layers' pattern and leaves the shared
noise list's type alone:

1. In `TextureManager.h`, add a `float` array of means beside
   `kpNoiseTextureNames`, in `kpNoiseTextureCrcs` order, with a `static_assert`
   that its size matches, as the names array has. Use the table's values, except
   the first entry, which keeps the shader's current `0.29446f` so the default
   look does not change. Comment that the values are UNORM means which keep
   terrain macro breakup neutral at 1.0.
2. In `ShaderGlobalLayout.h`, add one `float` field for the selected noise
   texture's mean directly after `uiTerrainNoiseTextureIndex`, with a comment.
3. In `PopulateTerrainParameters`, read the picker index once and publish both
   the texture index and the mean from it.
4. In `ApplyTerrainVegetationDetail`, subtract the new field, and remove
   `kfNoiseMean` and its comment.

A parallel array is preferred over turning the noise list into a struct because
the water color, foam breakup, smoke, and wind pickers all use
`kpNoiseTextureCrcs` directly and need no mean.

## Critical files

- `Engine/Source/Graphics/Managers/TextureManager.h`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Source/Graphics/Render/GlobalUniforms.cpp`
- `Engine/Data/Shaders/Terrain/TerrainMaterial.h`

## In scope

- `TextureManager`: the new array of noise means and its `static_assert`, beside
  `kpNoiseTextureNames`.
- `GlobalLayout`: the one new field.
- `PopulateTerrainParameters`: the `uiTerrainNoiseTextureIndex` write and the new
  field's write.
- `ApplyTerrainVegetationDetail`: `kfNoiseMean`, its comment, and the
  `fMacroModulation` expression.

## Out of scope

- `kpNoiseTextureCrcs`, `kpNoiseTextureNames`, and every other user of them:
  water color noise, foam breakup, smoke spread, and wind spread.
- `VegetationNoiseHeight`, the canopy normal, the vegetation mask sharpening,
  and `Terrain.frag`, which use the raw noise height.
- The noise textures, their contrast, and all macro breakup settings and
  defaults.
- The rock, beach, grass, and soil detail layers.

## Acceptance criteria

- `kfNoiseMean` no longer appears under `Engine/`, and the macro modulation
  subtracts the published mean.
- The array holds ten values in `kpNoiseTextureCrcs` order: `0.29446f` first,
  then the table's nine other values.
- The published texture index and mean come from the same picker index read.
- The shader export and the client, server, and ModelViewer builds succeed.
- The user confirms, following `.agents/references/visual-verification.md`, that
  terrain with the default "Noise" texture looks unchanged, and that switching
  "Terrain Macro Breakup Noise Texture" to Swirl or Glass changes the pattern on
  vegetation without brightening it overall. Judge this on flat vegetation away
  from rock and beach, whose edges still shift with the raw noise height.

## Notes

- Tier 3, trigger: data layout. The change adds a field to the shared CPU/GLSL
  `GlobalLayout`.
- The hash of `ShaderGlobalLayout.h` is part of the expected shader pack version
  (`ExpectedShaderManifestVersion`, `Common/DataFile.h`), so shader packs must be
  re-exported; no version constant needs a manual bump.
- Client rendering only; no simulation, CRC, wire, save, or replay exposure.
- The supplied evidence records no live game run or harness commands.
