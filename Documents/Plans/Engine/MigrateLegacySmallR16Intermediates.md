<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T22:15:33.893Z","dependsOn":[],"tier":2} -->
# Allow Small Legacy R16 Intermediates in MigrateLegacyIntermediates

## Context

`MigrateLegacyIntermediate`
(`DataPacker/Source/ExportJobs/Texture/MigrateLegacyIntermediates.cpp:47-51`)
skips any candidate file smaller than `iLegacyHeaderSize + sizeof(int64_t)` (32
bytes, matching the 4-qword header probe at lines 59-64) before calling
`ReadTextureIntermediateHeader`:

- A legacy (magic-less) texture intermediate has a 3-qword header (24 bytes:
  width, height, mip count) followed by its payload
  (`DataPacker/Source/ExportJobs/Texture/Texture.cpp:773-783`).
- For `VK_FORMAT_R16_UNORM`, `common::SizeInBytes` (`Common/DataFile.h:503-505`)
  and `common::ComputeImageByteSize` (`Common/DataFile.h:526-538`) compute 2
  bytes per pixel.
- A valid uncompressed single-mip 1x1 legacy `.R16_UNORM` file is therefore 26
  bytes (24-byte legacy header plus 2-byte payload), and valid 2-pixel or
  3-pixel uncompressed legacy `.R16_UNORM` files are 28 or 30 bytes.
- Because `MigrateLegacyIntermediate` requires at least 32 bytes at line 48 and
  reads 32 bytes unconditionally at lines 59-64, it silently skips every valid
  uncompressed legacy `.R16_UNORM` intermediate smaller than 32 bytes instead
  of migrating it to the magic-prefixed zlib format.

Originating gap: proven pre-existing out-of-scope residual noted during review
of texture intermediate validation; the 32-byte minimum and 4-qword probe
predate that change.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. In `MigrateLegacyIntermediate` at
   `DataPacker/Source/ExportJobs/Texture/MigrateLegacyIntermediates.cpp:47-69`,
   change the minimum file-size guard from
   `iFileSize < iLegacyHeaderSize + static_cast<int64_t>(sizeof(int64_t))` to
   `iFileSize <= iLegacyHeaderSize` so any file with a complete 3-qword legacy
   header and a non-empty payload (>= 25 bytes) proceeds, while files with empty
   or truncated headers (<= 24 bytes) are still skipped.
2. Shrink the fixed header peek buffer at lines 59-64 from
   `4 * sizeof(int64_t)` (32 bytes) to `3 * sizeof(int64_t)` (24 bytes,
   matching `iLegacyHeaderSize`) and update the comment at line 53. Rationale:
   `ReadTextureIntermediateHeader` (`Texture.cpp:760-783`) checks only qword 0
   against `kiTextureIntermediateMagic` to set `header.bHadMagic`, and
   `MigrateLegacyIntermediate` returns immediately at lines 66-69 whenever
   `header.bHadMagic` is `true` without reading `iWidth`, `iHeight`, or
   `iMipCount`; when `header.bHadMagic` is `false`, all three legacy header
   qwords lie completely within the 24-byte buffer.
3. Preserve all downstream validation unchanged: dimension bounds via
   `common::TextureHeader::AreDimensionsValid` (line 78), `iPayloadOffset ==
   iLegacyHeaderSize` (line 85), exact raw or `compressBound`-bounded payload
   size (lines 90-95), exact read verification (lines 98-107), and silent skip
   on malformed candidates (`DataPacker/Source/AGENTS.md` `## Architecture`,
   `DataPacker/Source/ExportJobs/Texture/AGENTS.md` `## Migration`).

Exposure: offline DataPacker legacy-intermediate migration only
(`MigrateLegacyIntermediates.cpp`). Valid magic-prefixed files, the 3-qword
legacy and 4-qword magic formats, `.pack` bytes, version constants,
determinism/CRC, wire, save/replay, threading, and runtime contracts are
unchanged.

## Critical files

- `DataPacker/Source/ExportJobs/Texture/MigrateLegacyIntermediates.cpp` —
  `MigrateLegacyIntermediate` size check and header read (lines 47-69)
- `DataPacker/Source/ExportJobs/Texture/Texture.h` —
  `ReadTextureIntermediateHeader` contract comment (lines 87-94, reference only)
- `DataPacker/Source/ExportJobs/Texture/Texture.cpp` —
  `ReadTextureIntermediateHeader` (lines 747-784, reference only)
- `Common/DataFile.h` — `SizeInBytes` and `ComputeImageByteSize`
  (lines 485-538, reference only)

## In scope

- Lowering the minimum file-size guard and fixed header peek in
  `MigrateLegacyIntermediate`
  (`DataPacker/Source/ExportJobs/Texture/MigrateLegacyIntermediates.cpp:47-69`)
  so valid 26-to-30-byte uncompressed legacy `.R16_UNORM` files pass the header
  probe and migrate cleanly while empty/truncated and magic-prefixed files
  remain skipped.

## Out of scope

- Changing `ReadTextureIntermediateHeader`, `Texture::Save`, the legacy or
  magic-prefixed intermediate format, format eligibility in
  `IntermediateFormatFromExtension`, or `ExportTexture::ProcessRawTexture`.
- Modifying `Common/DataFile.h`, runtime readers, or tracked asset files.

## Acceptance criteria

1. Static read: `MigrateLegacyIntermediate` accepts files with
   `iFileSize > iLegacyHeaderSize` (24 bytes), reads a complete 3-qword header
   and verifies `gcount()`, skips any file with `header.bHadMagic == true`
   before inspecting dimensions, and preserves `AreDimensionsValid`,
   `iPayloadOffset == iLegacyHeaderSize`, and payload size bounds so a 26-byte
   uncompressed 1x1 single-mip legacy `.R16_UNORM` file reaches the R16
   zlib-plus-magic migration path while <= 24-byte and malformed files return
   early without mutating disk.
2. Build verification: `DataPacker|Release|x64` builds cleanly with zero
   warnings or errors, and a clean `/compile` Local generation build of
   BrokenEngineSandbox without `-AllowGaeaExport` succeeds without mutating
   tracked assets.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): scoped behavior fix inside one
  tool file
  (`DataPacker/Source/ExportJobs/Texture/MigrateLegacyIntermediates.cpp`) at an
  existing boundary, keeping the intermediate formats, validation order, and
  trust policy unchanged; no determinism, CRC, wire, serialization, save/replay,
  threading, or build/bootstrap exposure.
