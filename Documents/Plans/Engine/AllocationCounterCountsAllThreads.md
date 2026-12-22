<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T18:02:52.925Z","dependsOn":[],"tier":1} -->
# Correct which allocations the profiling counter counts

## Context

An architecture review of `Engine/Source/Memory` found one false statement in
that directory's `AGENTS.md`. It predates the review, which changed no files.

The `## Architecture Notes` bullet at lines 43-47 says only threads with an
initialized `common::gpThreadLocal` "participate in tracking" and that other
threads "are naturally excluded". That is true only of the `DEBUG_BREAK`
tripwire. `TrackAllocation` (`Engine/Source/Memory/GlobalAllocator.cpp:5-29`)
increments `giAllocationsThisFrame` first, under `kbProfiling`, and only then
returns early when tracking is not ready, when `gpThreadLocal` is null, or when
allocation tracking is suppressed. So the profiling counter includes allocations
from every thread, suppressed ones too.

`Engine/Source/Profile/AGENTS.md` `## CPU Timing` (lines 25-26) already says
allocation counts are process-wide samples, which agrees with the code. The code
and that file are trusted; only the Memory text is wrong. A reader who believes
it could wrongly rule out operating system, third-party, or suppressed
allocations when explaining a timer's allocation count.

## Design

Rewrite the lines 43-47 bullet in place; add no new bullet. It should say:

- With `kbProfiling`, every hooked `new` increments the counter, whatever the
  main-loop enable flag, `gpThreadLocal`, or suppression; what the samples mean
  belongs to `../Profile/AGENTS.md`.
- Only the `DEBUG_BREAK` tripwire needs an initialized `gpThreadLocal`. Keep the
  existing facts about engine worker threads, operating system and third-party
  threads, `std::async` tasks, and the DxDiag task, worded as tripwire
  participation.

The neighboring bullets on the independent gates and on thread-local suppression
are correct and stay as they are.

## Critical files

- `Engine/Source/Memory/AGENTS.md`

## In scope

- `Engine/Source/Memory/AGENTS.md` `## Architecture Notes`: the bullet that
  begins "Only threads with an initialized `common::gpThreadLocal`".

## Out of scope

- Every other bullet of that file, and `Engine/Source/Profile/AGENTS.md`.
- Any code change, including the order of checks in `TrackAllocation`.

## Acceptance criteria

- The bullet states that the counter includes every hooked `new` under
  `kbProfiling`, regardless of the enable flag, `gpThreadLocal`, or suppression.
- The bullet limits the `gpThreadLocal` requirement to the `DEBUG_BREAK`
  tripwire and names `../Profile/AGENTS.md` as the owner of the sample meaning.

## Notes

- Tier 1 trigger: documentation only, with no behavior, signature, or invariant
  change. No build or live run is needed.
