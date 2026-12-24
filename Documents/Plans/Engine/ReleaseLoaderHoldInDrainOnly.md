<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T00:21:15.840Z","dependsOn":[],"tier":3} -->
# Release the Audio Rig's Hold and Stall in the Loader Drain Only

## Context

`AudioStreamingHarnessRig` is the Debug client class behind the
`audio_streaming_harness_rig` harness command. It can make a loader thread wait
in two ways: a read hold (`HoldAudioRead` waits while `meHoldState` is
`kConsumed`) and a loader stall (`mbLoadersStalled` stops both loaders from
taking work). Both must be released before anything waits for the loaders to go
idle, or that wait never ends.

Two places own that release during teardown. Line numbers are from when this
Plan was written; go by the symbol if they have moved.

- `AudioStreamingHarnessRig::Shutdown`
  (`Engine/Source/Agent/Commands/AudioStreamingHarnessRig.cpp:54`) calls
  `ReleaseHold` and `ReleaseLoaders`, then `StreamingVoices::Clear(false)`, then
  `PackChunkLoader::WaitForLoadersIdle`.
- `WaitForLoadersIdle` (`Engine/Source/File/PackChunkLoader.cpp:123`) first
  calls `AudioStreamingHarnessRig::PrepareLoaderDrain`, which makes the same two
  calls on the attached rig, and only then waits.

The first pair is redundant, by code reading:

- The rig is still attached when `Shutdown` runs. Its only caller,
  `~AgentCommandServer` (`Engine/Source/Agent/AgentCommandServer.cpp:118`),
  calls `Detach` after it, so `PrepareLoaderDrain` always finds the rig.
- `StreamingVoices::Clear`, the only step between the two releases, never waits
  for a loader. It cancels reads through `PackChunks::CancelChunkRead`, which
  changes the entry's ownership with a compare-exchange, and destroys the
  voices. A held read is marked cancelled, and its loader frees the entry once
  it is released.
- On a fully started client, the hold and the stall are already released before
  `Shutdown` starts. `ProcessMain` (`Engine/Source/Main.cpp`) constructs
  `Graphics` after `AgentCommandServer`, so `~Graphics` runs first, and its
  `Destroy` calls `WaitForLoadersIdle`
  (`Engine/Source/Graphics/Graphics.cpp:837`). No command runs after that.

This came from a review's design suggestion. Teardown works today, and no
acceptance criterion is unmet.

## Unresolved decisions

Should `Shutdown` stop releasing the hold and the stall itself?

- **Option A: delete the two calls (the author's recommendation).** The drain
  becomes the only teardown owner of the release, so each function that waits
  for the loaders gets it from one place. The gain is small: two lines and one
  duplicated rule. The cost is that `Shutdown` no longer shows the release, and
  if the hold or stall were still set, a waiting loader would wake after `Clear`
  instead of before it.
- **Option B: change nothing.** The present code is correct, and the repeated
  release does nothing harmful. Choose this if the visible release in `Shutdown`
  is worth more than the two lines, or if the code no longer matches
  `## Context`.

## Design

- Before asking, confirm that the three facts under `## Context` still hold. If
  one does not, recommend Option B.
- Option A: `Shutdown` keeps `Clear(false)` and then `WaitForLoadersIdle`, in
  that order. Nothing else changes.
- Option B: finish the Plan with no source change.

## Critical files

- `Engine/Source/Agent/Commands/AudioStreamingHarnessRig.cpp`

## In scope

- Until the user answers, no edit.
- If the user picks Option A, only the `ReleaseHold` and `ReleaseLoaders` calls
  in `AudioStreamingHarnessRig::Shutdown`.

## Out of scope

- `PrepareLoaderDrain`, `ReleaseHold`, `ReleaseLoaders`, `HoldAudioRead`,
  `Attach`, and `Detach`.
- `~AgentCommandServer` and its teardown order.
- `StreamingVoices::Clear`, `~Graphics`, and everything under
  `Engine/Source/File/`.
- The harness command's actions and replies, any new harness command, and any
  unit test.

## Acceptance criteria

Option B needs only the user's recorded choice and no source change. For Option
A:

- `Shutdown` no longer calls `ReleaseHold` or `ReleaseLoaders`, and the diff
  changes nothing else.
- By code reading, every path that reaches `Shutdown` has the rig attached, and
  nothing in `Shutdown` before `WaitForLoadersIdle` can wait for a loader. Only
  this reading settles the change, because on a normal quit `~Graphics` has
  already released both.
- The BrokenEngineSandbox client compiles in Debug.
- As a check that teardown still finishes, two Debug client runs through
  `/agent-harness` each exit with code 0. The supplied evidence records no
  observing run; these steps come from the command reference.
  1. Send `audio_resume`. Through `audio_streaming_harness_rig`, `hold_read` for
     offset 0 and length 16384 of a music track not yet loaded whole, `play`
     that track, and `inspect` until `holdState` is `consumed`. Send `quit`.
  2. In a new client, send `audio_resume`, then `stall_loaders`, then `play` a
     music track, and `inspect` until a pool entry is `queued`. Send `quit`.

## Notes

- Tier 3: Option A changes where teardown releases a waiting loader thread,
  which is threading, a surface Tier 2 excludes.
- The rig exists only in Debug clients with `kbAudioStreamingHarnessRig` on, so
  Release builds and the server are unaffected. There is no determinism, CRC,
  wire, serialization, `.pack`, replay, or shader exposure.
