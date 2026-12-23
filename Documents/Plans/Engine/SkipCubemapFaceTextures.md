<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T18:44:34.420Z","dependsOn":[],"tier":2} -->
# Stop Packing Cubemap Faces as Separate Textures

## Context

DataPacker packs each picture inside a six-face sky directory twice: once as a
face of the cubemap, and once as an ordinary texture that nothing uses.

- `DiscoverExportJobsAndAggregateDirty` (`DataPacker/Source/Main.cpp`, lines
  376-384) walks the input directories recursively and creates a texture job for
  every entry `ExportTexture::Handles` accepts. It visits the pictures inside a
  `[C]` directory as well as the directory itself.
- `ExportTexture::Handles` (`DataPacker/Source/ExportJobs/ExportTexture.cpp`,
  lines 6-17) looks for the `[C]` tag with `HasCubemapTag`
  (`DataPacker/Source/ExportJobs/Texture/Texture.h`, lines 99-102), which tests
  only the entry's own file name. The directory matches and becomes a cubemap.
  A face such as `px.png` does not match, so its extension alone makes it an
  ordinary texture. This is the root cause.
- `ExportTexture::ProcessLiveCubemap` reads the six faces from the directory
  itself, so the cubemap does not need the separate face textures.

Twelve pictures are affected: the six in `Engine/Data/Textures/[C]Ryfjallet/`
and the six in `Engine/Data/Textures/[C]Skybox/`. In a BrokenEngineSandbox
texture pack of 721 chunks and 2,442,468,464 bytes, they take 85,388,752 bytes,
about 3.5%. Each is an uncompressed-format (`VK_FORMAT_R8G8B8A8_UNORM`) image
with mips.

No source code or shader names the generated constants of these twelve
(`kTexturesCRyfjalletposxjpgCrc`, `kTexturesCSkyboxpxpngCrc`, and so on). The
only users of the two directories are the `rawCrc` entries in
`kpCubemapEnvironments` (`Engine/Source/Graphics/Managers/TextureManager.h`,
lines 284 and 290), which name the cubemap chunks.

The fault was found while preparing a change to how sky cubemaps are packed. It
is older than that change and outside its scope.

## Design

In `ExportTexture::Handles`, after the existing `[C]` test on the entry itself,
return `std::nullopt` when `HasCubemapTag` is true for the entry's
`parent_path()`. The order keeps every entry that carries the tag itself on its
current route.

The author recommends this over a list of face file names, because the parent's
tag already says what the pictures are and a name list would be a third copy of
the face names.

`ExportTexture::kiVersion` needs no bump, because no remaining chunk's bytes
change. `DiscoverExportJobsAndAggregateDirty` already compares the jobs' path
CRCs with the published manifest, so the smaller set rebuilds the pack from
cached chunks.

Risk trigger: Tier 2, because it changes which assets DataPacker writes to the
texture pack, which is tool behavior inside one subsystem. No chunk layout,
simulation, Frame CRC, network, save, or replay data changes.

## Critical files

- `DataPacker/Source/ExportJobs/ExportTexture.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`

## In scope

- `ExportTexture::Handles`: the parent-directory test.
- `DataPacker/Source/ExportJobs/AGENTS.md` `## Matching and Routing`: the words
  about `[C]` routing, so they say that pictures inside a `[C]` directory are
  packed only as its faces.

## Out of scope

- `HasCubemapTag` itself and its use in `ExportCubemapIbl.cpp`.
- How cubemaps are encoded, and the irradiance and prefiltered cubemaps.
- The source pictures and which skies the engine offers.
- Any other unused texture in the pack.

## Acceptance criteria

- DataPacker, and the BrokenEngineSandbox client and server, build, and the
  data export succeeds.
- The generated `Texture.h` has no constant for any of the twelve pictures and
  still has `kTexturesCRyfjalletCrc` and `kTexturesCSkyboxCrc`.
- Compared with an export of the same inputs without the change, the texture
  manifest lacks exactly those twelve entries, and every other entry keeps its
  path CRC and content CRC.

## Notes

- The root cause was confirmed by reading the code, and the sizes come from
  listing the chunks of an exported pack. No live run is needed to settle the
  criteria.
- Session worktrees omit `Engine/Data/Textures/`; root `AGENTS.md`
  `## Environment` tells how a data export gets it.
