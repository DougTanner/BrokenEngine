# Profile - Runtime Performance Telemetry

Engine CPU/GPU profiling, boot timing, overlays, and profile dumps.
`ProfileManager`, reached through `gpProfileManager`, is the only profile
manager; the game's counters and timers extend its engine counters and timers in
the same contiguous index space.

## Index and Lifetime Contracts

- Game CPU counter and timer enums start at the matching engine count. Name
  tables preserve enum order and exact extent, except that a game with no
  counters keeps one unread placeholder entry; compile-time checks enforce both
  contracts.
- The manager holds engine and game rows together in one CPU counter array and
  one CPU timer array, allocated in its constructor at the game counts.
- Recording code compiles out through `if constexpr (kbProfiling)`, except the
  server's full-update count, which the Server Monitor FPS row reads in every
  build.

## CPU Timing

- Per-thread timer state is mutex-protected; worker threads may contribute, and
  text formatting takes the same lock. Cross-thread scopes require the explicit
  cross-thread mode. This state survives graphics recreation, and starting a
  timer its thread left running asserts, so time a call that can throw surface
  or device loss with `ScopedCpuProfile`, or stop the timer before checking the
  Vulkan result.
- Allocation counts are process-wide samples over a timer's wall-clock window,
  not thread-local counts.
- Normal CPU timers latch into smoothing rings once per render frame. Timers
  that complete outside that cadence request latch-at-stop. A main-loop path
  that skips rendering while timers keep accumulating must discard those samples
  before rendering resumes, as the deferred-swapchain resume does, so the first
  rendered frame reports only its own work.
- Server raw timer samples are diagnostic-only and latch after all active-cell
  workers join, but only an accepted normal one-tick update at timescale 1/1
  advances the sample. Paused, burst, recording/replay, and no-dispatch paths
  discard pending raw values, so those updates never advance the sample.

## Slow-operation Diagnostics

Client slow-operation warnings run only under `kbProfilingFrameSpike`, on
the main thread. `ProfileManager` owns the rendered-interval history and cached
expected interval across graphics recreation; `RecordRenderedFrameInterval`
owns the warmup, and the history declaration owns the window size.
`ScopedSlowOperation` captures that interval before timing its operation and
owns the warning multiplier, so the operation cannot raise its own warning
boundary. Without a warmed baseline it does no timing or warning. Client focus
notifications clear diagnostic histories, cancel active warnings, and restart
warmup after discarding each diagnostic's next interval; unfocused intervals
never enter the histories. Hosts without focus notifications remain eligible.
These warnings measure elapsed wall time, not a CPU/GPU cause, and remain
independent of aggregated CPU timers.

`ProfileManager` also owns the per-call reconciliation snapshot and prior normal
tick-cost history. `GameBase::ClientUpdate` clears the snapshot before each
reconciliation; the dispatcher publishes worker diagnostics after joining them.
Executed coord-ticks include failed replays, unlike CRC validation counts.
`FrameTickPhaseTimings` stores steady-clock nanoseconds per coord before the
merge. The warning prints milliseconds for intervals and microseconds for
per-coord-tick averages. When a positive dispatcher interval was measured,
subtract it from the outer interval to get remaining reconciliation wall time.
`RunFrameTick` and phase totals sum elapsed wall time across workers and can
exceed dispatcher time. The normal comparison uses earlier eligible calls with
executions, no recalculation, and no desync. `ScopedSlowOperation` adds the
current sample after comparison, regardless of whether it warns. This history
follows the same focus and warmup eligibility as the slow-operation diagnostics.

## GPU Timing

- GPU queries and ImGui output are client-only. Query reads never stall. A row
  the submission did not write reads zero: its query returns `VK_NOT_READY`,
  or, for the world rows of a UI-only submission, is never read. Devices
  without timestamp support leave the pool unused.
- Each command buffer resets one contiguous timer range. Insert a timer into the
  range recorded by that command buffer and keep the enum and name table
  aligned.
- Timestamp endpoints use bottom-of-pipe ordering so adjacent regions measure
  completed preceding work.

`Graphics` registers each framebuffer's submission coverage with
`GpuSubmitted`; `GpuRead` consumes it once after that framebuffer's fence wait,
before reuse. Coverage belongs to the source submission, not the next frame's
world visibility. Unavailable results remain absent from raw diagnostics and
never advance their histories or the shadow sample; `LogTimers` only prints
cached timers and never consumes queries.

