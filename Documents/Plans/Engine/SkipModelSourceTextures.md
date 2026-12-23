<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T21:43:07.662Z","dependsOn":[],"tier":2} -->
# Stop Packing Model Source Pictures as Separate Textures

## Context

DataPacker packs the source pictures of each model twice: once as the encoded
textures the model draws with, and once as ordinary textures that nothing uses.

- `DiscoverExportJobsAndAggregateDirty` (`DataPacker/Source/Main.cpp`, lines
  374-385) walks the input directories recursively and creates a texture job for
  every entry `ExportTexture::Handles` accepts.
- `ExportTexture::Handles` (`DataPacker/Source/ExportJobs/ExportTexture.cpp`,
  lines 6-17) accepts every entry without a `[C]` tag whose extension is in
  `kpExtensions`. That list holds both the picture formats (`.png`, `.tga`,
  `.jpg`, `.ktx`) and the encoded formats DataPacker writes. A model's source
  picture therefore becomes a texture of its own. This is the root cause.
- `ExportScene` reads those pictures itself and writes each one it uses as an
  encoded `<scene>.Texture<n>.<BCn>` file beside the scene. The scene chunk
  stores only the path CRCs of those encoded files (`ExportScene::MainExport`,
  `DataPacker/Source/ExportJobs/ExportScene.cpp`, line 1019), so the separate
  source picture textures are not needed to draw a model.

Measured in the BrokenEngineSandbox texture pack exported at commit
`8ab1c15bd`, which has 721 chunks and 2,442,468,464 bytes:

| Chunks from `Projects/BrokenEngineSandbox/Data/Models/` | Count | Bytes |
|---|---|---|
| Source pictures, all `.png` | 109 | 785,620,656 (32%) |
| Encoded scene textures | 108 | 386,201,248 |

Nothing uses the 109 source picture chunks:

- The exported Scene pack holds the CRCs of all 108 encoded files and of none of
  the 109 source pictures. The Model, Islands, HitShape, Raw and Shader packs
  hold none of them either.
- No C++ source names a generated constant of a picture under `Models`. Every
  picture constant the code names begins with `kTextures`.
- `TextureManager` still creates one deferred texture entry and one descriptor
  slot for each of them, because it does so for every texture chunk in the pack
  (`Engine/Source/Graphics/Managers/TextureManager.cpp`, lines 161-192).

The fault was found while preparing another change to which textures DataPacker
packs. It is older than that change and outside its scope.

## Design

In `ExportTexture::Handles`, return `std::nullopt` for an entry without its own
`[C]` tag when its path has a `Models` component and its extension is a picture
format (`.png`, `.tga`, `.jpg` or `.ktx`). The encoded formats must still be
accepted there, because the scene chunks refer to them.

The author recommends the `Models` path component for these reasons:

- Every tracked scene source is under a `Data/Models/` directory, and no picture
  the code names is.
- DataPacker already routes by path component: `ExportRaw::Handles` tests `Raw`
  and `ExportScene::Handles` tests `Intermediates`.
- Skipping only the pictures a scene refers to would need each scene decoded
  during discovery, and would keep packing pictures no scene uses.

If a later game names the constant of a picture under `Models`, the build fails
because the constant does not exist, so the rule cannot hide a missing texture.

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

- `ExportTexture::Handles`: the test for source pictures under `Models`.
- `DataPacker/Source/ExportJobs/AGENTS.md` `## Matching and Routing`: words that
  say source pictures under a `Models` directory are packed only through their
  scene.

## Out of scope

- `ExportScene`, its encoded texture files, and its `.PreExport` proofs.
- `[C]` cubemap routing.
- Moving, renaming or deleting any source picture.
- Any other unused texture in the pack, such as unused pictures under
  `Engine/Data/Textures/`.

## Acceptance criteria

- DataPacker, and the BrokenEngineSandbox client and server, build, and the
  data export succeeds.
- Compared with an export of the same inputs without the change, the texture
  manifest lacks exactly the entries of the `.png`, `.tga`, `.jpg` and `.ktx`
  files under a `Models` directory, 109 at commit `8ab1c15bd`. Every other entry
  keeps its path CRC and content CRC.
- Every texture CRC stored in a scene chunk is still in the texture manifest.

## Notes

- The root cause was confirmed by reading the code, and the counts and sizes
  come from the manifest and generated header of an exported pack. No live run
  is needed to settle the criteria.
- The exported `Texture.manifest` is a 32-byte header with the entry count at
  byte 16, then 32-byte entries with the path CRC at byte 0, the size at byte 16
  and the content CRC at byte 24 (`common::ChunkLocation`,
  `Common/DataFile.h`). `Texture.h` maps each path CRC to its name.
- Keep an export made before the edit, so that the two manifests can be
  compared.
