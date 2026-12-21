<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T00:40:28.995Z","dependsOn":[],"tier":3} -->
# Hash Every Packed Chunk Path as UTF-8 Text

## Context

Each DataPacker chunk is found at runtime by the CRC of its relative path. The
packer builds that CRC from narrow path text made by
`std::filesystem::path::string()`, but it writes the chunk's `pcPath` as UTF-8
from `common::ToString` (`Common/StringUtils.cpp`, `WideCharToMultiByte` with
`CP_UTF8`).

- `DataPacker/Source/ExportJobs/ExportJob.cpp:100-101` (constructor):
  `mRelativeFile = mRelativeDirectory.string() + mInputPath.filename().string()`
  and `mCrc = common::Crc(mRelativeFile)`.
- `ExportJob.cpp:294` (`RunExport`): `pChunkHeader->crc =
  common::Crc(relativeFile.string())`, while `ExportJob.cpp:297-299` writes
  `pcPath` from `common::ToString(relativeFile.native())`.
- Cross-references to other chunks hash the same narrow text:
  `ExportScene.cpp:1024` (scene texture CRCs), `ExportScene.cpp:1029`
  (`sceneHeader.modelCrc` from `mRelativeFile + ".MODEL"`), and
  `ExportIsland.cpp:309-321` (the island's ambient-occlusion, color, normal, and
  mask CRCs).

MSVC STL `path::string()` narrows with the process ANSI code page.
`DataPacker.manifest` makes that code page UTF-8 only on Windows 10 version 1903
and later; earlier builds ignore `activeCodePage` and keep the ANSI code page
(`DataPacker/Source/AGENTS.md`). Verified against Microsoft Learn "Use UTF-8
code pages in Windows apps" and microsoft/STL `stl/src/filesystem.cpp`
`__std_fs_code_page()` at commit c465320797eac9ca0fe705fc1b2704be1e442bc6.

Observed defect: `common::HitShapeCrc` (`Common/DataFile.h`) derives a model's
hit-shape chunk CRC from the model chunk's UTF-8 `pcPath`. On Windows 10 before
1903 without a UTF-8 system code page, a model whose path holds non-ASCII
characters gets a hit-shape chunk CRC hashed from ANSI bytes, so
`ShipHitboxes.cpp` (`rChunkMap.find(common::HitShapeCrc(...))`) and
`ModelViewerMetadata.cpp` do not find its hit shape. A code review of the
HitShape pack change found this; it was deferred because `ExportJob.cpp` lay
outside that change's approved scope.

## Design

Make UTF-8 the only path text DataPacker hashes, so every chunk CRC equals the
CRC of its `pcPath` on every Windows 10 build.

Recommended shape (the executing session's plan review settles the details):

1. In the `ExportJob` constructor, build `mRelativeFile` from
   `common::ToString((mRelativeDirectory / mInputPath.filename()).native())`;
   `mCrc` keeps hashing `mRelativeFile`.
2. In `RunExport`, set `pChunkHeader->crc` to `mCrc` and write `pcPath` from
   `mRelativeFile`, so header CRC, path, and `mCrc` share one string.
3. In `ExportScene.cpp:1024` and `ExportIsland.cpp:309-321`, hash
   `common::ToString(<path>.native())` instead of `<path>.string()`.
   `ExportScene.cpp:1029` already follows once step 1 lands.
4. Bump the raw versions of `ExportScene::kiVersion` and `ExportIsland`'s
   `Version(...)`. Their cached chunk payloads hold the cross-reference CRCs,
   and the republish check in `ExportJob` compares only the chunk-header CRC
   with `mCrc`. A job whose header CRC changes already fails that check and is
   re-exported, so the other exporters need no bump.

On Windows 10 1903 and later, and for ASCII paths everywhere, the hashed bytes
do not change, so ASCII data packs keep the same CRCs. No pack format or runtime
reader changes.

## Critical files

- `DataPacker/Source/ExportJobs/ExportJob.cpp`
- `DataPacker/Source/ExportJobs/ExportScene.cpp`
- `DataPacker/Source/ExportJobs/ExportScene.h`
- `DataPacker/Source/ExportJobs/ExportIsland.cpp`
- `DataPacker/Source/ExportJobs/ExportIsland.h`

## In scope

- `ExportJob::ExportJob`: how `mRelativeFile` and `mCrc` are built.
- `ExportJob::RunExport`: the `pChunkHeader->crc` and `pcPath` assignments.
- `ExportScene.cpp`: the scene texture CRC loop's hash input.
- `ExportIsland.cpp`: the four island texture CRC hash inputs.
- The raw version numbers in `ExportScene::kiVersion` and the `ExportIsland`
  constructor's `Version(...)`.
- Any other `common::Crc` over `std::filesystem::path::string()` in
  `DataPacker/Source` that names a chunk path, if a fresh search finds one.

## Out of scope

- Runtime chunk lookup, `common::HitShapeCrc`, and `common::Crc` itself.
- `ChunkHeader` layout, pack or manifest format, and `DataHeader::kiVersion`.
- Narrow path text that only goes to logs or error messages.
- The DataPacker application manifest and the supported Windows versions.

## Risk triggers and invariants

- Tier 3 trigger: serialization and data identity. This changes the bytes
  hashed into packed chunk CRCs and the CRCs stored in scene and island
  payloads.
- Invariant: for every chunk, `ChunkHeader::crc == common::Crc(pcPath)`, and
  every stored cross-reference CRC equals the target chunk's header CRC.
- Generated `Data.h` symbol names come from `mRelativeFile`
  (`DataPacker/Source/Main.cpp`, `common::PathToCppVariable`); they stay the
  same for ASCII paths.
- No determinism, CRC-per-tick, wire, replay, or save exposure: these are
  offline pack identities.

## Acceptance criteria

- A fresh search of `DataPacker/Source` finds no `common::Crc` call over
  `std::filesystem::path::string()` text that names a chunk path.
- A Local BrokenEngineSandbox Client build exports cleanly, and the generated
  `Data.h` `k*Crc` constants match the pre-change build's for every current
  input.
- The game and ModelViewer still find every Sandbox model's hit shape through
  `common::HitShapeCrc`. No supplied evidence records a harness setup that
  reproduces the pre-1903 failure; settle this criterion by build output and
  code reading.

## Notes

- The pre-1903 failure cannot be reproduced on a Windows 10 1903+ or Windows 11
  machine with the UTF-8 manifest active. Settle it by reading the code.
