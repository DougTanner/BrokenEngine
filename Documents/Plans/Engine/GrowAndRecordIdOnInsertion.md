<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T23:48:16.861Z","dependsOn":[],"tier":2} -->
# Make the collection insertion helpers grow and record the ID themselves

## Context

Adding a row to a paired collection takes three steps, and the shared helpers
in `Engine/Source/Frame/Collections/CollectionLifecycle.h` do only the middle
one. Every caller must remember the other two. All callers do today, so behavior
is correct; the debt is that a future caller can omit a step and nothing at the
insertion reports it as such. Confirmed from source at `0a2f550fc`:

- **Growth before the insertion.** `AddElement` (line 33) advances both counts
  and only then asserts that the row fits. It relies on the caller having called
  `GrowPairedCollections` (line 44) first. All 16 calls to that helper pass the
  two collections' complete `Members()` tuples and are followed directly by one
  insertion. The unmet condition is that an insertion ensures paired capacity
  before it advances the counts.
- **The ID column after the insertion.** `AddGeneratedIndexableElement`
  (line 61) generates the ID and stores it in `idToIndexMap`, but leaves the
  matching PostRender `pIds` row unwritten. Twelve callers write it themselves.
  `DestroyElement` (line 163) trusts that column to repair the map, and
  `ValidateCollectionPair` (`Engine/Source/Frame/FrameUtils.h:413`) rebuilds the
  map from it after a frame read, rejecting only zero and duplicate IDs. A
  forgotten write therefore surfaces far from its cause, and a stale ID that
  happens to be unique passes. The unmet condition is that a generated insertion
  has recorded the ID in both places when it returns.

`Engine/Source/Frame/Collections/AGENTS.md`
`## Identity, Serialization, and CRC` already requires a `pIds` column of the
same `id_t` in the PostRender paired with every ID-mapped Interpolate, so the
shared helper can always write it.

## Design

Recommended:

- Move `GrowPairedCollections` above `AddElement` and call it as `AddElement`'s
  first statement, before either count changes. Keep it as a separate function,
  because the comment in `FramePostRenderBase::PushTransferRequest`
  (`Engine/Source/Frame/FrameBase.cpp:137`) names it. Drop its two tuple
  parameters and use `rInterpolate.Members()` and `rPostRender.Members()`
  inside, since no caller passes anything else.
- Remove `AddElement`'s capacity assertion, which growth directly above it makes
  impossible to fail.
- In `AddGeneratedIndexableElement`, write
  `rPostRender.pIds[iSpawnIndex] = newId` beside the map insertion, and have the
  function's comment say that it records the ID in both.
- Delete the 16 caller growth calls and the 12 caller `pIds` writes. The three
  ship `Spawn` functions use `newId` for nothing else, so mark their structured
  binding `[[maybe_unused]]`, as `Engine/Source/Graphics/Graphics.cpp:229`
  does. In the `PointLightsPostRender::AddControlled` lambda, return the index
  from the insertion directly.

Moving the growth is safe at every current caller: nothing runs between the
growth call and the insertion, and no caller holds a column pointer across them.
In `AddControlledElement` the insertion is the callback, which runs directly
after the growth call. For mapped collections the growth now runs inside the
allocation-tracking suppression of `AddGeneratedIndexableElement`; that
suppression is a nesting counter, and `GrowCapacityWithCopy` already suppresses
its own allocation.

Only deriving the tuples inside `GrowPairedCollections`, while callers keep
calling it, was considered and rejected: it leaves the forgettable step at all
16 sites.

Tier 2 trigger: the change edits public shared helpers that every collection
insertion runs through, including rows whose capacity and IDs enter the CRC. It
changes none of the values computed, so no Tier 3 surface changes.

## Critical files

- `Engine/Source/Frame/Collections/CollectionLifecycle.h`
- `Engine/Source/Frame/Collections/CollectionController.h`
- The caller files `## In scope` names
- `Engine/Source/Frame/Collections/AGENTS.md`
- `Documents/Features/Graphics/DecalSystem.md`

## In scope

- `CollectionLifecycle.h`: `AddElement`, `GrowPairedCollections`, and
  `AddGeneratedIndexableElement`, with its comment.
- The growth call in `AddControlledElement` (`CollectionController.h`).
- Under `Engine/Source/Frame/Collections/`, the growth call and the `pIds` write
  in `Add` of `AreaLights/AreaLightsUpdate.cpp`,
  `Billboards/BillboardsUpdate.cpp`, `HexShields/HexShieldsUpdate.cpp`,
  `PointLights/PointLightsUpdate.cpp`, `Pushers/PushersUpdate.cpp`,
  `SmokeTrails/SmokeTrailsUpdate.cpp`, `Sounds/SoundsUpdate.cpp`, and
  `WindTrails/WindTrailsUpdate.cpp`; the `pIds` write in
  `PointLightsPostRender::AddControlled`; and the growth call in
  `Explosions/ExplosionsSpawn.cpp`.
- Under `Projects/BrokenEngineSandbox/Source/Frame/Collections/`, the growth
  call and the `pIds` write in `Spawn` of `Battleships/Battleships.cpp`,
  `Fighters/Fighters.cpp`, and `Omnis/Omnis.cpp`; and the growth call in
  `Blasters/Blasters.cpp`, `Missiles/Missiles.cpp`, and `Wrecks/Wrecks.cpp`.
- The same two caller edits in any private game project present in the executing
  session's worktree. `Projects/` may hold gitignored project clones that
  ordinary search skips, so search them by explicit path for the three helper
  names, `AddIndexableElement`, and `AddVisualIndexableElement`.
- `Engine/Source/Frame/Collections/AGENTS.md`: the row-count bullet and the
  `AddElement` sentence in `## Core Contract`, and the generated-insertion
  bullet in `## Identity, Serialization, and CRC`, so they say that insertion
  grows the pair and records the ID in both places.
- `Documents/Features/Graphics/DecalSystem.md`: the `Add()` line that tells the
  author to call `GrowPairedCollections`.

## Out of scope

- The growth formula, physical-buffer reuse, and `GrowCapacityWithCopy`.
- `DestroyElement`, `RebuildFromIds`, `ValidateCollectionPair`, and any new
  check of the map against the column.
- Row initialization at the callers, `AddControlledElement`'s callback shape,
  and merging the similar `Add` functions.
- Any new member, collection, or helper.

## Acceptance criteria

By reading the diff:

- `AddElement` grows the pair before it changes either count, by the same rule
  as before: only when the next row does not fit, to the same new capacity.
- `AddGeneratedIndexableElement` calls its generator exactly once, after the row
  is added, writes the ID to the map and to `pIds`, and returns the same index
  and ID.
- No caller calls `GrowPairedCollections` or assigns a `pIds` row, in the
  engine, BrokenEngineSandbox, or a private project present in the worktree.
- The order of UUID generation in each ship `Spawn` is unchanged: row ID, pusher
  ID, registry ID.

The BrokenEngineSandbox client and server both build through `/compile`.

## Notes

- Capacity takes part in the collection CRC and row IDs are shared state, so the
  growth rule and generator order must stay exactly as they are. No wire,
  replay, save, `.pack`, or `kiVersion` change follows, because no layout or
  value changes.
- The visual, sound, and simulation ID streams stay separate; each caller keeps
  choosing its stream through the helper it calls.
- `AddVisualIndexableElement` and most of its callers are client-only, while
  the changed helpers compile into both executables.
