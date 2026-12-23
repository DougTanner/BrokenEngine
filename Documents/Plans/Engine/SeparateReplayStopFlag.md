<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T21:40:08.411Z","dependsOn":[],"tier":2} -->
# Give a Replay Playback Stop Its Own Flag

## Context

One flag, `GameFlags::kLoadReplay` (`Engine/Source/GameBase.h:57`), carries three
different replay requests on the server:

- start playback, set while nothing is playing;
- stop playback, set while playback runs. The F8 packet
  (`Engine/Source/Network/Server/ServerSessionBase.cpp:159`) and the
  `replay_play` agent command
  (`Engine/Source/Agent/AgentCommandsServerGeneric.cpp:327`) both set the same
  flag for a start and a stop;
- loop, set by `Replay::SyncReplayTick` when the last reader retires
  (`Engine/Source/File/Replay.cpp:898`).

`Replay::SaveLoadReplay` (`Replay.cpp:414`) tells them apart only by whether
readers exist at that moment: with readers it stops, without readers it starts.
A tick that ends the recording, or that aborts playback, removes the readers. If
a stop is waiting when such a tick runs, the stop therefore becomes a start.

This is a design improvement, not a defect: no key press is lost today.
`GameBase::ServerUpdate` prevents the case by running no tick while
`mbReplaying` and `kLoadReplay` are both set (`Engine/Source/GameBase.cpp:456`).
A design suggestion from a code review asked for a separate flag, so that the
meaning of a request no longer depends on when it is read. No acceptance
criterion is unmet.

The suggestion also expected that `GameBase.cpp:456` would then need no replay
condition at all. Reading the code shows that a separate flag alone does not
give that:

- When the last reader retires, `SyncReplayTick` has already erased every
  replayed cell (`Replay.cpp:829`). A stop served by the `SaveLoadReplay` call
  inside the tick loop (`GameBase.cpp:514`) would leave no frames to continue
  from.
- If the loop reload runs first and the stop is served right after it in the
  same call, `ServerUpdate` restores the tick counter from before the tick
  (`GameBase.cpp:515-520`), which no longer matches the reloaded frames.
- If the stop is left for the next update, the loop reload clears it, because
  the reload calls `GameBase::ResetSession` (`Replay.cpp:553`), which clears the
  replay request flags (`GameBase.cpp:1104-1105`).

## Unresolved decisions

D1. How far should the separation go?

