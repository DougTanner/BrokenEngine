<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T15:27:13.758Z","dependsOn":[],"tier":3} -->
# Escorted Battleships Pinned Against a Beach

## Context

In TestGame, a Battleship with escorting Fighters can stay pressed against a
beach for good. In a model of the game this happened to 23 of 43,618 random
starts. It has not been observed on a running server.

A Battleship uses two navigation graphs. Its own is graph 1. While Fighters
escort it, it steers on graph 2, `kiEscortClearanceTier`, whose polygons are
wider because the escort circle needs more room. Water close to a shore can
therefore be land of graph 2 and still be open water for the ship itself.

The cause, read from the code:

- `RecomputeNavigationPath`
  (`Projects/TestGame/Source/Frame/Collections/Ships/ShipNavigationUtils.cpp`)
  asks `engine::NavQueryRoute` for a route on graph 2. It falls back to graph 1
  only when graph 2 has no route.
- For a start inside a polygon, `NavQueryPath`
  (`Engine/Source/Frame/NavQuery.cpp`) returns the straight direction to the
  point that `SnapOutsidePolygon` gives. It checks that a route leads on from
  that point, but not what lies between the ship and the point.
- `NearestPolygonEdgePoint` passes over an edge whose nearest point another
  polygon covers. On graph 2, where polygons overlap a lot, the point is often
  far away: on 6,660 tested points on land it was farther than the plain nearest
  edge for 6,544, by 44.6 m on average and up to 176.1 m.
- Where real land lies on that line, `ResolveTerrainContact`
  (`Projects/TestGame/Source/Frame/Collections/Ships/ShipBehaviours.cpp`) stops
  the ship at the beach. Every new query gives the same direction, so the ship
  never turns.

Passing over covered edges is deliberate and stays. The plain nearest edge can
lie inside another island. With that older rule the same model held 157 of the
43,618 ships for good, against 23 now.

### Evidence

The model ran one Battleship at a time, with the escort rules but without the
Fighters, on the recorded polygons and terrain of 111 TestGame cells: 400 random
starts in open water of graph 1 in each cell, less the draws whose destination
lay outside the cell. "For good" means at least 4,000 of 8,000 ticks at one
place, within 15 m. All 23 ships started on land of graph 2 (5,881 of all starts
did), and for all 23 the straight way out crossed land of graph 1.

These eight of them still stood there after 3,000 ticks. In the next 1,000 ticks
each moved at most 0.5 m, touched terrain 70 to 266 times, and wanted the same
direction on every tick:

| Cell | Start | Heading | Destination | Held near |
|---|---|---|---|---|
| -1,-2 | -146.2679, 114.4413 | -0.8587599, -0.5123781 | -277.603, 364.8514 | -149, 103 |
| -1,0 | -325.2901, 134.8466 | 0.7787768, -0.6273012 | -333.0345, 64.00012 | -321, 122 |
| -1,0 | -318.9913, 155.5 | 0.3578236, 0.9337892 | 356.8985, -219.8126 | -321, 122 |
| -1,4 | 56.52907, 200.8207 | -0.02667139, 0.9996443 | 27.2202, 146.865 | 48, 217 |
| -2,-1 | 270.537, -225.3197 | -0.5101559, 0.860082 | 221.484, -146.7408 | 238, -263 |
| -2,-3 | -28.05299, -161.1488 | 0.9709876, 0.2391301 | -112.2319, -259.9963 | -36, -171 |
| -3,4 | 179.9308, 211.5159 | -0.6911579, 0.7227038 | 38.05529, 133.2397 | 186, 215 |
| -4,-1 | -261.052, -101.9164 | 0.9538301, 0.3003469 | -324.8075, -83.3398 | -241, -104 |

## Design

1. Reproduce it first, as criterion 2 describes. If no ship is held on the
   server, report that and finish without a code change.
