<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T02:50:16.487Z","dependsOn":[],"tier":3} -->
# Stop navigation links from crossing land at polygon corners

## Context

Before `kiNavDataVersion` 19, a cell's visibility graph held a few links that
ran through an island. The route search follows a link without testing it again,
so a route could lead a ship over land. Whether any such link is left is not
counted yet.

The cause, read from the code and reproduced on recorded cells:

- `BuildCellVisibilityGraph` (`Engine/Source/Frame/NavCellData.cpp`) keeps a
  vertex pair when `SegmentBlockedByObstacle` finds no crossed polygon edge and
  the middle of the link lies outside every polygon.
- Since `kiNavDataVersion` 19, `SegmentsIntersect`
  (`Engine/Source/Frame/NavBuild.cpp`) compares the signs of double-precision
  determinants without a tolerance, and route legs end at nodes off the corners
  (`NavData::nodes`). So a link that enters land at a corner crosses an edge and
  is dropped. Only touching still counts as no crossing. Both hold up to
  rounding, which is far below any distance that matters here.
- Before that version, the test left out a small part at both ends of each
  segment. A link that entered or left land at another vertex met both edges
  there within that tolerance, so no crossing counted. The middle test then saw
  only one point, which can lie in water while another part lies on land.

Overlapping islands were not the cause: the land belonged to one polygon.

Evidence, a record of the code before version 19: the polygons of all three
navigation graphs of 111 TestGame cells were recorded with
`cell_coordinate_probe`, and both predicates were recalculated on them in 32-bit
floats. The calculation gave the same number of visibility links as the server
logged on all 333 graphs. Ten of about 775,000 links crossed land. Vertex
numbers index the probe's `vertices`; "count" is the graph's `visEdges` in that
code:

| Cell | Graph | Link | Length | On land | Corners touched | Count |
|---|---|---|---|---|---|---|
| 0,-2 | 0 | 278-521 | 401 m | 21 m | 283 | 10402 |
| 3,-2 | 1 | 184-234 | 211 m | 41 m | 179 | 2557 |
| -1,-4 | 2 | 271-275 | 62 m | 13 m | 272, 274 | 291 |
| -1,0 | 1 | 20-23 | 19 m | 9 m | 21 | 5576 |
| -5,0 | 1 | 20-23 | 19 m | 9 m | 21 | 1640 |
| -4,-1 | 1 | 320-323 | 19 m | 9 m | 321 | 5797 |
| -4,0 | 1 | 561-564 | 19 m | 9 m | 562 | 4934 |
| 0,-2 | 1 | 349-352 | 19 m | 9 m | 350 | 6148 |
| 0,-3 | 1 | 593-596 | 19 m | 9 m | 594 | 7001 |
| -5,6 | 1 | 172-175 | 19 m | 9 m | 173 | 3105 |

The land lay at one end of nine links and in the middle of the 62 m one, so
testing only the direction in which a link leaves its own vertices would have
missed that one.

No live ship was observed on one of these links.

## Design

First count the links that cross land again, on new answers of
`cell_coordinate_probe`. When none is left, the Plan ends without a change.

Otherwise, recommended: replace the single middle test in
`BuildCellVisibilityGraph` with one test per section of the link.

- After the blocked test passes, collect the graph's vertices that lie on the
  link between its two ends, within a small distance, and order them along the
  link, with the lower vertex index first on a tie.
- They split the link into sections. Drop the link when the middle of any
  section lies in a polygon (`PointInAnyPolygon`). A link that touches no vertex
  has one section, so its test stays as it is today.
- Skip a section whose two ends are neighbors on one polygon: it is a perimeter
  edge, and its middle lies on the shore, where the point test can answer either
  way.

On the code before version 19, the same calculation with a distance of 1 mm
dropped exactly the ten links above and no other.

The extra work is one pass over the graph's vertices for each link that passes
the blocked test, on the server only, when the cell is built.

## Critical files

- `Engine/Source/Frame/NavCellData.cpp`
- `Engine/Source/Frame/NavBuild.h`

## In scope

- The middle test in `BuildCellVisibilityGraph` and that function's comment.
- `kiNavDataVersion`, raised because the routes change.

## Out of scope

- `SegmentsIntersect`, `SegmentBlockedByObstacle`, and the perimeter links of
  `BuildNavigationAdjacency`.
- The runtime tests from a route's start and end to the graph and to each other.
  No crossing of land there has been recorded.
- Merging, moving or simplifying polygons, and the layout of `NavData`.

## Acceptance criteria

1. On a TestGame server, each graph in which the new count of `## Design` finds
   links that cross land logs exactly that many visibility links fewer than the
   same probe logs on a build of the unedited tree.
2. The other graphs of the cells with such links log the same count as on the
   unedited tree.
3. The replay determinism check of `/agent-harness` passes, with no checksum
   mismatch between client and server.

Setup for criteria 1 and 2, as the recording run did it: start a TestGame server
through `/agent-harness`, then send, for each cell,
`{"cmd":"cell_coordinate_probe","params":{"coord":[q,r],"navigation":{"graphs":[0,1,2],"points":[]}}}`.
The cell needs no subscription. Read `visEdges` from the
`BuildCellNavigationData: graph=` lines the server logs for that probe.

## Notes

- Future Change Workflow tier: Tier 3. The routes feed simulated positions,
  which are CRC-checked, and the version change rejects older saves and replays.
- The server builds the visibility links and ships them to clients, so clients
  need no matching change. The vertex order and the tie rule keep the build
  deterministic.
- The wire layout does not change.
