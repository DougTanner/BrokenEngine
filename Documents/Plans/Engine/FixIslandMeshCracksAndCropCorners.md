<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T14:10:22.054Z","dependsOn":[],"tier":2} -->
# Remove the T-junctions and missing corner triangles from island meshes

## Context

A deep analysis of `DataPacker/Source/ExportJobs/Island` found two defects in
the offline island mesh code, both present in every island delivered today.
After reading the measured sizes below, the user said: "I think I've actually
seen these in-game, rare but worth fixing". That is a likely in-game sighting,
not a confirmed capture: no render was checked, and no camera position or
harness setup was recorded.

A T-junction here is a vertex that lies in the middle of a neighbouring
triangle's edge. `Terrain.vert` sets each vertex's height from the elevation
texture on its own, so where the ground is not flat along that edge the vertex
moves off the edge and a crack opens.

### Defect 1: absorption leaves T-junctions

In `DataPacker/Source/ExportJobs/Island/SubdivideBeachBand.cpp`:

- `BeachSubdivider::SplitInBand` (lines 310-325) queues its four children
  before the unsplit neighbours, and `Run` takes the queue in order. A child
  can therefore split half of a shared edge before the neighbour has absorbed
  that edge's own midpoint. No triangle on the neighbour's side uses the half
  edge yet, so `EdgeOther` finds nobody to notify.
- `AbsorbMidpoints` (lines 329-387) then splits the neighbour at the shared
  edge's midpoint and does not queue the children. A child edge that already
  has a midpoint is never looked at again. The comment at lines 383-386 covers
  only later splits, not ones that already happened.

Smallest case, with the `BakeRoute.cpp` tuning: triangles ABC and BAD with
A(0,0), B(4,0), C(2,3), D(2,-3) and heights A, B, D 0.75 m and C 0 m. ABC is in
the beach band, BAD is not. ABC splits twice before BAD is processed; BAD
absorbs only the midpoint of AB, and both quarter points of AB stay as
T-junctions at depth 2, far below the depth cap.

`SubdivideBeachBand` runs twice: on the full Mesher mesh in `LoadMesherMesh`
(`BakeRoute.cpp`), whose result is cropped into the delivered
`MeshProcessed.bin`, and on each leaf in `BuildPostBeachProcessedMesh`
(`BakeIslandIntermediates.cpp`), whose result goes into the island chunk. Both
passes add T-junctions.

### Defect 2: the crop drops triangles that cross a corner

`CropAndRepackMesh` in
`DataPacker/Source/ExportJobs/Island/ProcessBakedRegion.cpp` (line 229) discards
a triangle when all three vertices are outside the crop rectangle. A triangle
can have all vertices outside and still cover part of the inside. For the crop
[0,10] x [0,10], the triangle (-1,2), (2,-1), (-1,-1) covers 0.5 square metres
of the lower-left corner and is dropped. The function's own comment (lines
195-203) says to discard only triangles fully outside.

### Measured on all 72 delivered leaves

Measured at commit `beb65480f` with
[MeasureIslandMeshes.js](FixIslandMeshCracksAndCropCorners/MeasureIslandMeshes.js),
whose ports reproduced all 72 delivered `MeshProcessed.bin` files byte for byte
and the vertex and index counts of all 72 exported chunks. The raw Mesher
meshes have no interior T-junction.

| | Delivered mesh | Final (chunk) mesh |
|---|---|---|
| Triangles | 6,880,014 | 7,451,217 |
| Interior T-junction vertices | 3,858 | 4,949 |
| Leaves with one or more | 69 | 72 |
| Interior open edges (holes) | 36 | 36 |

- Crack size in the final mesh, from the leaf's own heightmap with the 0.5
  `kfIslandScale` and the underwater sink of `Terrain.vert` applied: largest
  0.183 m, and 43 vertices over 0.05 m, all on land. The largest is in leaf
  01/3x4/3 at unscaled leaf-local (38.4, -17.3) m. The delivered heights in
  `MeshProcessed.bin` themselves show no gap, because a midpoint starts on its
  edge; the gap appears once the height is sampled again.
- Dropped corner triangles: 83 in 48 leaves, 289.2 square metres in total and
  21.7 at most in one triangle, before the island scale. All lie within 2.2 m
  of a leaf corner, on the flat sea floor at -10 m.