2. Recommended: in `RecomputeNavigationPath`, when the route comes from the
   escort graph and the ship lies inside one of that graph's polygons
   (`engine::NavQueryPointBlocked`), take the way to the escape point from the
   ship's own graph. `NavQueryRoute` returns that point as its next waypoint. A
   second call, `engine::NavQueryDirection` from the ship to that point on
   `rOwnNavData` with no rectangles, gives the direction.
   - Where no land of graph 1 lies between, the second call returns the straight
     direction, so those ships behave as now.
   - Where land lies between, the ship sails round it.

   This keeps the change in TestGame, where the two graphs are known, and leaves
   the shared query alone.
3. The escape point is computed anew on every query. If a ship now sails to and
   fro between two such points, use the author's second choice: while the ship
   lies on land of the escort graph and the straight way to the escape point is
   blocked on its own graph, take the own graph's path to the real destination,
   as a missing route already does.

## Critical files

- `Projects/TestGame/Source/Frame/Collections/Ships/ShipNavigationUtils.cpp`
- `Projects/TestGame/Source/Frame/Frame.cpp`

## In scope

- `RecomputeNavigationPath` and its comment.
- The base literal of `Frame::kiVersion`, raised once.

## Out of scope

- `Engine/Source/Frame/NavQuery.cpp` and `NavCellData.cpp`: the snap, the path
  query and the graphs.
- Ships that steer on their own graph alone: Fighters, Omnis, and Battleships
  without an escort.
- Terrain contact, `AvoidTerrain`, line of sight, clearance tiers, and how
  destinations are drawn.
- Unit tests, and support for older saves or replays.

## Risk triggers and invariants

Tier 3, invariant/integration (`.agents/references/risk-tiers.md`): the change
alters ship steering, whose results are CRC-checked, and the version bump
rejects older saves and replays.

- The result depends only on CRC-checked state and the cell's navigation data,
  so client, server and replay agree. The change draws no random number.
- A Battleship outside the polygons of the escort graph keeps its present path.
- The extra query runs only when a path is recomputed for an escorted Battleship
  on land of the escort graph.

## Acceptance criteria

1. The TestGame server and client (`Debug|x64`) build through `/compile`.
2. Without the change, at least one of the eight ships in the table stays within
   15 m of one place for 960 ticks. With it, none does in the same run of 4,000
   ticks.
3. In that run, every one of the eight ships leaves the polygons of graph 2 at
   least once. Check the sampled positions with server `cell_coordinate_probe`.
4. The replay determinism check of `/agent-harness` passes, with no checksum
   mismatch between client and server.

The setup below was used for Battleships without an escort. The Fighters and the
escorted ships of the table are new to it, so no run has confirmed it for them.
Run it on a TestGame server through `/agent-harness`
(`Projects/TestGame/Documents/AgentHarness/commands-server.md`):

1. `reset`, then `pause` with `paused` true.
2. For each cell, `create_cell`, then `edit_frame` on `frame` with `fSpawnTimer`
   -1000, which keeps other ships from spawning there. Run the two ships of cell
   -1,0 one after the other.
3. `inject_payload` one `SpawnBattleship` with `orders` 1 (`kIsFlagship`) at the
   start. Then inject Fighters beside it with its global ID as
   `flagshipGlobalId` and without `kSeekAndDestroy` in `orders`, because
   `HasEscortingFighters` counts only those.
4. Step with `pause_at_tick` to multiples of 16 until `read_frame` shows a
   `pVecIslandDestinations` that is not zero. `edit_frame` keeps the fourth
   component of that vector, which marks it as set.
5. `edit_frame` `randomEngine` to 12345 and, on the Battleship,
   `pVecPositions` to the start at height 5, `pVecVelocities` to zero,
   `pVecDirections` and `pVecAiDirections` to the heading, `pfDeltaRotations` to
   zero, `pVecIslandDestinations` to the destination at height 5, `pFlags` to
   8192, and `pCellChangeTimers` to 0.
6. Step in 64 ticks and read the ship's position with `query_collection`.
   Confirm each time that at least one Fighter still escorts it.

## Notes

- A model start is exact, but a server run differs a little because Fighters and
  their pushes are present. If none of the eight is held, try more starts on
  land of graph 2 whose way to the snapped point crosses land of graph 1 before
  finishing under Design step 1.
- If the islands or the clearance tiers changed since the table was made, find
  such starts again with `cell_coordinate_probe`.
