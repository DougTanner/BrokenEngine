<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T23:43:05.693Z","dependsOn":[],"tier":3} -->
# Bake Hulls and Hit Shapes of Animated Models in the Pose They Are Drawn In

## Context

DataPacker computes the hull, hull reach, hull bottom, hit shape and target
points of an animated model from positions the runtime never draws. All of them
come out in the wrong size and place.

- A scene with an animation clip keeps its `.MODEL` vertices mesh-local, because
  the runtime places them with node and joint matrices (`BuildVertices`,
  `DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.cpp`, lines 167-180).
- The normalization that centers the model and makes its longest extent -1..1 is
  hierarchy node 0, not part of those vertices (`InsertNormalizationRootNode`,
  `DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp`, lines 285-287;
  `AssimpSceneDecoder::AssimpSceneDecoder`,
  `DataPacker/Source/ExportJobs/Scene/AssimpSceneDecoder.cpp`, lines 777-794).
- The runtime applies the whole hierarchy when it draws
  (`AnimationData::EvaluateMaterial`, `Engine/Source/Graphics/AnimationData.cpp`,
  lines 417-461, and `Engine/Data/Shaders/Model/ModelSkinned.vert`, lines 19-50).
- `ExportModel::AlignPositions`
  (`DataPacker/Source/ExportJobs/ExportModel.cpp`, lines 124-143) applies only
  the sidecar alignment to the mesh-local positions. `ExportModel::BuildHull` and
  `ExportHitShape::Export` (`DataPacker/Source/ExportJobs/ExportHitShape.cpp`,
  line 495) both take its result. This is the root cause: a `.MODEL` file holds
  neither the hierarchy nor posed positions, so neither job can do better.

`DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model` says exported
default-pose geometry is centered with its longest extent spanning -1..1, and
the sidecar alignment is authored for that space.

Measured on the three tracked models with an animation, by posing the `.MODEL`
vertices with the source glTF's node and inverse-bind matrices. "Baked" agrees
with the `HullReach` and `HullBottom` constants in the generated `Model.h`:

| Model under `Projects/BrokenEngineSandbox/Data/Models/` | Reach baked | Reach drawn | Bottom baked | Bottom drawn |
|---|---|---|---|---|
| `MolniaFbx/source/MolniaAnimated.fbx.glb` | 19.759 | 4.002 | -0.226 | -0.520 |
| `MolniaGltf/scene.gltf` | 20.492 | 4.002 | -5.684 | -0.520 |
| `SeaCreature2/scene.gltf` | 40.960 | 0.978 | -67.804 | -1.000 |

ModelViewer reads the wrong hull today: `ComputeModelShadowBounds`
(`Engine/Source/Graphics/Render/Render.h`, lines 21-37) gives it the model's
shadow range (`Projects/ModelViewer/Source/ModelViewerApplication.cpp`, lines
301-314). No Sandbox ship uses one of the three models, so no Sandbox collision
is affected. Any animated model a game does use gets a wrong hull, target points
and `HullReach`.

The fault was found by an architecture review of
`DataPacker/Source/ExportJobs`. That review changed no code, so the fault is
older than it. The unmet criterion: these values are baked in the same
normalized default-pose space the runtime draws.

## Design

What follows is the author's recommendation.

1. **`.MODEL` carries the posed positions of an animated scene.** When
   `SceneExportData::animations` is not empty, `ExportScene::WriteModelFile`
   appends one `XMFLOAT3` per vertex, in the file's final vertex order, after the
   vertices. A static scene appends nothing: its vertices already are the posed
   positions, so its `.MODEL` bytes stay the same.
2. **Posing reuses the existing code.** `AccumulateDrawnBounds` already computes
   the default-pose position of each drawn vertex. Move that per-vertex step into
   one function in `SceneVerticesLoader` that both it and the export call.
   - Joint matrices are inverse bind times joint node world. Node worlds come
     from one parent-first pass over `SkeletonData::nodes`, which both decoders
     fill with node 0 holding the normalization, using the local matrix formula
     `AnimationData::Load` uses.
   - A material that is not skinned uses `MaterialNodeInfo::matMeshWorld`, which
     both decoders leave with the normalization included.
   - Compute the positions in `WriteModelFile` after
     `meshopt_optimizeVertexFetch`, walking each material's range of the final
     indices. Every vertex belongs to one effective material, so each has one
     position. `GenerateTangents` has already added its copies by then.
3. **One reader serves both jobs.** `ExportModel::ReadModelFile` returns the
   positions in `ModelFile`: from the appended section when the file ends exactly
   one section after the vertices, from `ModelVertex::f3Pos` when it ends at the
   vertices. Any other length still throws. `AlignPositions` and `BuildHull` take
   those positions instead of vertex bytes, and `ExportHitShape::Export` passes
   them on.
4. **Versions.** Bump the raw versions in `ExportScene::kiVersion`,
   `ExportModel::kiVersion` and `ExportHitShape::kiVersion`. No packed structure
   changes, so `common::DataHeader::kiVersion` stays.

Posing in the Model and HitShape jobs instead would need the skeleton in
`.MODEL` too, and would do the work twice. Baking the pose into the vertices
would break skinning.

Risk trigger: Tier 3, because it changes the `.MODEL` file layout and the hull
and target points that game simulation reads from the packs.

## Critical files

- `DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.h`, `.cpp`
- `DataPacker/Source/ExportJobs/ExportScene.h`, `.cpp`
- `DataPacker/Source/ExportJobs/ExportModel.h`, `.cpp`
- `DataPacker/Source/ExportJobs/ExportHitShape.h`, `.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`
- `Common/DataFile.h` (comment only)

## In scope

- `AccumulateDrawnBounds`: its per-vertex posing step moved into a shared
  function.
- `ExportScene::WriteModelFile`, its two calls, and the computation of the
  posed positions it writes.
- `ExportModel::ModelFile`, `ReadModelFile`, `AlignPositions` and `BuildHull`,
  with their calls in `ExportModel::Export` and `ExportHitShape::Export`.
- The three version bumps, and the tracked `.MODEL` and `.PreExport` files the
  export then rewrites.
- `DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model` and
  `## Model Alignment`, and the comments on `common::ModelOutline`,
  `common::ModelHitShape` and the changed `ExportModel` members, where they
  describe which positions the bakes use.

## Out of scope

- The packed GPU vertices, skinning, animation data, and every runtime reader.
- Hulls that follow an animation; the bakes use the default pose only.
- Sidecar values, hardpoints, and how the hull and hit shape are built from the
  positions.
- When the Model and HitShape packs are published.

## Acceptance criteria

- DataPacker, ModelViewer, and the BrokenEngineSandbox client and server build,
  and the data export succeeds.
- The generated `Model.h` gives the three models of the table the "drawn" reach
  and bottom, to three decimals.
- Compared with an export of the same inputs without the change, the `HullReach`
  and `HullBottom` constants of every other model are the same, and so is the
  `.MODEL` file of every scene without an animation.
- The Model chunk of each of the three models keeps its index and vertex bytes;
  only its outline differs.
- Every target point in the HitShape chunks of the two Molnia models lies within
  4.000 of the origin in x and 1.427 in y.

## Notes

- The three "drawn" results also follow from the normalization: the Molnia
  sidecars scale by 4, and `SeaCreature2` has no sidecar.
- The scene version bump re-runs the pre-export of every scene, including its
  texture encoding, so the first export after the change is slow.
- The measurements come from the tracked source and `.MODEL` files. No live run
  was made, and none is needed to settle the criteria.
