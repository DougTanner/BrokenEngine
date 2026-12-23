<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T02:37:04.055Z","dependsOn":[],"tier":2} -->
# Drop the lifecycle flag from explosion spawns

## Context

`ExplosionsPostRender::SpawnInfo` has a `lifecycleFlags` member
(`Engine/Source/Frame/Collections/Explosions/Explosions.h:152`) that offers a
choice no caller makes:

- `ExplosionsPostRender::Spawn` copies it into the new row's `pLifecycleFlags`
  (`ExplosionsSpawn.cpp:44`).
- `ExplosionsPostRender::Destroy` skips the expiry of a row without `kDying`
  (`Explosions.cpp:101-104`). A row with it is marked through `MarkDestroy` once
  its last trail ends.
- All four callers pass `{engine::LifecycleFlags::kDying}`: `Fighters.cpp:222`,
  `Missiles.cpp:245`, `OmnisCombat.cpp:280`, and `Wrecks.cpp:185`, under
  `Projects/BrokenEngineSandbox/Source/Frame/Collections/`.

So the skip never happens. The default is also a trap: a new caller that omits
the member gets an explosion row that nothing in the collection ever removes.

An over-engineering review of a change to explosion trail timing suggested this
and the suggestion was accepted. That change did not touch the callers of
`Spawn`, so this was outside its scope. No current behavior is wrong.

## Design

Recommended: let every explosion expire when its last trail ends, and remove
the choice.

1. Delete `SpawnInfo::lifecycleFlags` and the four caller initializers.
2. Delete the `pLifecycleFlags` store in `Spawn`. `AddElement` already zeroes
   the column on every new row (`CollectionLifecycle.h:39`).
3. Delete the `kDying` check in `Destroy`, keeping the `explosionTime < endTime`
   check and the `MarkDestroy` call.
4. In `Explosions/AGENTS.md` `## Invariants`, change the sentence that starts
   "A `kDying` explosion marks its row" to say that an explosion marks its row
   `kDestroy` once its last trail ends.

The `pLifecycleFlags` column stays: `MarkDestroy` writes `kDestroy` to it and
`engine::CompactCollections` reads that to remove the row. Explosion rows then
hold no flag, instead of `kDying`, until they expire. Nothing else reads the
flag on an explosion row: the compaction test (`FrameUtils.h:379`) reads only
`kTransfer` and `kDestroy`.

## Critical files

- `Engine/Source/Frame/Collections/Explosions/Explosions.h`
- `Engine/Source/Frame/Collections/Explosions/Explosions.cpp`
- `Engine/Source/Frame/Collections/Explosions/ExplosionsSpawn.cpp`
- `Engine/Source/Frame/Collections/Explosions/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/Fighters.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Missiles/Missiles.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisCombat.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Wrecks/Wrecks.cpp`

## In scope

- `ExplosionsPostRender::SpawnInfo::lifecycleFlags`.
- The `pLifecycleFlags` store in `ExplosionsPostRender::Spawn`.
- The `kDying` check in `ExplosionsPostRender::Destroy`.
- The `.lifecycleFlags` initializer in the `ExplosionsPostRender::Spawn` calls
  of the four game files above.
- The `kDying` sentence in `Explosions/AGENTS.md` `## Invariants`.

## Out of scope

- The `ExplosionsPostRender::pLifecycleFlags` column and `Members()`.
- `LifecycleFlags`, `MarkDestroy`, `AddElement`, `CompactCollections`, and how
  any other collection uses `kDying`.
- Every other `SpawnInfo` member, trail times, and trail cleanup.

## Acceptance criteria

- No reference to `SpawnInfo::lifecycleFlags` remains, and
  `ExplosionsPostRender` code neither sets nor tests `kDying` directly.
- By code read, each explosion row is marked `kDestroy` on the same tick as
  before: the first Destroy phase at or after its last trail's end, or the first
  Destroy phase after the spawn when it has no trails.
- The BrokenEngineSandbox client and server targets build.

## Notes

- Tier 2. Trigger: the change alters the public spawn interface of the
  Explosions collection, which four game callers use, so it is not Tier 1. It
  reaches no Tier 3 surface: the collection compiles only under `BT_CLIENT` and
  is visual state outside the CRC, `SpawnInfo` is not serialized or sent, and no
  column is added, removed, or reordered. The caller edits only drop the
  removed member.
