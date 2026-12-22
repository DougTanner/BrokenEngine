<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T19:28:57.711Z","dependsOn":[],"tier":1} -->
# Assert the explosion trail limit and trim two trail descriptions

## Context

Three small corrections to how the explosion collection handles and describes
its fixed trail slots. The first changes code, the other two only wording.

`ExplosionsPostRender::Spawn`
(`Engine/Source/Frame/Collections/Explosions/ExplosionsSpawn.cpp:50`) stores
`std::min(rSpawnInformation.iTrailCount, kiMaxExplosionTrails)` in
`piTrailCounts`. A caller asking for more trails than the limit silently gets
fewer. `.agents/references/cpp-conventions.md` forbids this: a check on a value
a caller inside the codebase passes in is an ASSERT, never a silent clamp.

No current caller reaches the limit, `kiMaxExplosionTrails` (`Explosions.h:25`,
8), so the clamp never takes effect today:

- `Fighters.cpp:223` passes `kiFighterExplosionTrailCount`, 5.
- `Wrecks.cpp:186` passes `kiBattleshipExplosionTrailCount`, 5.
- `OmnisCombat.cpp:310` passes `kiDeathTrailCount`, 2.
- `Missiles.cpp:246` computes at most 6: the size and direction multipliers give
  at most 2 * 1 * 1 * 2 = 4, plus 2 times a random value in [0, 1).

An over-engineering review of this collection raised it. It is an existing
convention violation, not a visible defect.

The comment above the trail arrays (`Explosions.h:116`) says "8 separate
arrays", copying the value of `kiMaxExplosionTrails`. That is the copied-value
class of `Documents/C++StyleGuide.txt` rule 64: changing the constant would make
the comment false. It predates the explosion row cleanup.

The unused-slot bullet of `Explosions/AGENTS.md` `## Invariants` (lines 32-37)
says removing a row releases every handle it still holds. The text is correct,
but `Engine/Source/Frame/Collections/AGENTS.md` `## Core Contract` already owns
that rule through `OwnedHandles()`, and the bullet's own last sentence repeats
that remaining trails leave with their row. A progressive-disclosure review
raised it as a Medium duplication finding, accepted and deferred as separable
from the row cleanup that wrote the bullet.

## Design

Recommended corrections:

1. ASSERT the trail count, as described below.
2. Drop the "8 " from the comment, leaving the rest as it is.
3. In the bullet's first sentence, keep that `Spawn` zeroes the whole row so an
   unused slot never holds a stale handle, and replace the removal clause with a
   short reference to `OwnedHandles()`, which includes unused slots. Keep the
   `kDying` sentence. The bullet should not grow.

For the count, in `Spawn`, put
`ASSERT(rSpawnInformation.iTrailCount <= kiMaxExplosionTrails);` beside the two
`common::ValidateVector` parameter checks, and store the count with only its
`static_cast<int32_t>`.

The ASSERT is recommended over storing the count with no check. The count
bounds loops that index the fixed trail arrays of `ExplosionsInterpolate`
(`pTrails`, `pTrailTimes`, and the others), which are declared one after
another. An index past the end of one reads a pointer from the next, so a bad
count would write into another column rather than fail at once. That is the case
where the no-useless-ASSERT convention keeps a check.

## Critical files

- `Engine/Source/Frame/Collections/Explosions/ExplosionsSpawn.cpp`
- `Engine/Source/Frame/Collections/Explosions/Explosions.h`
- `Engine/Source/Frame/Collections/Explosions/AGENTS.md`

## In scope

- The parameter checks and the `piTrailCounts` store in
  `ExplosionsPostRender::Spawn`.
- The "Trail state" comment in `ExplosionsInterpolate`.
- The unused-slot bullet in `Explosions/AGENTS.md` `## Invariants`.

## Out of scope

- The value of `kiMaxExplosionTrails`, the trail array declarations, and
  `SpawnInfo`.
- Every other comment and bullet in these files, and the parent
  `Collections/AGENTS.md`.
- The callers and their trail counts.
- The trail loops, and any check for a negative count.

## Acceptance criteria

- `Spawn` stores the caller's trail count unclamped and asserts that it is
  within `kiMaxExplosionTrails` before adding the row.
- The "Trail state" comment states no count.
- The unused-slot bullet keeps the zeroing invariant and the `kDying` rule, and
  names `OwnedHandles()` instead of restating what removing a row releases.
- The BrokenEngineSandbox client builds.

## Notes

- Tier 1, trigger: local work that preserves behavior for every current caller,
  with no signature or data layout change, plus wording-only edits to a comment
  and one `AGENTS.md` bullet.
- Explosions compile only under `BT_CLIENT` and are client-only visual state, so
  there is no CRC, wire, grid save, or replay exposure and no version bump. The
  random draws are unchanged.
