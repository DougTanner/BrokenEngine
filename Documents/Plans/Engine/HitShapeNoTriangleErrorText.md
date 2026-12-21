<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T20:07:31.008Z","dependsOn":[],"tier":1} -->
# State the real condition in the empty hit-shape silhouette error

## Context

`ExportHitShape::Export` in
`DataPacker/Source/ExportJobs/ExportHitShape.cpp` (line 451) throws
`model has no top-down triangle with area` when `BuildSilhouette` returns an
empty ring. The words "with area" are wrong. They send someone whose export
failed looking for triangles that project to zero area, which the bake accepts.

Root cause, confirmed from source: `BuildSilhouette`'s triangle loop pushes the
longest edge of every triangle into `stripEdges` before the `fCross == 0.0`
check skips a zero-area triangle. After the loop, one `InflatePaths` call turns
those edges into `strips`, and Clipper2 gives an edge whose ends coincide a
square (`ClipperOffset::DoGroupOffset`, single-point case). The strip parts the
union does not cover then join it, so a model whose triangles all have zero
top-down area still yields a silhouette. The ring is empty only when the loop
never runs, which means the model has fewer than three indices and so no
triangle. The function's header comment already says so: "Empty when the model
has no triangle".

The condition is reachable: `ExportModel::ReadModelFile` checks that the index
count is representable and fits the file, but not that it is nonzero.

The wrong message was already in commit `36a5bb83a` and was found while
preparing a comment-only change to the same file, outside that change's scope.

## Design

Recommended: change the error text to `"{}" model has no triangles`, keeping
the same exception type, `std::format` call, and `mInputPath` argument. This
names the condition that fires, in the words the `BuildSilhouette` header
comment uses.

The bake's output bytes do not change, so `ExportHitShape::kiVersion` stays as
it is.

Tier 1 trigger: a local wording correction with no change to when the error
fires, to any signature, or to packed data.

## Critical files

- `DataPacker/Source/ExportJobs/ExportHitShape.cpp`

## In scope

- The message text of the `std::runtime_error` thrown under `rRing.empty()` in
  `ExportHitShape::Export`.

## Out of scope

- The `rRing.empty()` condition, `BuildSilhouette`, and every other error in
  the file.
- Index-count validation in `ExportModel::ReadModelFile`.
- `ExportHitShape::kiVersion` and the bake's output.

## Acceptance criteria

1. The error thrown for an empty ring says the model has no triangles and does
   not mention area.
2. DataPacker builds.

## Notes

- No live `/agent-harness` run is needed; the diff and the build settle the
  change.
- Find the throw by its message, as its line may have moved.
