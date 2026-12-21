<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T20:57:27.515Z","dependsOn":["Documents/Plans/Engine/HitShapeNoTriangleErrorText.md"],"tier":2} -->
# Collect the hit-shape bake's positive-area top-down triangles once

## Context

`ExportHitShape::Export` in `DataPacker/Source/ExportJobs/ExportHitShape.cpp`
reads a model's aligned top-down triangles twice, through two functions that
each walk the index data and each test every triangle's area with `Cross`:

- `SampleTargetPoints` keeps the triangles whose `std::abs(Cross(...))` is
  nonzero, builds a cumulative-area table over them, and returns `false` when
  none is left. `Export` then throws "model has no top-down triangle with
  area".
- `BuildSilhouette`, called only when the sidecar's corner count is nonzero,
  pushes a strip edge (the longest edge) for every triangle, skips a triangle
  whose `Cross` is zero, swaps two corners of a negative one so all are
  counter-clockwise, and unions them. Its header comment says it returns an
  empty path when the model has no triangle, and `Export` checks
  `rRing.empty()` after it and throws the same "model has no top-down triangle
  with area" message.

So the same zero-area test runs in two places, and the second throw is a
second check for a case the first already rejects. By the time
`BuildSilhouette` runs, `SampleTargetPoints` has proven that at least one
triangle has positive area, so there is at least one strip edge. Whether
`rRing.empty()` can still be reached then rests on the claim in the comment on
`kfStripHalfWidthMeters` in `BuildSilhouette`: a strip that wide survives
`kiClipperPrecision`'s rounding, so either the union is non-empty or the
strip parts in `uncovered` are, and the largest path of `unioned` exists.

Origin: an over-engineering review of the change that added
`SampleTargetPoints` suggested collecting the positive-area triangles once in
`Export` and passing them to both functions, so one "no top-down triangle with
area" check covers both and the `rRing.empty()` throw and `BuildSilhouette`'s
empty-path return go away. The user accepted it as a follow-up rather than a
change to that work. The suggestion is a simplification, not a defect fix:
current behavior is correct.

## Design

Recommended shape, the author's recommendation:

1. In `Export`, one loop over the index data (whichever of `indices16` and
   `indices32` `ExportModel::ReadModelFile` filled) builds two lists: every
   triangle's longest edge, which `BuildSilhouette` already collects as its
   strip edges, and each triangle with nonzero `Cross`, made
   counter-clockwise by the swap `BuildSilhouette` does today. When the
   triangle list is empty, `Export` throws the existing "model has no top-down
   triangle with area" error once.
2. `SampleTargetPoints` takes the triangle list instead of the points and
   index spans, builds its cumulative-area table from it with no zero test,
   and returns nothing (it can no longer fail).
3. `BuildSilhouette` takes the triangle list and the strip-edge list instead of
   the points and index spans, drops its own loop, zero test, and swap, and
   its header comment drops the empty-path case. `Export` drops the
   `rRing.empty()` throw.

`Documents/Plans/Engine/HitShapeNoTriangleErrorText.md` runs first (this Plan
depends on it) and rewords the `rRing.empty()` throw to name a model with no
triangles. Removing that throw here moves its case to the single check this
Plan keeps in `Export`, which fires for a model with no triangles as well as
for one whose triangles all have zero top-down area. Read the throw's current
message before removing it, and keep the kept check's message true for both
cases; "no top-down triangle with area" already is.

Keep a strip for every triangle, zero-area ones included: the commit
`aec9687d0` ("Give every projected triangle a hit-shape strip") made that a
deliberate choice, so the strip-edge list must not be filtered by area. This is
why the loop builds two lists rather than one.

Byte exposure: the swap reorders the corners of each clockwise triangle, so
the same random draws place target points differently in such triangles. The
sample stays area-weighted and uniform, but the baked target-point bytes can
change. The recommendation accepts that and bumps the raw value inside
`ExportHitShape::kiVersion`'s `Version(...)` in
`DataPacker/Source/ExportJobs/ExportHitShape.h` to a value no other build has
used (`DataPacker/Source/ExportJobs/AGENTS.md` `## Shared Pipeline`), so cached
chunks re-bake. The silhouette and hit-shape vertices are expected to stay
byte-identical, since `BuildSilhouette` unions the same triangles and strips.
Keeping target-point bytes identical instead (storing each triangle's original
corner order for sampling) adds a second triangle form for no gameplay gain.

Exposure: DataPacker's HitShape bake only. The `common::ModelHitShape` layout,
the chunk format, and every runtime reader stay unchanged; client and server
read the same packed data, so a re-bake changes neither client/server
agreement nor the CRC contract. No threading, wire, save/replay, or trust
boundary change.

Tier 2 trigger: a scoped behavior change inside one tool (DataPacker's
HitShape bake) that can change baked target-point bytes, with no chunk-layout
change.

## Critical files

- `DataPacker/Source/ExportJobs/ExportHitShape.cpp`
- `DataPacker/Source/ExportJobs/ExportHitShape.h`

## In scope

- `ExportHitShape::Export` in `DataPacker/Source/ExportJobs/ExportHitShape.cpp`:
  the new single loop over the index data, the one empty-list throw, the calls
  to `SampleTargetPoints` and `BuildSilhouette`, and removal of the
  `rRing.empty()` throw.
- `SampleTargetPoints` in the same file: its parameters, its triangle loop and
  zero-area test, its `bool` return, and its header comment.
- `BuildSilhouette` in the same file: its parameters, its index loop, zero-area
  test, and orientation swap, its empty-path return, and its header comment.
  The strip construction from the edge list, `covered`, `uncovered`, the
  union, and the join search stay as they are.
- The raw version value in `ExportHitShape::kiVersion` in
  `DataPacker/Source/ExportJobs/ExportHitShape.h`.
- The HitShape paragraph in `DataPacker/Source/ExportJobs/AGENTS.md`
  `## Model Alignment` only if a sentence there becomes false.

## Out of scope

- Which triangles get a strip, the strip width, `kiClipperPrecision`, the
  `covered`/`uncovered` tolerance, `JoinTrial`, `UnionTree`, and
  `ReduceOutward`.
- The target-point count, the random stream and its seed, and the sampling
  method (area-weighted pick plus the reflected two-draw point).
- `common::ModelHitShape`'s layout, the sidecar `hitbox` reader, ModelViewer,
  and runtime hit-shape and target-point consumers.
- `ExportModel` and its shared helpers.

## Acceptance criteria

1. `Export` holds the only "no top-down triangle with area" check, and neither
   `SampleTargetPoints` nor `BuildSilhouette` tests a triangle's area for zero.
2. DataPacker builds, and a BrokenEngineSandbox export after the version bump
   succeeds for every hit-shape sidecar, "sphere" and corner counts alike.
3. Every re-baked HitShape chunk's hit-shape vertices and vertex count match
   the previous bake byte for byte; only target points may differ.

## Notes

- No live `/agent-harness` run is needed; the supplied evidence records none.
- `Documents/Plans/Engine/HitShapeContainmentTolerance.md` also edits
  `BuildSilhouette` (its header comment and possibly its tolerance); the
  overlap is minor and the two Plans can land in either order. Read the current
  `BuildSilhouette` before editing.
