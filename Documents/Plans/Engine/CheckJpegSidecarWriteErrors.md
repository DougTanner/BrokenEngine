<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-19T15:41:37.202Z","dependsOn":[],"tier":2} -->
# Check JPEG Sidecar Write Errors in DataPacker

## Context

`Texture::SaveJpegSidecar`
(`DataPacker/Source/ExportJobs/Texture/Texture.cpp:711-712`) writes the island
diagnostic JPEG through `stbi_write_jpg` and asserts that the result is not
zero. That assert catches a failed open, but not a failed write or close.

Root cause, in the vendored `ThirdParty/stb/stb_image_write.h`:

- `stbi_write_jpg` (lines 1616-1625) returns the result of
  `stbi_write_jpg_core`, the encoder, and returns `0` itself only when the file
  does not open.
- `stbi__stdio_write` (lines 284-287) discards the `fwrite` result.
- `stbi__end_write_file` (lines 339-342) discards the `fclose` result.

So when the volume fills up or a write fails after the file opens, the JPEG is
truncated, the assert passes, and island publication continues as if the
sidecar were complete. The four sidecars per leaf (`Masks.jpg`,
`AmbientOcclusion.jpg`, `Color.jpg`, `Normals.jpg`) all go through
`MaskMipSaveTexture` in
`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp:102-108`. They are
not in that file's `kpcDeliveredFiles`, so no later hash check covers them.

The consequence is limited: the sidecars are debug images a person looks at,
kept in the `Gaea/Diagnostics/` cache tree
(`DataPacker/Source/ExportJobs/Island/AGENTS.md`). No code reads them back, and
delivered textures and `.pack` files are not affected.

This was found by reading code. No real occurrence is recorded, and there is no
reproducer.

Originating gap: a pre-existing leftover, outside the scope of the work that
found it, which looked at how callers of the `stb` image writers report write
failures. No acceptance criterion of that work was unmet.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

In `Texture::SaveJpegSidecar`, replace the `stbi_write_jpg` call with two steps:

1. Encode into a local `std::string` with `stbi_write_jpg_to_func`
   (`ThirdParty/stb/stb_image_write.h:1607-1612`), using a callback that appends
   each block, with the same dimensions, component count, pixels, and quality.
   Keep the existing assert on the encoder result.
2. Write the string with the existing `WriteEntireFile`
   (`DataPacker/Source/FileManager.cpp:310-316`), which closes the stream and
   checks it with `VERIFY_SUCCESS`. `Texture.cpp` already includes
   `FileManager.h`.

Rationale: `ThirdParty/` must stay unmodified (`ThirdParty/AGENTS.md`), and
`WriteEntireFile` already provides the missing check, so no new file-writing
code is needed. Both `stb` entry points call the same encoder, so the JPEG bytes
do not change.

A failed write then throws from `common::Assert`, as a failed open already does,
and stops the publication before its completion file is written. The
truncated file may stay in the diagnostics cache, as it does for other
`WriteEntireFile` callers; the failure is reported, which is the gap being
closed.

Exposure: offline DataPacker only. No determinism/CRC, serialization, `.pack`,
version constant, replay, wire, client/server affinity, threading, or shader
change. One encoded JPEG is held in memory per call.

## Critical files

- `DataPacker/Source/ExportJobs/Texture/Texture.cpp` —
  `Texture::SaveJpegSidecar` (lines 711-712)
- `DataPacker/Source/FileManager.cpp` — `WriteEntireFile` (lines 310-316,
  reference only)
- `ThirdParty/stb/stb_image_write.h` — `stbi_write_jpg_to_func` (lines
  1607-1612, reference only)

## In scope

- The encode and write at the end of `Texture::SaveJpegSidecar` in
  `DataPacker/Source/ExportJobs/Texture/Texture.cpp` (lines 711-712).

## Out of scope

- The client capture writes in `Engine/Source/Graphics/Screenshot.cpp`. The
  user chose to leave them unchanged and accept the same gap there, so add no
  client-side change and no helper shared with the client.
- Any file under `ThirdParty/`.
- `WriteEntireFile`, the sidecar pixel conversion, quality, names, and
  locations, and `Texture::Save`.
- Staged or atomic replacement of the sidecar, and cleanup of a truncated one.

## Acceptance criteria

1. Static read: `Texture::SaveJpegSidecar` no longer calls `stbi_write_jpg`, and
   an encoder, open, write, or close failure each reaches an `ASSERT` or
   `VERIFY_SUCCESS` that throws.
2. Static read: the dimensions, component count, pixel data, and quality passed
   to the encoder are unchanged.
3. Build: `DataPacker` `Release|x64` builds with no warnings or errors.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): changes tool error handling
  within one subsystem, and reaches none of the surfaces that tier excludes.
- No live run is needed: ordinary exports do not trigger a write failure, and
  the supplied evidence records no setup that does.
