<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-01T15:14:15.050Z","dependsOn":[],"tier":1} -->
# Say "obstacles" in the NavBuildInternal.h header comment

## Context

The header comment of `Engine/Source/Frame/NavBuildInternal.h` (lines 3-7) ends:
"One shared crossing test and one shared boundary rule prevent build/query
disagreement that routes paths through walls."

Navigation has no "walls". The established term is "obstacle": in the same file,
`SegmentBlockedByObstacle` and the comment of `PointInAnyPolygon` ("inside any
obstacle polygon") use it, and `Engine/Source/Frame/AGENTS.md`
`## Terrain and Navigation` states the same consequence as "threading paths
through obstacles". A whole-word search of the tracked engine and game sources
finds no other navigation text that says "wall"; the other matches are about
wall time.

A comment review of a wording change to the same comment reported this as a
Medium finding. It was accepted and deferred, because the sentence has the same
words at commit `6dacf02ea`, before that change.

## Design

Recommended: replace the sentence's last word, "walls", with "obstacles", which
matches the predicates and the `AGENTS.md` text. Rewrap the comment block only
if the new word needs it.

## Critical files

- `Engine/Source/Frame/NavBuildInternal.h`

## In scope

- The last sentence of the header comment of
  `Engine/Source/Frame/NavBuildInternal.h`.

## Out of scope

- Any code or declaration, and every other comment or `AGENTS.md` text.

## Notes

- Future Change Workflow tier: Tier 1, a comment change with no change of
  behavior, public signature, or invariant. Determinism, saves, replays, and the
  network protocol are not affected.
