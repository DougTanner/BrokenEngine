<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T18:29:42.618Z","dependsOn":[],"tier":1} -->
# Correct the CpuStart allocation suppression comment

## Context

The comment in `ProfileManager::CpuStart`
(`Engine/Source/Profile/ProfileManager.cpp:175`) is false. It reads "Exclude
timer-state insertion and resizing from allocation measurements", but the
`ScopedSuppressAllocationTracking` below it excludes nothing from the
measurements. Confirmed in source at commit `16452d7ba`:

- `TrackAllocation` (`Engine/Source/Memory/GlobalAllocator.cpp:5-29`) increments
  `giAllocationsThisFrame` under `kbProfiling` before it checks suppression.
  Suppression only skips the `DEBUG_BREAK` at the end.
- `CpuStart` reads its start sample on line 171, before the `try_emplace` on
  line 178 and the `resize` on line 181. `CpuStop` adds the difference from that
  sample, so a thread's first timer also counts these allocations.

The false comment predates the session that found it, which was correcting
documentation of the same counter and had no source file in scope. Unmet
requirement: `Documents/C++StyleGuide.txt` rule 64, under which every statement
a comment makes must be true of the present code.

## Design

Replace the one comment line with a `// Heap:` comment, the form
`.agents/references/cpp-conventions.md` pairs with
`ScopedSuppressAllocationTracking`. Recommended text:

`// Heap: a thread's first timer inserts and sizes its timer states; the allocation counter still counts this.`

Correcting the comment is recommended over changing the code to match it: the
extra count happens only at a thread's first timer, and
`Engine/Source/Profile/AGENTS.md` `## CPU Timing` already defines the counts as
process-wide samples.

## Critical files

- `Engine/Source/Profile/ProfileManager.cpp`

## In scope

- `ProfileManager::CpuStart`: the comment line directly above
  `ScopedSuppressAllocationTracking suppress;`.

## Out of scope

- Every code token in `CpuStart`, including where the start sample is read, and
  the order of checks in `TrackAllocation`.
- `ProfileManager::CpuStop`, including its similar comment on line 220.
  `Documents/Plans/Engine/RemoveUnusedProfileTimerCode.md` removes the code that
  comment describes.
- Every `AGENTS.md` file.

## Notes

- Tier 1 trigger: a comment-only edit, with no behavior, signature, or invariant
  change. There is no determinism, CRC, serialization, wire, threading, or
  shader exposure, and no live run is needed.
