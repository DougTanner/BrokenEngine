<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T18:06:23.217Z","dependsOn":[],"tier":2} -->
# Reject Non-Finite glTF Vertex Positions and Inverse-Bind Matrices

## Context

The glTF scene path reads two kinds of float from the source file without
checking that they are finite. Both gaps were confirmed by reading the code, not
by running an export, and both predate the change whose preparation found them.
Paths below are relative to `DataPacker/Source/ExportJobs/` unless they start at
the repository root.

- **Inverse-bind matrices.** `LoadSkeletonData`
  (`Scene/SceneSkeletonLoader.cpp:175-187`) checks the accessor's type, count,
  and byte range, then copies all 16 floats of each joint's matrix unchecked.
  They are written into the scene's animation section
  (`ExportScene.cpp:1143-1145`), and `AnimationData::Load`
  (`Engine/Source/Graphics/AnimationData.cpp:187-191`) copies them without a
  check. The runtime multiplies each one into the joint matrix it draws with
  (`AnimationData.cpp:447-448`), so a bad matrix breaks every vertex weighted to
  that joint.
- **Vertex positions.** `BuildVertices` (`Scene/SceneVerticesLoader.cpp:179`)
  stores `f3Pos` unchecked, while it passes `NORMAL`, `TANGENT`, `TEXCOORD_n`,
  and `WEIGHTS_0` to `RequireFiniteComponents` (`:121-130`). A bad position does
  not reach a published model pack: `ExportModel::AlignPositions`
  (`ExportModel.cpp:134`) rejects it. But that is a later, separate job. By then
  the scene job has succeeded and has written the bad `.MODEL` file and a
  current `.PreExport` proof into `Data/`, and the error names neither the
  primitive nor the vertex.

The bounds check in `InsertNormalizationRootNode`
(`Scene/GltfSceneDecoder.cpp:260`) looks as if it covers both, but it does not.
`AccumulateDrawnBounds` (`Scene/SceneVerticesLoader.cpp:482-522`) calls
`XMVectorMin(rVecMin, vecPosition)` and the matching `XMVectorMax`. On SSE these
are `_mm_min_ps` and `_mm_max_ps`, which return the second operand when either
one is NaN. A NaN position therefore enters the bounds, and the next vertex
replaces it. The check fires only when the last drawn vertex is NaN. Otherwise
the bounds cover only the vertices after the last NaN one, so the model is also
centered and scaled wrongly.

`.agents/references/cpp-conventions.md` requires a non-finite value read from a
file to be rejected. The Assimp path already does so
(`Scene/AssimpSceneDecoder.cpp:293,593`), and so do the glTF animation reads
(`AccessorFloats`, `Scene/SceneAnimationLoader.cpp`).

No asset hits this today: a parse of the 17 tracked glTF and GLB files under
`Engine/Data` and `Projects/BrokenEngineSandbox/Data` read every `POSITION` and
inverse-bind float and found none that is NaN or infinite.

## Design

The author recommends checking each value where it is read, as the neighboring
code does:

1. In `BuildVertices`, after `f3Pos` is stored, pass its three components to
   `RequireFiniteComponents` as `"POSITION"`, in the form the `NORMAL` check
   uses. The packed value also covers a finite source position that a static
   export's mesh-world matrix overflows. Update the comment above
   `RequireFiniteComponents` that lists which attributes pass the packed value.
2. In `LoadSkeletonData`, check the 16 floats of each joint's matrix with
   `std::isfinite` before storing it, and throw `std::runtime_error` in the
   style of the function's other inverse-bind errors, naming the joint index.
3. Update the sentence in `AGENTS.md` `## Scene and Model` that lists the
   non-finite glTF attributes that fail the export.

Both checks run in the normalization pass, before the first write to `Data/`.

The alternative is one check of each transformed position inside
`AccumulateDrawnBounds`. It is not recommended: it misses the matrix of a joint
no drawn vertex uses, its error cannot name the source value, and the Assimp
path shares the function.

Recommendation: leave `ExportScene::kiVersion` unchanged. The checks change no
bytes for a valid asset.

## Critical files

- `DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.cpp`
- `DataPacker/Source/ExportJobs/Scene/SceneSkeletonLoader.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`

## In scope

- `BuildVertices`: the finite check on `f3Pos`.
- The comment above `RequireFiniteComponents`.
- `LoadSkeletonData`: the finite check on the inverse-bind floats.
- `DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model`: the sentence
  listing the non-finite glTF attributes that fail the export.

## Out of scope

- `AccumulateDrawnBounds` and the bounds check in `InsertNormalizationRootNode`,
  which still rejects infinite bounds.
- glTF node translation, rotation, scale, and matrix values.
- `ExportModel::AlignPositions`, the runtime loader, the Assimp path, and any
  asset edit.

## Acceptance criteria

- Before editing, read the `POSITION` and inverse-bind floats of every project's
  glTF and GLB files under a DataPacker input root, private projects included.
  If one is not finite, stop and return to the user, because the check would
  fail that asset's export. Report a private asset to the user only, never in a
  file of this repository.
- Using an uncommitted copy of a tracked skinned scene, such as
  `Projects/BrokenEngineSandbox/Data/Models/SeaCreature2/scene.gltf`, the scene
  export fails with the new error for each of these, placed so that the last
  drawn vertex is unaffected: a NaN position, and a NaN inverse-bind value. The
  unedited code exports the scene in both cases.
- A fresh, uncached export of an unmodified tracked skinned scene writes the
  same bytes as before the change.
- DataPacker compiles and links.

## Notes

- Tier 2: the change adds checks inside one unit at an existing boundary; the
  format and trust stay unchanged. It is not Tier 1, because a file that exports
  today would be rejected.
- No version bump means a scene with a valid cache entry is not checked until
  its next export.
- No simulation, CRC, wire, replay, threading, or shader exposure.
