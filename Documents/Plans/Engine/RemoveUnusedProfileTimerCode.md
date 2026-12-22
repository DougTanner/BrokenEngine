<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:22:05.883Z","dependsOn":[],"tier":2} -->
# Remove Unused Timer Ids and the Unreachable CpuStop Fallback

## Context

Dead code in the profile manager, confirmed in source at commit `b075d5fad`. It
predates the session that found it.

- **Three timer ids that nothing records.**
  `Engine/Source/Profile/ProfileManager.h` declares
  `kCpuTimerReduceInputLagFence` (line 117), `kBootTimerWaitForTexturesFile`
  (line 304), and `kModelTexturesGeneration` (line 316). A search of the
  checkout, projects included, finds each name only at its declaration. The CPU
  timer still appears as a row that is always zero in the `query_profile` result
  (`Engine/Source/Agent/AgentCommandsClientGeneric.cpp:1003-1018`) and in the
  CSV dump.
- **A fallback that cannot help.** For a same-thread stop,
  `ProfileManager::CpuStop` (`Engine/Source/Profile/ProfileManager.cpp:217-224`)
  inserts and resizes the thread's timer states. `CpuStart` (lines 178-186)
  already did both on that thread before recording the start time, the timer
  count is fixed at construction, and nothing shrinks or erases the states. A
  state created here has no start time, so the assertion on line 225 would fail
  anyway.

Unmet requirement: root `AGENTS.md` `## Directives` (YAGNI, minimum sufficient
change) and the rule against unreachable fallbacks in
`.agents/references/cpp-conventions.md`.

## Design

- Search the checkout for the three names again, including ignored directories.
  If a use has appeared, stop and report it. Otherwise delete each enumerator
  together with its name-table entry: `"Reduce input lag fence"`,
  `"    Wait for textures file"`, and `"      Pbr textures"`. Game timer ids
  start at `kEngineCpuTimerCount`, so they shift without an edit.
- In the same-thread branch of `CpuStop`, replace the insertion and resize with
  a checked `.at()` lookup of the current thread's states and of the timer. Keep
  the assertion that the timer is running.

## Critical files

- `Engine/Source/Profile/ProfileManager.h`
- `Engine/Source/Profile/ProfileManager.cpp`

## In scope

- The three enumerators in `EngineCpuTimers` and `BootTimers`, and their entries
  in `kpEngineCpuTimerNames` and `kpBootTimerNames`.
- `ProfileManager::CpuStop`: the same-thread `else` branch.

## Out of scope

- `CpuStart`, the cross-thread branch, and the smoothing code in `CpuStop`.
- Every other timer, counter, and name-table entry.

## Acceptance criteria

- None of the three enumerators or their names remains in C++ source.
- `CpuStop` never inserts or resizes timer state, and a same-thread stop without
  a running timer still fails.
- ModelViewer and the BrokenEngineSandbox client and server compile, which also
  checks the name-table size assertions.

## Notes

- Tier 2: it removes public enumerators and one row from the `query_profile`
  output, which Tier 1 excludes. CPU timer indices after the removed one shift
  by one. The lock around the timer state is unchanged, and there is no
  determinism, CRC, wire, serialization, or shader exposure.
