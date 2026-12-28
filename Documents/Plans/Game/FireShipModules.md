<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T14:58:06.004Z","dependsOn":["Documents/Plans/Game/TurnShipModules.md"],"tier":3} -->
# Fire the Frigate's turrets

## Context

The Frigate carries a twin blaster turret and a beam turret, each a **module**
on one of its hardpoints. They already choose a target and turn toward it within
their arc (`ShipModules` in `Frame/Collections/Ships/`). This Plan makes them
fire.

The Fighter owns an instant beam today (`FireBeam` in `FightersCombat.cpp`). The
beam turret takes over that mechanic: one implementation, moved out of the
Fighter, which keeps using it until the new Fighter replaces its weapons.

Recommendation this Plan follows, which the user saw and did not object to: the
simulated turret angle decides where shots go.

Facts from the code:

- Bolts of every type do the same damage, `kfBlasterDamage`, and hit in three
  dimensions, so a flat bolt from a raised turret would pass over a low target.
- Weapon code spawns bolts in the `PostRender` spawn phase. The Fighter beam
  fires at the end of its `PostCollision` hook, so it sees that tick's hits.

## Design

### One rule for every module weapon

The module table gains a weapon kind, `kBlaster` or `kBeam`, and a fire
interval. A new checksummed column, `pNextModuleFireTimes`, holds one countdown
per hardpoint. It travels with a transfer, 8 bytes for a Frigate.

A module fires when all of this holds in the current frame:

- the ship is alive, not leaving the cell, and past its arrival grace;
- the countdown is at or below zero;
- the target the update chose is still alive, in range of the hardpoint, and in
  sight from it;
- the barrel is within the module's aim angle of the wanted direction.

Firing sets the countdown to the interval. A shot leaves every barrel tip of the
module, and a tip outside the cell is skipped before any random draw.

| Module | Weapon | Starting values |
| --- | --- | --- |
| Twin blaster turret | Blaster | Range `kfBlasterTargetRange`, interval 0.4 s |
| Beam turret | Beam | The Fighter beam's range, damage, interval, and aim angle |

### Blaster

- The wanted direction leads the target with `ComputeLeadPosition`, in the turn
  as well as the shot, from the hardpoint.
- A bolt takes the turret's direction, the Omni's angle jitter, and the climb or
  dive that brings it to the target's height at the target's distance.
- All blaster modules share one bolt type, registered by `ShipModules` with the
  Omni bolts' light and wind settings and an effect scale of 1.
- The bolt speed `kfOmniBlastersSpeed` becomes `kfBlasterSpeed`, since it is no
  longer the Omni's alone.
- The launch sound plays only when `Spawn` accepts the bolt.

### Beam

- Move what a beam hit does into a shared file: damage through the target's
  `ApplyHitDamage`, the line light with its fade, the impact light, and the
  sound. The Fighter's own target choice stays where it is.
- The turret's line runs from its barrel tip, posed again at each `Interpolate`
  update, to the stored end point. Its light handles and end points are
  client-only columns, and the handles are owned, as `pBeamAreaLights` is.
- Drop "Fighter" from the moved names: the constants, the tuning key
  `kfFighterBeamRange`, `SyncFighterBeam`, the `gFighterBeam*` light wrappers,
  the `gFighterBlaster*` sound wrappers, which only the beam uses, and their
  Tweaks labels.

### Sandbox, if it exists or is still planned

Sandbox is a planned second project that compiles TestGame's sources in place
and sets up test scenes. Its Plans may land before or after this one.

- `Projects/Sandbox/` exists: add new source files to its project files (its
  pair check names a missing one), and add the module bolt to a landed weapon
  list.
- A Sandbox Plan is still queued in `Documents/Plans/Game/`: change only the
  words this change makes false, which are the count of blaster bolt types and
  the claim that only a Fighter can show the beam.

## Critical files

- `Projects/TestGame/Source/Frame/Collections/Ships/ShipModules.h` and `.cpp`
- `Projects/TestGame/Source/Frame/Collections/Ships/ShipBeam.h` and `.cpp` (new)
- `Projects/TestGame/Source/Frame/Collections/Frigates/`
- `Projects/TestGame/Source/Frame/Collections/Fighters/`
- `Projects/TestGame/Source/Frame/Collections/Omnis/OmnisUpdate.cpp` and
  `OmnisCombat.cpp`
- `Projects/TestGame/Source/Frame/HealthDamage.h`
- `Projects/TestGame/Source/Ui/LightingWrappers.h` and `SoundWrappers.h`
- `Projects/TestGame/Source/Ui/Screens/TweaksScreen/`
- `Projects/TestGame/Data/TuningConstants.json`

## In scope

- The weapon columns of the module table, the countdown column with its
  `SpawnInfo` member, read check, and version bumps, and lead aiming in the
  module update.
- Firing calls in the Frigate's `Spawn` and `PostCollision` hooks.
- The module bolt type, the shared beam, the renames above, and the client-only
  beam columns.
- `query_collection` module fields, and the `AGENTS.md` and harness documents
  that describe the beam, the bolts, and the renamed values.

## Out of scope

- Damage per module or per bolt type, ammunition, heat, and recoil.
- Missiles from a module; the Fighter's Plan adds the launcher.
- Any change to what the Fighter's beam, the Omni's blaster, or the Battleship's
  missiles do.
- New sounds, textures, or effects.

## Risk triggers and invariants

Tier 3: a new checksummed column, a wire payload, and code that both builds must
run identically.

- A shot's horizontal direction comes from the simulated angle, never from the
  drawn model or the target.
- The Fighter's beam keeps its range, damage, interval, order of shooters, and
  tie-break.
- Lights, lines, and sounds stay out of the checksum.
- A read rejects a countdown that is not finite or is above the module's
  interval.

## Acceptance criteria

1. An injected Frigate destroys a Fighter and lowers an Omni's shield, at the
   same height and with a Fighter raised over terrain.
2. In the tick a bolt appears, its position is at a barrel tip and its
   horizontal direction is within the jitter of that turret's reported bearing.
3. A turret whose target lies outside its arc, out of range, or behind an island
   does not fire.
4. The beam turret's target loses the beam damage in the tick it fires, and
   shots come one interval apart.
5. An injected Fighter beside one enemy hits it for the same damage and at the
   same interval as before the change.
6. A replay with Frigates and Fighters fighting across a cell edge passes the
   determinism check.
7. The user confirms bolts and beams leave the barrels, the beam's fade, and the
   renamed Tweaks sliders (`.agents/references/visual-verification.md`).
