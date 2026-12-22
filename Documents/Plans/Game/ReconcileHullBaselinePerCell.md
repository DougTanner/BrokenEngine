<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:13:01.007Z","dependsOn":[],"tier":2} -->
# Migrate the hull baseline only from cells that replayed

## Context

`game::ReconcileUpdateClientState` scans each cell's replay stack for the
focused ship's cell transfer and copies the carried hull into the baseline
`Game::UpdateCameraShake` compares against (`mfPreviousClientArmor`). It means
to scan only cells that ran a full replay; commit `e571f6f11` said so in a
comment.

Root cause, confirmed by reading the source:

- `ClientReconciler::Run` (`ClientReconciler.cpp:111-116`) enables the scan of
  every cell when any one cell has `kReplayed`.
- The scan then skips only `kCrcFastPath` cells
  (`ReconcileReplayClientState.cpp:29`). A cell with no server update and no due
  full state sets neither flag (`CrcFastPathProcessCoord`,
  `Engine/Source/Network/Client/ReconcileReplayCrc.cpp:190-193`), yet its
  forward ticks are still in its replay stack (`ReconcileFastPathCatchUp`).

Result: a focused fighter takes a nonfatal blaster hit and leaves its cell on
the same speculative tick while an unrelated cell replays. The baseline becomes
the reduced hull before the shake check sees the ship again, so that hit causes
no camera shake. This was found by source tracing; no live reproduction is
recorded. Only an occasional visual cue is lost; the simulation is unaffected.

## Design

Recommended: decide per cell. In the scan, skip every cell without `kReplayed`.
That replaces the `kCrcFastPath` test, because `ApplyCrcFastPath` clears that
flag before a cell can get `kReplayed`. Then remove the `bAnyFullReplay`
parameter, its early return, and the `any_of` scan in `ClientReconciler::Run`,
which no longer do anything.

A replayed cell's stack also holds forward ticks, so this removes the dependence
on unrelated cells and does not limit the baseline to confirmed ticks.

Tier 2 trigger: client visual behavior in one subsystem. The baseline is
client-only and outside the CRC.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Network/Client/ReconcileReplayClientState.cpp`
- `Projects/BrokenEngineSandbox/Source/Network/Client/ClientReconciler.h`
- `Projects/BrokenEngineSandbox/Source/Network/Client/ClientReconciler.cpp`

## In scope

- `ReconcileUpdateClientState`: its declaration, signature, early return, and
  per-cell flag test.
- The `bAnyWorkReplayed` scan and the call in `ClientReconciler::Run`.

## Out of scope

- `Engine/` reconciliation, including `ReconcileDispatchResult::bAnyFullReplay`.
- `Game::UpdateCameraShake`, and excluding a replayed cell's forward ticks.

## Acceptance criteria

1. Only cells with `kReplayed` can change `fPreviousClientArmor`.
2. No replay flag aggregated over cells remains in the game reconciler.
3. The client builds.

## Notes

- The diff and the build settle the change; no `/agent-harness` run is needed.
