<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T16:37:25.198Z","dependsOn":[],"tier":2} -->
# Give every hit-shape triangle a strip so the union keeps thin exposed tips

## Context

`BuildSilhouette` in `DataPacker/Source/ExportJobs/ExportHitShape.cpp` builds
the top-down silhouette a model's hit shape is reduced from: the NonZero
`Clipper2Lib::Union` of the model's projected triangles at
`kiClipperPrecision`. The `DataPacker/Source/ExportJobs/AGENTS.md`
`## Model Alignment` contract says the reduced hit shape contains every
top-down triangle. To protect triangles the union's rounding can lose, the
triangle loop adds a rectangular strip around a triangle's longest edge
(`kfStripHalfWidthMeters` to each side and past each end), but only when the
whole triangle's height over that edge is at most `kfStripHalfWidthMeters`
(the `std::abs(fCross) <= kfStripHalfWidthMeters * fLongest` test). Strip parts
outside the union grown by twice the half width (`covered`) are added to the
triangles and the union is rebuilt.

Defect: a triangle taller than the threshold can still have a thin part that
pokes out of the other triangles, and the union can drop that part, leaving a
model vertex outside the silhouette and so outside the baked hit shape.
Example, in metres, both triangles counter-clockwise:

- body triangle (-1, 63/64), (0, -1), (1, 63/64), whose top edge is y = 63/64;
- needle triangle (0, 0), (1/2048, 0), (0, 1), height over its longest edge
  about 0.488 mm, above the 0.3 mm threshold, so it gets no strip.

The needle's apex (0, 1) sticks out 15.625 mm above the body's top edge, but
the needle is only about 0.00763 mm wide where it crosses that edge.

Verified Clipper2 behavior (vendored
`ThirdParty/Clipper2/CPP/Clipper2Lib`):

- Precision 4 gives a `ClipperD` scale of 2^14 = 16384 grid units per metre,
  so one grid unit is about 0.061 mm.
- The engine rounds edge crossings with `nearbyint`
  (`src/clipper.engine.cpp:131`, in `TopX`). Under round-to-nearest the
  needle's two sides cross y = 63/64 at grid x 0 and 0.125, which both round to
  0. Horizontal-edge processing and `CleanCollinear` then remove the
  zero-width spike (`src/clipper.engine.cpp:1542`, `:3118`). The NonZero union
  of the two triangles is one contour with maximum y 63/64, so the apex is
  lost.
- The `PolyTreeD` overload that `UnionTree` uses drops the apex too
  (`src/clipper.engine.cpp:2922`, `:3147`).
- An exposed single-vertex protrusion is removed only when its two boundary
  crossings round to the same grid x, which means its base width is at most
  one grid unit.
- `nearbyint` rounds to nearest under the default floating-point environment,
  and `double` has radix 2 (standard IEEE-754 binary64 on MSVC x64; not
  checked against official text). DataPacker never changes the rounding mode:
  it contains no `fesetround` or `_controlfp` call.

With hitbox 8 the bake then publishes a simple counter-clockwise polygon that
leaves the needle's apex, an indexed model vertex, 15.625 mm outside.

Origin: finding ADV003 (Critical) from the adversarial review of the change
that added `BuildSilhouette`. That change deferred it as a separable finding,
because no acceptance check failed: every BrokenEngineSandbox model's hit
shape contained its model, and all eleven BrokenEngineSandbox HitShape
payloads were byte-identical between the two bake versions compared. That
check never exercised overlapping triangles like the example.

## Design

Recommended rework (the deferring change chose it but did not implement it):

1. In the triangle loop, remove the height test and give every projected
   triangle, whatever its height, a strip around its longest edge, built as it
   is today: same half width, same extension past each end, same square for a
   zero-length edge. Zero-area triangles still get a strip and are still left
   out of `triangles`.
2. Keep the existing step that unions only the strip parts outside `covered`,
   and leave `kfStripHalfWidthMeters` unchanged.
3. Rewrite the comments that describe strips as only for thin triangles (above
   `kfStripHalfWidthMeters`, above `strips`, and above the `covered`
   computation) so they give the new reason, which follows.
4. Bump the raw value inside `ExportHitShape::kiVersion`'s `Version(...)` in
   `DataPacker/Source/ExportJobs/ExportHitShape.h` to a value no other build
   has used (`DataPacker/Source/ExportJobs/AGENTS.md` `## Shared Pipeline`), so
   DataPacker re-runs the bake instead of reusing cached chunks.

