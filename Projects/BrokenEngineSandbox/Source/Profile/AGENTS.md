# /Projects/BrokenEngineSandbox/Source/Profile/

The game CPU counter and timer rows of the engine-owned `engine::ProfileManager`
(no game GPU timers/counters).

Global: `engine::gpProfileManager` (engine-owned)

## Architecture

Game enums begin at `engine::kEngineCpuCounterCount` /
`engine::kEngineCpuTimerCount` so indices compose into one contiguous space. The
CPU-timer hierarchy mirrors the frame phases (interpolate / post-render /
render) and counters track per-collection populations and rendered subsets.

Overlay screens and their graphs are engine-owned, so this scope holds only the
game counter and timer rows.

## Invariants

- The engine compiles against these game symbols by name: the frame-phase
  timers `kCpuTimerFrameUpdate` (`GameBase.cpp` and `RenderInterpolation.cpp`
  time it; the FPS header derives its CPU fps estimate from it),
  `kCpuTimerFrameInterpolate`, and `kCpuTimerFramePostRender` (`RunFrameTick`
  times both per cell tick, and on the client `RenderInterpolation.cpp` also
  adds to Interpolate), the PostRender timers `kCpuTimerPostRenderCollide`
  (`Collision.cpp` times `Collision::Collide`) and
  `kCpuTimerPostRenderUpdateNavigationQuery` (`NavQuery.cpp` times
  `NavQueryDirection` and the escort route query `NavQueryRoute` and, on the
  server, adds their A* count), `kGameCpuCounterFirst`, the anchor the engine's
  compile-time check uses to pin the start of the game counter range, and
  `kGameCpuCounterCount`, `kGameCpuTimerCount`, `kpGameCpuCounterNames`, and
  `kpGameCpuTimerNames` (`ProfileManager.cpp` sizes the row arrays and reads the
  names). Renaming or removing any of them breaks the engine build.
- Display names live in `static_assert`-guarded name tables in `ProfileRows.h`
  (mirroring the engine convention; the struct rows carry only runtime state).
  Indented strings encode overlay hierarchy; preserve the leading-space
  convention when adding entries.
- The server registers `kCpuTimerPostRenderUpdateNavigationQuery` as a raw CPU
  timer, the only game timer registered that way (the `ProfileManager`
  constructor). Its latch and discard rules are engine-owned
  (`../../../../Engine/Source/Profile/AGENTS.md` `## CPU Timing`); the
  load/reset discard is in `../../../../Engine/Source/File/AGENTS.md`
  `## Grid Saves`.

## See Also
- Engine profiling base: `../../../../Engine/Source/Profile/AGENTS.md`
