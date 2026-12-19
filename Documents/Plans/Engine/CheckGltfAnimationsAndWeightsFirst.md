<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-19T21:17:43.123Z","dependsOn":[],"tier":2} -->
# Check glTF animations and skin weights before the code that relies on them

## Context

Two checks in the DataPacker glTF path run after code that already depends on
what they prove, so that code carries extra handling for input the checks
reject. Neither is a bug: the same models export and the same models fail today.
Both were found while reviewing the change that made bad animation channels and
bad skin weights fail the export, and the user chose to do them as separate
work.

**Animations are decoded up to three times.** `LoadAnimations`
(`DataPacker/Source/ExportJobs/Scene/SceneAnimationLoader.cpp:229`) is the only
check of a channel's target node, path, and keyframes. In
`DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp`:

- `HasSurvivingAnimationClip` (`:96-105`) decodes every clip into local buffers
  and keeps only whether one exists. `SetupSkeletonAndMaterials` (`:337`) calls
  it for a model without a skin, and `ValidateSkinAnimation` (`:359`) for a
  model with one.
- `DecodeAnimationSection` (`:567`) decodes them again into `SceneExportData`.
- For a model with a skin, `SetupSkeletonAndMaterials` skips the first decode
  and calls `DetermineAnimationPath` (`:341`) on unchecked channels. That is why
  `DetermineAnimationPath` tests `target_node >= 0`
  (`SceneAnimationLoader.cpp:191`).

**Skin weights are checked after the joint indices that need them.** In
`BuildVertices`
(`DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.cpp`), the joint loop
(`:234-248`) runs before the weight-sum check (`:257-265`). A primitive with
`JOINTS_0` and no `WEIGHTS_0` leaves `ModelVertex::f4Weight0` at its zero
default, so its weights sum to 0 and the sum check always rejects it. The joint
loop runs first, so it has to test `pfWeights != nullptr` (`:239`) and its
comment has to explain a missing-weights case (`:235-236`).

## Design

Recommended:

1. Call `LoadAnimations` once, in the `GltfSceneDecoder` constructor directly
   after `InsertNormalizationRootNode`, into the `animations`, `channels`,
   `keyframes`, and `cubicKeyframes` members of the `SceneExportData` it already
   receives. It must stay after the insertion, because `LoadAnimations` subtracts
   the inserted node from the numbers in its errors.
2. Delete `HasSurvivingAnimationClip`. `SetupSkeletonAndMaterials` and
   `ValidateSkinAnimation` take `const SceneExportData& rData`, as the other
   decoder steps take their data, and test `rData.animations.empty()`.
3. `DecodeAnimationSection` stops calling `LoadAnimations` and keeps its
   skeleton load and log lines.
4. Drop `rChannel.target_node >= 0` from `DetermineAnimationPath`. Both of its
   callers run after the constructor, which has rejected a negative target.
5. In `BuildVertices`, run the weight-sum check before the joint loop, both under
   `iSkinJointCount > 0`. Then drop the `pfWeights != nullptr` test inside the
   loop and the missing-weights sentence of its comment.

Two other `pfWeights != nullptr` tests in `BuildVertices` stay: the finite check
(`:229`) and the `f4Weight0` store (`:252`). The finite check runs before the sum
check, and both also run for a primitive whose node has no skin, where `WEIGHTS_0`
may be missing.

Rationale: `SceneExportData` already owns the decoded clips, so no new state is
needed, and each check then runs before everything that relies on it.

What changes for a model that fails anyway:

- A bad animation fails in the constructor, before any texture is encoded or
  published. It is then reported ahead of a skeleton, sampler, or other later
  fault in the same model.
- A vertex with both a bad weight sum and an out-of-range joint reports the
  weight sum.

This moves one documented order. `DataPacker/Source/ExportJobs/AGENTS.md`
`## Scene and Model` says texture publication and orphan sweeping precede the
pre-export skeleton/animation checks, and that a main-only export keeps its own
validation order. Update that passage to say animation decoding happens with
source loading and normalization.

