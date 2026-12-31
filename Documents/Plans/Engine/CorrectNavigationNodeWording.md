<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T22:34:30.162Z","dependsOn":[],"tier":1} -->
# Correct the wording that describes navigation nodes

## Context

The change that raised `kiNavDataVersion` to 19 made route legs end at nodes off
the polygon corners (`NavData::nodes`). Its last review round accepted four
Medium findings about words only and deferred them, because none affects what
the code does. The review read that change on top of commit `60c634ac8`, and all
four sites still read as described when this Plan was written:

1. `Engine/Source/Frame/AGENTS.md:293-295`, `## Terrain and Navigation`, says
   that the nodes stand a margin off the polygon corners, halved in a narrow
   gap. The comments of `NavData::nodes` (`Engine/Source/Frame/NavBuild.h:53`)
   and `BuildNavigationNodes` (`Engine/Source/Frame/NavCellData.cpp:167-171`)
   already own those facts.
2. `Engine/Source/Frame/AGENTS.md:305-306`, same section, says that both
   predicates test against the polygons, never the nodes, and that touching an
   edge is no crossing. The comments of `NavData::nodes` and `SegmentsIntersect`
   (`Engine/Source/Frame/NavBuildInternal.h:21-22`) already own those facts.
3. The comment of `NavData::nodes` ends with "tests against land use vertices",
   which can be misread as tests against "land use".
4. The header comment of `Engine/Source/Frame/NavBuildInternal.h:3-6` lists
   serialization among the uses of NavCellData. The navigation data is written
   and read by `WriteNavigationData` and `ReadNavigationData` in
   `Engine/Source/Frame/CellStaticData.cpp`, which does not include that header.

## Design

Recommended wording, which leaves each fact at its owner:

1. Replace the sentence about route legs with: "Route legs end at
   `NavData::nodes` (`NavBuild.h`), which `BuildNavigationNodes`
   (`NavCellData.cpp`) places."
2. Replace the sentence "Both test against the polygons, never the nodes, and
   touching an edge is no crossing." with: "The comments of `NavData::nodes`
   (`NavBuild.h`) and `SegmentsIntersect` state what they test against and what
   counts as a crossing." Keep the "Keep them shared" sentence and its reason.
3. End the comment of `NavData::nodes` with "land tests use the vertices"
   instead of "tests against land use vertices".
4. Change "(cell merge, acceleration, serialization)" to "(cell merge,
   acceleration)".

Rewrap only the edited paragraphs and the edited comment block.

## Critical files

- `Engine/Source/Frame/AGENTS.md`
- `Engine/Source/Frame/NavBuild.h`
- `Engine/Source/Frame/NavBuildInternal.h`

## In scope

- The two sentences named above in `Engine/Source/Frame/AGENTS.md`
  `## Terrain and Navigation`.
- The trailing comment of `NavData::nodes`.
- The header comment of `Engine/Source/Frame/NavBuildInternal.h`.

## Out of scope

- Any code, declaration, or `kiNavDataVersion`.
- The comments of `BuildNavigationNodes` and `SegmentsIntersect`, and every
  other navigation comment or `AGENTS.md` text.

## Acceptance criteria

1. The diff changes only the four sites above, and no code token.
2. `Engine/Source/Frame/AGENTS.md` still says that the build path and the
   runtime query must share both predicates, and why.

## Notes

- Future Change Workflow tier: Tier 1, documentation and comments with no change
  of behavior, public signature, or invariant. Determinism, saves, replays, and
  the network protocol are not affected.
