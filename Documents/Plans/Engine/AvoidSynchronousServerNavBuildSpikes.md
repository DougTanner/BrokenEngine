<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T14:29:23.146Z","dependsOn":[]} -->
# Avoid Synchronous Server Navigation Build Tick Spikes

## Context

On the server, `CellStaticData::BuildNavigationDataIfUnbuilt`
(`Engine/Source/Frame/CellStaticData.cpp:128-145`) synchronously calls
`BuildCellNavigationData(islands)` (`Engine/Source/Frame/NavCellData.cpp:281`)
and `gpIslandTerrain->BuildElevationGrid` the first time a cell enters
simulation (`Engine/Source/Frame/FrameBase.cpp:263` inside `RunFrameTick`,
`Engine/Source/Network/Server/ServerSessionRuntime.cpp:128` inside
`PreparePausedSubscriptions`, and server-side fleet/client-manager entry
points).

In `BrokenEngineSandbox` `Profile` `kChina` multi-cell stress testing (Run 2:
3-4 active cells, up to 77 omnis, 25 fighters, and 87 blasters), activating a
new cell at Tick 9618 built 3 navigation graphs synchronously for 16.2 ms
total, driving server `Frame update` to a 39,238 us spike (`PostRender` max
34,350 us) — exceeding the entire 31,250 us budget of a 32 Hz server tick and
stalling broadcast delivery to all connected clients.

## Design

Move navigation and elevation construction for newly subscribing server cells
off the synchronous simulation tick onto a background worker, mirroring the
client's asynchronous live terrain preparation model
(`Engine/Source/Network/Client/AGENTS.md` `## Live Terrain Preparation`):

