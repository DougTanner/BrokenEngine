<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T15:58:11.400Z","dependsOn":[],"tier":1} -->
# Correct the wording about navigation queries

## Context

Three accepted Medium review findings concern words about cell navigation. They
were found in the change that added `NavQueryRoute` and `NavQueryEdgeReachable`
and made `BuildNavigationAdjacency` leave out crossed perimeter edges, reviewed
on top of commit `a48676e71`. None is a behavior bug, so the review filed them
instead of fixing them.

Line numbers are from the time of writing; the named symbols are the anchors.

1. **A comment gives a result to the wrong function.** The comment above
   `NavQueryRoute` (`Engine/Source/Frame/NavQuery.h:20-23`) starts
   "NavQueryDirection's outputs, true, when the straight segment or A* joins the
   position to the destination." `NavQueryDirection` returns a vector and has no
   true or false result. `NavQueryRoute` returns true, and it hands back the
   direction through `rVecDirection`.
2. **A comment uses a term that the code does not.** In
   `BuildCellNavigationData` (`Engine/Source/Frame/NavCellData.cpp:377-379`),
   the comment above the `BuildNavigationEdgeGrid` call says "the visibility
   pass". The function it means is `BuildCellVisibilityGraph`.
   `Documents/C++StyleGuide.txt` rule 64 asks a comment to name a concept by its
   code identifier.
3. **A document repeats two declarations.** `Engine/Source/Frame/AGENTS.md`
   (lines 296-300, `## Terrain and Navigation`) says that a miss in
   `NavQueryEdgeReachable` and `NavQueryRoute` is an expected answer that logs
   nothing, and what each one asks. The comments on both declarations in
   `NavQuery.h` (lines 20-23 and 33-36) already say this. Root `AGENTS.md`
   `## Directives` (progressive disclosure) keeps each fact in one place. Only
   the reason `NavQueryRoute` returns a miss, so that its caller can fall back
   to another graph, is not in those comments.

## Design

The wording below is the author's recommendation.

1. Check that each place still reads as described and that the new text is true
   of the code. Drop a part whose code or text is gone.
2. Replace the first sentence of the comment above `NavQueryRoute` with:

   ```text
   NavQueryRoute returns true, with its outputs set, when the straight segment or A* joins the position to the
   destination.
   ```

   Keep the rest of that comment and rewrap it.
3. In the comment above the `BuildNavigationEdgeGrid` call, replace "the
   visibility pass" with "BuildCellVisibilityGraph" and rewrap the comment.
4. In `Engine/Source/Frame/AGENTS.md`, replace the sentence that starts "In
   `NavQueryEdgeReachable` and `NavQueryRoute` a miss is an expected answer"
   with:

   ```text
   The declarations of `NavQueryEdgeReachable` and `NavQueryRoute` (`NavQuery.h`) state how each answers a miss; a caller of `NavQueryRoute` can then fall back to another graph.
   ```

   Rewrap only that bullet.

## Critical files

- `Engine/Source/Frame/NavQuery.h`
- `Engine/Source/Frame/NavCellData.cpp`
- `Engine/Source/Frame/AGENTS.md`

## In scope

- `NavQuery.h`: the first sentence of the comment above `NavQueryRoute`.
- `NavCellData.cpp`: the words "the visibility pass" in the comment above the
  `BuildNavigationEdgeGrid` call in `BuildCellNavigationData`.
- `Engine/Source/Frame/AGENTS.md`: the one sentence named in `## Design` step 4.

## Out of scope

- Any change to code, behavior, or a version number.
- All other comments in these files, and the rest of that `AGENTS.md` bullet.
- Unit tests.

## Risk triggers and invariants

Tier 1, mechanical (`.agents/references/risk-tiers.md`): comments and
documentation only. The finished diff settles this Plan by itself: it holds no
code token, and no fact named in `## Context` is lost.

## Notes

- `DropNavigationLinksThroughCorners.md` and `LimitNavigationCrossingCheck.md`
  edit other functions of `NavCellData.cpp`. None of the three needs another
  first.
