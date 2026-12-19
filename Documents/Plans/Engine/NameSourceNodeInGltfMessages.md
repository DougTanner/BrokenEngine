<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-19T20:15:29.601Z","dependsOn":[],"tier":2} -->
# Name the source file's node in two DataPacker glTF messages

## Context

Two DataPacker messages can print a glTF node number one higher than the number
in the author's file, so a person fixing the model is pointed at the wrong node.
No packed output is affected.

Root cause, confirmed from source: `InsertNormalizationRootNode`
(`DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp:181-278`, added by
commit `601012a8d`) inserts a synthetic node at index 0 and raises every
nonnegative node reference by one. Code that runs after it sees raised numbers.
Both messages live in functions that run on both sides of that insertion, so the
printed number is right from one caller and one too high from the other:

| Message | Caller before the insertion (right) | Callers after it (one too high) |
| --- | --- | --- |
| Parent-order error in `LoadSkeletonData`, `SceneSkeletonLoader.cpp:211`, which prints the node and its parent | `InsertNormalizationRootNode` (`GltfSceneDecoder.cpp:206`), only when a drawn primitive is skinned | `SetupSkeletonAndMaterials` (`:340`) and `DecodeAnimationSection` (`:557`) |
| `COLOR_0` warning in `LoadVertices`, `SceneVerticesLoader.cpp:456` | `InsertNormalizationRootNode` (`:195`) | `DecodeVertices` (`:378`) |

What the author sees today:

- A model with a drawn skinned primitive and a child listed before its parent
  fails in the first caller, with the right numbers. An animated model without
  one passes that point and fails in `SetupSkeletonAndMaterials`, with both
  numbers one too high.
- Each primitive with `COLOR_0` is warned about twice in one export, once with
  the right node number and once with the next one, as if two nodes were at
  fault.

The animation channel errors in `LoadAnimations`
(`DataPacker/Source/ExportJobs/Scene/SceneAnimationLoader.cpp`) had the same
fault and already print the source number through `iSourceNode`. That function
only ever runs after the insertion, so it subtracts one unconditionally. Copying
that here would make the callers that are right today print a number one too low.

## Design

Recommended: each caller says how many nodes have been inserted ahead of the
source file's nodes, and the message subtracts that count.

- Give `LoadSkeletonData` a second parameter, `int64_t iInsertedNodeCount`, and
  subtract it from both numbers in the parent-order error.
  `InsertNormalizationRootNode` passes 0; `SetupSkeletonAndMaterials` and
  `DecodeAnimationSection` pass 1.
- Give `LoadVerticesContext` a member `int64_t iInsertedNodeCount = 0`, and
  subtract it from the node number in the `COLOR_0` warning. `DecodeVertices`
  sets it to 1; `InsertNormalizationRootNode` leaves it 0.

Only the printed numbers change. The indices used for lookups, parent links, the
effective-material key, and the packed skeleton stay raised.

Rationale: the insertion state is known at each call site, so no new model state
or detection is needed. Checking node order once before the insertion instead is
not equivalent: it would reject static models, which export today whatever their
node order.

## Critical files

- `DataPacker/Source/ExportJobs/Scene/SceneSkeletonLoader.cpp`
- `DataPacker/Source/ExportJobs/Scene/SceneSkeletonLoader.h`
- `DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.cpp`
- `DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.h`
- `DataPacker/Source/ExportJobs/Scene/GltfSceneDecoder.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`

## In scope

- `LoadSkeletonData`: its signature and the parent-order error text arguments.
- `LoadVerticesContext`: the one new member.
- `LoadVertices`: the node number argument of the `COLOR_0` warning.
- The `LoadSkeletonData` calls in `InsertNormalizationRootNode`,
  `SetupSkeletonAndMaterials`, and `DecodeAnimationSection`, and the
  `LoadVerticesContext` initializer in `DecodeVertices`.
- `DataPacker/Source/ExportJobs/AGENTS.md`: only its existing sentences on which
  node index an error names and on the `COLOR_0` warning, if the change makes
  them incomplete.

## Out of scope

- `LoadAnimations` and its errors, which are already right.
- `InsertNormalizationRootNode`'s insertion and reference raise.
- The duplicate `COLOR_0` warning: both lines stay, now naming the same node.
- Debug and verbose log lines that print node numbers or counts, such as the
  material split and material transform lines; they describe the packed skeleton,
  whose numbers are the raised ones.
- When either message is raised, and any other message wording.
- The pack format, `ExportScene::kiVersion`, and
  `ExportScene::kiPreExportMarkerVersion`.
- Committed tests or fixtures.

## Acceptance criteria

Use scratch glTF files that are not committed. The evidence this Plan is based on
is source reading; no export run was recorded.

1. An animated model with no skin, whose source node 1 is the parent of source
   node 0, fails its export with an error naming node 0 and parent node 1.
2. The same node order in a model with a drawn skinned primitive names the same
   source numbers, as it does today.
3. A model whose source node N draws a primitive with `COLOR_0` logs warnings
   that all name node N.
4. A valid skinned model exports a byte-identical pack chunk before and after
   the change.
5. DataPacker builds through `/compile`.

## Notes

- Risk tier 2: it changes one tool's diagnostic output and an internal function
  signature. Its highest trigger is scoped tool behavior in one subsystem.
  Nothing reaches determinism/CRC, wire, serialization, replay, threading, or a
  trust boundary.
- The fault is older than the change that corrected `LoadAnimations`: the
  parent-order error dates from commit `51c0f0a2a` and was right until
  `601012a8d` added the insertion; the `COLOR_0` warning arrived in `601012a8d`
  with the fault. The user kept that change to the animation errors and left
  these two messages for a follow-up.