Under `kbProfilingFrameSpike`, GPU anomaly comparisons use fresh raw results,
the source submission's expected interval, and prior eligible per-region
history. Focus transitions clear GPU diagnostic histories and cached context
and invalidate pending submissions' diagnostic eligibility; query-pool teardown
clears submission coverage and GPU diagnostic state.
Measured totals add only non-overlapping roots; child regions overlap them.
They exclude uninstrumented uploads and acquisition, queue waiting, and
presentation waiting. A graphics slow-operation warning prints one summary
line: the acquisition's fence-wait and `vkAcquireNextImageKHR` split when it is
an acquisition, and the newest eligible completed sample's measured GPU total
and age, which is older context, never same-frame CPU attribution. It marks the
newest submission pending unless teardown or a focus change cleared its ring
entry or an earlier pending dump is less than `kiGpuTimelineCapacity`
submissions old. When the pending submission retires in `GpuRead`, its region
breakdown prints if it exceeded its expected interval and was not an anomaly,
then a stall timeline of ring frames: submit time, GPU region ticks,
fence-observed time, and the first prior-acquisition fence wait after each
submission. With calibrated timestamps (`DeviceManager`), one calibration per
timeline aligns ticks to the CPU clock and the header prints `pMaxDeviation` as
`maxDeviation=<n>ns`, without a claim about what it bounds; without them the
cross-submission and CPU-aligned columns print `-`. `fence` and `late` come
from the once-per-frame non-blocking poll unless the fence was waited, so they
are upper bounds including up to one frame of poll delay. A hint naming
`/analyze-gpu-stall` prints only when a world row without
acquire-command-buffer work shows a gap with no measured region running and
queued work, both above the hint threshold (`fQuarterIntervalMilliseconds` in
`GpuStallTimeline.cpp`, derived from the pending submission's expected interval).
When that interval is zero, the breakdown and the hint are skipped and only
the timeline rows print. Focus changes and teardown drop a pending stall
timeline without printing it.

## Presentation and Dumps

- `TickVisibilityCadence` is the single synchronized visibility decision for CPU
  timers, CPU counters, and GPU rows. UI views hide sustained zero rows; raw
  agent queries include them.
- Engine formatters own shared CPU text and every overlay screen: CPU, GPU, and
  Network, which compile under `kbProfileScreens`; ModelViewer compiles neither
  screen file. The memory text on the CPU and GPU screens reads grid state
  stored on `GameBase` (through `game::gpGame`) and the client's viewed cell on
  `ClientSessionRuntime` (through `game::gpClientSession`), and the Network
  screen reads client session state and the viewed cell through
  `game::gpClientSession` and grid cells through `game::gpGame`, so
  `ProfileScreens.cpp` and `ProfileNetworkScreen.cpp` are deliberate engine
  consumers of `Game.h` and `Network/Client/ClientSession.h`. The Network
  screen reuses the FPS-header slot, which is free because the FPS header
  renders only on the CPU and GPU screens. Server formatting must remain
  server-safe and allocation-disciplined.
- CPU and GPU memory panels share client-process samples, refreshed on screen
  selection and every two seconds while visible. Private commit measures private
  committed backing; working set measures resident pages, including shared
  pages. These views overlap with pack payload and VMA accounting and must not
  be added into a combined total. Pack payload leaves other owners unmeasured;
  VMA block slack is the difference between VMA blocks and VMA allocations only.
- The ImPlot trend graphs beside the Network screen render only while that
  screen is selected and a client exists. The Network formatter itself samples
  most of their series, so the graphs only accumulate history while that screen
  is up; the clock series and the reconciliation rates instead arrive from the
  client session runtime and `ReconcileDispatcher`. Those callers submit every
  sample, including zero; `common::InTheLastSecond::Set` and `Get` own how the
  reconciliation rates expire. `NetworkGraphs.cpp` reads `common::Smoothed` ring
  internals directly and relies on `miNext == miCount` until the ring is full.
- When network simulation is enabled, Network-screen metrics append `"!"` when
  out of tolerance: RTT and loss compare against
  `GetNetworkSimulationConfiguration`, the reconciliation rates against
  `GetNetworkSimulationBounds`, rollback against a hard-coded cap. Fast-forward
  (`miTimeMultiply > 1`) bypasses only the loss comparison and shows `BYPASS`;
  the other warning indicators stay live.
- When `kbProfilingDump` is enabled, CSV sampling continues with the overlay
  hidden and without GPU timestamp support. Its diagnostic-log lifetime spans
  graphics recreation and ends with manager destruction.

## See Also

- Memory (`../Memory/AGENTS.md`) - Allocation tracking
- Game Profile (the game project's own `Source/Profile/AGENTS.md`)
