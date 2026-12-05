<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T14:29:13.304Z","dependsOn":[]} -->
# Eliminate FrameInterpolate AllocateAndCopy Heap Churn

## Context

Profiling `BrokenEngineSandbox` under multi-cell `kChina` load exposed heavy
per-tick heap allocation churn inside `FrameInterpolate::AllocateAndCopy`
(invoked during client simulation and reconciliation ticks via
`ReconcileRunTickCoord` in
`Engine/Source/Network/Client/ReconcileReplayTick.cpp:117,127` invoking
`RunFrameTick`). Two causes in
`Engine/Source/Frame/Collections/CollectionMemory.h` drive this churn:

1. `Allocate()` (`Engine/Source/Frame/Collections/CollectionMemory.h:191-194`)
   unconditionally executes `rCurrent.idToIndexMap = rPrevious.idToIndexMap`
   for every collection satisfying `HasIdToIndex<STRUCT>`. In
   `FrameInterpolate`, all 11 `kIdToIndex` collections copy a
   `std::unordered_map` on every tick, allocating and freeing hash-table nodes
   on the heap per entity row.
2. `Allocate()` (`Engine/Source/Frame/Collections/CollectionMemory.h:207`)
   tests `if (rCurrent.iCapacity != iCapacity)` and reallocates the aligned SOA
   backing buffer (`common::MakeAligned<std::byte>`) whenever the target ring
   slot's previous capacity differs from `rPrevious.iCapacity` — even when the
   ring slot already owns a larger physical buffer. Across the 128-slot client
   snapshot ring (`kiNetworkBufferSize`), normal entity count fluctuations
   cause repeated reallocations as ring slots are recycled.

In `BrokenEngineSandbox` `kChina` stress runs, `Interpolate::AllocateAndCopy`
recorded up to 157 allocations per sample on a 1-cell run (Run 1) and p95 = 317
/ max = 798 allocations per sample on a 3-4 cell run with up to 77 omnis, 25
fighters, and 87 blasters (Run 2), with `AllocateAndCopy` CPU time reaching
p95 = 93 us / max = 289 us.

## Design

Two-part change preserving all collection CRC and identity invariants:

1. **Reuse larger physical SOA buffers in `Allocate()`:**
   `Engine/Source/Frame/Collections/AGENTS.md` already separates serialized
   logical capacity (`iCapacity`, which participates in collection CRCs) from
   transient physical buffer capacity (`iPhysicalLayoutCapacity`, used when
   deserializing into a larger existing buffer and excluded from serialization,
   CRC, and difference logging). In `CollectionMemory.h` `Allocate()`,
   reallocate only when `rCurrent.pData == nullptr` or
   `rCurrent.iPhysicalLayoutCapacity < iCapacity` (calling `PublishAndAssign`,
   which sets both `iCapacity` and `iPhysicalLayoutCapacity` and assigns member
   pointers). Otherwise, reuse `rCurrent.pData`, leave all member pointers and
   `rCurrent.iPhysicalLayoutCapacity` unchanged (matching `AllocateAndAssign`
   at `CollectionMemory.h:128-131` and `SharedCollectionRead` at
   `Collection.h:334-337`), and set `rCurrent.iCapacity = iCapacity` so
   `rCurrent.iCapacity` matches `rPrevious.iCapacity`. Also update
   `GrowCapacityWithCopy` / grow helpers if needed so growth up to
   `iPhysicalLayoutCapacity` stays consistent with the retained stride.
