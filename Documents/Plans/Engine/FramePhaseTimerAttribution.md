<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T14:38:12.568Z","dependsOn":[],"tier":2} -->
# Time the Interpolate and PostRender Phases Separately

## Context

Two frame-phase timer rows, `kCpuTimerFrameInterpolate` and
`kCpuTimerFramePostRender`, do not report what their names say. Confirmed in
source at commit `6e422f20b`; it predates the session that found it.

- **Server: both rows time the same interval.**
  `GameBase::BuildAndDispatchFrameTicks` (`Engine/Source/GameBase.cpp:602-623`)
  starts both timers before the per-cell dispatch and stops both after it. The
  dispatch runs `RunFrameTick` (`Engine/Source/Frame/FrameBase.cpp:213-338`),
  which runs both phases and the shared CRC for each cell, so each row reports
  the whole dispatch. A slow collision phase raises the Interpolate row as much
  as the PostRender row.
- **Client: PostRender has no recording site.** The only client scope for either
  timer is Interpolate in `RenderInterpolation::UpdateRenderInterpolation`
  (`Engine/Source/RenderInterpolation.cpp:120-284`). Client replay runs the same
  `RunFrameTick` (`Engine/Source/Network/Client/ReconcileReplayTick.cpp:117` and
  `:127`), so the child rows recorded in
  `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp:302-316` get time while
  their PostRender parent stays zero and the overlay hides it.

The rows appear in the CPU screen, the Server Monitor profile text, the CSV
dump, and `query_profile` on both sides. Server capacity ("Potential") reads
`kCpuTimerFrameUpdate` and is not affected.

Unmet requirement: `ProfileRows.h` lists the two as sibling phase rows, each the
parent of its own phase's children, and
`Projects/BrokenEngineSandbox/Source/Profile/AGENTS.md` `## Architecture` says
the timer hierarchy mirrors the frame phases. No comment or history records an
intent to share one interval.

## Design

Recommended correction: move the two timers from the dispatch into
`RunFrameTick`, which both the server dispatch and client replay call.

- In `BuildAndDispatchFrameTicks`, delete the two `CpuStart` and two `CpuStop`
  calls.
- In `RunFrameTick`, outside any `BT_CLIENT`/`BT_SERVER` guard, time
  `kCpuTimerFrameInterpolate` around the `FrameInterpolate::AllocateAndCopy` and
  `Update` calls and the `iTick` store, and `kCpuTimerFramePostRender` from
  `FramePostRender::AllocateAndCopy` through `FramePostRender::Spawn`. Cell
  setup and the shared CRC stay outside both.
- In `Projects/BrokenEngineSandbox/Source/Profile/AGENTS.md` `## Invariants`,
  correct the statement that `GameBase.cpp` brackets the frame phases: name
  `RunFrameTick` for both phase timers and the render interpolation for the
  client Interpolate timer.

`CpuStart` and `CpuStop` already keep start times per thread and add into one
total under a mutex, as the child timers inside the same phases rely on, so no
profile manager change is needed.

Two consequences to expect, both matching the child rows today:

- The rows sum elapsed time across workers, so on a multi-worker dispatch their
  sum can exceed the Frame update row. `Engine/Source/Profile/AGENTS.md`
  `## Slow-operation Diagnostics` describes the replay phase totals the same
  way.
- The client Interpolate row gains the replay ticks' interpolate time beside the
  render interpolation. Its AllocateAndCopy and Update children already include
  both.

The phase timings `RunFrameTick` already collects (`FrameTickPhaseTimings`) are
not a simpler source. They exist only in client builds and record only under
`kbProfilingFrameSpike`, which is on only in the Profile configuration
(`Engine/Source/EngineSwitches.h`), while these rows need `kbProfiling` on both
sides. Using them would add server support, a wider switch, and a new way to add
a measured duration to a CPU timer.

## Critical files

- `Engine/Source/GameBase.cpp`
- `Engine/Source/Frame/FrameBase.cpp`
- `Projects/BrokenEngineSandbox/Source/Profile/AGENTS.md`

## In scope

- `GameBase::BuildAndDispatchFrameTicks`: the four timer calls around the
  dispatch.
- `RunFrameTick`: one timing scope per phase, as `## Design` places them.
- `Projects/BrokenEngineSandbox/Source/Profile/AGENTS.md` `## Invariants`: the
  frame-phase timer clause.

## Out of scope

- `FrameTickPhaseTimings`, its recording in `RunFrameTick`, and the
  reconciliation warning that prints it.
- The Interpolate scope in `RenderInterpolation::UpdateRenderInterpolation`, the
  Frame update scopes, and every child timer.
- `ProfileManager`, the timer enumerators, and their names.
- Dispatch order, phase order, and the point where the shared CRC is computed.

## Acceptance criteria

- On the server with active cells, `query_profile` reports different Interpolate
  and PostRender times. Interpolate is about the sum of its AllocateAndCopy and
  Update rows, and PostRender is at least the sum of its direct child rows,
  apart from microsecond rounding.
- On a client connected to that server, `query_profile` reports a nonzero
  PostRender time that is at least the sum of its direct child rows, apart from
  the same rounding.
- The BrokenEngineSandbox client and server compile.

The defect was found by reading source, so the evidence records no harness
setup. Use a Debug or Profile build, because Release compiles the timers out.

## Notes

- Tier 2: it changes what two profile rows report. The timers only read a clock,
  so no simulation value, CRC, wire, serialization, replay, or shader data
  changes. The change adds no shared state or locking: worker threads already
  record timers inside these phases.
- Each cell tick gains two timer start/stop pairs, beside the child timers it
  already records.