1. **Main-thread island generation and background job submission:**
   Add a server-side background cell-preparation queue owned by
   `ServerSessionRuntime`. When `ServerSessionRuntime::ComputeActiveSet()` /
   `SyncActiveCells()` encounters a newly subscribed coordinate not yet in
   `game::gpGame->mCells`, generate its `CellStaticData::islands` on the main
   thread (preserving `GenerateIslandChain`'s main-thread-only invariant) and
   dispatch a background worker job that computes
   `BuildCellNavigationData(islands)` and, when `!islands.empty()`,
   `gpIslandTerrain->BuildElevationGrid(islands, elevationGrid)`. Both read
   only immutable `gpIslandTerrain->mIslands` templates and the job's own
   `islands` copy.
2. **Hold unbuilt subscribed cells out of `mActiveCoordinates` until ready:**
   While background preparation is in flight, keep the coordinate out of
   `mActiveCoordinates` and `mCells`. Its `PendingNewSubscription` remains
   queued in `mpServer->mPendingNewSubscriptions`, where
   `ServerSessionRuntime::SendNewSubscriptionFullStates()`
   (`Engine/Source/Network/Server/ServerSessionRuntime.cpp:229-234`) already
   waits until the coordinate exists in `mCells` with
   `CellStaticDataFlags::kNavigationDataBuilt` set before sending static data
   and full state.
3. **Main-thread completion drain and synchronous fallbacks:**
   At the start of each server update before `ComputeActiveSet()`, drain
   completed preparation jobs on the main thread, installing the built
   `navigationData` and `elevationGrid` into the cell's `CellStaticData`,
   setting `CellStaticDataFlags::kNavigationDataBuilt`, and admitting the cell
   to `mCells` / `mActiveCoordinates`. Cancel or discard stale in-flight jobs
   for coordinates that are no longer subscribed or on server load/reset
   (`ResetTransportForLoad`) and join pending jobs cleanly on
   `ServerSessionRuntime` teardown. Retain
   `CellStaticData::BuildNavigationDataIfUnbuilt()` only for immediate
   synchronous paths (origin cell startup, save/replay load,
   `PreparePausedSubscriptions`, `ServerClientManager.cpp:178`, and
   `FleetNavigationController.cpp:24`).

Rationale: Running `BuildCellNavigationData` and `BuildElevationGrid` on a
background worker before admitting newly subscribed cells to `mActiveCoordinates`
completely removes multi-millisecond nav-build spikes from `RunFrameTick` while
preserving bit-identical `NavData` output and existing subscription-readiness
invariants.

## Critical files

- `Engine/Source/Frame/CellStaticData.cpp` (`BuildNavigationDataIfUnbuilt`)
- `Engine/Source/Frame/CellStaticData.h` (`CellStaticDataFlags`,
  `BuildNavigationDataIfUnbuilt`)
- `Engine/Source/Frame/NavCellData.cpp` (`BuildCellNavigationData`)
- `Engine/Source/Frame/FrameBase.cpp` (`RunFrameTick` call site at line 263)
- `Engine/Source/Network/Server/ServerSessionRuntime.h` and
  `ServerSessionRuntime.cpp` (`ComputeActiveSet`, `SyncActiveCells`,
  `PreparePausedSubscriptions`, `SendNewSubscriptionFullStates`,
  `ResetTransportForLoad`, teardown)
- `Projects/BrokenEngineSandbox/Source/Network/Server/FleetNavigationController.cpp`
  and `ServerClientManager.cpp` (verify synchronous fallback callers of
  `BuildNavigationDataIfUnbuilt`)

## In scope

- Adding asynchronous server cell navigation and elevation preparation in
  `Engine/Source/Network/Server/ServerSessionRuntime.h` and
  `ServerSessionRuntime.cpp` so newly subscribed cells build
  `BuildCellNavigationData` and `BuildElevationGrid` on a background worker
  before admission into `mActiveCoordinates` / `mCells`, with main-thread
  completion drain, stale-job discard on unsubscribe/load, and clean teardown.
- Updating `CellStaticData` installation helpers in
  `Engine/Source/Frame/CellStaticData.h` / `CellStaticData.cpp` and verifying
  existing `BuildNavigationDataIfUnbuilt` callers in
  `Engine/Source/Frame/FrameBase.cpp`,
  `Projects/BrokenEngineSandbox/Source/Network/Server/FleetNavigationController.cpp`,
  and `ServerClientManager.cpp` preserve the readiness contract.

## Out of scope

- Changing `NavData` wire encoding (`WriteNavigationData`/`ReadNavigationData`)
  or client navigation acceleration rebuilds.
- Changing island template contour baking (`GenerateIslandChain` or
  `IslandTerrain` template contours) or `Frame::kiVersion`.
- Changing gameplay pathfinding behavior or A* query semantics.

## Acceptance criteria

- `BrokenEngineSandbox` client and server build cleanly in `Debug|x64` and
  `Release|x64`.
- `BuildCellNavigationData` produces bit-identical `NavData` (vertices,
  polygon offsets, and visibility edges) before and after the change.
- Under a live `/agent-harness` multi-cell `Profile` run (launch server and
  client, zoom out and pan/move across cell boundaries with `set_client_grid_coord`
  to activate new island-bearing cells while simulating 3-4 active cells):
  - Cell activation does not cause server `Frame update` to exceed a 31.25 ms
    tick budget due to `BuildCellNavigationData`.
  - New subscriptions still receive valid static data with built navigation
    data and zero `CONFIRMED DESYNC`, CRC mismatch, or `DEBUG_BREAK` hits.

## Notes

- Risk tier: **Tier 3** — touches threading/cell-readiness invariants and spans
  `Engine/Source/Frame/` and `Engine/Source/Network/Server/` (and server
  callers in `BrokenEngineSandbox`).
- Preserve `Engine/Source/Frame/AGENTS.md` `## Terrain and Navigation`
  invariants: `GenerateIslandChain` stays main-thread-only, and
  `NavBuildInternal.h` keeps one shared segment-blocked and point-in-polygon
  predicate between build and runtime query.
- Preserve `Engine/Source/Network/Server/AGENTS.md` `## Buffered State`:
  cached static network bodies are prepared on the main thread after navigation
  is built.
