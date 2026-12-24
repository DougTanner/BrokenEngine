<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T01:54:56.240Z","dependsOn":[],"tier":2} -->
# Keep every active client cell drawable

## Context

`GameBase::mActiveCoordinates` on the client lists the cells to draw.
`ClientSessionRuntime::ComputeActiveSet`
(`Engine/Source/Network/Client/ClientSessionRuntime.cpp:884`) adds an in-game
cell only when its snapshot ring holds a frame (`iSnapshotCount > 0`). Two
resets then empty the rings and leave the list as it was, so the render code
checks each listed cell again for a missing cell or an empty ring.

**Root cause.** `Cell::ResetClientState` (`Engine/Source/GameBase.h:142`) is the
only code that sets a live cell's `iSnapshotCount` to zero, and it has two
callers:

- `ClientSessionBase::ResetCoordinateStatesForResynchronization`
  (`Engine/Source/Network/Client/ClientSessionBase.cpp:53`). With the current
  switches (`kbDesynchronizationRecovery` on, `kbDesynchronizationDebugFrames`
  off, `Engine/Source/EngineSwitches.h`), `ClientSessionBase::Reconcile` reaches
  it through `ClientDesyncCore::OnDesyncDetected` and `RecoverFromDesync`.
  `Reconcile` runs after `PrepareActiveSet` in `GameBase::ClientUpdate`, so the
  next `Render` sees listed cells with empty rings.
- `ClientSessionBase::OnRuntimeDisconnected` (`ClientSessionBase.cpp:71`),
  called only by `ClientSessionRuntime::Disconnect`. A client that leaves a game
  gets there from `GameBase::ChangeFrameToMainMenu`, which then has
  `CreateNewFrame` clear every cell, so the reset does nothing useful. The other
  callers are a failed or rejected connection (`ClientSessionRuntime.cpp:337`,
  `:429`, `:434`), which happen while the client is still on the main menu.
  There the reset empties the menu's own origin cell, which is not a network
  cell.

**Visible effect of the second caller.** Nothing refills the menu cell. The menu
branch of `ComputeActiveSet` lists it without looking at its ring, and only the
next `CreateNewFrame` builds a new one. Until then `Render` adds no island cell,
`mRenderInterpolates` stays empty, and `RenderFrameMain`
(`Engine/Source/Graphics/Render/MainUniforms.cpp:270`) draws no water. The menu
background therefore loses its water and island after a failed connection. This
was established by reading the code; no run has observed it.

**Why the two resets are the whole problem.** Reconciliation always leaves at
least one frame in a ring: `ComputeRetention`
(`Engine/Source/Network/Client/ReconcileReplay.h:57`) advances the head to at
most the confirmed frame, which is inside the ring, and the other layouts take
their count from `iReplayStackCount`, which `ResetReplayBase` starts at one.
Code that erases cells runs before `ComputeActiveSet` in the same update
(`UnsubscribeStaleCoordinates`, `ResetSessionForServerLoad`) or creates the cell
it lists (`ChangeFrameToMainMenu`). While a desync stall skips
`ComputeActiveSet`, `UnsubscribeStaleCoordinates` is skipped too, and a server
load or disconnect ends the stall through `ClientDesyncCore::Reset`. On the main
menu `mClientGridCoordinate` is the origin, the one cell that exists.

## Design

Recommended: fix the two resets so that, whenever `Render` runs, every
coordinate in `mActiveCoordinates` has a cell with at least one snapshot. Then
delete the checks that rule makes useless.

1. In `ResetCoordinateStatesForResynchronization`, clear
   `game::gpGame->mActiveCoordinates` where the rings are emptied.
2. In `OnRuntimeDisconnected`, delete the loop that resets the cells. Keep the
   reconciler and desync core resets. The menu cell then survives a failed
   connection and its background keeps drawing. Listing the menu cell only when
   it has a snapshot was considered and rejected: the menu background would stay
   missing.
3. State the rule in the existing `mActiveCoordinates` comment in `GameBase.h`,
   as a client-only guarantee.
4. In `GameBase::SelectRenderCamera`, when the client's cell is not renderable,
   take the first active coordinate if there is one, without checking it.
   A camera cell is then always available when the active list is not empty, and
   `UpdateRenderInterpolation` returns early when it is empty. Remove
   `rbHaveRenderableCamera` and the matching parameter, its conditions, and the
   comments about a frame with active cells but no renderable camera.