## Critical files

- `DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp`
- `DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.h`
- `DataPacker/Source/ExportJobs/Scene/SceneAnimationLoader.cpp`
- `DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.cpp`
- `DataPacker/Source/ExportJobs/ExportScene.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`

## In scope

- `GltfSceneDecoder`: the constructor, `HasSurvivingAnimationClip` (deleted),
  `SetupSkeletonAndMaterials`, `ValidateSkinAnimation`, and
  `DecodeAnimationSection`, with their declarations and comments.
- `ExportScene::PreExport`: the arguments of its `SetupSkeletonAndMaterials` and
  `ValidateSkinAnimation` calls.
- `DetermineAnimationPath`: the `target_node >= 0` test.
- `BuildVertices`: the order of the weight-sum check and the joint loop, the
  loop's null test, and its comment.
- `DataPacker/Source/ExportJobs/AGENTS.md`: the sentences on glTF decoding phases
  and main-only validation order.

## Out of scope

- Which models are accepted, and the wording of every error.
- `LoadAnimations` and `InsertNormalizationRootNode` themselves.
- Removing `DetermineAnimationPath`, although only log lines use its result.
- The two `pfWeights != nullptr` tests named as staying.
- The Assimp decoder.
- The pack format, `ExportScene::kiVersion`, and
  `ExportScene::kiPreExportMarkerVersion`: valid output does not change.
- Committed tests or fixtures.

## Acceptance criteria

1. Packed output is byte-identical before and after the change for one skinned,
   animated model and one static model. Both are under
   `Projects/BrokenEngineSandbox/Data/Models/`: `SeaCreature2/scene.gltf` and
   `SpaceGliderGltf/scene.gltf`. Measure it this way:
   1. On the unedited tree, copy each `scene.gltf` to `PackCheck.gltf` in the
      same folder. The untracked copies make the build choose `Local` data mode;
      confirm that with both paths in `dataInputChanges`, as
      `.agents/skills/compile/references/runtime-data-mode.md` describes.
   2. Build ModelViewer Debug x64 through `/compile`. The retained log must show
      an `Exported:` line and no `Failed:` line.
   3. Record the SHA-256 of each `PackCheck.gltf.MODEL` beside its copy, and of
      each scene chunk `PackCheck.gltf.v<version>.<key>.chunk` under
      `%LOCALAPPDATA%\BrokenEngine\DataPackerCache\BrokenEngineSandbox\Models\<model>\`,
      with the chunk's last write time.
   4. Delete, by exact path, each copy and every file the build generated beside
      it: `.MODEL`, `.PreExport`, and the `.Texture<n>.<format>` files. Without
      this the next build finds the copies clean and exports nothing.
   5. Make the change and repeat steps 1 to 3. The hashes must match, and each
      scene chunk's last write time must be later, which shows it was exported
      again.
   6. Repeat step 4, and also delete the `PackCheck.gltf*` files in both cache
      folders by exact path. `git status` must show none of these files.
2. Scratch copies of `SeaCreature2/scene.gltf`, each with one edit, still fail
   their export, and leave nothing behind once cleaned up as above:
   - an animation channel whose `target.node` is past the last node fails with
     the "targets a node outside the model" error, naming the number in the file;
   - a primitive without `WEIGHTS_0` fails with the "skin weights that sum to 0"
     error;
   - a `skins[0].joints` list shortened until a weighted index is past its end
     fails with the "skin declares only" error.
3. `LoadAnimations` has one call site, and `HasSurvivingAnimationClip` is gone.
4. DataPacker builds through `/compile`.

## Notes

- Risk tier 2: it changes scoped tool behavior in one subsystem, namely the order
  of validation and so which error a doubly broken model reports, plus internal
  function signatures. Serialized bytes, determinism/CRC, wire, replay,
  threading, and trust boundaries are unchanged.
- The line numbers above are from the tree this Plan was written against; find
  the code by symbol.
