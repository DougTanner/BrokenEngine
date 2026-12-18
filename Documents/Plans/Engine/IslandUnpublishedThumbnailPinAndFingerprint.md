<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-16T18:08:49.253Z","dependsOn":["Documents/Plans/Engine/IslandTextureMarkerSeeding.md"],"tier":2} -->
# Pin and Fingerprint Unpublished Island Thumbnail Texture Reads

## Context

In `DataPacker/Source/ExportJobs/ExportIsland.cpp`, `BuildIslandThumbnail`
(`:688-745`) builds each island leaf's map thumbnail by calling
`DecodeIslandTextureMip2` (`:654-682`) on `rInputPath / kpcIslandColor` (`:700`)
and `rInputPath / kpcIslandAmbientOcclusion` (`:701`). `ExportIsland::Export`
(`:1084-1180`) embeds the resulting RGBA8 pixels directly into the `kIsland`
chunk payload (`:1143-1146`).

`ExportIsland::GetInputFingerprint` hashes and pins `kpcIslandColor` and
`kpcIslandAmbientOcclusion` only inside
`if (IsPublishedIslandLeaf(mInputPath))`. Unpublished leaves
(`!IsPublishedIslandLeaf(mInputPath)`) always dirty `ExportIsland::CheckDirty`
and unconditionally re-encode all four BC textures in `ExportIslandData` under
raw cache `ScopedInputPins`, leaving only the post-encode read-back gap:

- `ExportIslandData` writes `kpcIslandAmbientOcclusion` and `kpcIslandColor`
  via `MaskMipSaveTexture` and then reads them back in `BuildIslandThumbnail`
  without pinning them first under `ExportJob::RunExport`'s `ScopedInputPins`.
- `DecodeIslandTextureMip2` reads `rFile` via `common::ReadEntireFile` without
  calling `InputFingerprintCache::RequirePinned`.

Pre-existing and out-of-scope proof: `DecodeIslandTextureMip2` (`:654-682`),
`BuildIslandThumbnail` (`:688-745`), and the `IsPublishedIslandLeaf` guard in
`ExportIsland::GetInputFingerprint` (`:952-958`) are unchanged from baseline
`2154a12ed1616ceb30cf0373dcf75103df4f3768`. This gap was surfaced as an
out-of-scope residual during adversarial review of a DataPacker cache-provenance
change whose `ExportIsland` scope covered only pre-encode author-input pinning.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. In `DecodeIslandTextureMip2` (`ExportIsland.cpp`), call
   `gpFileManager->mpInputFingerprintCache->RequirePinned(rFile)` before
   `common::ReadEntireFile(rFile)` so neither published nor unpublished leaves
   can decode thumbnail textures without an active `ScopedInputPins` handle.
2. In `ExportIslandData` (`ExportIsland.cpp`), immediately after the
   `if (bEncodeTextures)` block finishes and before calling
   `BuildIslandThumbnail(rInputPath, baked, rOut)`, pin
   `rInputPath / kpcIslandColor` and `rInputPath / kpcIslandAmbientOcclusion`
   via `gpFileManager->mpInputFingerprintCache->Pin(...)` (or `Get(...)`,
   discarding the hash). On published leaves this deduplicates against the
   pins already acquired in `GetInputFingerprint`; on unpublished leaves it
   pins the freshly encoded BC files after `MaskMipSaveTexture` closes its
   output handles and keeps them pinned through `ExportJob::RunExport`'s
   `.chunk` and `.meta` commit.
3. Update `DataPacker/Source/ExportJobs/Island/AGENTS.md` (`## Versioning`) to
   document unpublished-leaf thumbnail texture pinning.