- Neither pass hits its depth cap.

A trial of both fixes in the ported code brought T-junctions, open edges and
lost area to 0 in all 72 leaves, in both meshes, with no depth-cap hit. The
delivered meshes grew to 6,883,955 triangles and the final ones to 7,467,861.
The outcome is reachable without changing any tuning value.

## Design

Required outcome:

- The delivered and the final mesh of every leaf have no interior T-junction.
- The crop keeps every triangle that overlaps the crop rectangle with positive
  area, and still drops triangles disjoint from it.

The code shape is the executing session's choice. Two suggestions, both used by
the trial above: queue the children that `AbsorbMidpoints` appends, so `Run`
absorbs any midpoint their edges already have; and replace the all-vertices-
outside test with a triangle-rectangle overlap test. Absorption must still
create no midpoints, so the subdivision stops one ring outside the band.
Depth-capped triangles are skipped before absorption, so a cap hit can still
leave a T-junction; no current leaf reaches either cap, and the callers already
warn.

### One change, one republish

Both fixes change split output, so they share one version bump and one
authorized re-split. Versions, checked against
`DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Versioning`:

| Version | Bump | Why |
|---|---|---|
| `kiSplitVersion` (`BakeRoute.cpp`, now 9) | Yes | Crop and subdivision change the split leaves. |
| `ExportIsland` constructor's `Version(...)` (`ExportIsland.h`, now 46) | Yes | The second subdivision pass runs in the chunk export, so the payload changes for the same leaf files. |
| `kiBakeVersion`, `ExportIsland::kiTextureVersion` | No | Raw Gaea output, `BeachPass` and the texture encodes do not change. |
| Publication schema `version`, `DataHeader::kiVersion` | No | No file format or chunk layout changes. |
| `Frame::kiVersion` | No | See below. |

`Frame::kiVersion` stays because the island set, `Elevation.r32`, footprint and
hull do not change: leaf acceptance and the hull come from elevation, and the
engine reads mesh positions and indices only under `BT_CLIENT`
(`Engine/Source/Frame/IslandTerrain.cpp`, `WaitForElevationMaps`). If the
republish does change an `Elevation.r32`, a `BakedDimensions.json` or the leaf
set, stop and find out why.

### Running the re-split

- It runs without Gaea. `BakeRoute` launches Gaea only when `IsGaeaRawDirty`;
  a split-version change makes only `AreLeavesDirty` true and reuses the raw
  bake under `%LOCALAPPDATA%/BrokenEngine/DataPackerCache/BrokenEngineSandbox/Gaea/Islands/`.
  On the authoring PC, at `beb65480f`, all 13 routes had every raw file, bake
  version 29, and matching `Island.json`, route choice and archetype identities.
  Another PC without that cache would need a full Gaea bake; do not run it
  there.
- Run it in the implementing session's worktree, so the republished files are
  part of the change. A changed `DataPacker/**` file makes the
  BrokenEngineSandbox build a Local generation build, which restores the
  sparse-skipped island files itself. Pass `-AllowGaeaExport` to that `/compile` game build: it is the
  switch that permits publication, and approval of this Plan is the
  authorization it needs. Set `BT_DATAPACKER_FORBID_GAEA_EXPORT=1` in the
  calling environment for the same build; the script keeps a caller's guard, so
  a route that unexpectedly wants a raw bake fails instead of launching Gaea.
- Finish the C++ first. Once a re-split has stamped the new split version, a
  later edit to the subdivision or crop code does not re-split by itself; it
  needs a further bump, of `kiSplitVersion` and of the job version, to values no
  build has used.
- Code and republished files land together. With the version bumped and the old
  files in place, every ordinary DataPacker run fails with
  `Invalid published island route`.

Expected tracked changes under `Engine/Data/Islands`: all 72
`MeshProcessed.bin` (about 119 MB in total) and all 13 `BakedIsland.json`. The
republish also re-encodes all 288 BC textures, which should come out
byte-identical: an earlier full republish (`21e35c705`) changed only the one
`Color` file its code edit affected.

Risk tier: Tier 2. It changes the behavior of one tool subsystem, the island
export, and the asset bytes it produces, with no layout, simulation, CRC, wire,
save, threading or trust-boundary change. If the republish shows that
`Frame::kiVersion` must change, the change becomes Tier 3.

