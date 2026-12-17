<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-16T18:08:49.253Z","dependsOn":["Documents/Plans/Engine/IslandTextureMarkerSeeding.md"],"tier":2} -->
# Pin and Fingerprint Unpublished Island Thumbnail Texture Reads

## Context

In `DataPacker/Source/ExportJobs/ExportIsland.cpp`, `BuildIslandThumbnail`
(`:688-745`) builds each island leaf's map thumbnail by calling
`DecodeIslandTextureMip2` (`:654-682`) on `rInputPath / kpcIslandColor` (`:700`)
and `rInputPath / kpcIslandAmbientOcclusion` (`:701`). `ExportIsland::Export`
(`:1084-1180`) embeds the resulting RGBA8 pixels directly into the `kIsland`
chunk payload (`:1143-1146`).

`ExportIsland::GetInputFingerprint` (`:943-961`) hashes and pins
`kpcIslandColor` and `kpcIslandAmbientOcclusion` only inside
`if (IsPublishedIslandLeaf(mInputPath))` (`:952-958`). For an unpublished leaf
(`!IsPublishedIslandLeaf(mInputPath)`):

- `ExportIsland::Export` (`:1088-1095`) pins only the Gaea author inputs via
  `GetTextureFingerprint` (`:991-1014`), and `AreTextureOutputsPresent`
  (`:1016-1023`) checks only file existence (`is_regular_file`), not content
  hashes.
- `DecodeIslandTextureMip2` reads `rFile` via `common::ReadEntireFile` (`:656`)
  without calling `InputFingerprintCache::RequirePinned`.
- When textures are reused (`bTexturesFresh == true`, for example when the chunk
  dirties on `MeshProcessed.bin` or a chunk-version change), `kpcIslandColor`
  and `kpcIslandAmbientOcclusion` are neither covered by the chunk freshness
  check nor pinned in `ExportJob::RunExport`'s `ScopedInputPins`
  (`DataPacker/Source/ExportJobs/ExportJob.cpp:263-317`). A modified BC file on
  an unpublished leaf can therefore be packed into the chunk without dirtying
  `CheckDirty` or altering the cache key, and concurrent edits during `Export()`
  are neither blocked by OS pins nor caught by `RunExport`'s post-export
  `GetInputFingerprint` recheck (`ExportJob.cpp:274`).
- When textures are re-encoded (`bTexturesFresh == false`), `ExportIslandData`
  writes `kpcIslandAmbientOcclusion` (`:883`) and `kpcIslandColor` (`:901`) via
  `MaskMipSaveTexture` (`:145-151`) and then reads them back in
  `BuildIslandThumbnail` (`:916`) without pinning them first.

Pre-existing and out-of-scope proof: `DecodeIslandTextureMip2` (`:654-682`),
`BuildIslandThumbnail` (`:688-745`), and the `IsPublishedIslandLeaf` guard in
`ExportIsland::GetInputFingerprint` (`:952-958`) are unchanged from baseline
`2154a12ed1616ceb30cf0373dcf75103df4f3768`. This gap was surfaced as an
out-of-scope residual during adversarial review of a DataPacker cache-provenance
change whose `ExportIsland` scope covered only pre-encode author-input pinning.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. In `DecodeIslandTextureMip2` (`ExportIsland.cpp:654-656`), call
   `gpFileManager->mpInputFingerprintCache->RequirePinned(rFile)` before
   `common::ReadEntireFile(rFile)` so neither published nor unpublished leaves
   can decode thumbnail textures without an active `ScopedInputPins` handle.
