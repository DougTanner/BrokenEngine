<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T14:58:17.899Z","dependsOn":["Documents/Plans/Game/ReplaceFighterShip.md"],"tier":3} -->
# Add the Bomber ship

## Context

The user asked for a bomber with a removable missile launcher at the front and a
small turret at the back that turns within a limited arc, not a full circle. It
is a new ship type with its own collection, in TestGame and Sandbox.

Ships carry **modules**, separate models on hardpoints that aim, fire, and are
swapped during play, through `ShipModules` in `Frame/Collections/Ships/`. The
missile launcher exists. The Frigate shows how a ship type with modules is
built. The model is `Projects/TestGame/Data/Models/Bomber/Bomber.glb`, with a
fixed small hardpoint in front and a small one with a 120-degree arc facing the
stern.

## Design

`ShipType::kBomber` follows `kFrigate`, and the collections `Bombers` follow
Frigates in every tuple, before the client-only Wrecks. Build them with
`/add-collection` from the Frigate's pattern.

### Behavior

- **Attack runs.** A Bomber flies at its target, launches, turns away when
  close, and comes back, as a Fighter does. The Fighter's functions
  `ChooseFighterFleetTactic` and `ChooseAttackTactic` already do this for one
  type. Give them a ship type, take the clearance tier, the turn-away distances,
  and the side probe from that type, and drop "Fighter" from the first name.
- **Otherwise** a fleet Bomber patrols around its flagship like a Frigate, and
  an enemy one returns to an island.
- **Flight.** A constant flight height and routes around islands, like a
  Frigate; it does not climb over terrain as Fighters do.
- **Death, respawn, waves, and fleet panel** as for the Frigate, with a button
  to add one and no squadron settings.
- Its kept attack target is also what its modules prefer, so the launcher fires
  at the ship being attacked and the rear turret at it or at whoever is behind.

Starting values, as tuning constants: health 40, top speed 30 m/s, turn rate 1.2
rad/s, turn away at 40 m, squadron capacity 4, and a `kiMissilesPerTarget` entry
of 3. It uses the Battleship's clearance tier, so no navigation graph is added,
and its sidecar keeps `navigationObstacle` false, because the box test for line
of sight reads only Battleships.

### Modules

| Hardpoint | Default | Fits |
| --- | --- | --- |
| Front | Missile launcher | Every small module, or none |
| Rear | Rear turret | Every small module, or none |

The rear turret is new: small, turn rate 3 rad/s, a blaster with range
`kfBlasterTargetRange`, interval 0.4 s, and aim angle 0.05 rad. Its limited arc
comes from the Bomber's hardpoint, so the same turret turns freely on a hull
whose hardpoint allows a full circle.

### Sandbox, if it exists or is still planned

Sandbox is a planned second project that compiles TestGame's sources in place
and sets up test scenes. Its Plans may land before or after this one.

- `Projects/Sandbox/` exists: add the new source files to its project files (its
  pair check names a missing one), and add a Bomber to each scenario whose
  description says every or all ship types. If `ShipOrders::kHoldPosition`
  exists, a Bomber obeys it as the other types do.
- A Sandbox Plan is still queued in `Documents/Plans/Game/`: change only words
  that count or list the ship types without the Bomber where every type is
  meant.

## Critical files

- `Projects/TestGame/Source/Frame/Collections/Bombers/` (new)
- `Projects/TestGame/Source/Frame/Collections/Ships/`
- `Projects/TestGame/Source/Frame/Collections/Fighters/Fighters.cpp`
- `Projects/TestGame/Source/Frame/Frame.cpp`, `Frame.h`, `FrameCollections.h`,
  `StatusChange.h`, `StatusChange.cpp`, and `TerrainUtils.h`
- `Projects/TestGame/Source/Fleet.h`
- `Projects/TestGame/Source/Network/`
- `Projects/TestGame/Source/Ui/Screens/HudScreen.cpp`
- `Projects/TestGame/Source/Agent/`
- `Projects/TestGame/Data/TuningConstants.json`

## In scope

- The `Bombers` collections with their `AGENTS.md`, render file, profile rows,
  project membership, module columns, and module calls.
- The ship-type parameter of `ChooseFighterFleetTactic`, `ChooseAttackTactic`,
  `AttackOrStartVeerOff`, and `ContinueVeerOff`, and the Fighter's calls.
- The `ModuleType` and table row for the rear turret, and the Bomber's
  `kShipHardpointCounts` and `kDefaultModules`.
- Every per-type list or switch that names `ShipType::kFrigate`, and the fleet,
  packet, status-change, panel, statistics, and agent-command sites that name
  Frigates.
- Version bumps and the documents that list the ship types.

## Out of scope

- Bombs, and any weapon that falls.
- Bomber squadron settings, escort slots, and launching from the Battleship.
- Changing how Fighters, Frigates, or Omnis behave.
- Merging the ship collections into one.

## Risk triggers and invariants

Tier 3: a new checksummed collection, new wire tags, and new fleet save data.

- Giving the Fighter's tactic functions a ship type changes no Fighter result:
  same constants, reads, and random draws.
- The rear turret's angle never passes half its hardpoint's arc.
- Client and server hold the same shared columns in the same order.

## Acceptance criteria

1. TestGame's client and server build in Debug, Profile, and Release.
2. An injected Bomber flies at an enemy, launches missiles from the front, turns
   away, and attacks again.
3. An enemy placed behind it draws rear-turret fire. Stepping tick by tick, the
   turret stays within 60 degrees of the stern, and an enemy ahead never draws
   its fire.
4. The same rear turret mounted on a Frigate through the HUD turns past 60
   degrees.
5. Removing the launcher leaves a Bomber whose front hardpoint never fires and
   whose rear turret still does.
6. A fleet Bomber can be added, dies, respawns with its chosen modules, and
   follows its flagship to another cell. Enemy waves contain Bombers when the
   fleet does.
7. A replay with Bombers of both sides, swaps, and a cell transfer passes the
   determinism check, and a save loads.
8. The user confirms the look, the attack runs, and the turret's limited turn
   (`.agents/references/visual-verification.md`).
