<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T01:15:12.825Z","dependsOn":[],"tier":3} -->
# Stop the server saving the client's viewed cell

## Context

`GameBase::mClientGridCoordinate` (`Engine/Source/GameBase.h:261`) is the cell
the client is viewing. The server has no viewed cell, yet it writes this member
into every grid save and replay metadata file and restores it on load. On the
server the value is always the origin, and nothing acts on it. This is needless
state in two saved formats, against the root `AGENTS.md` `## Directives` rule on
minimum sufficient change. There is no runtime defect, and the value of the
cleanup is low.

**The server value is always the origin.** Four places write it on the server:
the member initializer (`GameBase.h:261`) and `GameBase::ResetSession`
(`Engine/Source/GameBase.cpp:1123`) write the origin, while
`ServerSaveLoad::ServerLoad` (`Engine/Source/File/ServerSaveLoad.cpp:41`) and
`Game::RestoreReplayMetadata` (`Projects/BrokenEngineSandbox/Source/Game.cpp:333`)
write back a saved value. Every other caller of `SetClientGridCoordinate` is
client code.

**Nothing uses it.** The server reads it only to save it
(`ServerSaveLoad.cpp:23`, `:68`, `Engine/Source/File/Replay.cpp:725`,
`Projects/BrokenEngineSandbox/Source/Save/GameSaveLoad.cpp:23`) and at
`GameBase.cpp:1131`, right after `ResetSession` sets it to the origin.

**One check depends on it.** `ReadGridSave` rejects a save that does not contain
the saved viewed cell (`Engine/Source/File/GridSave.cpp:118-123`). Since that
cell is the origin, the check is what rejects a save with no origin cell, and
that protection must stay:

- A save load without it would silently get a fresh origin cell from
  `ServerSessionRuntime::ComputeActiveSet`
  (`Engine/Source/Network/Server/ServerSessionRuntime.cpp:422-425`, `:366-370`).
- Replay playback creates only the cells its manifest lists, and the manifest's
  initial cells must match the grid (`Replay.cpp:547-550`). Code that then calls
  `mCells.at(kOriginCoordinate)`, such as
  `Engine/Source/Server/ServerMonitorHost.cpp:107` and
  `ServerFleetManager::SpawnFleetMember`
  (`Projects/BrokenEngineSandbox/Source/Network/Server/ServerFleetManager.cpp:444`),
  would throw.

## Design

Recommended: remove the value from both formats in one change, and make the
member client-only so server code cannot use it again. Removing only the replay
half was rejected, because the grid save would keep the same useless state and
the member could not become client-only.

**Grid save (engine).**

- Remove `StagedGridSave::clientGridCoordinate`, the `WriteGridSave` parameter,
  and the write and read of the value. Update the three `WriteGridSave` calls.
- Make the check in `ReadGridSave` require `kOriginCoordinate`, and reword its
  comment and exception text: the origin cell is always active, so a save
  without it is damaged.
- In `ServerLoad`, remove the local copy and the `SetClientGridCoordinate` call.
- Bump the base number in `game::Frame::kiVersion`
  (`Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp:238`), the version in
  the grid save header.

**Replay metadata (game).**

- Remove `ReplayMeta::clientGridCoordinate`, `ReplayStagedMeta::metadata`,
  `Game::RestoreReplayMetadata`, and the build, write, read and restore of the
  value in `GameSaveLoad.cpp`. Correct the layout comment there, which says a
  value follows the version header.
- Keep `ReplayMeta` as the owner of the file's `kiVersion`, and bump it.

**Client-only member (engine).**

- Put `mClientGridCoordinate` with its comment, and `SetClientGridCoordinate`,
  under `BT_CLIENT` in `GameBase.h` and `GameBase.cpp`. The guards inside the
  function then go.
- In `ResetSession`, move the `SetClientGridCoordinate(kOriginCoordinate)` call
  into the `BT_CLIENT` block above it (`:1120-1122`), after the line that clears
  the viewer pin. At `:1131`, push `kOriginCoordinate`. It equals the member on
  the client too, because the cleared pin lets the write through.
- In `Engine/Source/Network/Client/AGENTS.md`, drop the words "on the client"
  from the `SetClientGridCoordinate` bullet, since the function exists nowhere
  else.

## Critical files

- `Engine/Source/File/GridSave.h`
- `Engine/Source/File/GridSave.cpp`
- `Engine/Source/File/ServerSaveLoad.cpp`
- `Engine/Source/File/Replay.cpp`
- `Engine/Source/GameBase.h`
- `Engine/Source/GameBase.cpp`
- `Engine/Source/Network/Client/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Game.h`
- `Projects/BrokenEngineSandbox/Source/Game.cpp`
- `Projects/BrokenEngineSandbox/Source/Save/GameSaveLoad.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`

## In scope

- `GridSave.h:13`, `:20`; `GridSave.cpp:14`, `:24`, `:72`, `:118-123`.
- `ServerSaveLoad.cpp:23`, `:38`, `:41`, `:68`; the `WriteGridSave` call at
  `Replay.cpp:725`.
- `GameBase.h:259-262`; `GameBase::SetClientGridCoordinate`
  (`GameBase.cpp:1083-1095`); `GameBase::ResetSession` (`:1120-1123`, `:1131`).
- `Game.h:33-34`, `:41`, `:81`; `Game::RestoreReplayMetadata`
  (`Game.cpp:331-334`).
- `GameSaveLoad.cpp:16-18`, `:21-24`, `:29`, `:56`, `:77`.
- The base number at `Frame.cpp:238`.
- The `SetClientGridCoordinate` bullet in
  `Engine/Source/Network/Client/AGENTS.md:175-177`.

## Out of scope

- Reading saves or replays from before the change. The version bumps reject
  them.
- Any other field of the grid save, replay metadata or replay manifest.
- How the client chooses or uses its viewed cell, and the viewer pin.
- The rule that keeps the origin cell active, and the code that reads that cell.
- Merging `ReplayMeta` into another type.

## Risk and invariants

Tier 3. The trigger is serialization: two saved formats change layout, so saves
and replays from older builds stop loading. A server whose autosave is rejected
starts a fresh game.

- Bump both versions in the same change as the layouts.
- A save without the origin cell must still be rejected before anything in the
  running game changes.
- The simulation, frame CRCs, wire format and threading do not change.

## Acceptance criteria

- No server-built code stores, saves or restores a client cell: the server
  builds with `mClientGridCoordinate` and `SetClientGridCoordinate` declared
  only for `BT_CLIENT`.
- By reading the change, `ReadGridSave` returns false for a grid with no origin
  cell, before adoption.
- Client behavior is unchanged: by reading the change, `ResetSession` still sets
  the client's cell to the origin with the pin cleared, and leaves the same
  active cells.
- BrokenEngineSandbox client and server build.
- Live checks through `/agent-harness`. The evidence for this Plan records no
  earlier run, so take the commands from that skill:
  - `save`, let the game advance, then `load` the same file: it succeeds, and a
    connected client keeps playing.
  - Record a replay and play it through one full loop, following
    `.agents/skills/agent-harness/references/replay.md`
    `### Replay determinism acceptance`, with no read failure or CRC mismatch.
  - A save written by a build from before the change fails to load and leaves
    the running game as it was.

## Notes

- The finding came from reading the code. Nothing was built or run.
- `Documents/Plans/Game/CancelHoldPickWhenMapCloses.md` also edits `Game.cpp`, in
  a different function. Neither Plan needs the other first.
- Line numbers are from commit 1057c998d.
