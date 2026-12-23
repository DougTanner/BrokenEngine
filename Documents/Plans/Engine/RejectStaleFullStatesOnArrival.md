<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T23:21:32.934Z","dependsOn":[],"tier":2} -->
# Reject stale full states only on arrival

## Context

A full state that arrives for a client cell which already has confirmed state is
queued in `Cell::optionalPendingFullState` until reconciliation takes it.
`RunReplay` (`Engine/Source/Network/Client/ReconcileReplay.cpp:119`) has two
branches for a queued state that is not past the confirmed tick:

- lines 127-131 inject a state whose tick equals the confirmed tick;
- lines 132-136 discard a state whose tick is below it.

Neither can run, because a queued state's tick is always above
`Cell::iConfirmedTick`. They are control flow for a state no code can produce,
which `.agents/references/cpp-conventions.md` rules out. An over-engineering
review found them, and they were left out of that change because they were
outside its scope.

Proof, confirmed from source:

- `ClientSessionRuntime::AdoptFullState`
  (`Engine/Source/Network/Client/ClientSessionRuntime.cpp:556-563`) is the only
  code that queues a state. It first returns when the arriving tick is at or
  below the confirmed tick.
- Its other branch (line 526) sets the confirmed tick only for a cell that has
  none, and such a cell has no queued state.
- `Cell::ResetClientState` (`Engine/Source/GameBase.h:143`) clears the confirmed
  tick and the queued state together.
- `CrcFastPathProcessCoord` returns early when a queued state is due
  (`Engine/Source/Network/Client/ReconcileReplayCrc.cpp:195-200`). When it does
  advance the confirmed tick (line 264), any queued state is therefore past the
  target tick, and the walk never matches past the target tick (line 58).
- `ApplyCoordWriteback` (`ReconcileReplay.cpp:41`) commits a tick from one of
  four sources: the walk above; the unchanged confirmed tick (line 192); an
  adopted state's own tick, where adoption cleared the queue (line 29); or a
  tick replay validated (`ReconcileReplayTick.cpp:202`). Replay starts one tick
  past the confirmed tick, takes every tick in order, and injects and clears a
  queued state when it reaches that state's tick, before validating the tick
  (`ReconcileReplayTick.cpp:231-237`). It cannot pass a queued state.
- A desync returns from `ReconcileCoord` before the writeback.

### Documentation contradiction for the approver

Two documents describe the removed branches as real behavior:

- `Documents/Architecture/GameReconciliation.md:72-96` says a queued state below
  the confirmed tick is discarded, and its diagram shows an injection at the
  confirmed frame and a stale discard.
- `Documents/Architecture/Network.md:254-263` ends by saying states already
  behind confirmed are discarded as stale, as part of handling a queued state.

This Plan trusts the code: the client rejects such a state on arrival, so it
never reaches the queue. Approving this Plan approves that choice.

## Design

Recommended: keep the arrival check as the only place a stale full state is
rejected, delete the two branches, and correct both documents. The check already
decides every case, so a second one adds nothing.

`Engine/Source/Network/Client/ReconcileReplay.cpp`, `RunReplay`:

- Delete the inject-at-confirmed and stale-discard branches, their two logs, and
  the comment above them.
- Look up the due pending full state once, where the second lookup is now,
  immediately before the adoption check. Keep the adoption branch as it is: it
  is reachable when an update gap stops replay short of the queued tick.
- Keep the function comment, which still describes what remains: replay injects
  a due state at its matching tick, or the state is adopted.

`Documents/Architecture/GameReconciliation.md`,
`## Pending Full State Injection`:

- Replace the sentence about discarding a state below the confirmed tick with
  one saying `ClientSessionRuntime::AdoptFullState` rejects a state at or below
  the confirmed tick on arrival, so a queued state is always past it.
- Remove the `PRE` and `STALE` nodes and their two edges from the diagram.

`Documents/Architecture/Network.md`, the "Pending full-state handling" bullet:
replace its last sentence with the same fact, that a state at or below the
confirmed tick is rejected on arrival and never queued.

Tier 2 trigger: the change edits the replay control flow of one subsystem, and
its safety rests on an invariant held across the arrival and reconciliation
code, so it is not Tier 1. It is not Tier 3, because it changes nothing that is
simulated, hashed, sent, or saved.

## Critical files

- `Engine/Source/Network/Client/ReconcileReplay.cpp`
- `Documents/Architecture/GameReconciliation.md`
- `Documents/Architecture/Network.md`

## In scope

- `ReconcileReplay.cpp`: the pending full-state lookups and the two unreachable
  branches in `RunReplay`.
- `GameReconciliation.md`: the text and diagram of
  `## Pending Full State Injection`.
- `Network.md`: the last sentence of the "Pending full-state handling" bullet.

## Out of scope

- The arrival check in `ClientSessionRuntime::AdoptFullState`, which is already
  correct.
- `AdoptUnreachablePendingFullState`, its call in `RunReplay`,
  `ReconcileInjectPendingFullState`, `FindDuePendingFullState`, and the
  matching-tick injection in `ReconcileReplayCoord`.
- CRC validation, catch-up, output layout, writeback, and desync reporting.
- A new assertion restating the invariant.

## Acceptance criteria

- `RunReplay` calls `FindDuePendingFullState` once and handles only the adoption
  case itself.
- `AdoptFullState` still returns for a tick at or below the confirmed tick
  before it queues a state, and is the only code that rejects a full state for
  being at or below the confirmed tick.
- Neither architecture document describes an injection at the confirmed frame or
  a discard of a queued stale state, and both say the rejection happens on
  arrival.
- The BrokenEngineSandbox client builds through `/compile`.

## Notes

No wire, save, `.pack`, or version change. The code is client-only and runs in
the per-cell dispatch workers, whose ownership does not change. No live run is
needed: the removed branches cannot execute, so a run could not tell the builds
apart.
