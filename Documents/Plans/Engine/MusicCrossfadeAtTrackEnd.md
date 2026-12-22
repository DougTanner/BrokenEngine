<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T15:55:25.507Z","dependsOn":[],"tier":2} -->
# Start the Music Crossfade at the Track's Last Second

## Context

When one playlist track gives way to the next, the crossfade starts early and
the end of the outgoing track is never played. This was found by reading the
source at commit `61b981255`; it has not been reproduced at runtime, and the
times below are calculated.

`StreamingVoice::ShouldTransition` starts the crossfade when `GetRemainingTime`
falls to `kCrossfadeDuration`, one second
(`Engine/Source/Audio/StreamingVoice.cpp:42-45`). `GetRemainingTime` (lines
31-40) computes that time from `miNextReadOffset`, which `UpdateRequests` moves
forward as soon as a read is requested (line 85). It therefore measures audio not
yet requested from disk, not audio not yet played. Whatever sits in the three
16 KiB slots (`kiBufferCount` and `kiBufferSize`,
`Engine/Source/Audio/StreamingVoice.h:19-20`) is counted as already finished.

The music source files are stereo, and packing makes them 16-bit at 48 kHz, so
one second is 192,000 bytes and the three slots hold up to 49,152 bytes, or 0.256
seconds. The read that crosses the threshold leaves between 175,616 and 192,000
bytes unrequested. With full slots, about 1.17 to 1.26 seconds are still unplayed
when the fade starts, less the few updates before the next check.

The outgoing voice then fades to zero over one second, and
`StreamingVoices::Update` destroys it
(`Engine/Source/Audio/StreamingVoices.cpp:99-112`). Up to about a quarter of a
second of the track is lost, and the whole fade runs that much too early.

Unmet criterion: the one-second fade ends when playback of the track ends, and a
buffer submission failure still causes a transition.

## Design

The author recommends computing `GetRemainingTime` from playback progress: the
track's length in samples (`header.iSize / nBlockAlign`) minus `SamplesPlayed`
from `mpVoice->GetState`, divided by `nSamplesPerSec`. The Microsoft reference
for `XAUDIO2_VOICE_STATE` describes `SamplesPlayed` as the "Total number of
samples processed by this voice since it last started, or since the last audio
stream ended". Each track gets a newly created source voice
(`StreamingVoices::CreateStream` asks for no one-shot reuse) that is started
once, so the count begins at zero with the track. It also stops advancing if the
voice runs out of data, so a late read delays the fade instead of shortening the
track.

Keep `kLastBufferSubmitted` as the second condition in `ShouldTransition`:

- `DrainConsumedAndSubmitReady` sets it when `SubmitSourceBuffer` fails (line
  134). Playback progress would then stall and never reach the threshold.
- `SamplesPlayed` starts again once the buffer marked `XAUDIO2_END_OF_STREAM`
  has ended. The flag is set by then, so the restarted count cannot cancel the
  transition.
- On a normal track it does not start the fade early. When the last buffer is
  submitted, at most three slots remain, 0.256 seconds in stereo and 0.512 in
  mono, so the one-second threshold has already been reached.

The alternative of adding the bytes held in unconsumed slots, or using
`BuffersQueued`, which counts buffers including the one now playing, is accurate
only to one 16 KiB buffer, 85 milliseconds in stereo. The author prefers
`SamplesPlayed` because it needs no new state and is finer.

## Critical files

- `Engine/Source/Audio/StreamingVoice.cpp`

## In scope

- `StreamingVoice::GetRemainingTime`: measuring audio not yet played.
- `StreamingVoice::ShouldTransition`: only if the new measure requires it; both
  existing conditions stay.

## Out of scope

- The number and size of the slots, read requests, cancellation, and buffer
  submission order.
- `kCrossfadeDuration`, the fade curve, and `StreamingVoices::Update`.
- Playlist order and the retry of a failed voice allocation.
- Any new harness command or unit test.

## Acceptance criteria

- **Timing:** the crossfade starts at the first check at which one second or less
  of the track is unplayed, counting audio held in slots as unplayed, so the
  outgoing fade ends with the track to within an update and an XAudio2 processing
  pass. Settled by code reading.
- **Submission failure:** after a failed `SubmitSourceBuffer`, the next
  `CheckTrackTransition` still moves to the next track. Settled by code reading.
- **End of stream:** a voice whose last buffer has ended still reports that it
  should transition. Settled by code reading.
- The BrokenEngineSandbox client compiles in Debug and Release.
- In a Debug client run through `/agent-harness`, a track played to its end is
  followed by the next one. The supplied evidence records no reproducing run;
  these steps come from the command reference. Send `audio_resume`, then send
  `audio_streaming_harness_rig` `inspect` until `current.crc` changes. Do not
  send `play`, which stops playlist transitions. At the change, `newestFade`
  holds the old CRC with `fadingOut` true, and about one second later it is gone.

## Notes

- Tier 2: the change affects the runtime behavior of one subsystem.
- Audio is client-only presentation. There is no determinism, CRC, wire,
  serialization, `.pack`, replay, shader, threading, or allocation exposure.
- Still open: how long the mastering voice and the device delay a sample after
  the source voice has processed it. This does not affect the fix, because the
  fade volume is set on the same source voice whose progress is measured.
- The quoted reference does not say whether a stereo pair counts as one sample.
  The Windows SDK `xaudio2.h` comment that equates 1024 samples with 21.33 ms at
  48 kHz indicates that it does, and the design relies on that; confirm it with
  `/verify-external-claims` before editing.
