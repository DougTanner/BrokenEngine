<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T15:51:43.237Z","dependsOn":[],"tier":3} -->
# Check a missile tube is inside the cell before drawing its target offset

## Context

`BattleshipsPostRender::SpawnMissiles`
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/BattleshipsCombat.cpp:264`)
calls `SampleShipHitboxOffset`, which makes one draw from the simulation's
`rFrame.postRender.randomEngine` (`Ships/ShipHitboxes.cpp:110-115`). Only then
does it call `MissilesPostRender::Spawn`, which returns `false` without
appending when the launch position fails `engine::IsInsideCell`
(`Missiles/Missiles.cpp:317-320`). The draw is not undone.

`Engine/Source/Frame/AGENTS.md` `## Architecture` requires a producer to test
`IsInsideCell` itself before calling `Spawn` when a side effect that cannot be
undone precedes the append. The launch position is known before the draw, so the
producer can make that test.

The case is reachable. A Battleship's own position is inside its cell when Spawn
runs, because rows leaving the cell are removed in the Transfer phase first, but
a tube can sit well ahead of that position: the forward tube in
`Projects/BrokenEngineSandbox/Data/Models/BattleshipJesterz86/scene.gltf.model.json`
is about 14 units from the model's origin after its scale. Near a cell edge that
tube can be outside the cell while it is still the nearest one to an enemy in
range. Neither the tube choice nor `HasShipLineOfSight` tests cell containment.

A refused launch leaves the cooldown at or below zero, so the ship tries again
every tick, and each try advances the random stream once. Later random results
in that cell, such as another missile's aim point, then depend on launches that
never happened. The random engine is part of the frame CRC
(`FramePostRenderBase::Crcs`, `Engine/Source/Frame/FrameBase.cpp`). Client and
server do the same draws, so this causes no desync; it is a broken simulation
rule, not a divergence.

This was confirmed by reading the code at commit `61b981255`; no run recorded
the refusal. The behavior predates the analysis session that found it.

## Design

Recommended:

- After the existing `!optionalTarget` check and before the target offset is
  drawn, skip the row when `engine::IsInsideCell(vecTubePosition)` is false. The
  cooldown stays unchanged, as it does for a refused launch now.
- Remove the `bSpawned` check after the `Spawn` call. Containment is the only
  reason `MissilesPostRender::Spawn` refuses, so that branch can no longer run.
  Move its comment about the unchanged cooldown to the new check.
- Raise the base literal in `Frame::kiVersion` (`Frame.cpp`). The random stream
  changes on a refused launch, so computed CRCs change with no collection
  version changing.
- Update the last sentence of `Battleships/AGENTS.md` `## Weapon Invariants`,
  which says `MissilesPostRender::Spawn` refuses the launch, to say that a
  launch whose chosen tube is outside the cell is skipped before any random
  draw and leaves the cooldown unchanged.

Test only the chosen tube. Dropping outside tubes during the choice would let
the ship fire a different tube or at a different enemy, which changes targeting
behavior this Plan does not need to change.

Omni blasters are not affected: their random jitter helps decide the spawn
position, so it cannot be moved after the containment test, and their fire timer
advances whether or not the blaster spawns. Fighters fire a beam and spawn
nothing here.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/BattleshipsCombat.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/AGENTS.md`

## In scope

- `BattleshipsPostRender::SpawnMissiles`: the part after the target choice, that
  is the new containment test, the target offset draw, and the `bSpawned`
  handling.
- The base literal of `Frame::kiVersion` in `Frame.cpp`.
- The refused-launch sentence in `Battleships/AGENTS.md` `## Weapon Invariants`.

## Out of scope

- The enemy and tube choice, the per-target missile cap, and the cooldown value.
- `MissilesPostRender::Spawn`, `SampleShipHitboxOffset`, and other callers of
  either.
- Omni blaster and Fighter beam firing.
- Letting a Battleship launch from a tube outside its cell.

## Acceptance criteria

1. No random draw happens in `SpawnMissiles` for a row whose chosen tube is
   outside the cell, and that row's cooldown is unchanged.
2. A launch from a tube inside the cell makes the same draws in the same order
   as before.
3. The `Frame::kiVersion` base is raised.
4. The BrokenEngineSandbox client and server compile and link.
5. A `/agent-harness` replay determinism check on a newly recorded replay with
   Battleships firing reports no CRC mismatch. The supplied evidence records no
   setup that reproduces a refused launch, so this run does not have to include
   one; code inspection settles criteria 1 and 2.

## Notes

- Tier 3: the change alters the CRC-checked simulation random stream and
  rejects older saves and replays through `Frame::kiVersion`.
- No collection layout, serialized member, wire format, or threading change.
