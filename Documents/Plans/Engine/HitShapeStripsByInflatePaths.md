<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T16:17:45.344Z","dependsOn":[],"tier":2} -->
# Build hit-shape thin-triangle strips with Clipper2 InflatePaths

## Context

`BuildSilhouette` in `DataPacker/Source/ExportJobs/ExportHitShape.cpp` builds
the top-down silhouette a model's hit shape is reduced from. A projected
triangle whose height over its longest edge is at most
`kfStripHalfWidthMeters` (an edge-on fin, a near-flat triangle, or a
zero-area one) would be lost to the union's rounding, so the loop adds a
rectangular strip around that triangle's longest edge to `strips`, extending
`kfStripHalfWidthMeters` along the edge past each end and to each side.

The strip's four corners are computed by hand: unit-direction components
`fAlongX`/`fAlongY` scaled by the half width, their left perpendicular
`fLeftX`/`fLeftY`, and the four sums pushed as one `PathD`. A zero-length
longest edge (all three corners coincide) needs its own branch in the
`fAlongX`/`fAlongY` initializers, which substitutes an axis-aligned direction so
the strip becomes a square around the point.

Clipper2 already builds exactly this shape. `Clipper2Lib::InflatePaths` with
`EndType::Square` offsets a two-point open path into a rectangle that extends
the delta past each end and to each side. Its `ClipperOffset::Group`
constructor strips duplicate consecutive points, and
`ClipperOffset::DoGroupOffset`
(`ThirdParty/Clipper2/CPP/Clipper2Lib/src/clipper.offset.cpp`, the
single-point branch) turns a one-point path into an axis-aligned square of
half width `ceil(delta)` in Clipper2's scaled integer units when the join type
is not `JoinType::Round`, so a zero-length edge needs no special case. At
`kiClipperPrecision` the scaled half width is a whole number of units, so the
`ceil` does not change it.

During the change that added `BuildSilhouette`, an export of every
BrokenEngineSandbox model sidecar produced byte-identical HitShape chunks
before and after a rework of this strip code, which shows such a check is
practical; that check did not cover this proposed rewrite, which has not been
run.

Origin: a root-cause design suggestion from that change's over-engineering
review, outside that change's approved scope.

## Design

Recommended: replace the hand-computed rectangle with Clipper2's open-path
offset.

1. In the triangle loop, when the thin-triangle test passes, push the longest
   edge as a two-point open `Clipper2Lib::PathD` (its start and end corners)
   into an edge list instead of pushing four computed corners into `strips`.
2. After the loop, when the edge list is not empty, build `strips` with one
   `Clipper2Lib::InflatePaths` call over the edge list: delta
   `kfStripHalfWidthMeters`, `Clipper2Lib::JoinType::Square` (a two-point path
   has no join, and any non-round join gives the single-point square),
   `Clipper2Lib::EndType::Square`, and precision `kiClipperPrecision`, matching
   the existing `InflatePaths` calls in the file. One call over all edges is
   recommended over one call per triangle because the following
   `Clipper2Lib::Difference` already treats `strips` as one region under the
   nonzero fill.
3. Delete `fAlongX`, `fAlongY`, `fLeftX`, `fLeftY`, the zero-length branch in
   their initializers, and the comment above them that describes the
   hand-built rectangle. Keep the `kfStripHalfWidthMeters` rationale comment
   and the covered/uncovered `Difference` logic unchanged.

The resulting strips cover the same region in exact arithmetic. They may
differ in rounding, because `InflatePaths` scales and rounds the edge
endpoints to the `kiClipperPrecision` grid before offsetting, whereas the
current rectangle corners are computed in doubles and rounded only inside
`Difference`. The executing session therefore checks HitShape output byte for
byte (Acceptance criteria).

Exposure: DataPacker HitShape export only. The `common::ModelHitShape` layout,
the chunk format, and every runtime reader are unchanged. Hit-shape vertices
reach deterministic simulation only through packed data that client and server
read alike, so a changed bake would change gameplay geometry but not
client/server agreement. To make DataPacker re-run the bake instead of reusing
cached chunks keyed by the unchanged fingerprint, bump the raw value inside
`ExportHitShape::kiVersion`'s `Version(...)` to a value no other build has used
(`DataPacker/Source/ExportJobs/AGENTS.md` `## Shared Pipeline`), then compare
each new HitShape chunk body with the previous version's cached body for the
same content key.

Tier 2 trigger: scoped behavior change inside one subsystem's tool
(DataPacker's HitShape bake), with no chunk-layout, wire, save/replay,
threading, or trust-boundary change.

## Coordination

`Documents/Plans/Engine/HitShapeStripsForEveryTriangle.md` removes the
thin-triangle height test so every projected triangle gets a strip, and bumps
the same `kiVersion`. If it has landed, the edge list holds every triangle's
longest edge, the height test named in `## Out of scope` and acceptance
criterion 1 no longer exists, and the byte comparison runs against that
Plan's bake. Either way, bump `kiVersion` to a value neither change used.

## Critical files

- `DataPacker/Source/ExportJobs/ExportHitShape.cpp`
- `DataPacker/Source/ExportJobs/ExportHitShape.h`

## In scope

- `BuildSilhouette` in `DataPacker/Source/ExportJobs/ExportHitShape.cpp`: the
  thin-triangle strip construction inside the triangle loop (the longest-edge
  endpoints, `fAlongX`, `fAlongY`, `fLeftX`, `fLeftY`, and the
  `strips.push_back` of four corners) and the construction of `strips` before
  the `covered`/`uncovered` `Difference`.
- The raw version value in `ExportHitShape::kiVersion` in
  `DataPacker/Source/ExportJobs/ExportHitShape.h`, bumped only to force the
  comparison re-export.

## Out of scope

- The thin-triangle test, `kfStripHalfWidthMeters`, `kfJoinStepMeters`, and the
  covered/uncovered `Difference` that decides which strip parts join the union.
- `JoinTrial`, `UnionTree`, the join search, `ReduceOutward`, and every other
  function in the file.
- `common::ModelHitShape`, the sidecar `hitbox` reader, ModelViewer, and runtime
  hit-shape consumers.
- Any change to the bake's output. When any HitShape chunk differs, stop and
  surface the difference for re-planning instead of accepting new output or
  tuning constants.

## Acceptance criteria

1. `BuildSilhouette` contains no hand-computed strip corners and no zero-length
   edge special case; `strips` comes from one `Clipper2Lib::InflatePaths` call
   with `EndType::Square` over the thin triangles' longest edges.
2. DataPacker builds and a BrokenEngineSandbox export after the version bump
   succeeds, and every HitShape chunk body, including those of every sidecar
   whose `hitbox` is a corner count, is byte-identical to the chunk the previous
   version baked from the same inputs.

## Notes

- `ExportHitShape.cpp` is new in the change this Plan follows; read its
  current `BuildSilhouette` before editing, as line positions may have moved.
- No live `/agent-harness` run is needed: the bake's output bytes settle the
  change.
