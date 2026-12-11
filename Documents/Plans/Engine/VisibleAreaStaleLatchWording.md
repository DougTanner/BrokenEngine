<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T19:24:23.250Z","dependsOn":[],"tier":1} -->
# Remove stale latch wording from visible-area quad-size comments and docs

## Context

`CameraBase::CalculateMatricesAndVisibleArea` (`CameraBase.cpp`) no longer
latches the visible-area quad size: it holds the zoom bucket
(`miVisibleAreaZoomBucket`) and level of detail (`miVisibleAreaLevelOfDetail`)
with hysteresis, then recomputes `mf2VisibleAreaQuadSize` on every update from
`FootprintAtFraming` at the held bucket's widest admitted framing, padded by
`PadVisibleArea`. No latch key or stored latched quad size remains. Several
comments and one `AGENTS.md` sentence still describe the removed latch, use
names other than the established terms, or restate mechanics the code owns.

Originating findings (accepted Medium review findings deferred at Review and
resolve correctness of the change that removed the latch; all wording-only, no
behavior change):

1. `Engine/Source/Graphics/CameraBase.cpp`, the comment block above
   `VisibleAreaLevelOfDetail(fRenderFraming)` in
   `CalculateMatricesAndVisibleArea` — false claim: "The integer framing bucket
   latches quad size within a level of detail to prevent sub-pixel framing drift
   from jittering snapped edges." Nothing latches the quad size; it is
   recomputed every update from the held bucket. "Framing bucket" is not the
   established name (the code and `Engine/Source/Graphics/AGENTS.md` say "zoom
   bucket").
2. `Engine/Source/Graphics/CameraBase.h`, the comment on
   `miVisibleAreaZoomBucket` — "below every real framing bucket" uses "framing
   bucket" for the zoom bucket.
3. `Engine/Source/Graphics/CameraBase.cpp`, the comment block above the
   `f4BucketArea` computation in `CalculateMatricesAndVisibleArea` — "move the
   ground area" uses "ground area" where the code's term is the ground
   footprint (`FootprintAtFraming`).
4. `Engine/Source/Graphics/CameraBase.cpp`, `GameplayCeilingVisibleSpan` —
   comment "sized as the latch sizes them" names the removed latch.
5. `Engine/Source/Graphics/CameraBase.h`, the comment on
   `GameplayCeilingVisibleSpan` — "sized as CalculateMatricesAndVisibleArea
   latches it" names the removed latch.
6. `Engine/Source/Graphics/Render/WaterMainUniforms.cpp`, the per-wave alias
   weight loop — "flickers as the quad size re-latches" names the removed
   latch; the quad size now changes when the held zoom bucket, level of
   detail, or a sizing input (field of view, projection, tilt, look-at height,
   framebuffer extent) changes.
7. `Engine/Source/Graphics/AGENTS.md`, the zoom/framing bullet, closing
   sentences beginning "Every side of the snapped visible area keeps its
   padding" — duplication: the grid-contract bullet above it ("Visible-area
   edges snap to the water quad grid...") already states the zoom and level of
   detail hysteresis hold, and `CalculateMatricesAndVisibleArea` owns the
   per-update sizing mechanics. The sentence restates "holds the zoom bucket
   and level of detail and sizes the quads from them and the current inputs on
   every update".

Items 4-6 are pre-existing wording outside the originating change's edited
ranges, made stale by the latch removal; items 1-3 and 7 are in text that
change edited.

## Design

Author's recommendation: one wording-only pass over the seven sites, using the
established terms "zoom bucket" and "ground footprint" and describing the quad
size as recomputed every update from the held zoom bucket and level of detail.

- Item 1: replace the false latch sentence with "The held zoom bucket keeps
  sub-pixel framing drift from jittering snapped edges." Keep the surrounding
  sentences about level-of-detail quad halving and `floor(area / quadSize)`
  amplification unless the executing session finds them made false by the
  same rewrite.
- Item 2: "framing bucket" becomes "zoom bucket".
- Item 3: "ground area" becomes "ground footprint".
- Items 4 and 5: replace the latch phrasing with "sized as
  `CalculateMatricesAndVisibleArea` sizes it" (or equivalent) so the comment
  names the owning function without the removed latch.
- Item 6: replace "flickers as the quad size re-latches" with wording that the
  wave flickers when the quad size changes (for example "flickers as the quad
  size changes with the zoom bucket").
- Item 7: shorten the sentence to state only the padding guarantee for the
  held zoom bucket and level of detail and cite
  `CalculateMatricesAndVisibleArea`, removing the restated sizing mechanics;
  rewrap only that paragraph at about 80 columns.

Each edited comment follows `Documents/C++StyleGuide.txt` rule 64.

## Critical files

- `Engine/Source/Graphics/CameraBase.cpp`
- `Engine/Source/Graphics/CameraBase.h`
- `Engine/Source/Graphics/Render/WaterMainUniforms.cpp`
- `Engine/Source/Graphics/AGENTS.md`

## In scope

- `CameraBase.cpp`: the two comment blocks in
  `CalculateMatricesAndVisibleArea` named in items 1 and 3, and the comment in
  `GameplayCeilingVisibleSpan` named in item 4.
- `CameraBase.h`: the comments on `GameplayCeilingVisibleSpan` and
  `miVisibleAreaZoomBucket` (items 5 and 2).
- `WaterMainUniforms.cpp`: the alias-weight comment in the low-wave loop
  (item 6).
- `Engine/Source/Graphics/AGENTS.md`: the closing padding sentence of the
  zoom/framing bullet (item 7).

## Out of scope

- Any code, identifier, constant, or behavior change, including the zoom
  bucket and level-of-detail hysteresis and quad-size computation.
- Other comments or `AGENTS.md` text not listed above, and any reflow of
  unedited paragraphs.
- Reducing `AGENTS.md` sizes against their advisory budgets.

## Acceptance criteria

The diff is decisive: no comment or document at the listed sites names a
latch, "framing bucket", or "ground area" for the visible-area quad size, and
the `AGENTS.md` sentence states the padding guarantee without restating the
sizing mechanics. The client builds unchanged in behavior (comment-only C++
edits).

## Notes

- Risk tier: Tier 1 — documentation and comment wording only, no public
  signature, behavior, or invariant exposure (`.agents/references/risk-tiers.md`).
- No determinism/CRC, serialization, `.pack`, wire, replay, threading, shader,
  or live-verification exposure.