2. In `ExportIslandData` (`ExportIsland.cpp:876-917`), immediately after the
   `if (bEncodeTextures)` block finishes and before calling
   `BuildIslandThumbnail(rInputPath, baked, rOut)` (`:916`), pin and hash
   `rInputPath / kpcIslandColor` and `rInputPath / kpcIslandAmbientOcclusion`
   via `gpFileManager->mpInputFingerprintCache->Get(...)`. On published leaves
   this deduplicates against the pins already acquired in `GetInputFingerprint`;
   on unpublished leaves it pins the reused or freshly encoded BC files after
   `MaskMipSaveTexture` closes its output handles and keeps them pinned through
   `ExportJob::RunExport`'s `.chunk`, `UpdateCacheMetadata`, and `.meta` commit.
   Store the two pinned hashes on `ExportIsland` for `UpdateCacheMetadata`.
3. Bind each unpublished leaf's cached chunk entry to those exact consumed
   thumbnail texture hashes with a keyed cache sidecar beside
   `GetCacheMetadataFile()` (such as `<GetCacheMetadataFile()>.thumbnail`,
   mirroring `ExportScene::GetPreExportSidecarPath()`):
   - In `ExportIsland::UpdateCacheMetadata` (`:1064-1073`), for unpublished
     leaves, write the keyed sidecar from the pinned `kpcIslandColor` and
     `kpcIslandAmbientOcclusion` hashes recorded during `Export()` while
     `RunExport`'s pins remain held.
   - In `ExportIsland::CheckDirty` (`:1043-1062`), when `ExportJob::CheckDirty`
     is clean and `!IsPublishedIslandLeaf(mInputPath)`, compare the keyed
     sidecar against `GetUnpinned` hashes of `mInputPath / kpcIslandColor` and
     `mInputPath / kpcIslandAmbientOcclusion`, setting `mbDirty = true` on
     absence or mismatch.
   - In `ExportIsland::CleanupOnFailure` (`:1074-1081`), remove the keyed
     thumbnail sidecar alongside `GetTextureMarkerPath()` and
     `GetCacheMetadataFile()`.
4. Update `DataPacker/Source/ExportJobs/AGENTS.md` (`## Shared Pipeline`) and
   `DataPacker/Source/ExportJobs/Island/AGENTS.md` (`## Versioning`) to document
   unpublished-leaf thumbnail texture pinning and cache-freshness binding.

Rationale: folding `kpcIslandColor` and `kpcIslandAmbientOcclusion` directly
into `ExportIsland::GetInputFingerprint` for unpublished leaves fails when BC
outputs do not exist yet, holds `FILE_SHARE_READ` pins that block
`MaskMipSaveTexture` from overwriting them on a dirty encode, and trips
`ExportJob::RunExport`'s post-export `GetInputFingerprint` equality check
(`ExportJob.cpp:274`) when re-encoding changes BC bytes. A keyed chunk sidecar
avoids those conflicts and leaves `GetTextureMarkerPath()`, `kiTextureVersion`,
and `ExportIsland::HasAuthorTextureProof` untouched while ensuring that any
unpublished leaf whose `Color` or `AO` differs from the cached chunk dirties
the job and rebuilds the thumbnail under active OS pins.

Exposure: DataPacker unpublished-leaf cache freshness and read-time pinning
only. No `kIsland` chunk payload, `common::IslandHeader`, BC texture byte,
`.pack`/`.manifest` format, `kiVersion`, determinism/CRC, replay, wire,
threading, or tracked data file changes.

## Critical files

- `DataPacker/Source/ExportJobs/ExportIsland.h`
- `DataPacker/Source/ExportJobs/ExportIsland.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`
- `DataPacker/Source/ExportJobs/Island/AGENTS.md`

## In scope

- `DataPacker/Source/ExportJobs/ExportIsland.cpp`: `DecodeIslandTextureMip2`
  (`:654-682`), the post-encode / pre-thumbnail pin-and-hash step in
  `ExportIslandData` (`:876-917`), and unpublished-leaf thumbnail sidecar
  handling in `ExportIsland::CheckDirty` (`:1043-1062`),
  `ExportIsland::UpdateCacheMetadata` (`:1064-1073`),
  `ExportIsland::CleanupOnFailure` (`:1075-1082`), and `ExportIsland::Export`
  (`:1084-1111`).
