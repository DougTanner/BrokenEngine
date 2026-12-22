<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:22:05.883Z","dependsOn":[],"tier":2} -->
# Remove Unused Timer Ids and the Unreachable CpuStop Fallback

## Context

Dead code in the profile manager and the game's timer rows, confirmed in source
at commit `b075d5fad`, and at `6e422f20b` for the game timer. It predates the
sessions that found it.

- **Three engine timer ids that nothing records.**
  `Engine/Source/Profile/ProfileManager.h` declares
  `kCpuTimerReduceInputLagFence` (line 117), `kBootTimerWaitForTexturesFile`
  (line 304), and `kModelTexturesGeneration` (line 316). A search of the
  checkout, projects included, finds each name only at its declaration. The CPU
  timer still appears as a row that is always zero in the `query_profile` result
  (`Engine/Source/Agent/AgentCommandsClientGeneric.cpp:1003-1018`) and in the
  CSV dump.
- **One game timer id that nothing records.**
  `Projects/BrokenEngineSandbox/Source/Profile/ProfileRows.h` declares
  `kCpuTimerRenderFightersAnimate` (line 51) with the name `"        Animate"`
  (line 99). Fighter rendering records only its parent,
  `kCpuTimerRenderFighters`
  (`Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/FightersRender.cpp:136`
  and `:175`), and Git history shows no recording site under this name or its
  earlier Spaceships name, so no measurement was lost. The row is always zero in
  the CSV dump and in `query_profile` on both client and server.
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

- Search the checkout for the four names again, including ignored directories.
  If a use has appeared, stop and report it. Otherwise delete each enumerator
  together with its name-table entry: `"Reduce input lag fence"`,
  `"    Wait for textures file"`, `"      Pbr textures"`, and the game table's
  `"        Animate"`. Game timer ids start at `kEngineCpuTimerCount`, so they
  shift without an edit.
- In the same-thread branch of `CpuStop`, replace the insertion and resize with
  a checked `.at()` lookup of the current thread's states and of the timer. Keep
  the assertion that the timer is running.

## Critical files

- `Engine/Source/Profile/ProfileManager.h`
- `Engine/Source/Profile/ProfileManager.cpp`
- `Projects/BrokenEngineSandbox/Source/Profile/ProfileRows.h`

## In scope

- The three enumerators in `EngineCpuTimers` and `BootTimers`, and their entries
  in `kpEngineCpuTimerNames` and `kpBootTimerNames`.
- `kCpuTimerRenderFightersAnimate` in `GameCpuTimers`, and its entry in
  `kpGameCpuTimerNames`.
- `ProfileManager::CpuStop`: the same-thread `else` branch.

## Out of scope

- `CpuStart`, the cross-thread branch, and the smoothing code in `CpuStop`.
- Every timer, counter, and name-table entry that `## In scope` does not name,
  including the Fighters and Battleships render timers.

## Acceptance criteria

- None of the four enumerators or their name-table entries remains in C++
  source.
- `CpuStop` never inserts or resizes timer state, and a same-thread stop without
  a running timer still fails.
- ModelViewer and the BrokenEngineSandbox client and server compile, which also
  checks the name-table size assertions.

## Notes

- Tier 2: it removes public enumerators and two rows from the `query_profile`
  output, which Tier 1 excludes. CPU timer indices after each removed row shift
  down; no code reads a CPU timer by a fixed number. The lock around the timer
  state is unchanged, and there is no determinism, CRC, wire, serialization, or
  shader exposure.
