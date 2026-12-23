<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T19:34:17.495Z","dependsOn":[],"tier":2} -->
# Reject Sparse glTF Vertex and Index Accessors

## Context

A glTF accessor may carry a `sparse` object, which replaces some of the
elements its buffer view holds. The glTF scene path ignores that object for
vertex attributes and indices, so a valid file can export with the wrong
geometry and no error. This was confirmed by reading the code, not by running
an export. Paths below are relative to `DataPacker/Source/ExportJobs/`.

- `FindAttribute` (`Scene/SceneVerticesLoader.cpp:11-54`) checks the accessor's
  component count, element count, and byte range, then returns a pointer into
  its buffer view. It never reads `rAccessor.sparse`. `BuildVertices` reads
  every vertex attribute through it.
- `AppendIndices` (`Scene/SceneVerticesLoader.cpp:297-357`) reads the index
  accessor's buffer view directly and never reads `rIndicesAccessor.sparse`.

tinygltf does not apply the replacements: it parses them into
`Accessor::sparse` and leaves the buffer data as it is. A sparse accessor with a
buffer view therefore packs its unreplaced values. One without a buffer view,
which glTF also allows, already fails, but only through
`rModel.bufferViews.at(-1)`, whose error does not name the cause.

`AccessorFloats` (`Scene/SceneAnimationLoader.cpp:26-29`) already refuses a
sparse accessor for animation data, so the two readers disagree.

No asset hits this today: a parse of the 17 tracked glTF and GLB files under
`Engine/Data` and `Projects/BrokenEngineSandbox/Data` found no sparse accessor.
The gap matters when a new model is added.

## Design

The author recommends refusing the sparse accessor where it is read, as
`AccessorFloats` does:

1. In `FindAttribute`, after the accessor is fetched, throw
   `std::runtime_error` when `rAccessor.sparse.isSparse`, naming the attribute.
   Add the case to the comment above the function that lists when it throws.
2. In `AppendIndices`, after the accessor is fetched, throw in the same way,
   naming the indices.
3. In `AGENTS.md` `## Scene and Model`, add a sparse accessor to the sentence
   that lists the glTF attribute faults that fail the export.

Both reads run in the normalization pass, before the first write to `Data/`.

The alternative is to apply the replacements. It is not recommended: it adds a
second decoding path that no asset needs.

Recommendation: leave `ExportScene::kiVersion` unchanged. The checks change no
bytes for an asset without sparse accessors.

## Critical files

- `DataPacker/Source/ExportJobs/Scene/SceneVerticesLoader.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`

## In scope

- `FindAttribute`: the sparse check and the comment above the function.
- `AppendIndices`: the sparse check.
- `DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model`: the sentence
  listing the glTF attribute faults that fail the export.

## Out of scope

- Applying sparse replacements.
- `AccessorFloats` and its callers, which already refuse sparse accessors.
- The Gaea mesh reader in `Island/BakeRoute.cpp`, the Assimp path, and any asset
  edit.
- Primitives the export skips, whose accessors are never read.

## Acceptance criteria

- Before editing, look for a `sparse` accessor in every project's glTF and GLB
  files under a DataPacker input root, private projects included. If an
  exported primitive uses one, stop and return to the user, because the check
  would fail that asset's export. Report a private asset to the user only, never
  in a file of this repository.
- Using an uncommitted copy of a tracked scene, such as
  `Projects/BrokenEngineSandbox/Data/Models/SeaCreature2/scene.gltf`, the scene
  export fails with the new error for each of these: a valid `sparse` object
  added to a `POSITION` accessor that keeps its buffer view, and one added to an
  index accessor that keeps its buffer view. The unedited code exports the scene
  in both cases.
- A fresh, uncached export of an unmodified tracked scene writes the same bytes
  as before the change.
- DataPacker compiles and links.

## Notes

- Tier 2: the change adds checks inside one unit at an existing boundary; the
  format and trust stay unchanged. It is not Tier 1, because a file that exports
  today would be rejected.
- No version bump means a scene with a valid cache entry is not checked until
  its next export.
- No simulation, CRC, wire, replay, threading, or shader exposure.
