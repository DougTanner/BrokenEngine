<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T19:59:11.021Z","dependsOn":[],"tier":1} -->
# Fix BakedDimensions 2x1 Split Comment

## Context

The doc comment on `BakedDimensions`
(`DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.h:13-19`) states
at line 16 that `iCropX/Y/Width/Height` describe the sub-rect kept
`(for a 2x1 route, the left/right half's crop)`.

That contradicts the implementation:

- `kpRouteSubdivisions`
  (`DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.cpp:45,53`)
  documents labels as rows-by-columns and defines `"2x1"` with `.iColumns = 1,
  .iRows = 2`.
- `BakeRoute` (`DataPacker/Source/ExportJobs/Island/BakeRoute.cpp:643-654`)
  iterates `i` over `[0, rRoute.iColumns)` for `iStartX`/`iEndX` and `j` over
  `[0, rRoute.iRows)` for `iStartY`/`iEndY`, so a `2x1` route splits along Y
  (top/bottom halves), not along X (left/right halves).

Originating gap: Review and resolve correctness separable deferral of Round 7
`/comment-review` finding `F1` (Medium) under context wrap-up.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. Update line 16 of
   `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.h` from
   `(for a 2x1 route, the left/right half's crop)` to
   `(for a 2x1 route, the top/bottom Y half's crop)`.

Exposure: comment-only edit in one DataPacker header. No code, signature,
serialized output, build dependency, determinism/CRC, wire, threading, or
runtime exposure.

## Critical files

- `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.h` —
  `BakedDimensions` comment (lines 13-19)
- `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.cpp` —
  `kpRouteSubdivisions` `"2x1"` entry (lines 45, 53, reference only)
- `DataPacker/Source/ExportJobs/Island/BakeRoute.cpp` — chunk split loop
  (lines 643-654, reference only)

## In scope

- Updating the misleading `2x1` split-axis phrasing in the `BakedDimensions`
  comment (`DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.h:16`).

## Out of scope

- Any code or behavior change in `BakeIslandIntermediates`, `BakeRoute`, or
  other comments.

## Acceptance criteria

1. Static read:
   `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.h:13-19`
   accurately describes a `2x1` route as splitting into top/bottom Y halves,
   matching `kpRouteSubdivisions` (`BakeIslandIntermediates.cpp:53`) and
   `BakeRoute.cpp:650-653`.
2. Build verification: `DataPacker|Release|x64` builds cleanly.

## Notes

- Tier 1 (`.agents/references/risk-tiers.md`): mechanical comment-only
  documentation fix in one header with no code, public signature, or invariant
  exposure.
