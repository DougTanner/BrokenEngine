<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T04:06:45.745Z","dependsOn":[],"tier":1} -->
# Remove Hitbox-Level Branches the Two-Level Enum Leaves Dead

## Context

`common::ModelHitboxLevel` (`Common/DataFile.h`) now holds only `kSphere` and
`kOutline`: the per-model `.model.json` hit-shape setting is either "sphere" or
a corner count, and the former "box" setting and its `kBox` level no longer
exist. `InitializeShipHitboxes`
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipHitboxes.cpp`)
sets every ship hitbox to `kSphere` for a zero corner count and `kOutline`
otherwise, and no other producer writes `CollisionHitbox::eHitboxLevel`. Three
branches written for the box level survive and can no longer take the path they
were written for:

- `BuildShipHitbox` (`ShipHitboxes.cpp`, about line 106): after it returns early
  for `kSphere`, it tests `rShapeHitbox.eHitboxLevel ==
  common::ModelHitboxLevel::kOutline` before posing the outline. Past the early
  return the level is always `kOutline`, so the test is always true.
- `TestAndCollectPair` (`Engine/Source/Frame/Collision.cpp`, about line 678):
  inside the `bHitboxContact` block, which already requires a level other than
  `kSphere`, it tests `pHitbox->eHitboxLevel ==
  common::ModelHitboxLevel::kOutline` before the outline narrowing. That test is
  always true there; its false side was the box-only contact.
- `AreaDamage::Get` (`Engine/Source/Frame/AreaDamage.cpp`, about line 53): the
  `shapeVertices` span picks the outline for `kOutline` and otherwise
  `pf2BoxVertices`. The only other level is `kSphere`, whose loop branch (about
  line 64) measures sphere distance and never reads `shapeVertices`, so the box
  side of that conditional is never read.

These were raised as root-cause design suggestions by the over-engineering
review of the change that removed the "box" setting, and deferred to this Plan
rather than widened into that change.

## Design

Recommended: remove each dead test or fallback and keep the code it guards.

- `BuildShipHitbox`: drop the `kOutline` test and run its body unconditionally
  after the `kSphere` early return.
- `TestAndCollectPair`: drop the `kOutline` test and run the outline narrowing
  unconditionally inside the `bHitboxContact` block.
- `AreaDamage::Get`: build `shapeVertices` from the outline vertices only. For a
  `kSphere` row it is still never read, matching the `CollisionHitbox` comment
  in `Engine/Source/Frame/Collision.h` that a `kSphere` row's box and outline
  are unread.

The box prism (`pf2BoxVertices`) stays: the collision clip,
`SampleShipHitboxOffset`, `ShipHullContact`, and debug rendering still read it
for outline rows.

Risk tier: Tier 1, by the trigger "local behavior-preserving work with no public
signature or invariant exposure" in `.agents/references/risk-tiers.md`. Every
removed branch is either always taken or never read for the two levels that
exist, so collision, area damage, and ship hitbox results are bit-identical: no
CRC, determinism, serialization, `.pack`, `kiVersion`, replay, wire, threading,
or allocation change. No signature changes.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipHitboxes.cpp`
- `Engine/Source/Frame/Collision.cpp`
- `Engine/Source/Frame/AreaDamage.cpp`

## In scope

- `game::BuildShipHitbox` in `ShipHitboxes.cpp`: remove the `kOutline` test
  after the `kSphere` early return.
- `TestAndCollectPair` in `Collision.cpp`: remove the `kOutline` test inside the
  `bHitboxContact` block.
- `engine::AreaDamage::Get` in `AreaDamage.cpp`: remove the `pf2BoxVertices`
  fallback from the `shapeVertices` initializer.
- Any comment in those three functions that the removal makes false.

## Out of scope

- `common::ModelHitboxLevel` itself, `CollisionHitbox` layout, and the box prism
  and its readers (`SampleShipHitboxOffset`, `ShipHullContact`,
  `DebugRenderShipHitbox`, the collision box clip).
- The `kOutline`/`kSphere` tests that still separate two live cases, such as
  `DebugRenderShipHitbox`, `SampleShipHitboxOffset`'s switch, and the `kSphere`
  test in `AreaDamage::Get`'s loop.
- `ModelHitShape::iVertexCount` stays `int32_t`.
- Any DataPacker, sidecar, or `.pack` change.

## Acceptance criteria

- None of the three branches above remains; each guarded body runs
  unconditionally in its reachable context.
- The BrokenEngineSandbox client and server build.

## Notes

- The diff is decisive for behavior: each removed test is constant for the two
  existing levels. A replay determinism check is not required for a change that
  removes no reachable path.
