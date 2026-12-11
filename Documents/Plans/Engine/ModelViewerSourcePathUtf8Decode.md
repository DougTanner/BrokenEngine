<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T17:03:43.314Z","dependsOn":[],"tier":2} -->
# Decode the Packed Model Path as UTF-8 in ModelViewer Source Metadata Lookup

## Context

DataPacker writes each chunk header's `pcPath` as UTF-8: `ExportJob`'s chunk
header write in `DataPacker/Source/ExportJobs/ExportJob.cpp` copies
`common::ToString(relativeFile.native())` (UTF-16 to UTF-8,
`Common/StringUtils.cpp`) into `pChunkHeader->pcPath`.

ModelViewer reads it back through the ANSI code page. `LoadModelMetadata`
(`Projects/ModelViewer/Source/ModelViewerMetadata.cpp`) builds

`std::filesystem::path sourceRelativePath(rChunks.at(rScene.modelCrc).pHeader->pcPath);`

from the `const char*`, which MSVC decodes through `__std_fs_code_page()`: the
process ANSI code page, because ModelViewer builds with `CharacterSet`
MultiByte
(`Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj`),
embeds no `activeCodePage` manifest, and sets no UTF-8 locale (the only
`setlocale` call, in `engine::InitializeLocalization`, runs from the `Game`
constructor, and ModelViewer constructs no `Game`). For a model path holding
any non-ASCII character, the decoded relative path differs from the source
file's name (for example `é`, UTF-8 `C3 A9`, decodes under code page 1252 as
`Ã©`), so neither candidate under the checkout's `Engine/Data` or the project
`Data` root exists, `iMatches` is 0, and the function throws `Expected one
source for ...`. The catch shows `Load failed: ...` and leaves
`kMetadataLoaded` clear, so the source metadata tabs cannot Save for that model
(`Projects/ModelViewer/AGENTS.md` `## Source metadata authoring`: missing
source ownership disables Save).

This is pre-existing: the UTF-8 write and the ANSI read both predate the
DataPacker change that made DataPacker's process code page UTF-8 (an embedded
`activeCodePage` manifest, `DataPacker/Source/AGENTS.md` `## Architecture`).
That change lets DataPacker export a scene whose name holds such characters, so
the mismatch becomes reachable for a newly exportable scene. Found by that
change's adversarial review; its scope was DataPacker only.

The other ModelViewer consumers of `pcPath` already treat it as UTF-8: the
catalog sort (`std::strcmp`), the `--scene-path` comparison against
`engine::gLaunchOptions.scenePath` (UTF-8 from `common::ToString`,
`Engine/Source/LaunchOptions.cpp`), the ImGui catalog `Selectable`, and the
rest-preview `LOG`.

## Design

Recommended: construct `sourceRelativePath` from
`common::Utf8ToWide(rChunks.at(rScene.modelCrc).pHeader->pcPath)`
(`Common/StringUtils.h`), so the path holds the same UTF-16 text DataPacker
encoded. `Utf8ToWide` returns valid UTF-8 unchanged as UTF-16, and an all-ASCII
path decodes to the same characters as today, so every current model resolves
the same source and sidecar.

Tier 2 trigger: one subsystem's tool behavior (ModelViewer source metadata
lookup). No determinism/CRC, `.pack`, manifest, `kiVersion`, wire, replay,
threading, or allocation-tracking change: the line runs on the main thread
inside the existing `ScopedSuppressAllocationTracking` scope, and the packed
data is unchanged.

## Critical files

- `Projects/ModelViewer/Source/ModelViewerMetadata.cpp`

## In scope

- `LoadModelMetadata`'s `sourceRelativePath` construction from the model
  chunk header's `pcPath`.

## Out of scope

- The `Expected one source for {} under {}; found {}` message in
  `LoadModelMetadata`, whose `.string()` arguments narrow through the ANSI code
  page and throw for a character outside it; it runs only when the source is
  missing or ambiguous, and the catch still reports a load failure.
- Every other `pcPath` consumer in ModelViewer, and DataPacker's `pcPath`
  write.
- A manifest, `CharacterSet`, or locale change for ModelViewer.
- `common::Utf8ToWide` and `FindExecutableCheckout`.

## Acceptance criteria

- `LoadModelMetadata` builds `sourceRelativePath` from
  `common::Utf8ToWide(...pcPath)`, and no other line changes (diff check).
- ModelViewer builds `Release|x64` through `/compile`.
- Live check: with a byte copy of
  `Engine/Data/Models/DualGeodesicIcosahedron/DualGeodesicIcosahedron.gltf`
  named with a non-ASCII character (for example
  `DualGeodesicIcosahedronCopyé.gltf`) exported into the Sandbox data,
  selecting that scene in ModelViewer through `/agent-harness`
  (`--scene-path` set to its packed path) shows the no-sidecar status rather
  than `Load failed`, and an all-ASCII model still loads its sidecar; delete the
  copy and its generated `.MODEL` and `.PreExport` files by exact path
  afterwards. The supplied evidence records no reproducing run, so the
  executing session establishes the harness steps.

## Notes

The defect was established by code reading; no ModelViewer run with a
non-ASCII model path was recorded.