## Critical files

- `DataPacker/Source/ExportJobs/Island/SubdivideBeachBand.cpp`
- `DataPacker/Source/ExportJobs/Island/SubdivideBeachBand.h`
- `DataPacker/Source/ExportJobs/Island/ProcessBakedRegion.cpp`
- `DataPacker/Source/ExportJobs/Island/BakeRoute.cpp`
- `DataPacker/Source/ExportJobs/ExportIsland.h`
- `Engine/Data/Islands/*/*/*/MeshProcessed.bin`
- `Engine/Data/Islands/*/*/BakedIsland.json`

## In scope

- `BeachSubdivider::Run`, `SplitInBand` and `AbsorbMidpoints` in
  `SubdivideBeachBand.cpp`: what is needed to leave no T-junction, and the
  comments there and on `SubdivideBeachBand` in the header that become false.
- `CropAndRepackMesh` in `ProcessBakedRegion.cpp`: the test that discards a
  triangle, and its comment if it becomes false.
- The value of `kiSplitVersion` in `BakeRoute.cpp` and of `Version(...)` in the
  `ExportIsland` constructor.
- The re-split and republish of all 13 routes, and the resulting
  `MeshProcessed.bin` and `BakedIsland.json` files.
- `subdivide`, `crop` and the matching self-test expectations in this Plan's
  `MeasureIslandMeshes.js`.
- `DataPacker/Source/ExportJobs/Island/AGENTS.md`, only a sentence the change
  makes false.

## Out of scope

- The subdivision tuning: band heights, edge targets and depth caps, and what a
  depth-capped triangle does.
- Any raw Gaea bake, archetype, `Island.json` or `BeachColorTuning.json` change.
- The elevation edge taper, crop rectangle, leaf rejection, `BeachPass`, hull,
  and texture code.
- `Terrain.vert` and every other runtime file.
- Other findings of the same analysis, such as the duplicated midpoint lookups
  and the duplicated rejected-leaf cleanup.

## Acceptance criteria

1. DataPacker Release builds, and the BrokenEngineSandbox generation build
   publishes all 13 routes without launching Gaea, with no island subdivision
   depth-cap warning.
2. From the session worktree root,
   `node Documents/Plans/Engine/FixIslandMeshCracksAndCropCorners/MeasureIslandMeshes.js`
   reports, over 72 leaves: `port` 72 and `chunk` 72; `interiorT` 0 and
   `openEdges` 0 for both `stored` and `final`; `stored uncovered` 0.000 at most
   in any leaf; and `disjoint kept` 0.
3. Its `selftest` argument passes, with the two-triangle case at 0 interior
   T-junctions.
4. Under `Engine/Data/Islands`, only `MeshProcessed.bin` and `BakedIsland.json`
   files differ from the baseline, and the set of leaves is unchanged.
5. A later ordinary BrokenEngineSandbox build, without `-AllowGaeaExport`,
   accepts the published routes.

The criteria are structural, so no `/agent-harness` run or visual sign-off is
required. A user who wants to look can start with the leaf named under
`### Measured on all 72 delivered leaves`.

### Using the measurement after the fix

The script is read-only and takes about 10 seconds. Its first argument is the
repository root to measure, the current directory by default; its second is an
optional results file.

- Unaffected by the fix: the T-junction detector, the coverage and
  disjoint-triangle checks, and every `stored` figure. They read the delivered
  files only.
- Must follow the fix: `subdivide` and `crop`, ports of the current C++. The
  `final` figures and the `lost triangles` line come from them. Change both to
  mirror the new code, and change the corner-triangle self-test to expect that
  triangle to be kept. `port` 72 and `chunk` 72 then prove the ports match the
  real output; with a lower count the `final` figures prove nothing.
- With updated ports, `selftest` checks the new algorithm before the re-split.
  The full measurement still starts from the old delivered meshes then, so
  T-junctions remain in both meshes until the files are republished.

## Notes

- Origin: `/external-deep-analysis` of the island export; both defects were
  confirmed by a second reviewer and by the measurement. They are pre-existing.
- The re-split overwrites the split leaves in the per-user cache shared by all
  checkouts. A checkout whose published routes are valid does not read them.
