<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T22:15:41.734Z","dependsOn":[],"tier":2} -->
# Bound Compressed Payload Size Before Zlib Uncompress in ExportTexture

## Context

`ExportTexture::ProcessRawTexture`
(`DataPacker/Source/ExportJobs/ExportTexture.cpp:187-264`) reads an opaque
texture intermediate file into `fileBytes` (`:189`), validates the header
offset (`:199`) and declared dimensions (`:206`), copies the payload into
`data` (`:208`), and for non-half-float (BCn / R16 zlib-compressed)
intermediates calls `uncompress` at line 248:

- `static_cast<uLong>(std::ssize(data))` narrows a 64-bit `int64_t` payload
  length directly to 32-bit Windows `uLong` (`unsigned long`) without checking
  `std::in_range<uLong>(...)`.
- While `iUncompressedSize` on the `!bRawHalfFloat` path is bounded by
  `ValidateTextureIntermediateDimensions` (`:206`, keeping every valid mip
  chain well inside `uLongf` and `LZ4_MAX_INPUT_SIZE`), the on-disk compressed
  payload length `std::ssize(data)` comes directly from the opaque file size
  and has no upper bound on that path.
- An opaque intermediate whose compressed payload exceeds `uLong` max would
  silently truncate modulo 2^32 instead of failing cleanly through the export
  job's `std::runtime_error` path, violating the trust-boundary representability
  rule in `DataPacker/Source/AGENTS.md` `## Architecture` (unlike
  `DecodeIslandTextureMip2` in
  `DataPacker/Source/ExportJobs/ExportIsland.cpp:103-107`, which checks
  `std::in_range<uLong>(iPayloadSize)` and throws `std::runtime_error`).

Originating gap: proven pre-existing out-of-scope residual noted during
adversarial review of texture intermediate validation; the unchecked `uLong`
narrowing at `ExportTexture.cpp:248` predates that change.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. In `ExportTexture::ProcessRawTexture`
   (`DataPacker/Source/ExportJobs/ExportTexture.cpp:199-250`), compute
   `int64_t iPayloadSize = iFileSize - header.iPayloadOffset;` after validating
   `iFileSize > header.iPayloadOffset` and
   `ValidateTextureIntermediateDimensions`. For `!bRawHalfFloat`, check
   `if (!std::in_range<uLong>(iPayloadSize))` and
   throw `std::runtime_error` naming `mInputPath` and `iPayloadSize` (matching
   `DecodeIslandTextureMip2` at `ExportIsland.cpp:104-107`) before copying
   `fileBytes` into `data` (`:208`) and before resizing `inflated` and calling
   `uncompress` (`:246-248`). Rationale: enforces `uLong` representability
   before allocation or narrowing while preserving `ExportTexture`'s aggregate
   exception failure path.
2. Leave the `bRawHalfFloat` path unchanged (`:218-239`, which already bounds
   `std::ssize(data)` against `LZ4_MAX_INPUT_SIZE` and `iExpectedSize` and
   never calls `uncompress`).

Exposure: offline DataPacker validation only (`ExportTexture.cpp`). Valid
texture intermediates, `.pack` bytes, `ExportTexture::kiVersion`,
determinism/CRC, wire, serialization, save/replay, threading, and runtime
contracts are unchanged.

## Critical files

- `DataPacker/Source/ExportJobs/ExportTexture.cpp` —
  `ExportTexture::ProcessRawTexture` (lines 187-250)
- `DataPacker/Source/ExportJobs/ExportIsland.cpp` —
  `DecodeIslandTextureMip2` reference pattern (lines 102-107, reference only)

## In scope

- Checking `std::in_range<uLong>` on the compressed payload size in
  `ExportTexture::ProcessRawTexture`
  (`DataPacker/Source/ExportJobs/ExportTexture.cpp:199-250`) on the
  `!bRawHalfFloat` path and throwing `std::runtime_error` on overflow before
  narrowing to `uLong` for `uncompress()`.

## Out of scope

- Changing `ExportTexture`'s `ASSERT` on `uncompress()` result at line 249, the
  `bRawHalfFloat` validation path, `ReadTextureIntermediateHeader`,
  `ExportIsland.cpp`, `ExportTexture::kiVersion`, or runtime texture loading.
- Adding new harness commands or synthetic multi-gigabyte test files.

## Acceptance criteria

1. Static read (unreachable path in ordinary assets):
   `ExportTexture::ProcessRawTexture` rejects any `!bRawHalfFloat` intermediate
   whose payload length fails `std::in_range<uLong>(...)` by throwing
   `std::runtime_error` naming `mInputPath` before allocating the inflate
   buffer or narrowing the length to `uLong` in `uncompress()`.
2. Build and clean pack verification: `DataPacker|Release|x64` builds cleanly
   with zero warnings or errors, and a `/compile` Local generation build of
   BrokenEngineSandbox without `-AllowGaeaExport` succeeds with all existing
   texture intermediates accepted unchanged.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): tightening a validation check
  inside one unit (`DataPacker/Source/ExportJobs/ExportTexture.cpp`) at an
  existing trust boundary with the serialized format and trust policy
  unchanged; no determinism, CRC, wire, serialization, save/replay, threading,
  or build/bootstrap exposure.
