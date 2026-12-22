<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T18:02:45.469Z","dependsOn":[],"tier":1} -->
# Remove the unused axis-aligned quad vertex shader

## Context

No pipeline uses `Engine/Data/Shaders/Quads/QuadsAxisAligned.vert`. A deep
analysis of the Quads shaders found this by code reading. A repository-wide
search for the file name and for its generated constant
`kShadersQuadsQuadsAxisAlignedvertCrc` finds only two Visual Studio entries:
`BrokenEngineSandbox.vcxproj:586` and
`BrokenEngineSandbox.vcxproj.filters:1733-1735`.

The shader is still processed everywhere a used one is:

- DataPacker exports and packs every `.vert` file it finds
  (`DataPacker/Source/Main.cpp:388-398`,
  `DataPacker/Source/ExportJobs/ExportShader.cpp:301-305`).
- The client loads every shader chunk at startup
  (`Engine/Source/File/FileManager.h:136-139`) and creates a Vulkan shader
  module from it (`Engine/Source/Graphics/Managers/PipelineManager.cpp:23-76`,
  `Engine/Source/Graphics/Objects/Shader.cpp:35`).

No timing was measured, and this Plan claims no speed improvement.

## Design

Recommended correction: delete the shader file and remove its two project
entries through `/update-vcxproj`. Nothing replaces it, because every
axis-aligned quad draw already uses `QuadsAxisAlignedVisibleArea.vert`.

DataPacker rebuilds the shader pack and generated header by itself when a source
file is deleted (`DataPacker/Source/AGENTS.md` `## Design Patterns`), so no
version bump is needed.

## Critical files

- `Engine/Data/Shaders/Quads/QuadsAxisAligned.vert`
- `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/BrokenEngineSandbox.vcxproj`
- `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/BrokenEngineSandbox.vcxproj.filters`

## In scope

- Deletion of `QuadsAxisAligned.vert`.
- Its one `<None>` entry in each of the two project files.

## Out of scope

- `AxisAlignedQuadLayout` in `ShaderLayoutsBase.h`, which other shaders and the
  C++ instance buffers still use.
- `QuadsAxisAlignedVisibleArea.vert`, `QuadsVisibleArea.vert`, and
  `QuadsFullscreen.vert`, which all have pipelines.
- `Quads/AGENTS.md`, which describes the surviving shaders and stays correct.
- Shader export, loading, and module creation code.

## Acceptance criteria

- No tracked file outside `Documents/` names `QuadsAxisAligned.vert`, and the
  regenerated shader header has no `kShadersQuadsQuadsAxisAlignedvertCrc`.
- Every remaining `.vert` file in `Engine/Data/Shaders/Quads/` is named by a
  pipeline.
- The data export succeeds and the client builds.

## Notes

- Tier 1, trigger: local behavior-preserving removal plus project membership.
  The pack holds one chunk fewer, but its format does not change.
- The shader is client-only render data, so there is no CRC, wire, grid save, or
  replay exposure.
