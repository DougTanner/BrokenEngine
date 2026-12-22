<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:38:48.206Z","dependsOn":[],"tier":3} -->
# Remove duplicated and unread explosion row handling

## Context

Three problems in the client-only explosion collection
(`Engine/Source/Frame/Collections/Explosions/`), all confirmed by reading the
code. They edit the same rows and columns. None has a visible effect, and this
Plan claims no measured speed improvement.

1. `ExplosionsInterpolate::pVecPositions` and `pVecDirections`
   (`Explosions.h:113-114`) are never used. `Spawn` stores them
   (`ExplosionsSpawn.cpp:46-47`) and `Update` copies them each pass
   (`ExplosionsUpdate.cpp:22-23,31-32`), but nothing else reads them: effects
   use `SpawnInfo` directly and trails use their own start and end positions.
2. `PersistentMembers()` (`Explosions.h:130-133`) lists only `pTrails`, so
   `Update` copies every other column by hand (`ExplosionsUpdate.cpp:21-55`).
   All of those columns are fixed at spawn, so the default full copy in
   `AllocateAndCopyMembers` (`CollectionMemory.h`) gives the same rows. A new
   column must today be added to that second list too. HexShields, PointLights,
   Puffs, and WindRadials also declare `PersistentMembers()`, but their omitted
   columns are written by an owner or animated; explosions have no such column.
3. `Spawn` clears the five trail arrays with its own loop
   (`ExplosionsSpawn.cpp:53-61`), which `ZeroMemberRow` already does.
   `Engine/Source/Frame/Collections/AGENTS.md` `## Core Contract` directs spawns
   to use it.

## Design

Recommended corrections:

1. Remove both columns, their `Members()` entries, and their stores and copies.
2. Remove `PersistentMembers()` so the full `Members()` tuple is copied, and
   remove the manual copy from `Update`. `Update` then only animates and syncs
   the trails.
3. Call `ZeroMemberRow(iSpawnIndex, rInterpolate.Members())` right after
   `AddElement`, before the other column stores, and remove the loop. The full
   copy relies on `Spawn` leaving unused trail slots zeroed.
4. In `Explosions/AGENTS.md`, replace the `PersistentMembers()` bullet: every
   column is fixed at spawn except the trail handles, which clear as trails
   expire, and the default full-member copy carries all of them.

## Critical files

- `Engine/Source/Frame/Collections/Explosions/Explosions.h`
- `Engine/Source/Frame/Collections/Explosions/ExplosionsSpawn.cpp`
- `Engine/Source/Frame/Collections/Explosions/ExplosionsUpdate.cpp`
- `Engine/Source/Frame/Collections/Explosions/AGENTS.md`

## In scope

- `ExplosionsInterpolate`: the two vector columns, `Members()`, and
  `PersistentMembers()`.
- The row initialization at the top of `ExplosionsPostRender::Spawn`.
- The row copy at the top of the loop in `ExplosionsInterpolate::Update`.
- The `PersistentMembers()` bullet in `Explosions/AGENTS.md`.

## Out of scope

- `SpawnInfo`, `ExplosionType`, `OwnedHandles()`, and the order of the remaining
  columns.
- Trail animation, expiry, tuning, and `ExplosionsPostRender::Destroy`.
- Other collections and the shared collection helpers.

## Acceptance criteria

- `ExplosionsInterpolate` has no position or direction column and no
  `PersistentMembers()`, and `Update` copies no column by hand.
- `Spawn` zeroes the new row with `ZeroMemberRow` before any other column store,
  and its random draws keep their order.
- `Update` still takes its current time from the previous frame's tick and syncs
  the same trail positions and intensities.
- The client builds.

## Notes

- Tier 3, trigger: removing two columns changes the collection's data layout.
- Explosions are outside `ServerCollections()` and compile only under
  `BT_CLIENT`, so there is no CRC, wire, grid save, or replay exposure and no
  version bump.
