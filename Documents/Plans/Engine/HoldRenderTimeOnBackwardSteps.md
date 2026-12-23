<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T03:07:23.520Z","dependsOn":[],"tier":2} -->
# Hold the render time through small backward steps

## Context

A design suggestion from a review of the GPU particle timing change. It was left
out of that change, whose approved scope excluded the render clock. The code
paths below were confirmed by reading; nothing was measured.

`GameBase::Render` (`Engine/Source/GameBase.cpp:792-793`) builds the render time
from `miTickCounter` plus `mTimeStep.mTickRemainderNanoseconds`. Two paths can
make it lower than in the previous frame, without the simulation going back:

- **Pausing.** The client update sets the remainder to zero while paused
  (`GameBase.cpp:335-339`), so the time drops back to the current tick once per
  pause.
- **Clock correction.** `ClientSessionRuntime::ApplyClockCorrection`
  (`Engine/Source/Network/Client/ClientSessionRuntime.cpp:1125`) runs on every
  client `Reconcile` and shrinks the remainder, never below zero, when the
  client is ahead of its target. The time goes back only when the correction is
  larger than the frame's own advance. `EvaluateClock` (same file, `:1099-1101`)
  corrects by at most 3/64 of a tick for an error under four ticks, and by half
  a tick from four ticks up, so an ordinary error should do this only at very
  high frame rates.

Consumers handle a small backward step differently:

| Consumer | Small backward step |
|---|---|
| Normal-map scroll, beach waves, medium FFT waves | each holds through its own `AdvanceHighWaterClock` (`Engine/Source/Graphics/Render/Render.h:298`) |
| Water foam reset (`WaterFoamUniforms.cpp:42`) | ignored up to `kWaterFoamRewindThreshold` |
| Long, Square, and flipbook particles (`ParticleManager.cpp:91-92`) | no advance on that frame, then the regained time is counted a second time |
| Smoke offsets (`GlobalUniforms.cpp:407-414`) and low-frequency waves (`PopulateWaves`, `WaterMainUniforms.cpp:147`) | move back with the time, then forward again |

The flipbook pool double-counted in the same way before the particle change, so
this is existing behavior. How often it happens, and whether anyone can see it,
is unknown.

## Design

These are the author's recommendations.

1. **Measure first.** Add temporary logging in `GameBase::Render` that records
   each frame whose `elapsedTime` is lower than the previous frame's: the size
   of the step, whether the client is paused, and `miClockError`. Run a client
   connected to a server, for several minutes of ordinary play and for repeated
   pausing with particles and smoke on screen. Report the count, the largest
   step, and the cause of each kind. Remove the logging before landing.
2. **Take the numbers to the user** and settle `## Unresolved decisions`.
3. **Only if the shared clock is chosen**, pass the raw time in
   `GameBase::Render` through one `AdvanceHighWaterClock` and use the resulting
   high-water time as `elapsedTime` for every consumer in that function.
   - Advance it before the `HandleDeferredSwapchain` return, where the water
     clocks advance now.
   - A session rewind larger than `kWaterFoamRewindThreshold` must still rebase,
     so the lower time reaches the consumers, which then do their own resets.
   - While `gbGraphicsPinned` is set, use the raw time and rebase the clock to
     it. `pin_graphics` promises a render time exactly on the current tick, and
     a held time would sit above it.
   - Keep the consumers' own guards. The water clocks still detect rewinds,
     the normal-map scroll clock and the particles also run in ModelViewer,
     which supplies its own time
     (`Projects/ModelViewer/Source/ModelViewerApplication.cpp:422-429`), and the
     particle clamp at zero still covers the frame of a true rewind.

## Unresolved decisions

Does the measured effect justify one shared held clock?

- **A. Change nothing.** No new behavior. Particles keep counting regained time
  twice, by less than one tick per pause.
- **B. Hold the time in `GameBase::Render`.** Regained time is counted once, and
  smoke and low-frequency waves stop moving backward. The cost is a fourth
  high-water clock, and particles, smoke, and low-frequency waves stand still
  until the time catches up. No existing guard goes away.

Recommendation: A, unless the measurement shows backward steps during ordinary
unpaused play, or the user can see the effect when pausing. A is a complete
result for this Plan: it closes with no landed source change.

## Critical files

- `Engine/Source/GameBase.cpp`
- `Engine/Source/Graphics/Render/Render.h`
- `Engine/Source/Graphics/Render/AGENTS.md`

## In scope

- Temporary logging in `GameBase::Render`, removed before landing.
- Only if the user chooses B:
  - `GameBase::Render`: how `elapsedTime` is built from the raw time.
  - `Render.h`: the comments on `kWaterFoamRewindThreshold` and
    `AdvanceHighWaterClock`, where they list the users of the clock.
  - `Engine/Source/Graphics/Render/AGENTS.md` `## Precision and History`: the
    text on which consumers share the clock.

## Out of scope

- `mTickRemainderNanoseconds`, pausing, clock correction, and every other part
  of the simulation clock.
- `RenderInterpolation`'s separate render clock, which places ships and the sun.
- `ParticleManager::RenderGlobal`, the water clocks, the foam reset, and all
  tuning values, including `kWaterFoamRewindThreshold`.
- ModelViewer's elapsed time and the boot frames rendered in
  `Engine/Source/Main.cpp`.

## Acceptance criteria

1. The measurement is reported: the number of backward steps, their largest
   size, and their causes, in ordinary play and when pausing.
2. The user's choice between A and B is recorded. No logging remains in the
   diff.
3. If B is chosen:
   - Repeating the same measurement on the held time shows no backward step
     other than a session rewind or a pinned frame.
   - By code reading, a rewind larger than `kWaterFoamRewindThreshold` rebases
     on that frame, and a pinned frame uses the exact tick time.
   - The BrokenEngineSandbox client and ModelViewer build.
   - The user confirms through `.agents/references/visual-verification.md` that
     particles, smoke, and water look right when pausing and resuming.

The supplied evidence records no live setup that produced a backward step.
Pausing a connected client reaches the first path. No recorded setup reaches the
clock-correction path.

## Notes

- Tier 2. Trigger: runtime behavior within one subsystem, client rendering. The
  render time is not simulation state, so determinism, CRC, saves, wire data,
  replays, and shader layouts are not affected.
- A rewind smaller than `kWaterFoamRewindThreshold`, such as reloading a world
  only a few ticks old, is held instead of rebased, as the water clocks already
  do.
