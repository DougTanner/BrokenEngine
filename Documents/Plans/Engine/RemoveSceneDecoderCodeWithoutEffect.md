<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T14:36:17.602Z","dependsOn":[],"tier":2} -->
# Remove Scene Decoder Code That Has No Effect

## Context

The glTF scene decoder holds four pieces of code that change no exported byte,
and its documentation misstates when one check runs. All were confirmed in
source at commit `ca0d4df83` and predate the review that found them. Paths below
are relative to `DataPacker/Source/ExportJobs/Scene/`.

- **`DetermineAnimationPath`** (`SceneAnimationLoader.cpp:177-198`, declared at
  `SceneAnimationLoader.h:10-12`) has one caller, `GltfSceneDecoder.cpp:554`,
  which uses the result only in the debug log line at `:556`. That line is wrong
  for `Projects/BrokenEngineSandbox/Data/Models/SeaCreature2/scene.gltf`: one
  channel targets node 5, which is not a skin joint, so the log says
  `NODE-BASED` although the mesh is skinned.
- **`Parent::iNodeIndex`** (`SceneVerticesLoader.h:22`) is written at
  `SceneVerticesLoader.cpp:398` and `GltfSceneDecoder.cpp:365` and never read.
- **`IsNormal`, `IsNonOcclusionUse`, and `IsOcclusion`**
  (`SceneVerticesLoader.h:45-47`, `SceneVerticesLoader.cpp:496-517`) are called
  from outside their file only by `ComputeTextureFormats`
  (`GltfSceneDecoder.cpp:71-89`). `IsOcclusion` returns false when the same slot
  has a non-occlusion use, but `ComputeTextureFormats` already collects those
  uses for the whole image and picks BC4 only when there are none.
- **Two unreachable checks.** `AppendIndices` returns early on missing indices
  (`SceneVerticesLoader.cpp:297-300`), but its only caller (`:484`) has already
  thrown for them at `:423`. The `ASSERT` on `rPrimitive.material` at `:464`
  follows `rModel.materials.at(rPrimitive.material)` at `:442`, which already
  throws for a negative index.
- **Documentation.** `DataPacker/Source/ExportJobs/AGENTS.md`
  `## Scene and Model` says texture publication and orphan sweeping precede the
  mesh/material checks. `InsertNormalizationRootNode` calls `LoadVertices`
  (`GltfSceneDecoder.cpp:234-251`) from the decoder constructor (`:298`), so the
  checks on drawn vertices run during normalization, before any texture is
  published. The code is right: an invalid mesh fails before existing outputs
  change.

## Design

- Delete `DetermineAnimationPath`, its declaration and comment, its call, and
  the log line.
- Delete `Parent::iNodeIndex` and its two initializers.
- Move the texture tests, with their `UsesTexture` helper, into
  `GltfSceneDecoder.cpp` beside `ComputeTextureFormats` as file-local code.
  Delete the three header declarations and the `struct Material` forward
  declaration that only they use. Reduce the occlusion test to the
  `occlusionTexture` slot lookup.
- Delete the early return and the `ASSERT`.
- Correct the documentation sentence: normalization already validates the drawn
  vertices, and only the remaining mesh and material checks follow texture
  publication.

Every format choice stays the same, including BC5 for an image with any normal
use, which commit `fd21eb16b` chose on purpose. `ExportScene::kiVersion` stays
unchanged.

## Critical files

- `DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp`
- `DataPacker/Source/ExportJobs/Scene/SceneAnimationLoader.cpp`
- `DataPacker/Source/ExportJobs/Scene/SceneAnimationLoader.h`
- `DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.cpp`
- `DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.h`
- `DataPacker/Source/ExportJobs/AGENTS.md`

## In scope

- `DetermineAnimationPath`, its declaration, and its call and log line in
  `GltfSceneDecoder::DecodeAnimationSection`.
- `Parent::iNodeIndex` and its initializers in `LoadVertices` and
  `GltfSceneDecoder::DecodeVertices`.
- `UsesTexture`, `IsNormal`, `IsNonOcclusionUse`, `IsOcclusion`, their
  declarations, and their use in `ComputeTextureFormats`.
- The early return in `AppendIndices` and the material `ASSERT` in
  `LoadVertices`.
- The one sentence in `DataPacker/Source/ExportJobs/AGENTS.md`
  `## Scene and Model` that orders texture publication and the mesh/material
  checks.

## Out of scope

- `MaterialNodeInfo::iNodeIndex`, which is read.
- The order of the export phases, and every other check or error message.
- Any change to which texture format an image gets.

## Acceptance criteria

- A search of `DataPacker/` finds no `DetermineAnimationPath`, no
  `Parent::iNodeIndex` initializer, and no texture test declared in
  `SceneVerticesLoader.h`.
- A fresh, uncached export of the tracked BrokenEngineSandbox scenes writes the
  same bytes as before the change, texture intermediates included.
- DataPacker compiles and links.

## Notes

- Tier 2: behavior is unchanged apart from one debug log line, but the change
  removes function signatures from two headers, which Tier 1 excludes.
- No simulation, CRC, serialization, wire, replay, threading, or shader
  exposure.
