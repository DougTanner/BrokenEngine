# Flagship Pinned Against Terrain Blocks Fighter Launch

A fleet's flagship Battleship can stay stuck nose-first against terrain. While
it is stuck, Fighters added to that fleet never spawn. The defect predates the
fleet-replay change: the Fighter launch branch and all Frame navigation code are
older than that change, and its acceptance run found the defect. This is an
Investigation, not a Plan, because no one has decided yet which term holds the
ship.

Status, 2026-12-22: parts of this note describe older code, so reproduce the
problem on current code before acting on it. In current code, `SpawnFleetMember`
takes each launch pose from the Battleship model's packed `fighterLaunchBays`,
not from a point 3 m off the bow. It skips a bay that terrain or the cell bounds
block and tries the next one, so these checks stop a launch only when no bay is
left. The launch interval is not one of its early returns; its caller,
`TickRespawnTimers`, checks it. `kfBattleshipMaxTurnRate`
(`Projects/BrokenEngineSandbox/Data/TuningConstants.json`) is below the 1.0
clamp recorded under Symptom. `AvoidTerrainRows`
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipBehaviours.cpp`)
skips a fleet ship whose AI direction is outside its heading cone.

## Symptom

- In a live game and in its recordings, the flagship stayed at about (-242,-245)
  in cell (0,1), between islands #10 and #11. For thousands of ticks it stayed
  inside a box of 1.2 m x 0.5 m.
- It faced NNE while its AI direction pointed S and then W. The sign of its
  velocity kept flipping, and its delta rotation sat at the 1.0 clamp.
- Its wanted cell was (-1,1), but it never changed cell again.

## Consequence: Fighters never launch

- `SpawnFleetMember` returns at the terrain-avoidance gate
  (`Projects/BrokenEngineSandbox/Source/Network/Server/ServerFleetManager.cpp`).
  The gate waits on purpose while terrain is ahead of the launch pose
  (`vecLaunchPosition`), which is 3 m off the bow. The members stay dead, and
  their respawn timers keep getting more negative.
- Elimination proved that this gate is the return taken. The other early returns
  are the launch interval (`iNextFighterLaunchTick` in `TickRespawnTimers`), the
  cell lookup (`mCells.contains`), the flagship row lookup
  (`FindShipByGlobalId`), and the cell bounds test (`engine::IsInsideCell`).
- The gate works as designed. The root cause is the pinning.

## Suspected mechanism (not proven)

- Steering: `SteerHeading` sets `fDeltaRotation` toward `vecAiDirection`
  (`BattleshipsPostRender::Update` in
  `Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/Battleships.cpp`).
- Bounce: on contact, `ApplyTerrainBounce`
  (`Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipBehaviours.cpp`)
  overwrites `fDeltaRotation` with ±`kfTerrainBounceRotation` (8.0). The sign
  comes from the heading crossed with the contact normal, not from the wanted
  direction. The bounce also reflects the velocity about the normal
  (`XMVector3Reflect`).
- Ramp: `BattleshipsPostRender::Update` passes the result to
  `RampHeadingTurnRate` (`ShipBehaviours.cpp`). It moves the previous tick's
  turn toward the result by at most `kBattleshipMovement` `fTurnAcceleration`
  times the tick time, and clamps it to `fMaxTurnRate`.
- Navigation avoidance blends only 0.5% of its wanted turn into the current turn
  each tick (`AvoidTerrain` in
  `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipBehaviours.cpp`,
  `ComputeTerrainAvoidance` in
  `Projects/BrokenEngineSandbox/Source/Frame/TerrainUtils.cpp`, factor
  `kfDeltaAngleChangeAvoidTerrain`, 0.995).
- Hypothesis: steering and the bounce push the turn in opposite directions on
  alternate ticks, and the reflected velocity keeps the hull at the shore.

## Open decision

1. First prove which term holds the ship. At that spot, log the per-tick
   steering `fDeltaRotation`, the bounce sign and contact normal, and any path
   recompute.
2. Then choose a fix:
   - make the bounce turn agree with the wanted direction;
   - skip or invert steering while in contact;
   - reverse away from the terrain;
   - give the Fighter launch a fallback pose. This only hides the symptom.

## Proposed acceptance

- A Fighter added to a fleet whose flagship moves freely in a cell other than
  the origin spawns within 2 ticks.
- A flagship never stays pinned against terrain while its wanted direction
  points away from it.

## Notes

- Any fix is Tier 3, because it changes PostRender ship movement and therefore
  the determinism and CRC results.
- The Battleship and Fighter collections stay parallel
  (`Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/AGENTS.md`),
  so a movement fix applies to both.
- Session worktrees do not check out the island heightfields. Run
  `git sparse-checkout disable` or a Local generation build before you measure
  terrain heights.
