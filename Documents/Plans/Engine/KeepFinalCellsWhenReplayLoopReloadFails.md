<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T03:14:39.337Z","dependsOn":[],"tier":2} -->
# Keep the final cells when a replay loop fails to reload

## Context

When replay playback reaches its end, it reloads the recording to loop. If that
reload fails, the server is left with an empty world instead of the last frames
it was showing. Found while completing a private project change.

The cause, read from the code:

- `Replay::SyncReplayTick` (`Engine/Source/File/Replay.cpp`) retires each reader
  at its terminal tick and erases its cell, frame input and active coordinate
  (lines 828-830).
- When no reader is left, it sets `kLoadReplay` and stops the tick (lines
  894-899). By then every cell is gone.
- `GameBase::ServerUpdate` (`Engine/Source/GameBase.cpp:514-528`) then calls
  `Replay::SaveLoadReplay`. Several failures return before that function calls
  `GameBase::ResetSession`: an unreadable manifest, metadata or grid, a version
  mismatch, or corrupt stream data. The code expects this route only to follow
  success or an abort.
- `mbReplaying` is now false, so `ServerUpdate` calls
  `ServerSessionRuntime::ComputeActiveSet`, which creates a new empty origin
  cell, and an empty cell for each coordinate a client is still
  subscribed to.

An abort behaves differently: it keeps the current frames and calls
`Replay::ClearReplayAbortState`, which relinks clients to them
(`Engine/Source/File/AGENTS.md` `## Replay Streams`). That also frees every
subscription, so the `ComputeActiveSet` call that follows retires each cell that
is not the origin, holds no owned entity and is not pinned. This is normal cell
retirement.

The recording loaded successfully once before the loop, so the failure needs the
replay files to change, disappear or become unreadable during playback. No live
run of the failure has been recorded.

## Design

Recommended: make a failed loop reload end the way an abort does, because that
path already leaves a valid world.

- In `Replay::SyncReplayTick`, do not erase the cells that retire on the tick
  that ends the whole recording, when no live or pending reader remains. A
  successful reload replaces all of `mCells` in `engine::AdoptGridSave`, so the
  kept cells do not survive it. Cells that retire while other readers remain are
  still erased, as today.
- Keep erasing the frame inputs of every retiring coordinate. A successful
  reload does not clear `mFrameInputs`, so a kept input would outlive its cell.
- When the loop reload returns without playback running, run
  `Replay::ClearReplayAbortState`, so clients relink to the kept frames. Normal
  cell retirement then applies to the kept cells, as after an abort. Do this only
  for the loop reload: a load request that fails during normal play must keep
  leaving the live session untouched.

`ServerUpdate` already restores the tick counter after a stopped playback, and
the kept frames are from that tick, as on the abort path.

## Critical files

- `Engine/Source/File/Replay.cpp`
- `Engine/Source/GameBase.cpp`
- `Engine/Source/File/AGENTS.md`

## In scope

- The terminal-reader retirement and end-of-replay parts of
  `Replay::SyncReplayTick`.
- The failure result of the loop reload, in `Replay::SaveLoadReplay` or at its
  call after `kStopBeforeDispatch` in `GameBase::ServerUpdate`.
- The loop and abort bullet of `Engine/Source/File/AGENTS.md`
  `## Replay Streams`, and the comment at that `ServerUpdate` call.

## Out of scope

- Replay file formats, versions and validation.
- Retrying a failed reload, or keeping the recording in memory.
- Cells that retired earlier in the recording.
- A failed load requested outside playback.

## Acceptance criteria

1. When the loop reload fails, the server keeps the recording's last frame,
   entities included, for the origin cell and for each final cell that holds an
   owned entity or is pinned. The other final cells may retire normally, as after
   an abort. Playback is off, and live simulation continues from the kept frames
   with connected clients relinked.
2. When the reload succeeds, playback loops as before, with no checksum mismatch
   and no cell left over from the previous pass.
3. A failed load requested during normal play still changes nothing.

Harness setup for criterion 1, proposed because no run has been recorded: record
a short replay with an owned entity in the world, start playback, move
`F7.replay.manifest` out of the server's app-data directory before the recording
ends, wait for the end, then query the cells and entities.

## Notes

- Future Change Workflow tier: Tier 2, scoped behavior of one subsystem's
  runtime. The change does not alter the replay format or what a recording
  computes.
- The code is server-only and exists only when `kbDebugInput` is on.
