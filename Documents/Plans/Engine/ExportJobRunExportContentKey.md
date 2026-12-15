<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-15T20:51:07.826Z","dependsOn":[],"tier":2} -->
# Key ExportJob Cache Paths After Transient Discovery Fingerprint Failure

## Context

`ExportJob::ExportJob` (`DataPacker/Source/ExportJobs/ExportJob.cpp:97-106`)
initializes `mChunkFile` and `mCacheMetadataFile` to unkeyed paths
(`<filename>.v<miVersion>.chunk` and `<filename>.v<miVersion>.meta`) and leaves
`mContentKey` (`DataPacker/Source/ExportJobs/ExportJob.h:37`) empty.
`ExportJob::CheckDirty` (`DataPacker/Source/ExportJobs/ExportJob.cpp:138-149`)
catches any `std::exception` thrown by `GetInputFingerprint()`, logs a warning,
sets `mbDirty = true`, and returns early at `:147` before calling
`SetContentKey(common::Crc(inputFingerprint))` at `:149`.

On the worker thread, `ExportJob::RunExport`
(`DataPacker/Source/ExportJobs/ExportJob.cpp:246-283`) retries
`GetInputFingerprint()` at `:246` and proceeds into `Export()`, chunk writing,
`UpdateCacheMetadata()`, and `WriteFingerprintMetadata()` without calling
`SetContentKey` when `mContentKey` is still empty. If the discovery fingerprint
failure was transient and the worker retry succeeds:

- `RunExport` writes the chunk and `.meta` file to the unkeyed `.v<N>.chunk` and
  `.v<N>.meta` paths instead of the keyed `.v<N>.<key>.chunk` and
  `.v<N>.<key>.meta` paths, so the next normal run (where `CheckDirty` succeeds
  and keys the paths) misses the cache and re-exports while leaving unkeyed
  files in the shared cache directory.
- Subclasses that build sidecar paths from `mContentKey` or
  `mCacheMetadataFile` during `Export()`, `CleanupOnFailure()`, or
  `UpdateCacheMetadata()` — specifically `ExportScene`
  (`DataPacker/Source/ExportJobs/ExportScene.cpp:230-235`, `:352-358`,
  `:367-372`, `:463-480`, `:1015-1044`) for `.blender`, `.scene-dependencies`,
  and `.pre-export` markers — also read, remove, or write unkeyed marker paths
  (such as `.b<ver>..blender`).

This pre-existing bug was surfaced during adversarial review of an unrelated
shader-exporter change whose approved scope excluded `ExportJob.{h,cpp}`.

## Design

The recommended fix keeps the existing content-key format and single-keying
invariant with minimal code in `ExportJob`:

1. In `ExportJob::RunExport`
   (`DataPacker/Source/ExportJobs/ExportJob.cpp:246-249`), immediately after
   `std::string inputFingerprint = GetInputFingerprint();` succeeds and before
   calling `Export()`, call `SetContentKey(common::Crc(inputFingerprint))` when
   `mContentKey.empty()`.
   - Placing the call before `Export()` ensures `mContentKey`, `mChunkFile`, and
     `mCacheMetadataFile` are keyed before `ExportScene::Export()`,
     `CleanupOnFailure()`, the `.meta` removal at `:271`, the chunk write at
     `:273-278`, `UpdateCacheMetadata()` at `:280`, and
     `WriteFingerprintMetadata()` at `:281`.
   - Guarding on `mContentKey.empty()` preserves the already-keyed paths on the
     normal dirty path and on the cached-chunk validation fallback path
     (`ExportJob.cpp:215-244`), where `CheckDirty` already succeeded and called
     `SetContentKey`.
2. In `ExportJob::SetContentKey`
   (`DataPacker/Source/ExportJobs/ExportJob.cpp:112-117`), add
   `ASSERT(mContentKey.empty());` before replacing extensions. Because
   `std::filesystem::path::replace_extension` only replaces the final `.chunk`
   or `.meta` suffix, a second call on an already-keyed path would silently
   append a duplicate content key (`.v<N>.<key1>.<key2>.chunk`).
