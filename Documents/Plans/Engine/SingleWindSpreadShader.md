<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T14:31:49.581Z","dependsOn":["Documents/Plans/Engine/RewriteStaleWindTiles.md"],"tier":2} -->
# Use one shader file for both wind spread pipelines

## Context

`Engine/Data/Shaders/Wind/WindSpreadOne.comp` and
`Engine/Data/Shaders/Wind/WindSpreadTwo.comp` are the same shader twice. A diff
shows two differences: the opposite `fWindTextureIndex` guard with its comment
(lines 37-39), and the wording of one comment about the input texture. Every
change to the shared work must be made and checked in both files, against root
`AGENTS.md` `## Directives` (DRY).

The guard is the only reason for two files. Today both wind dilates run every
frame and fill both active lists, so the guards select which spread does work.
The prerequisite Plan in `dependsOn` lets only the dilate for the texture being
written dispatch. The other active list then keeps its per-frame reset to zero
groups, its spread dispatches nothing, and the guard is redundant.

Nothing else ties the two pipelines to two files:

- `PipelineManager.cpp` creates both spread pipelines in one loop and gives each
  its own source texture, destination texture, active list, and occupancy
  buffer. The bindings and image format are the same in both files.
- One shader serving two pipelines is already in use:
  `kPipelineWindOccupancyDilateA` and `kPipelineWindOccupancyDilateB` both use
  `WindOccupancyDilate.comp`.
- Command recording, GPU timers, and pipeline names use the `Pipelines` values,
  not the shader. DataPacker picks up every `.comp` file and derives the
  `data::` name from its path, and only `PipelineManager.cpp` uses the two names.

## Design

First confirm in the source that only the dilate for the texture being written
dispatches. If both still do, stop: removing the guards would run both spreads
every frame.

Recommended:

1. Rename `WindSpreadOne.comp` to `WindSpread.comp`, delete its guard and the
   guard's comment, and keep the rest unchanged. Its remaining comment about the
   input texture is true for both pipelines.
2. Delete `WindSpreadTwo.comp`.
3. In `PipelineManager.cpp`, remove `shaderCrc` from
   `WindSpreadPipelineDescription` and both entries, and use
   `data::kShadersWindWindSpreadcompCrc` in the creation loop, as the wind
   dilate loop does with its shader.
4. Replace the two entries with one in `BrokenEngineSandbox.vcxproj` and its
   `.filters` file through `/update-vcxproj`.

Keep `WindSpreadCommon.h` separate. Folding it in would add a move, and comments
in `Engine/Source/Ui/WindWrappersBase.h` name it.

## Critical files

- `Engine/Data/Shaders/Wind/WindSpreadOne.comp`
- `Engine/Data/Shaders/Wind/WindSpreadTwo.comp`
- `Engine/Source/Graphics/Managers/PipelineManager.cpp`
- `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/BrokenEngineSandbox.vcxproj`
- `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/BrokenEngineSandbox.vcxproj.filters`

## In scope

- The rename, the guard removal, and the deletion of the second file.
- `WindSpreadPipelineDescription`, its two entries, and its creation loop.
- The project and filter entries for the two shader files.

## Out of scope

- Any other change to the spread code, including the `1e-10f` occupancy cutoff,
  and `WindSpreadCommon.h`.
- Merging the two pipelines or their `Pipelines` values: each needs its own
  descriptors.
- Command recording, dilation, bindings, and `fWindTextureIndex`, which
  `SmokeSpreadCommon.h` still reads.

## Acceptance criteria

- `WindSpread.comp` is the only wind spread `.comp` file, holds no
  `fWindTextureIndex` test, and serves both pipelines. No reference to the two
  old files or their `data::` names remains in source or project files.
- The shader export and the client build succeed, and Vulkan validation reports
  no new error.
- Wind-driven smoke looks unchanged while the camera is still, panning, and
  zooming, and while paused, checked through
  `.agents/references/visual-verification.md`.

## Notes

- Tier 2, trigger: scoped behavior in one client rendering subsystem. The result
  should look the same, but which spread runs now depends only on the active
  lists covered by `Engine/Data/Shaders/Wind/AGENTS.md`
  `## Sparse Dispatch Invariants`.
- No shared CPU/GLSL layout, `.pack` format, simulation, CRC, or wire exposure.
