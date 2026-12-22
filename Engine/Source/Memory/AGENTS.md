# `/Engine/Source/Memory/` - Global Allocator & Allocation Tracking

## Overview

Overrides the global C++ `operator new`/`delete` to route through mimalloc (or
optionally the CRT debug heap) and hooks every `new` for allocation tracking
(`GlobalAllocator.{h,cpp}`). No class or `gp*` singleton — free functions and
operator overloads only; shared by client and server.

## Architecture Notes

- Only the C++ operators live here; the C-level `malloc`/`free` family is
  overridden by `<mimalloc-override.h>` in `Common/ExternalHeaders.h`
  (`BT_ENGINE`-gated). Tools builds (DataPacker) compile neither, so they keep
  the default allocator and suppression is inert there.
- The non-debug-heap operator block is a hand-maintained fork of
  `ThirdParty/mimalloc/include/mimalloc-new-delete.h` with `TrackAllocation()`
  injected (the stock header has no hook point) — diff against the stock header
  on each mimalloc upgrade.
- mimalloc's own process init reserves and commits an executable-selected arena
  up front, before any C++ static. Each executable compiles
  `Engine/Source/Memory/Mimalloc.cpp` with its startup default;
  the consuming project's build documentation owns the value. The engine static
  initializer reads the effective reserve option, including upstream environment
  overrides, and verifies that mimalloc's reserved and committed totals cover it
  and turns purge off before `main()`. With purge off, mimalloc never decommits
  freed pages back to Windows, so nothing is recommitted during gameplay,
  committed memory never drops below the up-front arena, and touched pages stay
  committed. If the OS refuses the reserve, startup logs a warning and continues
  on on-demand arenas. The eager arena is not a process-memory limit.
  `ENABLE_CRT_DEBUG_HEAP` is a compile-time alternative
  routing through the CRT debug heap for leak detection.
- Counter and debug break are independently gated. The main-loop enable flag and
  the per-frame counter are both atomic-relaxed (main thread toggles the flag
  while allocating threads read it; relaxed suffices — tracking is a best-effort
  tripwire, not a synchronization point); the counter compiles out unless
  `kbProfiling`; its per-frame reset and consumption belong to the Profile
  subsystem (`../Profile/AGENTS.md`). The `DEBUG_BREAK` tripwire works even when
  profiling is disabled. Deletes are never tracked.
- RAII suppression is thread-local — other threads still trip. The suppression
  counter and RAII type live in `../../../Common/AllocationTracking.h` so
  common-layer code can use them; only the allocator here reads the counter.
- With `kbProfiling`, the per-frame counter includes every hooked `new` on any
  thread, whatever the enable flag, `common::gpThreadLocal`, or suppression;
  `../Profile/AGENTS.md` owns what its samples mean. Only the `DEBUG_BREAK`
  tripwire needs an initialized `gpThreadLocal`, so engine threads,
  `std::async` tasks included, can trip it, while OS and third-party threads,
  which never construct one, cannot.
- Debug builds route mimalloc output to VS Output; all builds hook `SIGABRT`
  into `engine::HandleException` so an `abort()` — including a terminate from a
  thread outside `MainThread`'s try/catch — still writes a crash report.
  Debug-build shutdown reports mimalloc's page-committed peak and arena counts,
  and trips `DEBUG_BREAK` if the arena count grew past its post-reserve
  baseline (arena undersized or reserve failed).

The main-loop allocation boundary is defined at the Engine Source hub.