3. Update the member and helper comments in
   `DataPacker/Source/ExportJobs/ExportJob.h:36,52` and the `SetContentKey`
   sentence in `DataPacker/Source/ExportJobs/AGENTS.md:16-18` so they reflect
   that `RunExport` keys the job when discovery fingerprinting failed
   transiently.

## Critical files

- `DataPacker/Source/ExportJobs/ExportJob.h`
- `DataPacker/Source/ExportJobs/ExportJob.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`

## In scope

- `DataPacker/Source/ExportJobs/ExportJob.cpp`: `ExportJob::SetContentKey`
  (`:112-117`) and the dirty export path in `ExportJob::RunExport` (`:246-249`).
- `DataPacker/Source/ExportJobs/ExportJob.h`: comments on `mContentKey` (`:36`)
  and `SetContentKey` (`:52`).
- `DataPacker/Source/ExportJobs/AGENTS.md`: `## Shared Pipeline` (`:16-18`)
  description of where `ExportJob` sets the content key.

## Out of scope

- `ExportJob::ExportJob` path initialization, `ExportJob::CheckDirty` exception
  handling, `.chunk`/`.meta` binary formats, `ExportJob::Version`, and the
  content-key hash (`common::Crc(inputFingerprint)`).
- All `ExportJob` subclasses (`ExportScene`, `ExportIsland`, `ExportShader`,
  `ExportModel`, `ExportTexture`, `ExportAudio`) and
  `DataPacker/Source/Main.cpp`.
- Supporting concurrent edits to source assets while a DataPacker run is in
  progress.
- Sweeping or deleting pre-existing unkeyed `.v<N>.chunk`/`.v<N>.meta` files
  from `%LOCALAPPDATA%\BrokenEngine\DataPackerCache`.

## Risk and invariants

- **Risk tier**: Tier 2 — scoped behavior fix in one DataPacker unit
  (`ExportJob.{h,cpp}`) plus its owning `AGENTS.md` sentence. No determinism or
  CRC, wire/protocol, `.pack`/`.manifest`/`.chunk`/`.meta` serialization,
  trust-boundary, or threading-model surface changes.
- **Thread safety**: `DiscoverExportJobsAndAggregateDirty`
  (`DataPacker/Source/Main.cpp:385-476`) finishes on the main thread before
  `RunDirtyExport` (`DataPacker/Source/Main.cpp:619-622`) launches
  `std::async` workers, and only reads `mCacheMetadataFile`/`mChunkFile` when
  `!rbDirty`. During `RunExport`, `mContentKey`, `mChunkFile`, and
  `mCacheMetadataFile` are accessed only by that job's worker thread.
- **Format invariance**: Keyed cache filenames, `.chunk`/`.meta` payloads,
  emitted pack/manifest bytes, and every exporter `kiVersion` stay unchanged.

## Acceptance criteria

1. `DataPacker` (`Release|x64`) builds cleanly via `/compile`, and
   `Invoke-StaticChecks.ps1` passes with zero errors.
2. Code inspection confirms:
   - `ExportJob::RunExport` calls `SetContentKey(common::Crc(inputFingerprint))`
     when `mContentKey.empty()` after `GetInputFingerprint()` succeeds and
     before `Export()`, so transient discovery-fingerprint recovery writes keyed
     `.chunk`, `.meta`, and subclass sidecar paths.
   - `ExportJob::SetContentKey` asserts `mContentKey.empty()` and is never
     called twice on a job that `CheckDirty` already keyed (including the
     cached-chunk validation fallback path at `ExportJob.cpp:215-244`).
   - `ExportJob.h` comments and `DataPacker/Source/ExportJobs/AGENTS.md`
     accurately describe both keying sites.
3. Because a transient discovery-only fingerprint failure is not triggered by an
   ordinary asset tree without fault injection, runtime verification of the
   recovery branch stays code-inspection plus build (no new harness command or
   permanent fault-injection hook).

## Notes

- No exporter `kiVersion` bump is needed because the keyed cache filename and
  chunk/metadata binary formats are unchanged.
- Keying before `Export()` automatically fixes `ExportScene`'s `.blender`,
  `.scene-dependencies`, and `.pre-export` marker paths on the same retry path
  without modifying `ExportScene.cpp`.
