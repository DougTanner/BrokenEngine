<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T15:51:46.329Z","dependsOn":[],"tier":2} -->
# Share the ship blast damage query between the three ship types

## Context

The `AreaDamage` hooks of the three ship types repeat the same block for each
row, differing only in the collection they read:

- `BattleshipsPostRender::AreaDamage`
  (`Battleships/BattleshipsCombat.cpp:137-155`)
- `FightersPostRender::AreaDamage` (`Fighters/FightersCombat.cpp:240-258`)
- `OmnisPostRender::AreaDamage` (`Omnis/OmnisCombat.cpp:177-195`)

All paths here are under
`Projects/BrokenEngineSandbox/Source/Frame/Collections/`. Each block skips a
dying row, skips a transferring row, takes the row's posed hitbox from the
type's collision layer, picks the opposing blast category from the row's
alignment, calls `engine::AreaDamage::Get`, and skips a row with no positive
damage.

`Ships/AGENTS.md` `## Ship Invariants` makes the missile-damage shape shared
ship policy, and `AddShipCollisionLayer` (`Ships/ShipHitboxes.h:79-110`) already
shares the code that writes those hitboxes. The code that reads them for blasts
has no shared owner, so a change to which rows a blast can hit, or to how the
hitbox is found, must be made the same way in three files. That goes against the
root `AGENTS.md` directive to reuse one mechanism instead of keeping copies.

What each type does with the damage differs and is not a copy: a Fighter's death
uses the closest blast source for its knockback direction, an Omni passes the
closest source to its shield and armor damage, and a Battleship ignores the
source and holds a fleet ship's health at zero.

This was confirmed by comparing the three blocks at commit `61b981255`. They
predate the analysis session that found them. Behavior is correct today.

## Design

Recommended: add one function template to `Ships/ShipHitboxes.h`, next to
`AddShipCollisionLayer` and templated on the same collection pair. It takes the
current Interpolate and PostRender collections, the collision layer index, the
fleet alignment, the row index, and an output for the closest blast source. It
returns zero for a dying or transferring row, and otherwise the result of the
`engine::AreaDamage::Get` call the three hooks make now.

Each hook keeps its own ascending row loop, calls the function, skips a row
whose damage is not positive, and then runs its own damage code unchanged. The
output source is only meaningful when the damage is positive, which is the only
case where a hook reads it.

A shared loop that calls back into each type was considered and is not
recommended: it adds indirection and shares only the loop line.

Include `Frame/HealthDamage.h` in `ShipHitboxes.h` for `OpposingBlastCategory`,
and drop the include from a ship file only if nothing else there needs it.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipHitboxes.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/BattleshipsCombat.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/FightersCombat.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Omnis/OmnisCombat.cpp`

## In scope

- `ShipHitboxes.h`: the new per-row blast damage function template, its comment,
  and the include it needs.
- The `AreaDamage` hook of `BattleshipsPostRender`, `FightersPostRender`, and
  `OmnisPostRender`: replacing the repeated eligibility and query block with a
  call to it.
- The include lists of the three ship combat files, only as the move requires.

## Out of scope

- Each type's damage response: `ApplyDamage`, `HandleArmorDepleted`, health
  subtraction, knockback direction, and `BeginExplosion`.
- `engine::AreaDamage`, `engine::Collision`, `OpposingBlastCategory`, and
  `AddShipCollisionLayer`.
- The `PostCollision` hooks and beam damage.
- `Frame::kiVersion` and every collection version.

## Acceptance criteria

1. The dying and transferring checks, hitbox lookup, opposing blast category,
   and `engine::AreaDamage::Get` call for ships exist in one place, used by all
   three hooks.
2. Rows are still visited in ascending order, the same rows query the same
   sources, and each type's response is unchanged.
3. The BrokenEngineSandbox client and server compile and link.

## Notes

- Tier 2: behavior is unchanged, but the change adds a shared function signature
  used by three collections, which Tier 1 excludes.
- Area damage feeds the CRC-checked simulation. The result must stay
  bit-identical: the same call with the same inputs in the same row order. No
  version bump is needed for that reason.
- No random draw, layout, serialization, wire, replay, or threading change.
- The collision layer index stays each type's own `thread_local` value and is
  passed in.
