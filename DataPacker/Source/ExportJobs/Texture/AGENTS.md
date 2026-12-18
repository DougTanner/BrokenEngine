# Texture Export Helpers

Texture transforms, intermediate-file I/O, block encoding, and
legacy-intermediate migration. The parent ExportJobs hub owns asset matching and
final chunk routing.

## Intermediate Contract

`Texture::Save` validates dimensions and mip count through
`ValidateTextureIntermediateDimensions` before encoding, then writes a magic
marker, dimensions, mip count, and the encoded payload. BCn and R16
intermediates are zlib-compressed on disk; half-float cubemap pre-pass output
remains raw. Readers must use the shared parser and its returned payload offset
rather than duplicating header math.

Intermediates written by `Texture::Save` and by both IBL cubemap pre-pass
writers in `ExportJobs/ExportCubemapIbl.cpp` are published through the shared
staged atomic replace helper `WriteStagedIntermediate` in `Texture.h`. A process
killed between the staged write and the replace leaves that stage behind as an
inert orphan nothing sweeps.

Final texture chunks use LZ4 and store compressed and uncompressed sizes for
`FileManager`. Raw intermediate input is decoded as needed and re-encoded for
the chunk; changing the intermediate or chunk contract requires coordinated
producer, exporter-version, shared-header, and runtime-reader updates.

## Encoding

Mip generation, format conversion, underwater masking, and direct BC4/5/7 block
compression are offline quality-sensitive work. Preserve deterministic inputs
and the configured BC7 base encoder; the optional bc7e.ispc route remains
disabled. BC4/BC5 encode and the BC4/BC5 cases of `DecodeBcnToRgba8` both stay
on `ComputeBc4Palette`. The shared worker pool dispatches bounded block-row
ranges, and whole encode chains remain serialized by the caller-held
`sEncodeMutex`;
[Common threading](../../../../Common/Threading/AGENTS.md) owns `Dispatch`
participation and reentrancy. `BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1` fails
before encoding in both the job entry point and shared encoding path.

## Migration

`MigrateLegacyIntermediates()` runs before readers consume cached intermediates.
It walks the tracked asset input directories
(`gpFileManager->mpInputDirectories`), not the `%LOCALAPPDATA%` cache, and
rewrites qualifying files in place. It is idempotent: files already carrying the
magic marker are skipped. Migration validates the legacy shape and payload
before that rewrite; preserve the ordering, because the write is not
transactional and it is changing tracked files. Dimensions, mip count, texture
format, and payload meaning must survive migration.

Eligibility is deliberately narrow: the inverse format map recognizes only the
BC4, BC5, BC7, and R16 intermediate extensions, and everything else is skipped.
The IBL (image-based lighting) `.R16G16B16A16_SFLOAT` cubemap intermediates are
excluded on purpose — they are legacy-shaped by design and carry no magic
marker, so they look exactly like unmarked files awaiting migration. Widening
the format map would zlib-wrap and re-header raw half-float cube faces and
silently break IBL.

## See Also

- `../Island/AGENTS.md` - island texture producers and masking order
- `../../../../Engine/Source/File/AGENTS.md` - runtime chunk decompression
