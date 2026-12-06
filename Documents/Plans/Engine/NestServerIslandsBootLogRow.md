<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T18:20:30.287Z","dependsOn":[],"tier":2} -->
# Nest the server Islands boot-log row under Total

## Context

`ProfileManager::BootLog` (`Engine/Source/Profile/ProfileManager.cpp`) prints
every boot timer above its threshold in `BootTimers` enum order, labelled by
`kpBootTimerNames` (`Engine/Source/Profile/ProfileManager.h`). The label's
leading spaces express nesting: a row indented deeper than the row above it
reads as a child of that row.

`kBootTimerIslands` is the only boot timer that runs only on the server: its one
use is `ScopedBootTimer scopedTimer(kBootTimerIslands)` inside the `BT_SERVER`
block of `IslandTerrain::WaitForElevationMaps`
(`Engine/Source/Frame/IslandTerrain.cpp`), timing the NavContour build. Its
enumerator sits outside both `BT_CLIENT` blocks of `BootTimers`, between the
client-only Vulkan child rows (`kBootTimerBufferManager`) and
`kBootTimerTextureManager`, and its label is `"      Islands"` (six spaces), the
Vulkan-child depth.

On the server the `BT_CLIENT` rows do not exist, so the enum reduces to
`kBootTimerTotal`, `kBootTimerWaitForDataFile`, `kBootTimerIslands`, and the log
prints `"      Islands"` directly below `"    Wait for data file"`, nesting it as
a child of that wait. That nesting is false: in the server branch of
`MainThread` (`Engine/Source/Main.cpp`), `HandleEagerLoadCompletion()` runs
before `IslandTerrain` is constructed and
`gpIslandTerrain->WaitForElevationMaps(game::kNavigationGraphSpecs)` is called.
The data-file wait (`kBootTimerWaitForDataFile`, started and stopped in
`PackChunks::GetEagerChunkMap`, `Engine/Source/File/PackChunks.cpp`) has
therefore ended before the Islands timer starts. The Islands work is a direct
child of `Total`, a sibling of the data-file wait. The server log has no
`Vulkan` row for the current six-space depth to sit under either.

This is a pre-existing defect: the `"      Islands"` label and the enumerator
position predate the change that re-nested the client's `Pbr textures` and
`Render present` rows, which left this server-only row untouched because fixing
it changes server boot-log output and needs a placement choice.

## Design

Make the server log show `Islands` at the depth of a direct child of `Total`
(four spaces, matching `"    Wait for data file"`), keeping the enum and the
name table in the same order so the existing `static_assert` on
`kpBootTimerNames` still holds.

Placement is the one choice. Options:

- A — move `kBootTimerIslands` to directly after `kBootTimerWaitForDataFile`,
  wrapped in `#if defined(BT_SERVER)`, with its label `"    Islands"` moved to
  the matching position in `kpBootTimerNames`. The row then sits where the
  server runs it, and the client, which never starts this timer, no longer
  carries an unused row between its Vulkan and TextureManager rows. Its one use
  is already inside a `BT_SERVER` block, so the guard breaks no client code.
- B — keep the enumerator where it is and change only the label to
  `"    Islands"`. Smallest diff, but the row stays declared among client-only
  Vulkan children, where a reader of the header still sees it misplaced.

The author recommends A: the enum is the boot log's nesting map, and A makes
that map match the server's actual boot order at a cost of a few moved lines.
The executing session may take B instead if it judges the move unwarranted.

## Critical files

- `Engine/Source/Profile/ProfileManager.h` — `BootTimers` and
  `kpBootTimerNames`.
- `Engine/Source/Frame/IslandTerrain.cpp` — `WaitForElevationMaps`, the only
  `kBootTimerIslands` user (read only, for confirmation).
- `Engine/Source/Main.cpp` — server boot order in `MainThread` (read only).
- `Engine/Source/File/PackChunks.cpp` — `GetEagerChunkMap`, the data-file wait
  timer (read only).

## In scope

- The `kBootTimerIslands` enumerator's position and preprocessor guard in
  `BootTimers`, and its label and position in `kpBootTimerNames`, in
  `Engine/Source/Profile/ProfileManager.h`.

## Out of scope

- Any other boot timer's enumerator, label, indentation, or position, including
  every client row.
- Where or what `kBootTimerIslands` times in `WaitForElevationMaps`, the server
  boot order in `Main.cpp`, and `PackChunks::GetEagerChunkMap`.
- `ProfileManager::BootLog`'s threshold, log level, and formatting.
- Adding new boot timers or renaming `kBootTimerIslands`.

## Risk triggers and invariants

- Tier 2: one subsystem's runtime behavior (Profile's server boot-log output).
  No determinism/CRC, wire, serialization, save/replay, threading, or trust
  surface is touched; boot timer indices index only `ProfileManager`'s own
  in-process array.
- `kpBootTimerNames` stays one entry per `BootTimers` enumerator in order for
  both the client and the server build; the existing `static_assert` enforces
  the count.
- Both the client and the server build must compile (`/compile`).

## Acceptance criteria

- A server boot log (profiling build, debug log level, NavContour build above
  the `BootLog` threshold) prints the `Islands` row with the same four-space
  indent as `Wait for data file`, so it no longer nests under that wait.
- The client boot log's rows and indentation are unchanged.
- Both the client and the server of BrokenEngineSandbox build.

The supplied evidence records no harness setup that produced the server boot
log; `MainThread` calls `gpProfileManager->BootLog()` once boot completes,
before the main loop, so a plain `/agent-harness` server launch in a build with
`kbProfiling` on (`Engine/Source/EngineSwitches.h`) is expected to print it.

## Notes

- Origin: a code-review residual noting the server-only `Islands` row is
  indented under `Vulkan`, which the server log lacks, and the preparation note
  that the Islands timer runs after the data-file wait ends yet its row shows
  under that wait.
