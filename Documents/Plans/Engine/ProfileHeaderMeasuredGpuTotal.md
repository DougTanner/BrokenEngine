<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:21:59.515Z","dependsOn":[],"tier":2} -->
# Count All Measured GPU Work in the Profile Header

## Context

`FormatFramesPerSecondHeader`
(`Engine/Source/Profile/ProfileScreens.cpp:215-250`) computes its GPU FPS by
adding the smoothed times of `kGpuTimerGlobal`, `kGpuTimerMain`, and
`kGpuTimerImage` (line 233). Confirmed in source at commit `b075d5fad`; the
defects predate the session that found them:

- **Old values while only UI is submitted.** Behind an opaque map, or without a
  renderable world basis, `Engine/Source/GameBase.cpp:856-864` submits UI only.
  `ProfileManager::GpuRead` (`Engine/Source/Profile/ProfileManager.cpp:416-417`)
  then reads from `kGpuTimerUiRender` onward, so the three world timers receive
  no samples and keep their last average. The header shows the old world GPU FPS
  for as long as the map is open.
- **Measured UI work is left out.** On world frames `kGpuTimerUiRender` is a
  separate root that starts after the main command buffer ends, and it contains
  the HDR resolve
  (`Engine/Source/Graphics/Managers/ImGuiManager.cpp:652-727`). The header does
  not count it, so it shows a higher GPU FPS than was measured.
- **Missing parenthesis.** Both CPU branches append a trailing `", "`, and only
  the GPU branch closes the parenthesis. When there is no GPU time, for example
  without timestamp support, the header reads
  `(Cpu: 200 fps,    Frame updates:`.

Unmet requirement: `Engine/Source/Profile/AGENTS.md` `## GPU Timing` says that
coverage belongs to the source submission and that measured totals add the
non-overlapping roots. `GpuDiagnosticSample::RootMicroseconds`
(`ProfileManager.cpp:479-496`) already computes that total for both kinds of
submission.

## Design

- Add one client-only `common::Smoothed<int64_t>` member for the GPU total to
  `ProfileManager`, beside the public `mpGpuTimers`.
- In `GpuRead`, after the query loop and outside the `kbProfilingFrameSpike`
  block, assign `sample.RootMicroseconds()` to it when it has a value. An
  unavailable total adds no sample.
- In `UpdateProfileText`, call its `Update()` next to the loop that updates
  `mpGpuTimers`.
- In the header, use its `mSmoothedValue` in place of the three-timer sum. End
  the CPU text without a separator, append `", Gpu: <n> fps"` only when the
  total is positive, and always append `")"`.

While only UI is submitted, the header then shows the GPU FPS of the UI work.

## Critical files

- `Engine/Source/Profile/ProfileManager.h`
- `Engine/Source/Profile/ProfileManager.cpp`
- `Engine/Source/Profile/ProfileScreens.cpp`

## In scope

- `ProfileManager`: the new member, its assignment in `GpuRead`, and its update
  in `UpdateProfileText`.
- `FormatFramesPerSecondHeader`: the CPU and GPU FPS text (lines 221-239).

## Out of scope

- The individual GPU rows, their histories, and `RootMicroseconds` itself.
- GPU anomaly detection, the stall timeline, and the CSV dump.
- Query recording and submission coverage.

## Acceptance criteria

- The header's GPU FPS comes from the smoothed `RootMicroseconds` total, for
  world and UI-only submissions, in Debug and Profile builds.
- The parenthesis closes in all four combinations of the CPU and GPU branches.
- The BrokenEngineSandbox client and server and ModelViewer compile.

## Notes

- Tier 2: runtime behavior in one subsystem. Client-only diagnostics; no
  determinism, CRC, wire, serialization, threading, or shader change.
- The supplied evidence records no live reproduction. If the header is checked
  on screen, use `.agents/references/visual-verification.md`: show the CPU or
  GPU profile screen, open the map until it is opaque, and see that the GPU FPS
  moves to the UI-only value.
