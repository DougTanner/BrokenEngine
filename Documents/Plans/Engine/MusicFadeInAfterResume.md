<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T15:55:21.138Z","dependsOn":[],"tier":2} -->
# Keep Music Fade-In After Resume and Device Recovery

## Context

Music that starts after audio was suspended, or after a lost audio device comes
back, can skip its one-second fade-in and begin at full volume. This was found
by reading the source at commit `61b981255`; it has not been reproduced at
runtime.

`AudioManager::Update` measures elapsed time with `mRealTime.GetDeltaNs(true)`
(`Engine/Source/Audio/AudioManager.cpp:478`), the only use of that timer. Two
paths return before that line, so the time they cover stays in the timer. Both
were confirmed in the source:

- **Suspended.** `Update` returns at line 415 for as long as `mbSuspended` is
  set. `Suspend` has already cleared every voice (line 268), and `Resume`
  (lines 271-281) does not touch the timer. With the default
  `gMuteInBackground` (`Engine/Source/Ui/SoundSettingsWrappersBase.h:14`),
  losing window focus suspends audio and regaining it resumes
  (`Engine/Source/Main.cpp:856-859` and `:832`), so switching to another program
  for a second or more is enough.
- **Device absent.** `Update` returns at line 473 while no device is present.
  Losing the device clears the voices. The next update tries one reset with the
  pinned format; if that succeeds, only that short gap is counted. If it fails,
  or no format was pinned, the engine probes only once every
  `kiSilentRecoveryRetryFrames` updates (lines 465-469), and the whole absence
  accumulates.

The first update to get past both returns creates the next playlist track in
`StreamingVoices::CheckTrackTransition`, then passes the accumulated time to
`StreamingVoices::Update` (lines 478-488). `StreamingVoice::UpdateVolume` adds
that time divided by `kCrossfadeDuration` to the new voice's volume and clamps
the result to 1 (`Engine/Source/Audio/StreamingVoice.cpp:173-196`). A gap of one
second or more therefore finishes the fade in its first update, and a shorter
gap skips part of it.

Unmet criterion: a voice created after a suspension or a device recovery starts
its fade from zero, with none of the suspended or device-absent time counted.

## Design

The author recommends resetting `mRealTime` at the two places where normal
updates become possible again:

- in `AudioManager::Resume`; and
- in `AudioManager::FinishDeviceReset`, which every successful recovery path
  calls (lines 403 and 456) before `Update` reaches the timer. The pinned-format
  path also calls it when the reset failed, where the extra timer reset does no
  harm.

`common::Timer::Reset` (`Common/Timer.h`) already exists, so no new state is
needed. Reading the timer at the top of `Update` instead would cover suspension,
but would still count the time spent inside a successful device reset. Limiting
the size of the delta would hide the problem and also slow the fades after an
ordinary long frame.

`Resume` also runs on focus gain when audio was not suspended. Resetting the
timer then drops less than one update of fade progress, which is acceptable.

## Critical files

- `Engine/Source/Audio/AudioManager.cpp`

## In scope

- `AudioManager::Resume` and `AudioManager::FinishDeviceReset`: resetting
  `mRealTime`.

## Out of scope

- Fade length and curve, `StreamingVoice::UpdateVolume`, and starting a fade only
  once audio data has arrived.
- `Suspend`, voice clearing, `mbClearVoicesRequested`, and the device probe and
  its interval.
- Which track plays after a resume.
- Any new harness command or unit test.

## Acceptance criteria

- **Resume:** the first update after `Resume` passes on only time that elapsed
  after the resume. Settled by code reading.
- **Device recovery:** the update that recovers the device passes on only time
  that elapsed after the reset finished, on both the pinned-format path and the
  silent-probe path. Settled by code reading.
- The BrokenEngineSandbox client compiles in Debug and Release.
- A Debug client run through `/agent-harness` shows the fade after a resume. The
  supplied evidence records no reproducing run; these steps come from the command
  reference. Send `audio_resume`, then through `audio_streaming_harness_rig` send
  `suspend`, wait at least three seconds, send `resume`, and send `inspect`
  repeatedly without delay. Do not send `play`, which stops playlist transitions.
  The first reply whose `current.present` is true, received well within a second
  of the resume, shows `fadingIn` true and `volume` below 1, and later replies
  show `volume` rising to 1 over about one second.

## Notes

- Tier 2: the change affects the runtime behavior of one subsystem.
- Audio is client-only presentation. There is no determinism, CRC, wire,
  serialization, `.pack`, replay, shader, or allocation exposure.
- `mRealTime` is not atomic. `Resume` runs from the window procedure and from
  agent commands, and `Update` from the main loop, all on the main thread; keep
  it that way.
- The same delta also drives the fades of persistent static voices
  (`StaticVoices::UpdateLifecycle`, line 495), so they gain the same correction.