Why this covers what rounding removes: a protrusion the union rounds away is a
single-vertex needle whose base is at most one grid unit wide. Its apex is the
triangle's smallest-angle vertex, which lies on the triangle's longest edge
(the smallest angle is opposite the shortest edge, so its vertex ends both
other edges). The whole exposed part therefore lies within its base width,
about 0.061 mm, of that edge, inside the 0.3 mm strip, which also extends past
the apex. A triangle thin enough for the rounding to flatten completely is
covered as before, since its strip is the same.

Expected effect on shipping models: the strip of a triangle the union keeps
lies within `covered`, so it adds nothing, and output should change only where
the union actually lost part of a triangle. Strips for every triangle make the
`covered`/`uncovered` `Clipper2Lib::Difference` run over one strip per
triangle instead of only the thin ones, which lengthens the bake. That cost is
accepted; this Plan sets no time budget.

Exposure: DataPacker HitShape export only. The `common::ModelHitShape` layout,
the chunk format, and every runtime reader stay the same. Hit-shape vertices
reach the deterministic simulation only through packed data that client and
server read alike, so a changed bake changes gameplay geometry but not
client/server agreement or the CRC rules. No wire, save, replay, threading, or
trust-boundary change.

Tier 2 trigger: scoped behavior change inside one subsystem's tool
(DataPacker's HitShape bake), with no chunk-layout, wire, save/replay,
threading, or trust-boundary change.

## Coordination

`Documents/Plans/Engine/HitShapeStripsByInflatePaths.md` rewrites the same
strip construction to build the rectangles with one `Clipper2Lib::InflatePaths`
call over an edge list, and bumps the same `kiVersion`. If it has landed, make
step 1's change in that form: push every triangle's longest edge into its edge
list. Either way, bump `kiVersion` to a value neither change used.

## Critical files

- `DataPacker/Source/ExportJobs/ExportHitShape.cpp`
- `DataPacker/Source/ExportJobs/ExportHitShape.h`

## In scope

- `BuildSilhouette` in `DataPacker/Source/ExportJobs/ExportHitShape.cpp`: the
  height test that decides which triangles get a strip, the strip push inside
  the triangle loop, and the comments describing which triangles get strips
  and why (above `kfStripHalfWidthMeters`, above `strips`, and above
  `covered`).
- The raw version value in `ExportHitShape::kiVersion` in
  `DataPacker/Source/ExportJobs/ExportHitShape.h`.

## Out of scope

- `kfStripHalfWidthMeters`, `kfJoinStepMeters`, `kiClipperPrecision`, and any
  other Clipper2 setting or rounding mode.
- The `covered`/`uncovered` `Clipper2Lib::Difference` logic and the join
  search that follows it.
- A containment check of model vertices against the baked hit shape.
- `JoinTrial`, `UnionTree`, `ReduceOutward`, and every other function in the
  file.
- `common::ModelHitShape`, the sidecar `hitbox` reader, ModelViewer, and the
  runtime hit-shape consumers.
- Changes to the vendored Clipper2 library.

## Acceptance criteria

1. In `BuildSilhouette`, every projected triangle, whatever its height over its
   longest edge, adds a strip around that edge, and only strip parts outside
   `covered` join the union, as before.
2. `ExportHitShape::kiVersion`'s raw value is bumped to a value no other build
   has used.
3. DataPacker builds, and a BrokenEngineSandbox export after the bump
   succeeds. For each of the eleven BrokenEngineSandbox model sidecars, the
   new HitShape chunk body is compared byte for byte with the body the
   previous version baked from the same content key. The expected result is
   identical bodies. If any body differs, the session reports the model and
   the difference to the user instead of accepting the new output silently.
4. Reading the changed code with the example in `## Context` shows that the
   needle triangle's strip reaches past the apex (0, 1), that the part of the
   strip beyond `covered` joins the union, and that the apex therefore lies
   inside the silhouette the bake reduces.

## Notes

- `ExportHitShape.cpp` was new in the change this Plan follows; read the
  current `BuildSilhouette` before editing, as line positions may have moved.
- No live `/agent-harness` run is needed: the bake's output bytes and the code
  reading settle the change.
