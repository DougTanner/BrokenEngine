<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T19:59:18.469Z","dependsOn":[],"tier":2} -->
# Return void from Texture::Save

## Context

`Texture::Save` (`DataPacker/Source/ExportJobs/Texture/Texture.h:164`,
`DataPacker/Source/ExportJobs/Texture/Texture.cpp:905-923`) returns
`std::vector<std::byte>` containing the encoded, uncompressed mip-chain buffer
(`data`) after compressing and staging it to disk.

Zero callers consume that return value:

- `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp:112`:
  `rTexture.Save(rSavePath, vkFormat, saveOptions);`
- `DataPacker/Source/ExportJobs/Texture/MigrateLegacyIntermediates.cpp:157`:
  `texture.Save(rPath, vkFormat, {});`
- `DataPacker/Source/ExportJobs/ExportScene.cpp:717`:
  `texture.Save(rAttempt.stagingPath, rAttempt.vkFormat, {});`

The last caller that consumed the returned buffer was removed when island
texture encoding moved out of `ExportIsland` into `PublishedIslandBake` and
thumbnail decoding switched to pinned published BC intermediates. Returning
`data` now keeps the full uncompressed mip-chain buffer alive across
`WriteStagedIntermediate` solely to construct a return value every caller
immediately discards.

Originating gap: proven out-of-scope residual after island BC texture encoding
stopped consuming `Texture::Save`'s return value.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. Change `Texture::Save`'s return type from `std::vector<std::byte>` to `void`
   in `DataPacker/Source/ExportJobs/Texture/Texture.h:164` and
   `DataPacker/Source/ExportJobs/Texture/Texture.cpp:905-923`.
2. In `Texture::Save` (`Texture.cpp:907-922`), pass `Export(vkFormat, options)`
   directly to `ZlibCompress` (or let the uncompressed buffer go out of scope
   before `WriteStagedIntermediate`) and remove `return data;`. Rationale:
   removes the dead return value from the public method signature and releases
   the uncompressed mip-chain allocation before staging I/O.

Exposure: DataPacker-only public method signature on `Texture`. On-disk texture
intermediate bytes, `WriteStagedIntermediate` staging/atomic replace semantics,
`.pack` output, and runtime readers are unchanged. No determinism/CRC, wire,
serialization, save/replay, threading, or trust-boundary exposure.

## Critical files

- `DataPacker/Source/ExportJobs/Texture/Texture.h` — `Texture::Save`
  declaration (line 164)
- `DataPacker/Source/ExportJobs/Texture/Texture.cpp` — `Texture::Save`
  definition (lines 905-923)
- `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp` — caller
  (line 112, verification only)
- `DataPacker/Source/ExportJobs/Texture/MigrateLegacyIntermediates.cpp` —
  caller (line 157, verification only)
- `DataPacker/Source/ExportJobs/ExportScene.cpp` — caller (line 717,
  verification only)

## In scope

- Changing `Texture::Save` to return `void` in
  `DataPacker/Source/ExportJobs/Texture/Texture.h:164` and
  `DataPacker/Source/ExportJobs/Texture/Texture.cpp:905-923` and dropping the
  unused return buffer.

## Out of scope

- Changing `Texture::Export`, `ZlibCompress`, `WriteStagedIntermediate`,
  intermediate file format, or caller behavior.

## Acceptance criteria

1. Static read: `Texture::Save` returns `void` in `Texture.h` and
   `Texture.cpp`, and no caller expects a return value from `Texture::Save`.
2. Build verification: `DataPacker|Release|x64` (and `Debug|x64` if checked)
   builds cleanly with zero warnings or errors.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): changes a public member function
  signature within one tool subsystem (`DataPacker/Source/ExportJobs/Texture`);
  no determinism, CRC, wire, serialization, save/replay, threading,
  build/bootstrap coordination, or trust-boundary exposure.
