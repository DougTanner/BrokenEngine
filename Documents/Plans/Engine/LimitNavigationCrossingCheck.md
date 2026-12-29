<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T02:50:20.709Z","dependsOn":[],"tier":2} -->
# Let the navigation crossing check accept overlapping islands

## Context

`DebugCheckCrossingEdges` (`Engine/Source/Frame/NavCellData.cpp`) is a server
diagnostic for navigation polygons that cross themselves. It is off by default
(`kbDebugNavigationCrossingCheck` in `Engine/Source/EngineSwitches.h`). When
switched on, it reports normal cells as broken.

The cause, read from the code: its loop over `k` compares every edge with the
edges of the same polygon and of every later polygon, and any crossing logs
`[DEBUG-nav-crossing]` at error level and runs `DEBUG_BREAK()`. Its own comment
says that overlap between island placements is allowed, and so does
`Engine/Source/Frame/AGENTS.md` `## Terrain and Navigation`.

Evidence: the polygons of 111 TestGame cells were recorded with
`cell_coordinate_probe`, and the check's crossing rule was recalculated on them
in 32-bit floats:

| Graph | Crossings within one polygon | Crossings between polygons | Cells with those |
|---|---|---|---|
| 0 | 0 | 0 | 0 |
| 1 | 0 | 396 | 88 |
| 2 | 0 | 10084 | 110 |

So every report on these cells would be a false one. No build with the switch on
has been run.

## Design

Recommended: compare only edges of the same polygon. That is what the comment
says the check is for, and it needs no new data. Remove the loop over later
polygons, and let the log line name one polygon.

The alternative is to keep comparing the polygons of one placement with each
other. The graph data does not record which placement a polygon came from, so
that needs an extra input to the check. It is not recommended without a known
defect of that kind.

## Critical files

- `Engine/Source/Frame/NavCellData.cpp`

## In scope

- `DebugCheckCrossingEdges`: its polygon loops, its log line, and its comment
  where the wording no longer fits.

## Out of scope

- The default of `kbDebugNavigationCrossingCheck`.
- `SegmentsIntersect` and every other navigation function.
- Preventing or merging overlapping polygons.

## Acceptance criteria

1. With `kbDebugNavigationCrossingCheck` temporarily set to true in a Debug
   TestGame server, building the navigation data of cell 1,0 logs no
   `[DEBUG-nav-crossing]` line. The same run on the unedited tree logs at least
   one.
2. The switch is back at its committed value in the finished change.

Proposed setup, because no run with the switch on has been recorded: start the
server through `/agent-harness` and send
`{"cmd":"cell_coordinate_probe","params":{"coord":[1,0],"navigation":{"graphs":[0,1,2],"points":[]}}}`,
which builds the production navigation data for that cell, then read the server
log.

## Notes

- Future Change Workflow tier: Tier 2, the behavior of one diagnostic in one
  subsystem. The code is compiled out while the switch is off, so navigation
  data, checksums, saves and the network protocol do not change.
