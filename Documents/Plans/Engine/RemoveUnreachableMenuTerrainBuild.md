<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T00:58:20.660Z","dependsOn":[],"tier":2} -->
# Remove the terrain build for main-menu ticks that never run

## Context

On the client, `RunFrameTick` (`Engine/Source/Frame/FrameBase.cpp:267-291`)
builds a cell's elevation grid and render queries on the spot when
`GameFlags::kMainMenu` is set. That branch cannot run, because the client never
ticks a frame while on the main menu. Two profiling phases exist only to time
it, a debug key clears caches so that it can refill them, and several comments
and two `AGENTS.md` files describe it as working behavior.

**Root cause.** Client ticks come only from reconciliation, which requires an
accepted connection, and accepting a connection leaves the menu first:

- The only client calls to `RunFrameTick` are in
  `Engine/Source/Network/Client/ReconcileReplayTick.cpp:117` and `:127`. The
  call at `Engine/Source/GameBase.cpp:611` is server code.
- `ClientSessionBase::Reconcile`
  (`Engine/Source/Network/Client/ClientSessionBase.cpp:31`) runs the reconciler
  only when `Client::ClientStateFlags::kConnectionAccepted` is set. Only
  `Client.cpp:682` sets it, inside the `mpClient->Poll` call in
  `ClientSessionRuntime::PollAndDrain` (`ClientSessionRuntime.cpp:421`). That
  same function then calls `GameBase::ChangeFrameToGame` (`:446`), which clears
  `kMainMenu` (`GameBase.cpp:1018`) before `Reconcile` runs.
- `GameBase::ChangeFrameToMainMenu` disconnects before it sets the flag
  (`GameBase.cpp:993`, `:1000`).
- Separately, the reconciler skips any cell whose `iConfirmedTick` is negative
  (`ReconcileReplay.cpp:267`), and a menu cell keeps the default of -1
  (`GameBase.h:90`).

**What the menu does today.** `GameBase::CreateNewFrame` fills only the menu
cell's `islands`. Background preparation works on `mPendingCells`, which the
menu cell never enters. So the menu cell's `elevationGrid` and
`islandRenderQueries` are always empty, and clearing them in
`Projects/BrokenEngineSandbox/Source/Game.cpp:270-274` does nothing. Nothing on
the menu needs them: the only callers of `ProjectToBaseHeight` are per-entity
loops, and the menu frame has no entities.

The cost is maintenance only. Players see no effect. This was established by
reading the code; nothing was built or run.

## Design

Recommended: delete the branch and what exists only for it, and correct the text
that says it runs. Making menu terrain preparation work instead was considered
and rejected, because nothing on the menu uses the result.

1. In `RunFrameTick`, replace the client block with an unconditional assertion
   that `CellStaticDataFlags::kTerrainPrepared` is set, followed by the existing
   `RecordPhase(Phase::kCellSetup, phaseStartTime)`. Replace the comment above
   it with one that says client cells arrive prepared. Remove the `Game.h` and
   `Frame/IslandTerrain.h` includes, whose only uses in this file are in the
   deleted code; keep either one if a build shows it is still needed.
2. In `FrameTickPhaseTimings::Phase`, remove `kElevationGridBuild` and
   `kRenderPlacementCacheBuild`. In the reconciliation warning in
   `ProfileManager.cpp`, remove the `if (rPhase.ePhase == Phase::kCellSetup)`
   block that reports them, then the local `PhaseTiming::ePhase` member and its
   initializers, which only that block reads.
3. In `Game.cpp`, remove the two cache clears and the comment above them from
   the menu island cycling key. Keep the `AcquireTextureSlot` loop and its
   comment.
4. Correct the text listed in `## In scope` to match: clients prepare terrain
   before publishing a cell, the server builds it on the tick or during
   subscription preparation, and a menu cell never has either cache.

## Critical files

- `Engine/Source/Frame/FrameBase.cpp`
- `Engine/Source/Frame/CellStaticData.h`
- `Engine/Source/Frame/IslandTerrain.h`
- `Engine/Source/Frame/IslandTerrain.cpp`
- `Engine/Source/Frame/AGENTS.md`
- `Engine/Source/Profile/ProfileManager.h`
- `Engine/Source/Profile/ProfileManager.cpp`
- `Engine/Source/Profile/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Game.cpp`

## In scope

Code:

- `FrameBase.cpp`: the client terrain block in `RunFrameTick` (`:267-291`) and
  the two includes named in `## Design`.
- `ProfileManager.h`: the two enumerators at `:166-167`.
- `ProfileManager.cpp`: the cell-setup sub-report (`:986-998`) and
  `PhaseTiming::ePhase` with its initializers (`:961-972`).
- `Game.cpp`: the cache clears and their comment (`:270-274`).

Comments and documents:

- `CellStaticData.h`: the menu clauses in the `elevationGrid` comment
  (`:51-53`) and the `islandRenderQueries` comment (`:57-59`).
- `IslandTerrain.h`: the sentence in the `CellNormal` comment (`:153-154`) that
  says builds happen at the top of `RunFrameTick`, which is true only of the
  server's fallback.
- `IslandTerrain.cpp`: the `CellElevation` comment (`:292-297`), where it says
  placement edits clear the cache and `RunFrameTick` rebuilds it.
- `Engine/Source/Frame/AGENTS.md` `## Terrain and Navigation`: the clause "while
  menu ticks retain synchronous lazy terrain construction".
- `Engine/Source/Profile/AGENTS.md`: the sentence "Lazy build timings are
  included in cell setup."

## Out of scope

- Preparing terrain for the menu cell in any form.
- The uncached fallback inside `IslandTerrain::CellElevation`. It gives a menu
  cell correct heights if a menu entity is ever added.
- `mutable` and `const` on the `CellStaticData` caches and their build
  functions. The server's const build needs `elevationGrid` to be mutable.
- The `GameBase.cpp:933` and `:970` comments, which are true for the server.
- `CellStaticDataPreparer`, `BuildNavigationDataIfUnbuilt`, and menu island
  cycling itself.

## Risk and invariants

Tier 2. The trigger is a corrected subsystem contract: the documented rule for
when client terrain is built, with its assertion and its profiling report. No
Tier 3 surface changes. The deleted code never ran, so simulation results, CRCs,
wire data, saves, replays and threading stay as they are. The phase timings are
in-memory diagnostics and are not serialized.

Every client tick must still assert that terrain is prepared, and the server's
tick fallback must stay unchanged.

## Acceptance criteria

- `RunFrameTick` asserts `kTerrainPrepared` on every client tick, and neither
  reads `kMainMenu` nor builds terrain on the client.
- A search of tracked source finds no `kElevationGridBuild` or
  `kRenderPlacementCacheBuild`, and no comment or `AGENTS.md` says a menu tick
  builds terrain.
- The BrokenEngineSandbox client and server and ModelViewer build.
  `ProfileManager.cpp` and `IslandTerrain.cpp` are compiled into all three.
- In a client and server run through `/agent-harness`, the client starts on the
  main menu, connects, plays, returns to the menu and connects again with no
  assertion. No earlier run of this sequence is recorded, so take the commands
  from that skill.

## Notes

- Originating gap: the client terrain contract in
  `Engine/Source/Frame/AGENTS.md` `## Terrain and Navigation` makes an exception
  for menu ticks, which do not exist.
- Line numbers are from commit 19d1fcdb7.
