<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T19:02:47.902Z","dependsOn":[],"tier":2} -->
# Reconcile the hit-shape containment contract with the bake's covered tolerance

## Context

Two contracts state that a baked hit shape contains its model without any
tolerance:

- `Common/DataFile.h`, the comment above `struct ModelHitShape`: a corner-count
  hit shape is a polygon "that does not cross itself and contains the model's
  top-down silhouette".
- `DataPacker/Source/ExportJobs/AGENTS.md` `## Model Alignment`, the HitShape
  paragraph: a count N "bakes a hit shape of at most N corners that contains
  every aligned top-down triangle".

The code does not guarantee that. `BuildSilhouette` in
`DataPacker/Source/ExportJobs/ExportHitShape.cpp` unions the projected
triangles at `kiClipperPrecision`, then adds back what that rounding lost
through strips around each triangle's longest edge. Before adding them, it
inflates the union by `2.0 * kfStripHalfWidthMeters` into `covered` and keeps
only `Clipper2Lib::Difference(strips, covered, ...)`. So a part of a triangle
the union lost (a narrow tip the rounding cut off, or a whole thin triangle)
that lies no farther than `2.0 * kfStripHalfWidthMeters` outside the union is
never added back. It stays outside the silhouette, and so it can stay outside
the baked hit shape, which is reduced outward from that silhouette. At the
baseline value of `kfStripHalfWidthMeters` that bound is 0.6 mm. The code
comment above `covered` already says that such a part "may sit up to that far
outside the silhouette"; the two contracts above do not.

The gap predates the change that surfaced it: the baseline commit
`5b083f483` already had the same `covered` inflation by
`2.0 * kfStripHalfWidthMeters` and the same comment. Two reviews of that change
(its plan audit and a correctness review) read the gap from the cited code and
docs and recorded it as a pre-existing, out-of-scope residual. That change kept
the covered tolerance unchanged by an approved decision. An earlier choice in
the same work passed over a finer Clipper2 grid (precision 8, about a 60 nm
tolerance) and recorded it only as a possible later change if the current
tolerance proves too loose.

A third contract errs the other way. The header comment above
`BuildSilhouette` calls the silhouette "the outer contour of the model's
top-down triangles" and the largest path of their union. But when `uncovered`
is not empty, `BuildSilhouette` unions those strip parts into the result, and
a strip reaches up to `kfStripHalfWidthMeters` past its triangle, so the
silhouette can hold area no triangle covers. The baseline commit `5b083f483`
had the same header comment and the same join of `uncovered`, and a comment
review of the change above recorded the mismatch as a pre-existing,
out-of-scope residual.

## Design

The executing session first settles `## Unresolved decisions` with the user,
then makes only the edits the chosen option names under `## In scope`.

- Option A (contracts): reword the two contract sites so they state the bounded
  tolerance. Per root `AGENTS.md` progressive disclosure, the docs name the
  owning identifier and code (`kfStripHalfWidthMeters` in `BuildSilhouette`)
  and never copy its value.
- Option B (code): change the bake so the two contracts hold as written. The
  executing session designs that change; it touches `BuildSilhouette`'s
  tolerance (`kfStripHalfWidthMeters`, `kiClipperPrecision`, or the
  `covered`/`uncovered` `Difference`) and bumps the raw value inside
  `ExportHitShape::kiVersion`'s `Version(...)` to a value no other build has
  used (`DataPacker/Source/ExportJobs/AGENTS.md` `## Shared Pipeline`) so cached
  chunks re-bake. A finer grid alone still leaves a nonzero tolerance, so
  choosing it also needs Option A's wording unless the tolerance falls to zero.
- Under either option, reword the header comment above `BuildSilhouette` so it
  says the silhouette is the outer contour of the triangles' union together
  with the strip parts the union lost, not of the triangles alone. Neither
  option removes the strips, so this edit does not depend on the decision.

Exposure: Option A is documentation only. Option B changes HitShape chunk bytes
from DataPacker only; the `common::ModelHitShape` layout, the chunk format, and
every runtime reader stay unchanged, and client and server read the same packed
data, so a changed bake changes gameplay geometry but not client/server
agreement or the CRC contract.

Tier 2 trigger: Option B is a scoped behavior change inside one tool
(DataPacker's HitShape bake) with no chunk-layout, wire, save/replay,
threading, or trust-boundary change. Option A alone would be Tier 1; the Plan
carries the higher tier because the decision is open.

## Unresolved decisions

1. Which side changes: the contracts (Option A) or the bake (Option B).
   - Option A: keeps current bake output and needs no re-export; the contracts
     become accurate about a bound far below any distance the top-down
     RTS-scale camera or hit tests resolve.
   - Option B: keeps the unconditional contracts; costs a re-bake of every
     corner-count hit shape, and a finer grid makes the Clipper2 work in
     `BuildSilhouette`, `JoinTrial`, and `ReduceOutward` run on a finer integer
     grid.
   - Recommendation: Option A, because the bound is sub-millimeter, the code
     comment already documents it, and the finer grid was set aside before.
     The user decides.

## Critical files

- `Common/DataFile.h`
- `DataPacker/Source/ExportJobs/AGENTS.md`
- `DataPacker/Source/ExportJobs/ExportHitShape.cpp`
- `DataPacker/Source/ExportJobs/ExportHitShape.h`

## In scope

Before the user answers, no edit is authorized. After the answer:

- Option A: the comment above `struct ModelHitShape` in `Common/DataFile.h`
  and the HitShape paragraph's containment sentence in
  `DataPacker/Source/ExportJobs/AGENTS.md` `## Model Alignment`.
- Option B: the `covered`/`uncovered` tolerance in `BuildSilhouette` in
  `DataPacker/Source/ExportJobs/ExportHitShape.cpp` (`kfStripHalfWidthMeters`,
  `kiClipperPrecision`, or the `Difference` against `covered`), the comments
  that describe it, the raw version value in `ExportHitShape::kiVersion` in
  `DataPacker/Source/ExportJobs/ExportHitShape.h`, and Option A's two sites
  only when the tolerance stays nonzero.
- Under either option: the header comment above `BuildSilhouette` in
  `DataPacker/Source/ExportJobs/ExportHitShape.cpp`.

## Out of scope

- Which triangles get a strip and how strips are built.
- `JoinTrial`, `UnionTree`, the join search, and `ReduceOutward`, except that
  they read `kiClipperPrecision` if Option B changes it.
- `common::ModelHitShape`'s layout, the sidecar `hitbox` reader, ModelViewer,
  and runtime hit-shape consumers.
- `ModelOutline` and the convex hull bake.

## Acceptance criteria

1. The `Common/DataFile.h` `ModelHitShape` comment and the
   `DataPacker/Source/ExportJobs/AGENTS.md` `## Model Alignment` HitShape
   paragraph agree with `BuildSilhouette`: either they state the bounded
   tolerance by naming `kfStripHalfWidthMeters`, or the bake keeps every lost
   triangle part inside the silhouette with no tolerance.
2. Option B only: DataPacker builds, and a BrokenEngineSandbox export after the
   version bump succeeds for every sidecar whose `hitbox` is a corner count.
3. The header comment above `BuildSilhouette` describes the silhouette as
   including the strip parts joined from `uncovered`, not as the outer contour
   of the triangles alone.

## Notes

- No live `/agent-harness` run is needed; the supplied evidence records none.
- Read the current `BuildSilhouette` before editing; line positions may have
  moved since this Plan was written.
