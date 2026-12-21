<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T22:15:24.025Z","dependsOn":[],"tier":3} -->
# Decode sRGB Faces for Prefiltered Reflection Cubemaps

## Context

Two of the engine's skies reflect too brightly because DataPacker filters their
reflection cubemaps without first decoding the source pictures from sRGB to
linear.

- Each sky under `Engine/Data/Textures/` gets two derived half-float cubemaps:
  `_Irradiance` (diffuse light) and `_Prefiltered` (reflections). Shaders sample
  both as linear light.
- `LoadCubemapSourceImage` (`DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`,
  line 263) loads a six-face directory's 8-bit pictures with
  `cmft::imageLoadStb`, which scales them to floats but does not decode sRGB.
  `RunIblCubemapPass` (line 344) decodes them with `LinearizeSrgbRgba32f` only
  when its `bLinearizeSrgbFaces` argument is true (line 416).
- `GenerateIrradianceCubemaps` passes `true` (line 488).
  `GeneratePreFilteredCubemaps` passes `false` (line 575). That `false` is the
  root cause.
- Only the two six-face directories are affected: `[C]Ryfjallet/` and
  `[C]Skybox/`. Every other sky is a half-float `.ktx`, which is already linear
  and which the decode step skips.
- Measured mean RGB of the Ryfjallet +y face: packed reflection
  0.386 0.466 0.670; source picture without decoding 0.386 0.466 0.670; source
  picture decoded 0.216 0.261 0.442. Skybox also matches its undecoded values.
  For the Kloofendal Puresky `.ktx`, source and packed means are equal, as they
  should be.
- The tracked proofs agree: `[C]Ryfjallet_Irradiance`'s `.IblExport` file holds
  `"inputColorSpace":"srgb"` and `[C]Ryfjallet_Prefiltered`'s does not.

Where it shows:

- **Water, by default.** `gWaterSkyboxTexture`
  (`Engine/Source/Ui/WaterWrappersBase.h`) defaults to index 1, which is
  Ryfjallet in `kpCubemapEnvironments`
  (`Engine/Source/Graphics/Managers/TextureManager.h`). `ComposeWaterSpecular`
  (`Engine/Data/Shaders/Water/WaterSpecular.h`) samples its reflection cubemap,
  and `Water.frag` uses the result for the sun and moon reflection and for the
  ambient floor of the water color.
- **Models, only when picked.** `gPbrIblPrefilteredTexture`
  (`Engine/Source/Ui/PbrWrappersBase.h`) defaults to Kloofendal Puresky, so
  models show the fault only after Ryfjallet or Skybox is selected in Tweaks.

The fault predates this Plan's session and was found while diagnosing an
unrelated color question; no acceptance criterion of that work depends on it.
No source comment or document found gives a reason for the two passes to differ.

## Design

1. Decode directory faces in both passes. Once both pass `true`, the
   `bLinearizeSrgbFaces` parameter has one value, so the recommendation is to
   remove it from `GetCubemapSourceProof` and `RunIblCubemapPass`: a directory
   source always records `inputColorSpace` and is always linearized, and a
   `.ktx` source never is.
2. Leave `kiCubemapIblFingerprintVersion` alone. The new `inputColorSpace` entry
   already makes the two wrong outputs stale, while a version bump would also
   rerun the slow filtering for every correct sky.
3. Run DataPacker to regenerate the two reflection cubemaps and their proofs,
   and land them with the code. Session worktrees omit
   `Engine/Data/Textures/`, so restore it first as root `AGENTS.md`
   `## Environment` directs. The bytes depend on the bake host
   (`DataPacker/Source/AGENTS.md` `## Design Patterns`), so generate them on the
   machine that baked the current ones.
4. Correct the text that describes the two passes as different: the comment
   above `LinearizeSrgbRgba32f`, and the directory-face color sentence in
   `DataPacker/Source/ExportJobs/AGENTS.md` `## Cubemap Pre-pass`.
5. Apply the user's answer to `## Unresolved decisions`.

Risk trigger: Tier 3, because the change can span independently owned
subsystems, DataPacker's cubemap export and the engine's water tuning. If the
user picks option 1 below, the change stays inside DataPacker and its outputs,
and may be reclassified as Tier 2.

Invariants:

- No chunk layout, texture format, face order, mip count, or texture CRC name
  changes; only pixel values in two cubemaps do.
- Nothing here feeds the simulation, the Frame CRC, the network, saves, or
  replays.

## Unresolved decisions

The default water was tuned against the too-bright Ryfjallet reflection, so the
fix darkens the water's reflections in the game. How should the water look
afterward?

1. **Fix the cubemap and keep the water tuning (recommended).** The smallest
   change, and the only one whose result is purely the correct data. The water's
   sky reflection becomes darker and more contrasty. The user checks it in the
   game before landing and can still switch to option 2.
2. **Fix the cubemap and raise the default of `gLightingWaterSkyboxIntensity`**
   until the user is satisfied with the reflection brightness. This keeps the
   water closer to its current look, but cannot match it exactly: decoding
   darkens dim colors more than bright ones, and the slider does not affect the
   ambient floor in `Water.frag`.
3. **Leave the export as it is.** The water does not change, but Ryfjallet and
   Skybox stay too bright wherever they are used. This rejects the Plan.

## Critical files

- `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`
- `Engine/Data/Textures/[C]Ryfjallet_Prefiltered.R16G16B16A16_SFLOAT` and its
  `.IblExport` proof
- `Engine/Data/Textures/[C]Skybox_Prefiltered.R16G16B16A16_SFLOAT` and its
  `.IblExport` proof
- `Engine/Source/Ui/WaterWrappersBase.h` (option 2 only)

## In scope

- `ExportCubemapIbl.cpp`: `GeneratePreFilteredCubemaps`,
  `GenerateIrradianceCubemaps`, `RunIblCubemapPass`, `GetCubemapSourceProof`,
  and the comment above `LinearizeSrgbRgba32f`, only to make both passes decode
  directory faces.
- The directory-face color sentence in `DataPacker/Source/ExportJobs/AGENTS.md`
  `## Cubemap Pre-pass`.
- The four regenerated Ryfjallet and Skybox reflection files listed above.
- The default value of `gLightingWaterSkyboxIntensity`, and its range if the
  chosen value needs it, only if the user picks option 2.

## Out of scope

- The irradiance cubemaps, every `.ktx` sky, and the source pictures.
- The raw cubemap export (`ExportTexture::ProcessLiveCubemap`) and the hex
  shield shader that reads a sky cubemap.
- Shader changes, which sky each picker selects by default, and every other
  water or model lighting value.
- The filter settings, the intermediate file format, and
  `kiCubemapIblFingerprintVersion`.

## Acceptance criteria

- DataPacker builds, and its export succeeds and regenerates exactly the four
  Ryfjallet and Skybox reflection files under `Engine/Data/Textures/`; `git
  status` shows no other changed texture or proof.
- Both regenerated proofs hold `"inputColorSpace":"srgb"`, and a second export
  regenerates no cubemap.
- The mean RGB of the largest mip of the Ryfjallet reflection's +y face is close
  to the decoded source mean, 0.216 0.261 0.442, and no longer to the undecoded
  0.386 0.466 0.670. The Skybox reflection likewise matches its decoded source.
- The user approves the default water's reflections in the game, following
  `.agents/references/visual-verification.md`.

## Notes

- The measured means came from reading the packed and source pixels directly.
  The supplied evidence records no live game run or harness commands.