- Option A (the author's recommendation): add the flag and keep holding back the
  tick, with the condition testing the new flag alone. Each flag then has one
  meaning, and what the user sees does not change. Cost: one more flag, and the
  two places that set a request choose between two flags. The replay condition
  in `ServerUpdate` gets simpler but stays.
- Option B: add the flag and remove the replay condition from `ServerUpdate`. A
  stop that meets the loop is served by the next update, after the reload. The
  stop must then survive `ResetSession` during a loop reload, `SaveLoadReplay`
  must not consume it in the call that performs that reload, and `AbortReplay`
  must clear it. Cost: a full reload only to stop, and the game then continues
  from the start of the recording instead of from its end, which changes what
  the user sees.
- Option C: change nothing and reject this Plan. The present condition is one
  line with a comment that explains it.

A is recommended over B because it keeps today's result and adds no ordering
rules. Its gain over C is clarity only, so C is reasonable if the extra flag
does not seem worth it.

## Design

This section describes option A. Option B needs a new design before any edit.

- Add `GameFlags::kStopReplay` with an unused bit.
- The F8 packet handler and `CommandReplayPlay` set `kStopReplay` when
  `mbReplaying` is true and `kLoadReplay` otherwise. Their existing refusal
  while recording stays first and unchanged.
- `Replay::SaveLoadReplay` serves `kStopReplay` with the stop steps it runs today
  when readers exist (`Replay.cpp:430-435`): clear the flag, discard the raw
  timer samples, `ClearReplayAbortState`, reset the harness rigs, return.
  `kLoadReplay` then always means load and start, so the check for existing
  readers leaves that branch.
- `GameBase::ServerUpdate` holds back the tick when `kPaused` or `kStopReplay` is
  set. Its comment drops the explanation of the shared flag and says why a stop
  must come before the tick: the tick may retire the last reader and erase the
  frames the stop keeps.
- `GameBase::ResetSession` clears `kStopReplay` with the other two flags.
- `GameFlagNames` lists the new flag beside the others.

Because no tick runs while a stop waits, and `ResetSession` clears the stop
together with the readers, `kStopReplay` is only ever set while `mbReplaying` is
true. The checks that refuse a recording or an autosave already test
`mbReplaying`, so they need no new condition.

## Critical files

- `Engine/Source/GameBase.h`
- `Engine/Source/GameBase.cpp`
- `Engine/Source/File/Replay.cpp`
- `Engine/Source/Network/Server/ServerSessionBase.cpp`
- `Engine/Source/Agent/AgentCommandsServerGeneric.cpp`
- `Engine/Source/Agent/AgentCommandsClientGeneric.cpp`

## In scope

Nothing is authorized until D1 is answered. Option C is an empty change. For
option A:

- The `GameFlags` enum in `GameBase.h`: one new value.
- `GameBase::ServerUpdate`: the zero-tick condition and its comment
  (`GameBase.cpp:453-456`), and the comment above `PollTickBoundary`, which lists
  the requests the next update serves.
- `GameBase::ResetSession`: clear the new flag.
- `Replay::SaveLoadReplay`: the `kLoadReplay` branch down to the return of the
  existing stop path.
- The `kClientReplayPlaybackRequest` case in `ServerSessionBase.cpp`: which flag
  it sets.
- `CommandReplayPlay` in `AgentCommandsServerGeneric.cpp`: which flag it sets.
- `GameFlagNames` in `AgentCommandsClientGeneric.cpp`: one new name.

## Out of scope

- `Replay::SyncReplayTick`, including the loop request and the abort path.
- The order of `SaveLoadReplay`, the tick wait, and the two network polls.
- `kSaveReplay` and how recording starts and stops.
- Packet types, packet contents, and agent command names and replies.
- Replay file formats, checksums, and the simulation.
- New harness commands and unit tests.

## Risk and invariants

Tier 2: scoped runtime behavior of the server's replay control. Nothing changes
in the simulation, CRC input, replay or save format, packets, or threading; the
flags are read and written on the server main thread, and replay requests exist
only when `kbDebugInput` is on.

- One stop request always stops playback, including when the next tick would
  loop or abort.
- A stop keeps the frames and the tick counter from before the tick that did not
  run, and leaves neither request flag set.
- Without a stop request, playback loops as before.
- Two F8 presses handled before the server serves the first still count as one.
- A load or reset clears a waiting stop.

## Acceptance criteria

- The BrokenEngineSandbox client and server compile in Debug and Release
  through `/compile`.
- Start, loop, stop, and restart by F8 work at normal speed, shown by
  `status.replaying` in one `/agent-harness` session.
- A stop sent just before the loop stops playback. In the same session:
  1. `replay_record {"start":true}`, wait about 160 ticks,
     `replay_record {"start":false}`, then client `key {"key":"F8"}`. Read N from
     the `End replay <N>, looping` server log line (`set_log_level` for category
     `Default` at `Debug`).
  2. `pause_at_tick {"tick":N-1}` and wait for `paused:true` at that tick with
     `replaying:true`.
  3. `timescale {"faster":false}` until the denominator is 32, so the wait before
     the tick lasts about a second.
  4. Server `pause {"paused":false}` and, as soon as it answers, client
     `key {"key":"F8"}`.
  5. The `kClientReplayPlaybackRequest` log line must show tick N-1; otherwise
     the press missed the window and the steps are repeated.

  Expected: no `End replay` line after the request, and `replaying:false` in two
  samples with a rising `tick`. When a tick was still allowed to run with a stop
  waiting, these steps gave the request at N-1, then `End replay N, looping`, and
  `replaying:true`.
- Code reading confirms that `kStopReplay` is never set while `mbReplaying` is
  false.

## Notes

- Line numbers are from the tree this Plan was written against; find the symbols
  again before editing.
