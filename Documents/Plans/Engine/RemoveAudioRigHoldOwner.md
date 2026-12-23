<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T19:34:40.212Z","dependsOn":[],"tier":2} -->
# Remove the Unused Hold Owner from the Audio Streaming Harness Rig

## Context

`AudioStreamingHarnessRig` is the Debug client class behind the
`audio_streaming_harness_rig` harness command. Its read hold makes a loader
thread wait on one chosen Audio read. `muiHoldToken` packs two values: the hold
state (idle, armed, consumed) and an owner,
`AudioStreamingHarnessRigHoldOwner`, which is `kNone` or `kControlled`.

The owner carries no information, because every caller passes `kControlled`.
Line numbers below are from when this Plan was written; go by the symbol if they
have moved.

- `ArmHold` has one caller, the `hold_read` action
  (`Engine/Source/Agent/Commands/AgentCommandsAudioStreaming.cpp:281`).
- `ReleaseHold` has three callers: the `release_read` action (line 340 of the
  same file), and `Shutdown` and `PrepareLoaderDrain`
  (`Engine/Source/Agent/Commands/AudioStreamingHarnessRig.cpp:74` and `:494`).
- The token starts at zero, which is `kNone` with idle. Only three places write
  it: `ArmHold` stores `kControlled` with armed, `HoldAudioRead` keeps the owner
  and stores consumed, and `ReleaseHold` stores `kNone` with idle. The owner is
  therefore `kNone` exactly when the hold is idle.

So the owner check in `ReleaseHold` only asks whether the hold is idle, and the
`holdOwner` reply field can be worked out from the hold state. This came from a
review's design suggestion. Behavior is correct today, and no acceptance
criterion is unmet.

## Design

These are the author's recommendations.

- Delete the owner enum, the owner parameters, the owner snapshot field, and the
  packing helpers. Make the atomic hold the state enum itself
  (`std::atomic<AudioStreamingHarnessRigHoldState> meHoldState`), because the
  state is then the only thing left in the token.
- Keep every load, store, wait, and notify where it is, under the same lock and
  with the same memory order. The three states map one to one onto the three
  token values used today, so the loader's wait ends in the same cases.
- In `ReleaseHold`, drop the early return along with the owner check. Storing
  idle over idle and notifying does nothing: a loader waits only while the state
  is consumed.
- Keep the `holdOwner` reply field, because it is part of the documented harness
  interface. Report `none` when the state is idle and `controlled` otherwise.

## Critical files

- `Engine/Source/Agent/Commands/AudioStreamingHarnessRig.h`
- `Engine/Source/Agent/Commands/AudioStreamingHarnessRig.cpp`
- `Engine/Source/Agent/Commands/AgentCommandsAudioStreaming.cpp`
- `Documents/Investigations/Engine/RefactorCandidates.md`

## In scope

- `AudioStreamingHarnessRig.h`: `AudioStreamingHarnessRigHoldOwner`,
  `AudioStreamingHarnessRigSnapshot::eHoldOwner`, the `eOwner` parameters of
  `ArmHold` and `ReleaseHold`, and `muiHoldToken`.
- `AudioStreamingHarnessRig.cpp`: `kuiHoldStateMask`, `kuiHoldOwnerMask`,
  `PackHoldToken`, `HoldOwner`, `HoldState`, and the uses of the token or the
  owner in `ArmHold`, `ReleaseHold`, `HoldAudioRead`, `InspectFile`, `Shutdown`,
  and `PrepareLoaderDrain`.
- `AgentCommandsAudioStreaming.cpp`: `AudioStreamingHarnessRigHoldOwnerName`,
  the `eHoldOwner` comparison and the `holdOwner` line in
  `BuildAudioStreamingHarnessRigSnapshot`, and the `ArmHold` and `ReleaseHold`
  calls in the `hold_read` and `release_read` actions.
- `RefactorCandidates.md`: remove the entry about this hold token's owner, if it
  is still there.

## Out of scope

- The command's actions, reply fields, and reply values, and its text in
  `.agents/skills/agent-harness/references/command-reference.md`.
- When a hold is armed, matched, consumed, or released, and which lock guards
  each step.
- The rest of `Shutdown`, the record history, the loader stall, and everything
  under `Engine/Source/File/`.
- Any new harness command or unit test.

## Acceptance criteria

- No hold owner type, parameter, snapshot field, or token packing helper remains
  in the three source files.
- By code reading, each hold state change and the loader's wait happen under the
  same lock, in the same order, and with the same memory order as before.
- The BrokenEngineSandbox client compiles in Debug and Release, and ModelViewer
  compiles.
- A Debug client run through `/agent-harness` reports the same `holdOwner` and
  `holdState` as before. No failing run exists to reproduce; these steps come
  from the command reference. Send `audio_resume`. Then, through
  `audio_streaming_harness_rig`:
  1. `inspect` reports `none` and `idle`.
  2. `hold_read` for offset 0 and length 16384 of a music track not yet loaded
     whole reports `controlled` and `armed`.
  3. `play` that track, then `inspect` until `holdState` is `consumed`;
     `holdOwner` is `controlled`.
  4. `release_read` reports `none`, `idle`, and a null `heldPoolIndex`.
  5. `release_read` again, with the hold already idle, reports the same.
  6. The client quits with exit code 0.

## Notes

- Tier 2: the change alters public member function signatures and a snapshot
  field used from another source file, which Tier 1 excludes. It stays inside
  one subsystem. It does not change threading, because no lock, order, or wait
  condition changes; if the work turns out to need such a change, the tier rises
  to 3.
- The rig exists only in Debug clients with `kbAudioStreamingHarnessRig` on.
  There is no determinism, CRC, wire, serialization, `.pack`, replay, or shader
  exposure.