5. Delete the checks listed in `## In scope`, reading the cell with `mCells.at`
   where the lookup is still needed.

An empty active list already takes the early return in
`UpdateRenderInterpolation`. That path clears `mRenderInterpolates`, holds the
camera, and gives the same Observer mode result as today's frame whose rings are
all empty.

One difference is accepted, and only with the manual diagnostic switch
`kbDesynchronizationDebugFrames` on: if the update buffer fills during a desync
stall, the world stays undrawn until the stall ends, even when new full states
arrive first. `ClientDesyncCore::kDesyncDebugTimeout` bounds that wait.

## Critical files

- `Engine/Source/Network/Client/ClientSessionBase.cpp`
- `Engine/Source/RenderInterpolation.cpp`
- `Engine/Source/RenderInterpolation.h`
- `Engine/Source/GameBase.cpp`
- `Engine/Source/GameBase.h`

## In scope

- `ClientSessionBase.cpp`: `ResetCoordinateStatesForResynchronization` and
  `OnRuntimeDisconnected`.
- `GameBase.h`: the `mActiveCoordinates` comment and the `SelectRenderCamera`
  declaration.
- `GameBase.cpp`: `SelectRenderCamera`, and in `Render` its call, the
  `bHaveRenderableCamera` uses, and the missing-cell and empty-ring check in the
  island cell loop (`:817`) with the comment above that loop.
- `RenderInterpolation.h` and `.cpp`: `UpdateRenderInterpolation` only:
  - the `bHaveRenderableCamera` parameter and its conditions;
  - in the Observer loop, the missing-cell check (`:132`) and the
    `iSnapshotCount == 0` check (`:137`);
  - the `IsCoordinateRenderable` half of the erase condition (`:164`);
  - the empty-ring skip and its comment (`:286`).

## Out of scope

- The Observer loop's `iConfirmedTick < 0` check and subscription check, and the
  same two checks in `Render`. A local frame can be active before its first full
  state.
- `GameBase::IsCoordinateRenderable` for the client's own cell, which can be
  absent from the active list.
- Empty-ring checks in loops over `mCells`, such as the audio cell search in
  `Main.cpp` and the HUD. A cell still has an empty ring after a
  resynchronization until its full state arrives.
- `ComputeActiveSet`, the server's active set, reconciliation, and the desync
  stall itself.
- `Cell::ResetClientState` and the packets a resynchronization sends.

## Risk and invariants

Tier 2. The trigger is scoped runtime behavior in the client's drawing of active
cells: the main menu after a failed connection. No Tier 3 surface changes. The
active list is main-thread state and does not feed client simulation, which
reconciles every confirmed cell in `mCells`. CRCs, wire data, saves, replays and
threading stay as they are.

- `RenderFrame` asserts that its cell has a snapshot, so a missed way of
  emptying a listed ring fails there. Recheck every `ResetClientState` caller
  and every client `mCells` erase or clear before deleting the checks.
- The per-frame path must add no heap allocation outside the existing
  suppression scopes.

## Acceptance criteria

- `Cell::ResetClientState` has one caller, which also clears the active list.
- The checks named in `## In scope` are gone, and a search finds no
  `bHaveRenderableCamera`.
- The BrokenEngineSandbox client and server build.
- After a failed connection from the main menu, dismissing the message leaves
  the same water and island as before it. Verify this by
  `.agents/references/visual-verification.md`. No observing run is recorded. To
  set it up, start a client with no server running and connect from the menu.
- In a client and server run through `/agent-harness`, the client connects,
  recovers from `desync_probe` with `triggerRecovery`, returns to the main menu
  and connects again with no assertion. No earlier run of this sequence is
  recorded. The probe resets the cells before `ComputeActiveSet` runs, so the
  reset inside `Reconcile` is settled by reading the code.

## Notes

- Originating gap: the code review of an earlier change to
  `UpdateRenderInterpolation` found the repeated checks but left them, because
  removing them needed this change to the session resets. No acceptance
  criterion of that change was unmet.
- Line numbers may have moved; the function names are the reference.
