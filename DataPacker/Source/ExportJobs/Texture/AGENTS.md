# Texture Export Helpers

Texture transforms, intermediate-file I/O, and block encoding. The parent
ExportJobs hub owns asset matching and final chunk routing.

## Intermediate Contract

`Texture::Save` validates dimensions and mip count through
`ValidateTextureIntermediateDimensions` before encoding. The comment on
`TextureIntermediateHeader` in `Texture.h` owns the header layout. BCn and R16
intermediates are zlib-compressed on disk; half-float cubemap pre-pass output
remains raw. DataPacker never converts an intermediate: a BCn or R16 file whose
payload is not zlib fails its texture export. Readers must use the shared parser
and its returned payload offset rather than duplicating header math.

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

## See Also

- `../Island/AGENTS.md` - island texture producers and masking order
- `../../../../Engine/Source/File/AGENTS.md` - runtime chunk decompression
