<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T22:04:15.759Z","dependsOn":[],"tier":2} -->
# Remove the camera's unused previous cell loaded area

## Context

`CameraBase::mbPreviousCellLoadedAreaValid` (`Engine/Source/Graphics/CameraBase.h`
line 99) is never set to true. Its only writes are the `false` initializer and
two `= false` assignments in `Engine/Source/Graphics/CameraBase.cpp`:
`ClearCellLoadedArea` (line 168) and the visible-area update (line 793).
`mf4PreviousCellLoadedArea` (`CameraBase.h` line 98) never receives a computed
area either: its only write is the shift in `ShiftToRenderedCell`
(`CameraBase.cpp` line 402). Every reader is therefore dead:

- the `if (gpCamera->mbPreviousCellLoadedAreaValid)` block in
  `ClientSessionRuntime::UpdateDesiredCoordinates`
  (`Engine/Source/Network/Client/ClientSessionRuntime.cpp` lines 772-783);
- the last clause of `bInLoadedArea` in `WrecksPostRender::Destroy`
  (`Projects/BrokenEngineSandbox/Source/Frame/Collections/Wrecks/Wrecks.cpp`
  line 84).

Root cause, confirmed from history: commit `81c17f92c` removed the only
`= true` write and left the readers behind. The removal was deliberate:

- Before it, the cell loaded area followed the camera, and a camera jump copied
  the departure area so that its cells stayed subscribed. The commit made the
  area follow a subscription center instead, and its message says to "keep cell
  subscriptions anchored to the focused fleet's Flagship only".
- The same edit replaced the conditional set and clear with one unconditional
  `mbPreviousCellLoadedAreaValid = false`.
- The same commit replaced the description of the departure copy in
  `Engine/Source/Graphics/AGENTS.md` with "`mbPreviousCellLoadedAreaValid`
  stays clear".

A camera jump no longer moves the cell loaded area, so there is no departure
area to keep. Cells that stop being desired are still held for
`kStickySubscriptionDuration` through `mUnwantedTimestamps`.

These descriptions still present the old behavior as live:

- `Engine/Source/Network/Client/AGENTS.md` `## Overview` (lines 11-13);
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/AGENTS.md`,
  the bullet starting "Its PostRender Destroy marks" (lines 79-85);
- the comment above `WrecksPostRender::Destroy` in `Wrecks.h` (lines 39-40), and
  the one inside its definition in `Wrecks.cpp` (lines 82-83);
- the comment in `ClientSessionRuntime::ComputeActiveSet` (lines 938-939), which
  says the area is "centred on the destination during a camera jump". It is
  centered on the subscription center.

## Design

Recommended: delete both members and all code that reads or writes them, and
correct the descriptions in the same change. Restoring the write is not
recommended, because it would bring back the camera-following subscriptions that
`81c17f92c` replaced.

## Critical files

- `Engine/Source/Graphics/CameraBase.h`
- `Engine/Source/Graphics/CameraBase.cpp`
- `Engine/Source/Graphics/AGENTS.md`
- `Engine/Source/Network/Client/ClientSessionRuntime.cpp`
- `Engine/Source/Network/Client/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Wrecks/Wrecks.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Wrecks/Wrecks.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/AGENTS.md`

## In scope

- `CameraBase.h`: the members `mf4PreviousCellLoadedArea` and
  `mbPreviousCellLoadedAreaValid`.
- `CameraBase.cpp`: the two `mbPreviousCellLoadedAreaValid = false` assignments
  and the `ShiftArea(mf4PreviousCellLoadedArea, ...)` call.
- `ClientSessionRuntime.cpp`: the dead block and its comment in
  `UpdateDesiredCoordinates`, and the camera-jump wording in the
  `ComputeActiveSet` comment.
- `Wrecks.cpp`: the last clause of `bInLoadedArea` and the "previous area"
  wording in the comment above it.
- `Wrecks.h`: the previous-area wording in the comment above
  `WrecksPostRender::Destroy`.
- The previous-area wording in the three `AGENTS.md` files listed above.

## Out of scope

- `mf4CellLoadedArea`, `mOptionalSubscriptionCenter`, `ClearCellLoadedArea`, and
  the camera jump itself.
- Which cells are subscribed, how long unwanted cells are held, and which wrecks
  are removed.
- The primary-cell exception that the wreck removal descriptions leave out,
  which `Documents/Plans/Game/WreckRemovalPrimaryCellWording.md` covers.

## Acceptance criteria

1. No source file or `AGENTS.md` names `mf4PreviousCellLoadedArea` or
   `mbPreviousCellLoadedAreaValid`, or describes a previous cell loaded area.
2. The conditions that remain in `UpdateDesiredCoordinates` and
   `WrecksPostRender::Destroy` are otherwise unchanged.
3. The BrokenEngineSandbox client and ModelViewer, which both compile
   `CameraBase`, build without errors.

## Notes

- Tier 2 trigger: behavior is unchanged, but the change removes public members
  of an engine class that engine networking and game code read, which is not the
  local work Tier 1 covers.
- It is not Tier 3: the deleted code never runs, and all of it is client-only.
  Determinism, CRC, wire, serialization, replay, and threading are unaffected.
- No live `/agent-harness` run is needed; the diff and the builds settle the
  change.