Rationale: folding `kpcIslandColor` and `kpcIslandAmbientOcclusion` directly
into `ExportIsland::GetInputFingerprint` for unpublished leaves fails when BC
outputs do not exist yet, holds `FILE_SHARE_READ` pins that block
`MaskMipSaveTexture` from overwriting them on a dirty encode, and trips
`ExportJob::RunExport`'s post-export `GetInputFingerprint` equality check
(`ExportJob.cpp`) when re-encoding changes BC bytes. Post-encode pinning
before `BuildIslandThumbnail` avoids those write conflicts and post-export
mismatches while ensuring thumbnail reads run under active OS pins; no
unpublished thumbnail sidecar is needed because unpublished leaves
unconditionally dirty `ExportIsland::CheckDirty` and re-encode all four BC
textures.

Exposure: DataPacker unpublished-leaf read-time pinning only. No `kIsland`
chunk payload, `common::IslandHeader`, BC texture byte, `.pack`/`.manifest`
format, `kiVersion`, determinism/CRC, replay, wire, threading, or tracked data
file changes.

## Critical files

- `DataPacker/Source/ExportJobs/ExportIsland.cpp`
- `DataPacker/Source/ExportJobs/Island/AGENTS.md`

## In scope

- `DataPacker/Source/ExportJobs/ExportIsland.cpp`: `DecodeIslandTextureMip2`
  and the post-encode / pre-thumbnail pinning step in `ExportIslandData`.
- `DataPacker/Source/ExportJobs/Island/AGENTS.md` (`## Versioning`): document
  unpublished-leaf thumbnail pinning.

## Out of scope

- Changing `common::IslandHeader`, the `kIsland` chunk payload layout, the
  thumbnail algorithm in `BuildIslandThumbnail`,
  `ExportIsland::kiTextureVersion`, or the `ExportIsland` constructor's
  `Version(...)`.
- Changing `ExportIsland::GetInputFingerprint` for published leaves,
  `PublishedIslandBake`, `BakeRoute`, or tracked files under
  `Engine/Data/Islands/**`.
- Island texture freshness and unpublished-leaf dirtying in `ExportIsland` and
  `PublishedIslandBake`: `ExportIsland` removed the texture marker machinery,
  `HasAuthorTextureProof`, `UpdateCacheMetadata`, and unpublished texture
  reuse, leaving `PublishedIslandBake` as the sole owner of island texture
  freshness.
- Other `ExportJob` subclasses and `InputFingerprintCache`.

## Risk triggers and invariants

- Tier 2 (`.agents/references/risk-tiers.md`): one subsystem's tool behavior
  (`DataPacker` `ExportIsland` read-time pinning at an existing boundary), with
  no change to determinism/CRC, `.pack`/`.manifest` or chunk serialization,
  `kiVersion`, wire/protocol, replay, threading model, trust-boundary format,
  or tracked assets.
- Invariant: `DecodeIslandTextureMip2` never reads `kpcIslandColor` or
  `kpcIslandAmbientOcclusion` without an active `ScopedInputPins` handle on the
  calling thread.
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
   - `ExportIslandData` pins `kpcIslandColor` and `kpcIslandAmbientOcclusion`
     after `if (bEncodeTextures)` writes finish and before
     `BuildIslandThumbnail` reads them, holding those pins through
     `ExportJob::RunExport`'s `.chunk` and `.meta` commit without storing
     hashes or overriding `UpdateCacheMetadata`.
3. `Invoke-StaticChecks.ps1`, run as `.agents/references/change-workflow.md`
   documents it, exits 0 with every triggered check passing.

## Notes

- `ExportIsland` removed the texture marker machinery, `UpdateCacheMetadata`,
  and unpublished texture reuse — unpublished leaves always dirty
  `ExportIsland::CheckDirty` and re-encode unconditionally — so no unpublished
  thumbnail sidecar is needed, leaving only `RequirePinned` in
  `DecodeIslandTextureMip2` and post-encode pinning of `kpcIslandColor` and
  `kpcIslandAmbientOcclusion` in `ExportIslandData` before
  `BuildIslandThumbnail`.
- No `ExportIsland` version bump is needed because chunk payload bytes and BC
  texture bytes stay unchanged.