2. **Replace `std::unordered_map` with a flat open-addressed table for
   `idToIndexMap`:**
   Replace `std::unordered_map<id_t, int64_t> idToIndexMap` in
   `OptionalIdToIndex` (`Engine/Source/Frame/Collections/Collection.h:173`)
   with a flat open-addressed hash table (`FlatIdToIndexMap<id_t>`) backed by a
   single contiguous buffer of `{id_t key; int64_t iValue;}` slots using
   `key.uuid.iValue == 0` as the empty sentinel (zero IDs are already rejected
   by `RebuildFromIds` at `Collection.h:185`), power-of-two capacity with max
   load factor <= 0.5, and backward-shift deletion on erase so no tombstones
   accumulate. Implement copy assignment so a destination table whose allocated
   slot count is at least the source's slot count reuses its existing buffer
   and copies the active table state via `std::memcpy` with zero steady-state
   heap allocations. Keep `OptionalIdToIndex::Crc()`, `RebuildFromIds()`,
   `LogDifferences()`, and `EraseStaleRenderState()` producing identical
   results.

Rationale: Reusing `iPhysicalLayoutCapacity` with its existing layout stride
matches the invariant already maintained for deserialization, and moving
`idToIndexMap` off node-based `std::unordered_map` onto a flat open-addressed
table with high-water buffer reuse eliminates the remaining O(entities)
per-tick heap allocations across all 11 `kIdToIndex` collections on both client
and server.

## Critical files

- `Engine/Source/Frame/Collections/CollectionMemory.h` (`Allocate`,
  `PublishAndAssign`, `ResetDataToNull`, `GrowCapacityWithCopy`)
- `Engine/Source/Frame/Collections/Collection.h` (`idToIndexMap` declaration
  and lookup/insert/erase helpers)
- `Engine/Source/Frame/FrameUtils.h` (`ValidateCollectionPair` at line 413 for
  `RebuildFromIds` verification)
- `Engine/Source/Network/Client/ReconcileReplayTick.cpp` (call site context
  for snapshot ring reuse)

## In scope

- Changing `Allocate()` (and any paired buffer-layout helpers in
  `Engine/Source/Frame/Collections/CollectionMemory.h`) to reuse existing
  `pData` when `iPhysicalLayoutCapacity >= iCapacity` while keeping
  `rCurrent.iCapacity` identical to `rPrevious.iCapacity`.
- Eliminating per-tick node-based heap allocation churn from `idToIndexMap`
  copies in `Engine/Source/Frame/Collections/Collection.h` and
  `CollectionMemory.h` (and updating affected collection identity/rebuild call
  sites).

## Out of scope

- Changing `Frame::kiVersion`, collection wire serialization format, or which
  columns participate in `SharedCrcMembers()`.
- Changing client snapshot ring size (`kiNetworkBufferSize`) or reconciliation
  policy.
- Refactoring individual game collection `Update` or `Render` logic beyond any
  required `idToIndexMap` API adaptation.

## Acceptance criteria

- `BrokenEngineSandbox` client and server build cleanly in `Debug|x64` and
  `Release|x64`.
- Client/server simulation remains bit-deterministic: a live `/agent-harness`
  multi-cell `kChina` run (launch `Profile` server and client, zoom out to
  3-4 cells, inject 48 `SpawnOmni` entities, trigger combat and reconciliation
  rollbacks) produces zero `CONFIRMED DESYNC`, zero CRC mismatches, and zero
  `DEBUG_BREAK` hits.
- Replay determinism check passes with identical tick CRCs.
- At steady-state entity counts under the multi-cell stress run,
  `Interpolate::AllocateAndCopy` steady-state allocations drop to near-zero
  (eliminating the 157-798 allocations/sample churn).

## Notes

- Risk tier: **Tier 3** — modifies core `Collection<T>` memory layout,
  `iCapacity` / `iPhysicalLayoutCapacity` reuse, and `idToIndexMap` identity
  mechanics shared across all engine and game collections (determinism/CRC and
  data-layout surface).
- Preserve `Engine/Source/Frame/Collections/AGENTS.md` invariants: `iCapacity`
  participates in collection CRCs, `iPhysicalLayoutCapacity` stays out of
  serialization/CRC/difference logging, and `ValidateCollectionPair` rebuilds
  `idToIndexMap` on every frame read.
- Do not add backward compatibility; keep one current `idToIndexMap`
  representation.
