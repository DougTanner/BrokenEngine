<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T02:01:06.893Z","dependsOn":[],"tier":3} -->
# Decode sRGB Sky Faces for the Hex Shield

## Context

The hex shield reflects a sky that is too bright, because it samples a sky
cubemap whose colors are still sRGB-encoded and uses them as linear light.

- `ExportTexture::Export` (`DataPacker/Source/ExportJobs/ExportTexture.cpp`,
  lines 125-127) gives a six-face directory cubemap the format
  `VK_FORMAT_BC7_UNORM_BLOCK`. `ExportTexture::ProcessLiveCubemap` (line 256)
  then encodes the 8-bit PNG or JPG faces without converting them, so the pack
  holds sRGB-encoded values in a format the GPU does not decode.
- `Engine/Data/Shaders/Objects/HexShield.frag` (lines 42-44) samples that
  cubemap and mixes the result straight into its output color. The output is
  linear: `HdrResolve.frag` applies the sRGB encoding later. No conversion
  happens in between, which is the root cause.
- `DynamicPipelines::CreatePipelineHexShields`
  (`Engine/Source/Graphics/Managers/DynamicPipelines.cpp`, line 311) binds the
  cubemap from `TextureManager::kRawCubemapCrcs`. The hex shield is the only
  reader of that table's cubemaps.
- `gHexShieldSkyboxTexture` (`Engine/Source/Ui/HexShieldWrappersBase.h`, line
  23) defaults to index 2, which is Skybox in `kpCubemapEnvironments`
  (`Engine/Source/Graphics/Managers/TextureManager.h`), so the fault shows by
  default.
- Only Skybox and Ryfjallet are six-face directories. The other five skies in
  the table are half-float `.ktx` files, already linear, which
  `ExportTexture::ProcessKtxCubemap` packs as `VK_FORMAT_R16G16B16A16_SFLOAT`.
  The Tweaks picker can select any of the seven, so converting every sample in
  the shader would make those five too dark.

The visible change has not been measured. The shader mixes the sky with the
shield color by `fColorMix`; the sandbox's Omnis use 0.85
(`kfHexShieldColorMix`,
`Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisUpdate.cpp`),
so there the sky supplies 15% of the color.

The fault is older than the session that filed this Plan. It was found while
preparing a separate fix for the reflection cubemaps that DataPacker filters
from the same skies, and the user kept it out of that change.

## Design

1. Get the user's answer to `## Unresolved decisions` before editing.
2. Make only the edits listed for that option in `## In scope`.
3. Have the user compare the shields before and after in the game.

Risk trigger: Tier 3, because option 1 changes DataPacker's inputs and exporters
together with the engine's texture table, which are independently owned
subsystems. If the user picks option 2, the change stays inside the engine's
rendering and may be reclassified by `.agents/references/risk-tiers.md`.

Invariants:

- The five `.ktx` skies look the same on the shield as before.
- The order of `kpCubemapEnvironments`, and so the meaning of every sky picker's
  index, does not change.
- Nothing here feeds the simulation, the Frame CRC, the network, saves, or
  replays.

## Unresolved decisions

How should the shield get linear sky colors? The user has not chosen.

1. **Convert both source skies to linear half-float `.ktx` files.** Every sky
   then has one format, and the code that handles six-face directories can go.
   - The repository has no `.ktx` writer, so this needs a one-time conversion
     made outside it.
   - The files grow. At their current face sizes (2048 for Ryfjallet, 1024 for
     Skybox) one mip level is about 201 MB and 50 MB, against about 9 MB and
     7 MB of source pictures now. The unpacked GPU texture grows eightfold from
     BC7. Smaller faces would save space but blur the shield's reflection.
   - The four derived irradiance and reflection cubemaps of these skies are
     regenerated, because their recorded source changes. Rounding to half-float
     can change their pixels slightly.
   - The Skybox pictures are licensed CC BY 3.0, so the author credit in
     `[C]Skybox/LICENSE.md` has to stay with the new file.
2. **Convert in the shield only (recommended).** `HexShield.frag` applies the
   existing `SrgbToLinear` (`Engine/Data/Shaders/ShaderFunctions.h`) when the
   selected sky is a six-face directory. No asset, pack format, or DataPacker
   code changes. The cost is that the raw cubemaps stay in two color encodings,
   so any future shader that reads them must make the same distinction.

Option 2 is the author's recommendation because the shield is the only reader
of these cubemaps, so the larger assets of option 1 would buy no other visible
improvement.

## Critical files

- `Engine/Source/Graphics/Managers/TextureManager.h` (both options)
- Option 1:
  - `Engine/Data/Textures/[C]Ryfjallet/` and `Engine/Data/Textures/[C]Skybox/`
  - `DataPacker/Source/ExportJobs/ExportTexture.cpp` and `ExportTexture.h`
  - `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`
  - `DataPacker/Source/ExportJobs/AGENTS.md`
- Option 2:
  - `Engine/Data/Shaders/Objects/HexShield.frag`
  - `Engine/Data/Shaders/ShaderMainLayout.h`
  - `Engine/Source/Graphics/Render/MainUniforms.cpp`

## In scope

Nothing is edited until the user answers. Then only the chosen option's list:

- Option 1:
  - Replace the two directories with `[C]Ryfjallet.ktx` and `[C]Skybox.ktx`,
    keeping their author and license text, and regenerate their four derived
    cubemaps and `.IblExport` proofs. A directory and a `.ktx` for the same sky
    cannot coexist, because both map to the same derived files.
  - Point the two `rawCrc` entries in `kpCubemapEnvironments` at the new names.
  - Remove the six-face directory handling this leaves unused:
    `ExportTexture::ProcessLiveCubemap` and its dispatch, the directory case for
    `[C]` in `ExportTexture::Handles`, and the directory branches and sRGB
    decode in `ExportCubemapIbl.cpp`; and the sentences about them in
    `DataPacker/Source/ExportJobs/AGENTS.md`.
- Option 2:
  - A member of `CubemapEnvironmentEntry` that marks Ryfjallet and Skybox as
    having an sRGB-encoded raw cubemap.
  - One value in `MainLayout` beside the other hex shield values, written in
    `MainUniforms.cpp` from the entry `gHexShieldSkyboxTexture` selects.
  - In `HexShield.frag`, the conversion of the sampled sky color when that value
    is set.

## Out of scope

- The water and model shaders, and which sky any picker selects by default.
- The shield's own color, color mix, edge, direction, wave, and lighting values.
- The five existing `.ktx` skies and every cubemap derived from them.
- Adding a `.ktx` writer or a conversion script to the repository.

## Acceptance criteria

- The changed targets build. For option 1 the DataPacker export also succeeds,
  and `git status` shows no changed texture or proof other than those of
  Ryfjallet and Skybox.
- With Skybox or Ryfjallet selected, the sky color that `HexShield.frag` mixes
  is the linear value of the source picture's sRGB color.
- With each of the five other skies selected, the shield looks the same as
  before.
- The user approves the shields in the game with the default sky, following
  `.agents/references/visual-verification.md`.

## Notes

- The root cause was confirmed by reading the code. The supplied evidence
  records no live run or harness commands.
- Session worktrees omit `Engine/Data/Textures/`; root `AGENTS.md`
  `## Environment` tells how to restore it. Option 1 needs that, and its derived
  cubemaps depend on the bake host (`DataPacker/Source/AGENTS.md`
  `## Design Patterns`), so bake them on the machine that baked the current
  ones.
