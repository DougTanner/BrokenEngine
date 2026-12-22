<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:21:56.513Z","dependsOn":[],"tier":2} -->
# Balance the CPU Timers Around Vulkan Submission and Presentation

## Context

Two defects in how Graphics uses the CPU timers, confirmed in source at commit
`b075d5fad`. Both predate the session that found them.

**A device or surface loss leaves a timer running.** `Graphics::PresentAcquire`
(`Engine/Source/Graphics/Graphics.cpp:409-414`) starts
`kCpuTimerWaitPresentFuture`, waits for the presentation worker, and stops the
timer. `SwapchainManager::PresentToQueue` runs on that worker and passes the
`vkQueuePresentKHR` result to `CHECK_VK`
(`Engine/Source/Graphics/Managers/SwapchainManager.cpp:646`), which throws
`std::system_error` for `VK_ERROR_DEVICE_LOST` and `VK_ERROR_SURFACE_LOST_KHR`
(`Engine/Source/Graphics/GraphicsUtils.cpp:46-51`).
`PersistentWorker::Wait` rethrows it on the main thread
(`Common/Threading/PersistentWorker.cpp:55-59`), so the stop at line 414 is
skipped. `Engine/Source/Main.cpp:467-478` catches the exception and recreates
`Graphics`, but the profile manager and its per-thread timer state survive. The
next `CpuStart` for that timer on the main thread fails the assertion at
`Engine/Source/Profile/ProfileManager.cpp:185`, whose exception is not a
`std::system_error`, so the client ends. Release has no profiling and is
unaffected; Debug and Profile are.

`Engine/Source/Graphics/Managers/CommandBufferManager.cpp` has the same defect
at its two manual pairs around `CHECK_VK(vkQueueSubmit(...))`:

- `SubmitMainToQueue` (lines 152-157) runs on the main thread, so a device loss
  there leaves `kCpuTimerSubmitImage` running and fails the same assertion.
- `SubmitGlobalToQueue` (lines 107-109) runs on a worker that recovery
  replaces, so `kCpuTimerSubmitGlobal` fails only if the new worker is given the
  old thread id.

The Vulkan 1.2.198 registry lists `VK_ERROR_DEVICE_LOST` for both calls and
`VK_ERROR_SURFACE_LOST_KHR` for `vkQueuePresentKHR`
(<https://raw.githubusercontent.com/KhronosGroup/Vulkan-Docs/v1.2.198/xml/vk.xml>,
lines 8212 and 9225).

Unmet requirement: device or surface loss recreates `Graphics` in place and
rendering resumes (`Engine/Source/AGENTS.md` `## Startup and Main Loop`).

**The presentation timer is sampled at the wrong time.**
`SwapchainManager.cpp:637` stops `kCpuTimerPresent` with the default mode, but
the call completes on the worker while the main thread runs
`UpdateProfileText` (`Graphics.cpp:405`), before the join at line 412. When one
presentation finishes after that smoothing and the next finishes before it, the
timer records an empty sample and then two calls added together.

Unmet requirement: timers that complete outside the once-per-frame cadence
request latch-at-stop (`Engine/Source/Profile/AGENTS.md` `## CPU Timing`).

## Design

- Replace each of the three manual start/stop pairs with a `ScopedCpuProfile`
  in a block that covers the same statements. Its destructor stops the timer
  when an exception passes through. In `PresentAcquire`, declare it before the
  existing `ScopedSlowOperation`, in the same block.
- Pass `CpuStopFlags::kSmoothNow` to the `kCpuTimerPresent` stop. Its manual
  pair stays: it closes before `CHECK_VK` and cannot be skipped by the throw.

## Critical files

- `Engine/Source/Graphics/Graphics.cpp`
- `Engine/Source/Graphics/Managers/CommandBufferManager.cpp`
- `Engine/Source/Graphics/Managers/SwapchainManager.cpp`

## In scope

- `Graphics::PresentAcquire`: the `kCpuTimerWaitPresentFuture` pair.
- `CommandBufferManager::SubmitGlobalToQueue`: the `kCpuTimerSubmitGlobal` pair.
- `CommandBufferManager::SubmitMainToQueue`: the `kCpuTimerSubmitImage` pair.
- `SwapchainManager::PresentToQueue`: the flag on the `kCpuTimerPresent` stop.

## Out of scope

- `ProfileManager`, `ScopedCpuProfile`, and the recovery code in `Main.cpp`.
- Every other timer, including the cross-thread `kCpuTimerAcquireToGlobal`.
- Submission order, fences, semaphores, and worker synchronization.

## Acceptance criteria

- No exception thrown by the presentation wait or by either queue submission
  can leave its CPU timer running.
- The `kCpuTimerPresent` stop requests `kSmoothNow`.
- The BrokenEngineSandbox client and ModelViewer compile.

## Notes

- Tier 2: runtime behavior in one subsystem. No synchronization, determinism,
  CRC, wire, serialization, or shader change.
- The loss path was proven by reading the code. The supplied evidence records no
  live reproduction, and the diff settles the criteria.
