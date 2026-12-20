<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-19T23:53:31.036Z","dependsOn":[],"tier":1} -->
# Read ModelViewer skin components through real arrays

## Context

`ForEachRestPosition` in `Projects/ModelViewer/Source/ModelViewerMetadata.cpp`
skins each drawn vertex on the CPU. At `:81-82` it takes the address of one
float member and later subscripts all four components from it:

```cpp
const float* pfJoints = &vertex.f4Joint0.x;
const float* pfWeights = &vertex.f4Weight0.x;
```

`ModelVertex::f4Joint0` and `ModelVertex::f4Weight0` (`Common/DataFile.h:744-745`)
are `XMFLOAT4`, whose `x`, `y`, `z` and `w` are four separate float members, not
an array. The loop at `:84-103` reads `pfJoints[k]` and `pfWeights[k]` for `k`
from 0 to 3.

Root cause: C++ does not define those reads for `k` above 0. `E1[E2]` is by
definition `*((E1)+(E2))` ([expr.sub]/2), an object that is not an array element
counts as belonging to a single-element array for pointer arithmetic
([expr.add] footnote 57), and going past that array is undefined
([expr.add]/4.3). The wording was checked in the C++ working draft
(<https://eel.is/c++draft/expr.add>, <https://eel.is/c++draft/expr.sub>).

No wrong result has been observed: the four floats are adjacent in memory and
the current build reads them as intended. This removes reliance on undefined
behavior; it does not fix a visible fault.

The code predates the change during whose plan review it was found. That change
was limited to DataPacker, so this site was left out of it.

## Design

Recommended: replace each pointer with a four-element array filled from the
named components, the form `AccumulateDrawnBounds` in
`DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.cpp` already uses for
the same two members:

```cpp
const float pfJoints[] = {vertex.f4Joint0.x, vertex.f4Joint0.y, vertex.f4Joint0.z, vertex.f4Joint0.w};
const float pfWeights[] = {vertex.f4Weight0.x, vertex.f4Weight0.y, vertex.f4Weight0.z, vertex.f4Weight0.w};
```

Keeping the names leaves every subscript in the loop unchanged, so this is the
smallest edit and the two CPU skinning loops stay parallel.

## Critical files

- `Projects/ModelViewer/Source/ModelViewerMetadata.cpp`

## In scope

- The `pfJoints` and `pfWeights` declarations in `ForEachRestPosition`.

## Out of scope

- The rest of `ForEachRestPosition`, including its weight and joint checks,
  their order and their messages.
- `common::ModelVertex` and its layout in `Common/DataFile.h`.
- DataPacker, including the component addresses `ExportScene::GenerateTangents`
  passes to `meshopt_generateTangents`, whose interface takes a float pointer
  and a stride.

## Acceptance criteria

1. In `ForEachRestPosition`, `pfJoints` and `pfWeights` are four-element arrays
   initialized from the `x`, `y`, `z` and `w` members in that order, and no
   pointer to a single component of either member is subscripted.
2. ModelViewer builds through `/compile` with no error or new warning.

## Notes

- Risk trigger: Tier 1, a local behavior-preserving edit inside one function
  with no public signature or invariant exposure.
- ModelViewer is a client-only tool, so the edit reaches no simulation state,
  CRC, replay, wire or server code. It changes no pack format or version, no
  shader and no threading, and the arrays are on the stack.
- The change has no visible result to check, so the diff and the build settle
  it without a live run.
