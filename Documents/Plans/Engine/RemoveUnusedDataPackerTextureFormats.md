<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-19T14:06:13.688Z","dependsOn":[],"tier":2} -->
# Remove unused BC5 decode and R16_UNORM support from DataPacker

## Context

DataPacker's texture code carries two format branches that nothing reaches.

BC5 decode: `DecodeBcnToRgba8`
(`DataPacker/Source/ExportJobs/Texture/Texture.cpp:794-885`) has one caller,
`DecodeIslandTextureMip2` (`DataPacker/Source/ExportJobs/ExportIsland.cpp:118`),
which `BuildIslandThumbnail` calls only with BC7 and BC4
(`ExportIsland.cpp:130-131`). The `VK_FORMAT_BC5_UNORM_BLOCK` case
(`Texture.cpp:835-844`) is therefore dead. The comment at `Texture.h:92` and
`DataPacker/Source/ExportJobs/Texture/AGENTS.md:33` still name it. BC5 encoding
is a separate, live path: scene and island normal textures use it.

`.R16_UNORM` intermediates: nothing writes one and no such file exists.

- `Texture::Save` has two callers. `PublishedIslandBake.cpp` passes BC4, BC5, or
  BC7, and `ExportScene.cpp:717` passes the format its decoders chose, which is
  BC4, BC5, or BC7 (`GltfSceneDecoder.cpp:81-89`,
  `AssimpSceneDecoder.cpp:264-268`).
- `ExportTexture::Export` resolves `VK_FORMAT_R16_UNORM` only from the
  `.R16_UNORM` file extension (`ExportTexture.cpp:113-116`), and such a file goes
  to `ProcessRawTexture`, which never encodes. So the `ToR16` case in
  `Texture::Export` (`Texture.cpp:645-647`) has no caller.
- No tracked file has that extension, and neither did any file under the data
  trees of the primary checkout, private project clones included, when this Plan
  was written.

`ToR16` (`Texture.cpp:573-601`) is also the only user of
`common::FloatToUnsignedNormalizedInteger` (`Common/Math/MathUtils.h:158-172`),
so removing it leaves that template unused.

Originating gap: proven out-of-scope residuals of the change that removed the
last caller decoding BC5. The R16 branch was already unused before that change.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it). Both removals are one Plan because they share the same cause (a
format branch with no producer or caller), the same files, and the same proof
that output does not change.

1. Delete the BC5 case of `DecodeBcnToRgba8`. A BC5 request then reaches the
   existing `default` assert. Keep the `DecodeBc4Channel` lambda as it is, for
   the BC4 case.
2. Delete `.R16_UNORM` from `TextureIntermediateSuffix`, from
   `ExportTexture::Handles` `kpExtensions`, and from `bRawTexture` and the format
   selection in `ExportTexture::Export`. The BC4 test becomes the first `if`.
3. Delete `Texture::ToR16` and its case in `Texture::Export`, then the orphaned
   `common::FloatToUnsignedNormalizedInteger`. Keep
   `common::UnsignedNormalizedIntegerToFloat`, which `Texture.cpp:231` uses.
4. Correct the comments and documents that name either branch, stating only the
   present behavior.

One behavior changes: a `.R16_UNORM` file added later would no longer be picked
up as a texture. Rationale for accepting that: no tool here produces the format,
so support can return with a producer if one is ever written.

Exposure: no exported byte changes for any existing input, so
`ExportTexture::kiVersion`, the island job's version, and the `.pack` and
intermediate layouts stay as they are. No determinism/CRC, wire, save/replay,
threading, or shader exposure. Editing `MathUtils.h` recompiles every project
but removes only an unreferenced template.

## Critical files

- `DataPacker/Source/ExportJobs/Texture/Texture.cpp`
- `DataPacker/Source/ExportJobs/Texture/Texture.h`
- `DataPacker/Source/ExportJobs/ExportTexture.cpp`
- `Common/Math/MathUtils.h`
- `DataPacker/Source/ExportJobs/Texture/AGENTS.md`
- `DataPacker/Source/ExportJobs/AGENTS.md`

## In scope

- `Texture.cpp`: the BC5 case of `DecodeBcnToRgba8`, `Texture::ToR16`, and the
  `VK_FORMAT_R16_UNORM` case of `Texture::Export`.
- `Texture.h`: the `VK_FORMAT_R16_UNORM` case of `TextureIntermediateSuffix`, the
  `ToR16` declaration, and the comments on `ZlibCompress` (line 50) and
  `DecodeBcnToRgba8` (line 92).
- `ExportTexture.cpp`: the `VK_FORMAT_R16_UNORM` entries in `Handles` (line 8)
  and `Export` (lines 110-116), and the comment in `ProcessRawTexture` that names
  R16 (line 212).
- `MathUtils.h`: `FloatToUnsignedNormalizedInteger`.
- `Texture/AGENTS.md`: the R16 mentions in `## Intermediate Contract` (lines 10
  and 13) and the BC5 decode mention in `## Encoding` (line 33).
- `DataPacker/Source/ExportJobs/AGENTS.md` `## Matching and Routing`: the R16
  mention (line 89).

## Out of scope

- BC5 encoding (`ToBc5`, `EncodeBlocks`), BC5 intermediates and their routing,
  and BC4 and BC7 decoding.
- `FileType::kUint16Raw` and `LoadUint16Raw`, which read Gaea's
  `AmbientOcclusion.r16` (`PublishedIslandBake.cpp:464`).
- `VK_FORMAT_R16_UNORM` in `common::SizeInBytes` and in the runtime, which uses
  it for render targets and screenshots.
- `.R16G16B16A16_SFLOAT` intermediates, the `ReadTextureIntermediateHeader` code,
  any version constant, and any tracked asset.

## Acceptance criteria

1. `git grep -n -E "VK_FORMAT_R16_UNORM|ToR16|\bR16\b" -- DataPacker` and
   `git grep -n FloatToUnsignedNormalizedInteger` over the source trees return
   nothing, and no file in a private project clone uses that template.
2. Static read: `DecodeBcnToRgba8` handles exactly BC4 and BC7, both of its
   call formats are still handled, and its comment and `Texture/AGENTS.md` say
   the same.
3. Static read: no tracked file, and no file in the primary checkout's data
   trees, has the `.R16_UNORM` extension, so `ExportTexture::Handles` accepts the
   same existing files as before.
4. `DataPacker`, `Release|x64`, builds with no errors or warnings, and a
   `/compile` Local generation build of the BrokenEngineSandbox server without
   `-AllowGaeaExport` succeeds with no tracked asset changed.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): scoped behavior of one tool,
  because `ExportTexture::Handles` stops accepting a file extension. The BC5 part
  alone would be Tier 1. No Tier-3 surface changes: no format, writer, or
  exported byte changes for any existing input.
