<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T16:48:54.446Z","dependsOn":[],"tier":1} -->
# Correct when a navigation query moves its ends

## Context

A code review of the comment above `NavQueryRoute`
(`Engine/Source/Frame/NavQuery.h:20-23`) found one sentence that is not true in
every case. It is not a behavior bug, and the sentence was outside the approved
scope of the change under review, so it was filed instead of fixed. The sentence
came in with commit `78f6f79dc`.

Line numbers are from the time of writing; the named symbols are the anchors.

The sentence says: "As in NavQueryDirection, either end inside a polygon is
first moved past the nearest polygon edge whose point nearest to it no other
polygon covers; an inside start then escapes toward its moved point."

Both functions run `NavQueryPath` (`Engine/Source/Frame/NavQuery.cpp:684`), which
has two guards that the sentence leaves out:

1. **Ends that nearly coincide are never moved.** `NavQueryPath` first compares
   the position with the destination (`NavQuery.cpp:691-696`). When they are
   almost the same point it returns true with a zero direction and the
   destination as the waypoint. That is before the first `PointInAnyPolygon`
   test, so it happens inside a polygon too.
2. **A start already at its moved point does not escape.** The escape block
   (`NavQuery.cpp`, the first `PointInAnyPolygon` test in `NavQueryPath`) sets
   the escape direction only when the moved point is not almost the start itself.
   Otherwise the query goes on as for a start outside. `SnapOutsidePolygon` adds
   no offset when the start lies on the edge point, so this can happen.

`Documents/C++StyleGuide.txt` rule 64 asks that every statement of a comment be
true of the code.

## Design

The wording below is the author's recommendation. The code is right as it
stands: with both ends at one point there is no direction to give, so the
comment changes and not the code.

1. Check that the sentence and both guards still read as described. If a guard is
   gone, leave out its part of the new wording.
2. Replace the sentence with this one, keep the other sentences of the comment,
   and rewrap the block:

   ```text
   As in NavQueryDirection, unless the two ends nearly coincide, either end inside a polygon is first moved past the
   nearest polygon edge whose point nearest to it no other polygon covers; an inside start not already at its moved
   point then escapes toward it.
   ```

   The distance limit stays in `NavQueryPath`; the comment does not copy it.

## Critical files

- `Engine/Source/Frame/NavQuery.h`

## In scope

- `NavQuery.h`: the sentence that starts "As in NavQueryDirection, either end
  inside a polygon" in the comment above `NavQueryRoute`, and the rewrap of that
  comment.

## Out of scope

- Any change to code, behavior, or a version number, including the early return
  in `NavQueryPath`.
- The other sentences of that comment, and every other comment.
- Unit tests.

## Risk triggers and invariants

Tier 1, mechanical (`.agents/references/risk-tiers.md`): one comment changes. The
finished diff settles this Plan by itself: every changed line is a `//` comment
line above `NavQueryRoute`, and the new sentence agrees with `NavQueryPath`.

## Notes

- `Documents/Plans/Game/FreePinnedEscortedBattleships.md` changes a caller of
  `NavQueryRoute` and leaves the query itself alone. Neither Plan needs the other
  first.
