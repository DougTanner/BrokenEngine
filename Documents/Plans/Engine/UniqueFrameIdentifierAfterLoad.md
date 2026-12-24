<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T01:07:05.610Z","dependsOn":[],"tier":2} -->
# Give each new server cell a frame identifier no live cell holds

## Context

After a server restarts from an autosave, a newly created cell can get the same
frame identifier as a cell that was loaded. Two cells then give their visual
effects and sounds the same ids, and the client mixes them up.

Root cause, confirmed from source at `2070584bb`:

- `GameBase::muiNextFrameId` (`Engine/Source/GameBase.h:318`) starts at 0 and is
  used only in `GameBase::CreateCellFrame`
  (`Engine/Source/GameBase.cpp:908`), which stores it in
  `postRender.uiFrameIdentifier` and increments it.
- No load path moves it forward. `AdoptGridSave`
  (`Engine/Source/File/GridSave.cpp:143-151`) replaces `mCells`,
  `miNextGlobalId` and `miTickCounter`, but not this counter.
- `Game::Game` (`Projects/BrokenEngineSandbox/Source/Game.cpp:31-34`) creates no
  frame when `Autoload` succeeds, so the counter is still 0 while the loaded
  cells hold saved identifiers. The next new cell takes 0, which the origin cell
  of a fresh game also took. The origin is always active
  (`ServerSessionRuntime.cpp:422-425` under `Engine/Source/Network/Server/`).

A load into a running server can collide the same way when the save holds
identifiers the counter has not reached. So can a replay abort, which keeps the
replayed frames (`Replay::ClearReplayAbortState`,
`Engine/Source/File/Replay.cpp:280`). A server reset cannot, because
`CreateNewFrame` clears `mCells` first.

The identifier is the only per-cell part of an id from
`FramePostRenderBase::MakeUuid` (`Engine/Source/Frame/FrameBase.h:212-216`). The
client's visual and sound counters are not sent
(`FrameBase.h:287-291`), so they start again at 1 in each received cell. Two
cells with one identifier therefore produce overlapping ids. Effects on the
client:

- False wind streaks on every unpaused frame while both cells hold wind trails.
  `WindTrailsInterpolate::sPreviousPositions` is shared by all cells and keyed
  by id alone, so one cell's trail reads the other's last position
  (`Engine/Source/Frame/Collections/WindTrails/WindTrailsRender.cpp:96`).
- When the camera changes cell, a looping sound can continue on the wrong
  emitter, because `StaticVoices` matches voices by id alone
  (`Engine/Source/Audio/StaticVoices.cpp:236`, `:356`).

Both sides hold the same identifier, so there is no CRC mismatch.

The unmet condition: a newly created server cell never shares a
`uiFrameIdentifier` with another cell in `mCells`, including after a load into a
fresh process. The defect was found by reading the code; the evidence records
no reproducing run.

## Design

Recommended: in the server branch of `GameBase::CreateCellFrame`, before
`GameBase.cpp:905` creates the frame, increment `muiNextFrameId` while any
`mCells` entry with a non-null `pCurrent` holds that value in
`postRender.uiFrameIdentifier`. The existing line 908 then uses the result.

- The new cell is already in `mCells` at that point, with a null `pCurrent`, so
  the null check is required.
- The search ends: there are far fewer live cells than 16-bit values.
- It runs only when a cell is created and allocates nothing.
- The result does not depend on the iteration order of `mCells`.

The alternative, raising the counter past the highest loaded identifier in
`AdoptGridSave`, was not chosen. It misses replay cells that become active after
the load (`Replay::ActivateReplayReader`, `Replay.cpp:372-384`) and does not
cover the counter wrapping at 16 bits.

Add a short comment giving the reason: loaded and replayed cells bring
identifiers this counter never issued. Correct the comment on `Cell::pCurrent`
(`GameBase.h:79`) only if the new null check makes it misleading.

## Critical files

- `Engine/Source/GameBase.cpp`

## In scope

- The `#else` (server) branch of `GameBase::CreateCellFrame`
  (`GameBase.cpp:904-907`) and one comment there.
- The comment at `GameBase.h:79`, on the condition above.

## Out of scope

- Rewriting identifiers in loaded cells. Duplicates already in a save remain
  until one of the two cells retires.
- The client branch of `CreateCellFrame`.
- The grid save, replay and network formats, and their versions.
- The keys of `sPreviousPositions` and the `StaticVoices` matching.

## Acceptance criteria

- By reading the change: every server path that creates a cell reaches the
  search before the identifier is stored, and the stored value differs from
  that of every other `mCells` entry with a non-null `pCurrent`.
- When no live cell holds the counter's value, the identifier issued is the same
  as before.
- BrokenEngineSandbox client and server build.
- Live check through `/agent-harness`, server only, on a BrokenEngineSandbox
  build with `kbDebugInput`. The supplied evidence records no run of this; the
  steps come from the command documentation:
  1. Start a server with no autosave. Use `create_cell` to add one pinned cell.
  2. Stop the server normally so that it autosaves, then start it again so that
     it loads that autosave.
  3. Use `create_cell` at a new coordinate. Read `uiFrameIdentifier` of all
     three cells with `read_frame`.

  The three values differ. Without the change, the new cell is expected to have
  the origin's value.
- A replay recorded and played back in the same build reports no mismatch.

## Notes

- Risk tier: 2, scoped behavior in one subsystem. No CRC formula, data layout,
  wire, save or replay format changes. The issued value is itself CRC-checked
  and saved, but the server issues it once and clients, saves and replays carry
  it as data; none of them computes it again.
- Playback uses the identifiers in each recorded start frame, so existing
  replays are unaffected.
- Cells are created on the main thread, outside the per-cell dispatch.
