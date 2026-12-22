<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T16:38:20.746Z","dependsOn":[],"tier":2} -->
# Clear the Pending Playback Request on Load and Reset

## Context

A quickload or a reset on the server can be undone at once by a replay playback
request that was still waiting. This was found by reading the source at commit
`c84c48473`; it has not been reproduced at runtime.

A client's playback request (F8) only sets `GameFlags::kLoadReplay`
(`Engine/Source/Network/Server/ServerSessionBase.cpp:151-161`). The server acts
on it later, in `Replay::SaveLoadReplay`, the only place that clears it
(`Engine/Source/File/Replay.cpp:426`). Load and reset requests run immediately,
in the same packet loop (lines 125-139). Both `ServerSaveLoad::ServerLoad` and
`ServerSaveLoad::ServerReset` call `GameBase::ResetSession`
(`Engine/Source/File/ServerSaveLoad.cpp:39` and `:56`).

`ResetSession` removes the replay readers and writers and clears the pending
record request, `kSaveReplay`, but leaves `kLoadReplay` set
(`Engine/Source/GameBase.cpp:1105-1108`). The next `SaveLoadReplay` finds the
request and no readers, so it treats it as a request to start playback. If a
valid recording exists, it replaces the world that was just loaded or reset.

Two ways to reach it, both in a `kbDebugInput` build:

- F8 and Backspace pressed in one client input poll: the client sends playback,
  then reset (`GameBase.cpp:202-209`). This happens whether or not playback was
  running; if it was, the F8 meant to stop it starts it again.
- F8, then quickload or Backspace, with both packets handled before the next
  `SaveLoadReplay`. An F8 that arrives in the second network poll of an update
  waits until the next update (`GameBase.cpp:440-445`), and that update handles
  new packets before it runs `SaveLoadReplay` (lines 426-435).

Unmet criterion: `Engine/Source/File/AGENTS.md` `## Grid Saves` says a
successful load keeps the saved simulation clock and resynchronizes clients to
that state, and a reset gives a fresh game.

The request that `Replay::SyncReplayTick` sets when a playback loop finishes
(`Replay.cpp:898`) does not cause this. `ServerUpdate` calls `SaveLoadReplay`
right after it (`GameBase.cpp:502-512`), with no network poll or agent command
in between.

## Design

The author recommends clearing `GameFlags::kLoadReplay` in the server block of
`GameBase::ResetSession`, beside the existing `kSaveReplay` clear. That one line
covers both load and reset, and it matches how the record request is handled.

- A failed load must leave a pending playback request untouched. It already
  returns before `ResetSession` (`ServerSaveLoad.cpp:33-36`), so nothing else is
  needed; do not clear the request earlier in `ServerLoad`.
- Playback's own `ResetSession` call (`Replay.cpp:553`) is unaffected, because
  `SaveLoadReplay` has already cleared the request by then.
- A playback request handled after the load or reset is a newer request and
  still starts playback.

## Critical files

- `Engine/Source/GameBase.cpp`

## In scope

- `GameBase::ResetSession`: clear `GameFlags::kLoadReplay` in its `BT_SERVER`
  block.

## Out of scope

- `Replay::SaveLoadReplay`, `Replay::SyncReplayTick`, playback looping, and
  playback abort.
- `ServerSaveLoad`, the packet handlers, packet order, and the agent commands.
- Any new harness command or unit test.

## Acceptance criteria

- **Load and reset:** after a successful load or a reset, no earlier playback
  request remains, so playback is inactive and the loaded or fresh game keeps
  running. Settled by code reading.
- **Failed load:** a load that fails to read leaves a pending playback request
  set. Settled by code reading.
- **Playback:** starting, looping, and cancelling playback behave as before.
  Settled by code reading of every server `ResetSession` caller.
- The BrokenEngineSandbox server compiles in Debug and Release.

## Notes

- Tier 2: the change affects the runtime behavior of one subsystem. It changes
  no replay or save format, wire data, CRC input, threading, or allocation.
- The supplied evidence records no reproducing run. The agent channel alone
  cannot produce one: the server handles one agent command per update and runs
  `SaveLoadReplay` after it, so `replay_play` is always used up before a
  following `load` or `reset`.