- `DataPacker/Source/ExportJobs/ExportIsland.h`: private helper and member
  declarations for the unpublished thumbnail sidecar path and pinned hashes.
- `DataPacker/Source/ExportJobs/AGENTS.md` (`## Shared Pipeline`) and
  `DataPacker/Source/ExportJobs/Island/AGENTS.md` (`## Versioning`): document
  unpublished-leaf thumbnail pinning and freshness binding.

## Out of scope

- Changing `common::IslandHeader`, the `kIsland` chunk payload layout, the
  thumbnail algorithm in `BuildIslandThumbnail`,
  `ExportIsland::kiTextureVersion`, or the `ExportIsland` constructor's
  `Version(...)`.
- Changing `ExportIsland::GetInputFingerprint` for published leaves,
  `PublishedIslandBake`, `BakeRoute`, `ExportIsland::HasAuthorTextureProof`, or
  tracked files under `Engine/Data/Islands/**`.
- Removing the texture marker seeding block in `ExportIsland::CheckDirty`
  (owned by `Documents/Plans/Engine/IslandTextureMarkerSeeding.md`).
- Other `ExportJob` subclasses and `InputFingerprintCache`.

## Risk triggers and invariants

- Tier 2 (`.agents/references/risk-tiers.md`): one subsystem's tool behavior
  (`DataPacker` `ExportIsland` cache freshness and read-time pinning at an
  existing boundary), with no change to determinism/CRC, `.pack`/`.manifest` or
  chunk serialization, `kiVersion`, wire/protocol, replay, threading model,
  trust-boundary format, or tracked assets.
- Invariant: `DecodeIslandTextureMip2` never reads `kpcIslandColor` or
  `kpcIslandAmbientOcclusion` without an active `ScopedInputPins` handle on the
  calling thread.
- Invariant: an unpublished leaf's cached chunk is never reused when
  `kpcIslandColor` or `kpcIslandAmbientOcclusion` differs from the bytes that
  produced its thumbnail.
- Invariant: dirty unpublished BC encodes (`bEncodeTextures == true`) overwrite
  `kpcIslandColor` and `kpcIslandAmbientOcclusion` without colliding with
  self-held `FILE_SHARE_READ` pins and without tripping `ExportJob::RunExport`'s
  post-export `GetInputFingerprint` recheck.

## Acceptance criteria

1. `DataPacker` (`Release|x64`) builds cleanly via `/compile`, and a `/compile`
   Local generation build of the client and server without `-AllowGaeaExport`
   succeeds.
2. Code inspection confirms:
   - `DecodeIslandTextureMip2` enforces `RequirePinned(rFile)` before reading
     `rFile`.
   - `ExportIslandData` pins and hashes `kpcIslandColor` and
     `kpcIslandAmbientOcclusion` after any `bEncodeTextures` writes finish and
     before `BuildIslandThumbnail` reads them, holding those pins through
     `.chunk`, `UpdateCacheMetadata`, and `.meta` commit.
   - For unpublished leaves, `ExportIsland::CheckDirty` validates the keyed
     thumbnail sidecar against `GetUnpinned` hashes of `kpcIslandColor` and
     `kpcIslandAmbientOcclusion` and dirties the job on absence or mismatch,
     `UpdateCacheMetadata` writes the sidecar from the pinned hashes, and
     `CleanupOnFailure` removes it.
3. `Invoke-StaticChecks.ps1`, run as `.agents/references/change-workflow.md`
   documents it, exits 0 with every triggered check passing.

## Notes

- Depends on `Documents/Plans/Engine/IslandTextureMarkerSeeding.md` so
  `ExportIsland::CheckDirty` has only `UpdateCacheMetadata` writing texture
  markers before adding unpublished thumbnail sidecar validation.
- No `ExportIsland` version bump is needed because chunk payload bytes and BC
  texture bytes stay unchanged.
