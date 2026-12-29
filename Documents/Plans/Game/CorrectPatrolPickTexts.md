<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T17:33:36.547Z","dependsOn":[],"tier":1} -->
# Correct two texts about patrol picks and immediate paths

## Context

Two texts about ship navigation in TestGame are not true in every case. The code
behaves as intended, so only the texts are wrong. Both are older than the review
that found them and were outside the scope of the change under review.

Line numbers are from the time of writing; the named symbols are the anchors.

1. **A patrol pick is not always clear of terrain.**
   `Projects/TestGame/Source/Frame/Collections/Omnis/AGENTS.md:21-24`, in
   `## Behavior Invariants`, says a patrolling Omni picks a random point
   "snapped clear of terrain". `ComputeNavigation`
   (`Projects/TestGame/Source/Frame/Collections/Ships/ShipNavigationUtils.cpp`)
   passes the pick through `engine::NavQuerySnapToNavigable` and then tests only
   the cell inset. The returned point can still lie inside a navigation polygon:
   - `NearestPolygonEdgePoint` (`Engine/Source/Frame/NavQuery.cpp:213-214`)
     returns the position itself when another polygon covers the nearest point
     of every edge. `SnapOutsidePolygon` then adds no offset, so the point does
     not move.
   - When the point does move, only the edge point is tested against the other
     polygons, not the point `kfSnapOffset` past it.
2. **A mode change does not always force a path at once.** The comment above
   `iEntryNavigationDirection` in `ComputeNavigation`
   (`ShipNavigationUtils.cpp:272-273`) says "a mode change forces an immediate
   pathfind below (see bRecompute)". `ShouldRecomputeNavigation` does set
   `bRecompute` for a mode change, but the mode 6 branch sets it back to false
   on a tick that ends without a destination: a patrol point outside the cell
   inset, an island point past the cell edge, or a Patrol Together follower when
   neither it nor its leader has a destination. For example, an Omni that enters
   mode 6 on the tick its first pick is dropped keeps its cached steering. The
   next tick enters in mode 6, so the mode change asks for no path again; the
   next kept pick does.

`Documents/C++StyleGuide.txt` rule 64 asks that every statement of a comment be
true of the code.

## Design

The wording below is the author's recommendation. The comment on the patrol
draws in `ComputeNavigation` explains why a dropped pick keeps the cached
steering: a path would aim at the zero destination. So the texts change and not
the code.

1. Check that both texts and the code they describe still read as above. Drop
   the correction of a text that is already true or gone.
2. In `Omnis/AGENTS.md`, replace "snapped clear of terrain, keeps it only when
   it lies" with "moves it to the point `engine::NavQuerySnapToNavigable`
   returns for it, keeps it only when it then lies", and rewrap that bullet to
   about 80 columns.
3. In `ShipNavigationUtils.cpp`, replace the comment above
   `iEntryNavigationDirection` with:

   ```text
   // Throttle bookkeeping: capture mode before the fleet/flagship/timer blocks can change it; a mode change requests an
   // immediate pathfind below (see bRecompute), which a mode 6 tick left without a destination cancels.
   ```

## Critical files

- `Projects/TestGame/Source/Frame/Collections/Omnis/AGENTS.md`
- `Projects/TestGame/Source/Frame/Collections/Ships/ShipNavigationUtils.cpp`

## In scope

- `Omnis/AGENTS.md` `## Behavior Invariants`: the words about the snap in the
  bullet that starts "A fleet-controlled Omni in its flagship's cell", and the
  rewrap of that bullet.
- `ShipNavigationUtils.cpp`: the comment above `iEntryNavigationDirection` in
  `ComputeNavigation`.

## Out of scope

- Any change to code, behavior, or a version number, including the snap, the
  patrol draws, and when `ComputeNavigation` recomputes a path.
- Every other sentence of that bullet, and every other comment and document.
- Unit tests.

## Risk triggers and invariants

Tier 1, mechanical (`.agents/references/risk-tiers.md`): documentation only, one
comment and part of one sentence in a subsystem `AGENTS.md`. The finished diff
settles this Plan by itself: every changed line of the C++ file is a `//` line
of the named comment, every changed line of `AGENTS.md` is in the named bullet,
and the new words agree with `ComputeNavigation` and `NavQuerySnapToNavigable`.

## Notes

- `Documents/Plans/Game/FreePinnedEscortedBattleships.md` edits another function
  of `ShipNavigationUtils.cpp`, and `Documents/Plans/Game/ReplaceOmniShip.md`
  edits the Omnis document for new ship parts. Neither needs this Plan first,
  nor this Plan them.
