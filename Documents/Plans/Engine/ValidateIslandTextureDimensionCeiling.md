<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T19:59:26.700Z","dependsOn":[],"tier":2} -->
# Validate ExportTexture 16384 Ceiling During Island Publication

## Context

`ExportTexture::ProcessRawTexture`
(`DataPacker/Source/ExportJobs/ExportTexture.cpp:204-210`) rejects any texture
intermediate declaring `iWidth > 16'384 || iHeight > 16'384 || iMipMaps > 15`
(matching `TextureUploadManager::ValidateTextureDimensions` fixed pack ceilings
at `Engine/Source/Graphics/Managers/TextureUploadManager.cpp:366-376`), and
line 229 rejects `iUncompressedSize > LZ4_MAX_INPUT_SIZE`.

Island publication does not currently enforce that `16'384` dimension ceiling
or the `15`-mip ceiling across all four BC outputs before certifying
`BakedIsland.json`:

- `LoadUnscaledIslandLeaf`
  (`DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.cpp:361-380`)
  bounds `baked.iCropWidth` and `baked.iCropHeight` only by `int32_t` and
  `iCropPixelCount <= INT64_MAX / 4`, allowing crops such as `32768x32768`.
- `Texture::MakeMipmaps`
  (`DataPacker/Source/ExportJobs/Texture/Texture.cpp:382-394`) stops BC chains
  at 4x4, so a `32768x32768` crop produces 14 mips (`<= 15`) and a ~1.43 GB BC7
  inflated chain (`<= uLong` max and `<= LZ4_MAX_INPUT_SIZE`), passing
  `MaskMipSaveTexture`
  (`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp:102-114`) and
  `ValidateIslandTextureInflatedByteSize`
  (`BakeIslandIntermediates.cpp:648-656`).
- `MaskMipSaveTexture` (`PublishedIslandBake.cpp:107`) only checks
  `iMipCount <= kiIslandThumbnailMaximumMipCount` (15) when
  `bRequireThumbnailMips` is `true` (AmbientOcclusion and Color), leaving Masks
  (`:459`) and Normals (`:501`) unchecked for the maximum mip ceiling.

Because `PublishIslandRoute` (`PublishedIslandBake.cpp:566-644`) writes
`BakedIsland.json` before `ExportTexture` runs, an oversized leaf (for example,
`32768x32768`) passes `PublishIslandRoute` and `ExportIsland`, certifies
`BakedIsland.json`, and then fails downstream in `ExportTexture.cpp:207`. Later
runs accept the broken route via `UsePublishedIslandBake`
(`PublishedIslandBake.cpp:505-550`) and fail again in `ExportTexture`.

Originating gap: proven pre-existing out-of-scope residual noted during review
(the downstream `ExportTexture.cpp:207` ceiling already ran after island
publication before publication moved into `BakeRoute`).

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. Define shared DataPacker constants for the texture-intermediate dimension
   and mip ceilings (`16'384` and `15`) in
   `DataPacker/Source/ExportJobs/Texture/Texture.h` (matching
   `TextureUploadManager::ValidateTextureDimensions`), and reference them from
   `DataPacker/Source/ExportJobs/ExportTexture.cpp:207` and
   `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.h:35` instead
   of duplicating raw literals. Rationale: keeps DataPacker's producer and
   consumer ceilings locked to one definition inside `DataPacker` without
   touching `Common/` or `Engine/`.
2. In `LoadUnscaledIslandLeaf`
   (`DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.cpp:361-369`),
   reject `baked.iCropWidth > kiMaxTextureIntermediateDimension ||
   baked.iCropHeight > kiMaxTextureIntermediateDimension`. Rationale: validates
   both fresh Gaea bakes and cached leaves before `PublishIslandRoute` mutates
   delivered geometry, encodes BC textures, or writes `BakedIsland.json`, while
   still allowing a split route (such as `2x2` of `32768`) whose individual
   leaf crops stay within `16'384`.
3. In `MaskMipSaveTexture`
   (`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp:106-111`),
   enforce the `16'384` dimension ceiling and `15`-mip maximum unconditionally
   for all four island BC textures (keeping the
   `kiIslandThumbnailMinimumMipCount` minimum gated by `bRequireThumbnailMips`).
   Rationale: ensures Masks and Normals cannot bypass the `ExportTexture` bounds
   either.

Exposure: offline DataPacker validation only. Existing tracked islands are well
below `16'384`, so no `BakedIsland.json`, BC texture, `.pack` byte, version
constant, determinism/CRC, wire, save/replay, threading, or runtime contract
changes.

## Critical files

- `DataPacker/Source/ExportJobs/Texture/Texture.h` — shared dimension/mip
  ceiling constants
- `DataPacker/Source/ExportJobs/ExportTexture.cpp` — `ProcessRawTexture`
  ceiling check (lines 204-210)
- `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.h` —
  `kiIslandThumbnailMaximumMipCount` (lines 33-35)
- `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.cpp` —
  `LoadUnscaledIslandLeaf` crop validation (lines 358-381)
- `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp` —
  `MaskMipSaveTexture` (lines 102-114) and `PublishIslandRoute` (line 606)
- `Engine/Source/Graphics/Managers/TextureUploadManager.cpp` — runtime pack
  ceilings (lines 364-377, reference only)

## In scope

- Sharing the `16'384` dimension ceiling and `15`-mip ceiling constants across
  `Texture.h`, `ExportTexture.cpp`, `BakeIslandIntermediates.h`,
  `BakeIslandIntermediates.cpp`, and `PublishedIslandBake.cpp`.
- Rejecting `baked.iCropWidth > 16'384` or `baked.iCropHeight > 16'384` in
  `LoadUnscaledIslandLeaf`.
- Enforcing the maximum dimension and maximum mip count unconditionally across
  all four island BC textures in `MaskMipSaveTexture`.

## Out of scope

- Changing `Engine/Source/Graphics/Managers/TextureUploadManager.cpp` or
  runtime GPU limit checks.
- Capping `Island.json`'s `texturePixels` directly in `BakeOne` (a split route
  can produce valid `<= 16'384` leaf crops from a larger full-route bake).
- Modifying `BakedIsland.json` schema version, `ExportIsland::kiTextureVersion`,
  or tracked `Engine/Data/Islands/**` files.

## Acceptance criteria

1. Static read: `LoadUnscaledIslandLeaf` rejects leaf crops exceeding `16'384`
   on either axis before `PublishIslandRoute` copies geometry, encodes BC
   textures, or writes `BakedIsland.json`; `MaskMipSaveTexture` enforces the
   dimension and `15`-mip ceilings for all four island BC outputs; and
   `ExportTexture.cpp:207` shares the same constants.
2. Build and clean pack verification: `DataPacker|Release|x64` builds cleanly
   and a `/compile` Local generation build of BrokenEngineSandbox without
   `-AllowGaeaExport` succeeds with all existing published island routes
   accepted unchanged.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): tightening validation checks
  within one subsystem (`DataPacker`) at an existing boundary with the
  serialized format and trust policy unchanged; no determinism, CRC, wire,
  serialization, save/replay, threading, or build/bootstrap exposure.
