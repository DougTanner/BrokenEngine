<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:21:35.487Z","dependsOn":[],"tier":2} -->
# Remove the unreachable shrunk rollback from client reconciliation

## Context

When a client cell's frames disagree with the server, `ReconcileCoord`
(`Engine/Source/Network/Client/ReconcileReplay.cpp:279`) rolls back and replays.
The code offers two rollback bases: the confirmed tick, and a later "shrunk"
base one tick before the lowest mismatch, with a retry from the confirmed tick
when the shrunk base fails. The shrunk base can never be chosen, so the
selection function, the retry, one flag, one result field, and one log field are
control flow for a state no code can produce, which
`.agents/references/cpp-conventions.md` rules out.

Proof, confirmed from source. Below, C is `Cell::iConfirmedTick` as it stands
after the CRC walk, and L is
`CrcFastPathCoordResult::iLowestUnresolvedMismatch`:

- `DetermineRollbackBase` (`ReconcileReplay.cpp:133`) shrinks only when L is
  above C + 1 and no pending full state is due.
- `EarlyReturnIfNoServerData` (`ReconcileReplay.cpp:104`) runs first. With no
  full state due, it lets the cell continue only when `serverUpdates` holds an
  update at C + 1.
- `CrcValidateLoop` (`ReconcileReplayCrc.cpp:56-65`) walks every update from
  the confirmed tick + 1 to the target tick in ascending order. The only step
  that removes updates before the check above, `CrcApplyMatchResult`
  (`ReconcileReplayCrc.cpp:173`), removes ticks at or below C. So the update at
  C + 1 was walked, because C + 1 is below L and L is within the target.
- The walk skips a tick only when the ring holds no frame for it
  (`ReconcileReplayCrc.cpp:69`). The ring is contiguous and starts at or below
  C, and it holds a frame at L, so it holds one at C + 1.
- The update at C + 1 therefore either matched or mismatched. A match would have
  made C + 1 or later the confirmed tick. A mismatch would have made L equal to
  C + 1. Both contradict L above C + 1.

The state cannot change between the walk and the check: each dispatch worker
touches only its own cell.

The code is the same at commit `90a062e4d`, where it was found by a
findings-only review of `Engine/Source/Network/Client`.

### Documentation contradiction for the approver

Two documents disagree about the intended behavior:

- `Documents/Architecture/Network.md:235-255` describes shrunk rollback as the
  default and confirmed rollback as the exception.
- `Documents/Architecture/GameReconciliation.md:45` and `:87` specify rollback
  to the confirmed frame and never mention shrinking.

This Plan trusts `GameReconciliation.md`, because the proof above shows the
client has only ever been able to do what it says. Approving this Plan approves
that choice. The alternative, making shrunk rollback reachable, would be a new
optimization and is not proposed here.

## Design

Recommended: delete the shrunk path and always replay from the confirmed frame,
which is what runs today. No computed state, CRC, or replayed tick range
changes.

`Engine/Source/Network/Client/ReconcileReplay.cpp`:

- Delete `DetermineRollbackBase` and its comment, and `ReplayMode`.
- Reduce `RunReplay` to `rWork`, `rInputs`, and the confirmed rollback offset by
  value. Remove the `kFallback` block and assertion, drop the `kPrimary`
  conditions, and start replay at `rCell.iConfirmedTick + 1`. Rewrite its
  comment to describe the single pass.
- In `ReconcileCoord`, take the rollback offset from
  `fastPathResult.preWritebackLayout.iConfirmedInner`, call `RunReplay` once,
  and remove the retry and the locals only it used. Keep the
  `iDesyncTick >= 0` return.
- In the `ApplyCrcFastPath` comment, drop the claim that it reports the lowest
  unresolved mismatch.
- Remove the `ShrunkRollback: {}` field and its argument from both
  `Reconcile post-replay` logs in `ReconcileDispatcher::Run`.

`Engine/Source/Network/Client/ReconcileReplay.h`:

- Remove `ReconcileScratchFlags::kShrunkRollback`, leaving the other values as
  they are.
- Remove `CrcFastPathCoordResult::iLowestUnresolvedMismatch` and its comment.
- Remove the `FindSnapshotIndex` declaration.

`Engine/Source/Network/Client/ReconcileReplayCrc.cpp`:

- Make `FindSnapshotIndex` `static`; its only remaining caller is
  `CrcValidateLoop`.
- Remove the two writes to `result.iLowestUnresolvedMismatch` in
  `CrcFastPathProcessCoord`. `CrcValidateResult::iLowestUnresolvedMismatch`
  stays: log suppression and two logs read it.

`Documents/Architecture/Network.md`, mismatch path step 1: replace the shrunk
description and its list of exceptions with rollback to `iConfirmedTick`. Keep
the note that `Replayed: true` in a `Reconcile post-replay` line means the
rollback-and-replay pipeline ran, without the comparison to `ShrunkRollback:`.

Tier 2 trigger: the change edits the rollback control flow of one subsystem, and
its safety rests on the invariant proved above. It is not Tier 3, because it
changes nothing that is simulated, hashed, sent, or saved.

## Critical files

- `Engine/Source/Network/Client/ReconcileReplay.cpp`
- `Engine/Source/Network/Client/ReconcileReplay.h`
- `Engine/Source/Network/Client/ReconcileReplayCrc.cpp`
- `Documents/Architecture/Network.md`

## In scope

- `ReconcileReplay.cpp`: `DetermineRollbackBase`, `ReplayMode`, `RunReplay`,
  `ReconcileCoord`, the `ApplyCrcFastPath` comment, and the two
  `Reconcile post-replay` logs.
- `ReconcileReplay.h`: `kShrunkRollback`,
  `CrcFastPathCoordResult::iLowestUnresolvedMismatch`, and the
  `FindSnapshotIndex` declaration.
- `ReconcileReplayCrc.cpp`: `FindSnapshotIndex` linkage and the two result
  writes in `CrcFastPathProcessCoord`.
- `Network.md`: step 1 of the mismatch path under `## Client per Frame`.

## Out of scope

- Making shrunk rollback reachable, or any other replay optimization.
- `iHighWaterValidatedTick`, CRC validation, pending full-state injection and
  adoption, catch-up, output layout, and desync reporting.
- `ReconcileReplayTick.cpp` and `GameReconciliation.md`, which are already
  correct.

## Acceptance criteria

- No `ShrunkRollback`, `DetermineRollbackBase`, or `ReplayMode` remains under
  `Engine/`, `Projects/BrokenEngineSandbox/`, or `Documents/Architecture/`.
- `ReconcileCoord` calls `RunReplay` exactly once, with the confirmed offset,
  and `RunReplay` still injects, discards, or adopts a due pending full state as
  before.
- The BrokenEngineSandbox client builds through `/compile`.
- `Network.md` and `GameReconciliation.md` agree that rollback goes to the
  confirmed tick.

## Notes

No wire, save, `.pack`, or version change. The code is client-only and runs in
the per-cell dispatch workers, whose ownership does not change. No live run is
needed: the removed branch cannot execute, so a run could not tell the builds
apart except by the missing log field.
