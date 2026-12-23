<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T18:44:25.074Z","dependsOn":[],"tier":2} -->
# Cancel Playback When the Request Arrives as It Loops

## Context

On the server, a request to stop replay playback (F8) can be lost: playback
loops and keeps running, and the user has to press F8 again. This was found by
reading the source at commit `e794f69af`; it has not been reproduced at runtime.

F8 sets `GameFlags::kLoadReplay`
(`Engine/Source/Network/Server/ServerSessionBase.cpp:151-161`).
`Replay::SaveLoadReplay` consumes the flag: with replay readers present it stops
playback, and with none it starts playback
(`Engine/Source/File/Replay.cpp:418-434`).

The request is lost in this order, all inside one `GameBase::ServerUpdate`
(`Engine/Source/GameBase.cpp`):

1. `SaveLoadReplay` runs with no request waiting (line 435).
2. The second network poll, `PollTickBoundary`, handles the F8 packet and sets
   `kLoadReplay` (line 445). Playback is running, so this means stop.
3. The tick loop calls `Replay::SyncReplayTick` (line 502). The last reader
   retires on this tick, its cell is erased, and playback sets the same flag to
   ask for the loop reload (`Replay.cpp:895-900`).
4. `SaveLoadReplay` runs again (line 511), finds the flag set and no readers,
   and starts the recording over. The stop request has merged with the loop
   request.

The same order with a replay error in step 3 also goes wrong: the abort clears
the readers but not the waiting flag, so line 511 starts playback again. The
comment at lines 509-510 says an abort leaves no load request.

An F8 that arrives in the second poll of any other playback update works: the
next update's `SaveLoadReplay` stops playback.

The window is one update per playback loop, only in builds where `kbDebugInput`
is true (Debug and Profile). The connected client is an existing actor that can
send F8 at that time, so `.agents/references/change-workflow.md`
`### Resolving Ambiguity` treats the ordering as reachable despite its rarity.

Unmet criterion: F8 during playback stops it, as
`Engine/Source/Agent/AgentCommandsServerGeneric.cpp` `CommandReplayPlay` states
for F8 and its own request ("starts playback, or cancels if already replaying").

## Design

The author recommends consuming a waiting stop request in
`Replay::SyncReplayTick`, before the tick retires any reader. Right after the
`AbortReplay` lambda is defined, when `mbReplaying` and `kLoadReplay` are both
set, clear `kLoadReplay` and return `AbortReplay()`.

- At that point the flag can only mean stop. The loop request is set later in
  the same function and is consumed by the `SaveLoadReplay` call that follows
  it, before any other tick runs.
- `AbortReplay` does the same cleanup as the stop branch of `SaveLoadReplay`
  (`ClearReplayAbortState` and `ReplayHarnessRigs::Reset`).
- The check must come before the reader-retirement loop. After it, the finished
  cells are already erased, so stopping there would leave an empty grid.
- `ServerUpdate` already handles the returned `kStopBeforeDispatch`: the second
  `SaveLoadReplay` finds no request, the pre-tick clock is restored, and live
  simulation resumes from the frames that were on screen.
- A stop request from the second poll now takes effect in the same update when a
  tick runs. Correct the comment at `GameBase.cpp:440-444`, which says every
  load-replay request arriving there waits for the next update; a start request
  still does.

Rejected: calling `SaveLoadReplay` again after `PollTickBoundary`. It would also
move recording stops and playback starts, with their file reads and writes, to
after the tick wait.

## Critical files

- `Engine/Source/File/Replay.cpp`
- `Engine/Source/GameBase.cpp`

## In scope

- `Replay::SyncReplayTick`: the stop check described above.
- `GameBase::ServerUpdate`: the comment above the `PollTickBoundary` call.

## Out of scope

- `Replay::SaveLoadReplay`, the loop reload request, and the reader-retirement
  and activation code.
- Recording start and stop, `GameBase::ResetSession`, the packet handlers, the
  poll order, and the agent commands.
- A second flag or a new request type, any new harness command, and unit tests.

## Acceptance criteria

- **Stop at loop end:** an F8 handled by the second poll of the update in which
  playback would loop stops playback, keeps the frames from before that tick,
  and leaves no request waiting. Settled by code reading.
- **Stop with a replay error:** an F8 handled in the second poll of an update
  whose tick would abort playback does not start playback again. Settled by code
  reading.
- **Unchanged behavior:** without a waiting request, playback still loops; F8
  while nothing plays still starts playback on the next update. Settled by code
  reading.
- The BrokenEngineSandbox server compiles in Debug and Release.

## Notes

- Tier 2: the change affects the runtime behavior of one subsystem. It changes
  no replay or save format, wire data, CRC input, threading, or trust boundary.
- The supplied evidence records no reproducing run. The agent command
  `replay_play` cannot produce one: agent commands are handled before the first
  `SaveLoadReplay` of the update (`GameBase.cpp:428-435`), never in the second
  poll.
