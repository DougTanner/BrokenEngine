<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T23:43:08.609Z","dependsOn":[],"tier":1} -->
# Write Every Texture Chunk Through One Function

## Context

`ExportTexture` has five copies of the code that writes a finished texture
chunk. Each copy compresses the payload with `Lz4Compress`, calls
`AllocateHeaderAndData`, sets `iUncompressedSize`, fills
`ChunkHeader::textureHeader`, and copies the compressed bytes
(`DataPacker/Source/ExportJobs/ExportTexture.cpp`):

| Function | Lines |
|---|---|
| `ProcessKtxCubemap` | 171-181 |
| `ProcessRawTexture` | 244-254 |
| `ProcessLiveCubemap` | 295-306 |
| `ProcessArrayTexture` | 344-354 |
| `ProcessRegularTexture` | 365-375 |

The runtime decompresses all of them by one rule, and one
`ExportTexture::kiVersion` covers them, so a change to that rule must be made
five times. The five differ only in the payload and the `common::TextureHeader`
values.

An architecture review of `DataPacker/Source/ExportJobs` found this. That review
changed no code, so the copies are older than it. The unmet criterion:
`ExportTexture` has one implementation of writing the final texture chunk.

## Design

The author recommends one private member function of `ExportTexture` that takes a
`const common::TextureHeader&` and the uncompressed payload as
`std::span<const std::byte>`, and does the five steps above. The uncompressed
size is the span's size, which equals the value each copy stores today. Copy only
the compressed bytes: the span `AllocateHeaderAndData` returns is rounded up to
the alignment.

It is a member because `AllocateHeaderAndData` is one. Each `Process` function
keeps its payload preparation, validation, and header values, and ends with the
call. `ProcessRegularTexture` keeps its lock to the end of the function, as now.

The output bytes do not change, so `ExportTexture::kiVersion` stays.

Risk trigger: Tier 1, because it is local work inside one class that preserves
behavior and changes no public signature, chunk layout, or version.

## Critical files

- `DataPacker/Source/ExportJobs/ExportTexture.h`
- `DataPacker/Source/ExportJobs/ExportTexture.cpp`

## In scope

- One new private member function of `ExportTexture`.
- The line ranges in the table above, replaced by calls to it.

## Out of scope

- `ExportTexture::Handles`, `ExportTexture::Export`, and format selection.
- Payload preparation and validation, including the size check in
  `ProcessRawTexture` and the cubemap face names in `ProcessLiveCubemap`.
- `ExportJob::AllocateHeaderAndData`, `Lz4Compress`, and `ExportIsland`.

## Acceptance criteria

- DataPacker builds.
- `Lz4Compress` and `AllocateHeaderAndData` are each called once in
  `ExportTexture.cpp`.
- With every texture exported again by the changed code, each entry of the
  texture manifest has the same path CRC, size, and content CRC as in an export
  of the same inputs without the change.

## Notes

- Cached chunks hide a difference, because a clean job is packed from its cached
  bytes. To export every texture again, raise the raw number in
  `ExportTexture::kiVersion` for the comparison run only, then restore it. The
  version is part of the cache file name and not of the chunk.
