<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T14:58:21.909Z","dependsOn":["Documents/Plans/Game/SwapShipModules.md"],"tier":3} -->
# Replace the Omni with a flying saucer

## Context

The user asked for a new omni ship like a flying saucer, with a small,
fast-firing turret in the middle that turns a full circle. It replaces the
existing Omni inside the existing Omnis collection.

Ships carry **modules**, separate models on hardpoints that aim, fire, and are
swapped during play, through `ShipModules` in `Frame/Collections/Ships/`. The
Saucer model (`Projects/TestGame/Data/Models/Saucer/Saucer.glb`) has one small
hardpoint in its center with a 360-degree arc.

Today the Omni has a blaster of its own: the hull turns toward the target and
alternates between two offsets. With a turret that turns by itself, a hull that
still followed the target would hide the turret's turning.

## Design

### Model

The Saucer replaces both Omni models, the fleet's and the enemies'. Its
`effectHullReaches` entry is its packed hull reach. The two sides then look
alike; that follows from one saucer for both. The shield already sizes itself
from the hull reach.

### Weapon

- `Omnis` gets the module columns, `SpawnInfo` members, and calls the other
  ships have, with `kShipHardpointCounts` 1. Size its arrays by that count: with
  the blaster countdown's 4 bytes removed and 9 added, a spawn payload is 116 of
  the 128 bytes allowed.
- The default module is the rapid turret, which is new: small, turn rate 4
  rad/s, a blaster with range `kfBlasterTargetRange`, interval 0.2 s, and aim
  angle 0.05 rad.
- Remove the Omni's own blaster: `SpawnBlasters`, `AcquireTarget`, the
  countdown, the fire and barrel-side flags, and its two bolt types. Every
  blaster is now a module with the shared bolt type, so the light, sound, and
  wind wrappers of the Omni's blaster and their Tweaks labels lose "Omni".

### Hull direction

The hull turns toward the direction it flies, `pVecAiDirections`, at the turn
speed it has now, and holds while it has none. `pVecWantedDirections` then has
no reader and goes. The aim debug drawing uses the turret's direction instead.

### Healing and transfer lock

A module call takes one flag from the ship: whether it may fire this tick. The
Omni clears it while `kHealing` is set and during its transfer lock, so its
turret returns to rest and holds fire, as its blaster does today. In the tick
that its armor and shield become full, the turret picks a target again, and it
fires once it points there. Healing, the heal beam, shield, armor, and squadron
settings do not change.

### Sandbox, if it exists or is still planned

Sandbox is a planned second project that compiles TestGame's sources in place
and sets up test scenes. Its Plans may land before or after this one.

- `Projects/Sandbox/` exists: add new source files to its project files (its
  pair check names a missing one), remove the two Omni bolt types from a landed
  weapon list, and use the renamed Tweaks labels in its scenario table. Its
  shield and healing scenes need no other change.
- A Sandbox Plan is still queued in `Documents/Plans/Game/`: change only the
  words this change makes false, which are the count of blaster bolt types and
  the Tweaks labels that name the Omni's blaster.

## Critical files

- `Projects/TestGame/Source/Frame/Collections/Omnis/`
- `Projects/TestGame/Source/Frame/Collections/Ships/ShipModules.h` and `.cpp`
- `Projects/TestGame/Source/Frame/Collections/Ships/ShipTypes.h`,
  `ShipQueries.h`, `ShipQueries.cpp`, `ShipHitboxes.h`, and `ShipModels.h`
- `Projects/TestGame/Source/Agent/`
- `Projects/TestGame/Source/Ui/LightingWrappers.h`, `SoundWrappers.h`, and
  `WindDepositsWrappers.h`
- `Projects/TestGame/Source/Ui/Screens/TweaksScreen/`

## In scope

- The Omni rows of `kShipHitboxTypes`, `kuiOmniFleetModel`,
  `kuiOmniRandomModel`, `kShipHardpointCounts`, and `kDefaultModules`.
- The Omni's module columns, calls, and instance transform for drawing, and the
  may-fire flag of the module calls.
- The rapid turret's `ModuleType` and table row.
- Removing the blaster and `pVecWantedDirections` from both Omni structs, their
  `SpawnInfo`, `Update`, `Spawn`, `Transfer`, `PostRead`, and `Register`, with
  `ShipFlags::kFireBlaster`, `ShipFlags::kBlasterSpawnLeft`, `AcquireTarget`,
  and anything only they used.
- The hull turn in `OmnisInterpolate::Update` and `RenderCombatAim`.
- The renames above, version bumps, and the Omnis, Ships, and Blasters
  `AGENTS.md` files and harness documents that describe the Omni's weapon.

## Out of scope

- Renaming `ShipType::kOmni`, the `Omnis` collection, or the word Omni in the
  HUD.
- Deleting `SpaceGliderGltf` and `SpaceFighter`. They stay in the tree unused by
  the game; removing them is a later choice.
- Omni movement, patrol, healing amounts, and shield values.
- Marking the two sides apart, for example by color.

## Risk triggers and invariants

Tier 3: removed and added checksummed columns, a wire payload, and freed flag
bits.

- A fleet Omni still never dies, and heals only near its flagship.
- A healing or transfer-locked Omni never fires.
- One bolt type serves every blaster, registered in the same order on client and
  server.

## Acceptance criteria

1. TestGame's client and server build, and a search finds no Omni blaster code.
2. With one enemy placed in turn at eight bearings around an injected Omni, the
   turret points at and fires at each while the hull points along its flight,
   and it crosses the stern without going the long way round.
3. At zero armor a fleet Omni stops firing, goes to its flagship, shows the heal
   beam, heals, and fires again when full.
4. An Omni does not fire in its first second after a cell transfer.
5. In the HUD the Omni's one hardpoint takes any small module or none.
6. Shield hits, the shield falling, and armor damage behave as before.
7. A replay with both sides' Omnis, healing, swaps, and a cell transfer passes
   the determinism check, and a save loads.
8. The user confirms the saucer, its turret, the shield's fit around both, and
   the weapon (`.agents/references/visual-verification.md`).
