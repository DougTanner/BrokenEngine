<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T14:58:14.010Z","dependsOn":["Documents/Plans/Game/SwapShipModules.md"],"tier":3} -->
# Replace the Fighter with one that carries modules

## Context

The user asked for a new fighter whose weapons can be removed, with
fixed-direction hardpoints so that different blasters and missile launchers can
be swapped. It replaces the existing Fighter inside the existing Fighters
collection.

The Frigate already carries **modules** (separate models on hardpoints) that
aim, fire, and are swapped during play through `ShipModules` in
`Frame/Collections/Ships/`. This Plan gives the Fighter the same, on two
hardpoints that do not turn, and adds the two modules it needs.

Today the Fighter fires its own instant beam. The beam turret already shares
that mechanic, so the Fighter's use of it can go.

## Design

### Model

`Projects/TestGame/Data/Models/Fighter/Fighter.glb` replaces both Fighter
models, the fleet's and the enemies'. Its `effectHullReaches` entry is its
packed hull reach, so effect lengths start at their authored size. The two sides
then look alike; that follows from one Fighter for both.

The hull reach of the Fighter also sizes the shared navigation tier, so routes
near islands shift a little for Fighters and Omnis.

### Weapons

- Remove the Fighter's beam: `FireBeam`, its aim angle, its cooldown, and its
  light and end-point columns. The beam now belongs to the beam turret alone.
- `Fighters` gets the module columns, `SpawnInfo` members, and calls that
  `Frigates` has, with `kShipHardpointCounts` 2. A spawn payload stays within
  the 128-byte limit: 97 bytes less the beam cooldown's 4, plus 18.
- `kDefaultModules` for the Fighter: a fixed blaster on both hardpoints.

| New module | Size | Turn rate | Weapon | Starting values |
| --- | --- | --- | --- | --- |
| Fixed blaster | Small | 0 | Blaster | Range `kfBlasterTargetRange`, interval 1 s, aim angle 0.1 rad |
| Missile launcher | Small | 0 | Missile | Range `kfBattleshipMissileRange`, interval 2 s, aim angle 90 degrees |

A fixed mount has arc 0, so its angle stays 0 and its target must lie within the
aim angle of its facing. The pilot aims by flying, as with the beam.

### Missiles

The weapon kind `kMissile` uses the existing `Missiles` collection. The
Battleship already holds the rules, so move two parts of `SpawnMissiles` into
shared functions and call them for both:

- counting the missiles that target an enemy against `kiMissilesPerTarget`;
- launching one missile from a position and direction at a chosen enemy, with
  its random target offset and its sound.

A launcher fires one missile per barrel tip in the `PostRender` spawn phase. It
skips a tip outside the cell before the random draw, and stops at the cap.

### Sandbox, if it exists or is still planned

Sandbox is a planned second project that compiles TestGame's sources in place
and sets up test scenes. Its Plans may land before or after this one, and one
scene shows a held Fighter firing its beam at another.

- `Projects/Sandbox/` exists: add new source files to its project files (its
  pair check names a missing one). If that scene exists, make its shooter a held
  Frigate with a beam turret, and name the scene for the beam.
- A Sandbox Plan is still queued in `Documents/Plans/Game/`: make the same
  change to its words about that scene and about the Fighter's weapon, and
  nothing else.

## Critical files

- `Projects/TestGame/Source/Frame/Collections/Fighters/`
- `Projects/TestGame/Source/Frame/Collections/Battleships/BattleshipsCombat.cpp`
- `Projects/TestGame/Source/Frame/Collections/Ships/ShipModules.h` and `.cpp`
- `Projects/TestGame/Source/Frame/Collections/Ships/ShipHitboxes.h` and
  `ShipModels.h`
- `Projects/TestGame/Source/Frame/StatusChange.cpp`
- `Projects/TestGame/Source/Agent/Commands/ServerSimulationHarnessRigs.cpp` and
  `ServerFrameEdit.cpp`

## In scope

- The Fighter rows of `kShipHitboxTypes`, `kuiFighterFleetModel`,
  `kuiFighterRandomModel`, `kShipHardpointCounts`, and `kDefaultModules`.
- Removing the beam from `FightersInterpolate`, `FightersPostRender`, their
  `SpawnInfo`, `Transfer`, `Spawn`, `PostRead`, `ClientInitialize`, and every
  check or document that names its cooldown.
- The Fighter's module columns, calls, and instance transform for drawing.
- `ModuleType` and table rows for the two modules, `kMissile`, and the two
  shared missile functions with the Battleship's calls to them.
- Version bumps, and the Fighters, Battleships, and Ships `AGENTS.md` files and
  harness documents that describe Fighter weapons or parameters.

## Out of scope

- Deleting `RavenStarConflictV2` and `Spaceship`. They stay in the tree unused
  by the game; removing them is a later choice.
- Fighter flight, targeting, fleet tactics, and launch from the Battleship.
- Marking the two sides apart, for example by color.
- A module on the Battleship, and new missile kinds.

## Risk triggers and invariants

Tier 3: checksummed columns, a wire payload, and shared launch code.

- The Battleship's launches keep their order, random draws, cap, and timing.
- No Fighter beam code or value remains.
- The bank and climb tilt move the drawn module only; shots use the heading.

## Acceptance criteria

1. TestGame's client and server build, and a search finds no Fighter beam name
   outside history.
2. An injected Fighter destroys an enemy Fighter with fixed blasters, and does
   not fire while its nose is more than the aim angle off.
3. With missile launchers, its missiles leave the barrel tips, home, and hit,
   and the number targeting one enemy never passes its cap.
4. In the HUD a Fighter's left and right hardpoints take a fixed blaster, a
   missile launcher, or nothing, separately, and are never offered the Frigate's
   medium turrets.
5. Battleships launch missiles as before: same interval and same tubes.
6. Fleet Fighters still launch from the Battleship's bay, escort, and attack.
7. A replay with both sides' Fighters, swaps, and a cell transfer passes the
   determinism check, and a save loads.
8. The user confirms the new model, its size, the modules while banking, and the
   weapons (`.agents/references/visual-verification.md`).
