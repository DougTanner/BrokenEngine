<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T14:57:57.846Z","dependsOn":["Documents/Plans/Game/WaitForShipModels.md"],"tier":3} -->
# Add the Frigate ship

## Context

The user asked for a frigate with a couple of turret spots, in TestGame and
Sandbox, as a new ship type with its own collection. This Plan adds the ship
without weapons. Later Plans mount and fire its turrets, so until then a Frigate
flies, takes damage, and dies, but does not shoot.

The model is `Projects/TestGame/Data/Models/Frigate/Frigate.glb`. TestGame has
three ship types today: Fighters, Omnis, and Battleships. Each is a pair of
collections, a fleet side and an enemy side share each type, and
`ShipController` picks a row's script and its model.

## Design

`ShipType::kFrigate` follows `kBattleship`, and the collections `Frigates`
follow Battleships in every tuple, before the client-only Wrecks. Build them
with `/add-collection`.

### Behavior

The Frigate steers like an Omni and moves like a Battleship:

- **Steering.** In its flagship's cell a fleet Frigate patrols around the
  flagship, and circles its kept attack target once weapons are free. An enemy
  Frigate circles its kept attack target, or the enemy flagship when its orders
  say so, and otherwise returns to an island. That code is inside
  `OmnisPostRender::Update` today. Move it, with `OmniCirclingPoint`, into one
  function in `FleetCoordination` that takes the ship type and the circling
  distance, and call it for both types. On a clearance tier other than the
  firing tier, flying at the target also needs sight on the ship's own tier, as
  the Battleship's chase does.
- **Movement.** `HeadingMovementConstants` with a limited turn rate, the shared
  terrain bounce, pushers, and terrain avoidance, at a constant flight height.
- **Patrol.** `ComputeNavigation` patrols an Omni around its flagship; it does
  the same for a Frigate. `ChooseFleetTactic` gives an escort slot only to
  Fighters.
- **Death.** Staged explosions while the hull shrinks, as an Omni dies. No
  wreck. A fleet Frigate can die and respawns after `kRespawnDelay`.

Starting values, as tuning constants: health 100, top speed 22 m/s, turn rate
0.7 rad/s, circling distance 40 m, squadron capacity 2. They keep it faster than
the Battleship it follows and able to hold the circle.

### Other rules

- Both controllers use the same Frigate model.
- It uses the Battleship's clearance tier, so no navigation graph is added and
  no other ship's routes change. Its sidecar keeps `navigationObstacle` false,
  because the box test for line of sight reads only Battleships.
- Players add and destroy Frigates in the fleet panel like Fighters and Omnis.
  Frigate squadrons have no settings.
- Enemy waves mirror fleet Frigates through the existing per-type loop.
- `kiMissilesPerTarget` gets a Frigate entry of 6.
- `IsAdoptableStatusChange` treats every ship that is not a Fighter or an Omni
  as a Battleship; test for the Battleship by name instead.

### Sandbox, if it exists or is still planned

Sandbox is a planned second project that compiles TestGame's sources in place
and sets up test scenes. Its Plans may land before or after this one.

- `Projects/Sandbox/` exists: add the new source files to its project files (its
  pair check names a missing one), and add a Frigate to each scenario whose
  description says every or all ship types. If `ShipOrders::kHoldPosition`
  exists, a Frigate obeys it as the other types do.
- A Sandbox Plan is still queued in `Documents/Plans/Game/`: change only its
  words that count or list the ship types as three, such as "all three types"
  and "both models of every ship type", so they mean every ship type and every
  model. A combat check among them means every armed type, because this Frigate
  has no weapon yet.

## Critical files

- `Projects/TestGame/Source/Frame/Collections/Frigates/` (new)
- `Projects/TestGame/Source/Frame/Collections/Ships/`
- `Projects/TestGame/Source/Frame/Collections/Omnis/OmnisUpdate.cpp`
- `Projects/TestGame/Source/Frame/Frame.cpp`, `Frame.h`, `FrameCollections.h`,
  `StatusChange.h`, `StatusChange.cpp`, and `TerrainUtils.h`
- `Projects/TestGame/Source/Fleet.h`
- `Projects/TestGame/Source/Network/`
- `Projects/TestGame/Source/Ui/Screens/HudScreen.cpp`
- `Projects/TestGame/Source/Agent/`
- `Projects/TestGame/Data/TuningConstants.json`

## In scope

- The `Frigates` collections with their `AGENTS.md`, render file, profile rows,
  and project membership.
- The shared steering function and the Omni's call to it.
- Every per-type list or switch that must name the new type: `ShipType` and
  `ShipTypeName`; `ForEachShipType`, `VisitShip`, and `ShipPosition`;
  `ShipHitboxes.h` and `ShipModels.h`; `kShipTypeClearanceTiers`; the one-tick
  bounds and `AvoidTerrain` in `ShipBehaviours`; `ChooseFleetTactic` and
  `ComputeNavigation`; `ApplyUpdateStatusChanges`; `ValidateShipKinematics`; the
  spawn and transfer tags with `SpawnTraits` and `DefaultDataForType`; the three
  per-type arrays in `Fleet.h` and the sizes in `FleetSyncMessage`;
  `QueueFleetSpawn` and `SpawnFleetMember`; `HydrateReceivedFullState`; the
  panel buttons and display order; cell statistics and counters; `query_frame`,
  `query_collection`, `describe_scene`, `inject_payload`, `edit_frame`, and
  replay capture counts.
- The frame, `FrameInput`, and protocol version bumps those changes require.
- Documents that list the ship types: the `AGENTS.md` files of the folders
  above, `Projects/TestGame/Documents/AgentHarness/`, and
  `Documents/Architecture/`.

## Out of scope

- Hardpoints, modules, and weapons.
- Changes to how Fighters, Omnis, or Battleships behave.
- Frigate squadron settings and a Frigate as flagship.
- Merging the ship collections into one.

## Risk triggers and invariants

Tier 3: a new checksummed collection, new wire tags, and new fleet save data.

- Moving the Omni's steering changes no Omni result: same reads, same random
  draws, same order.
- The fleet's flagship is still its one Battleship.
- Client and server hold the same shared columns in the same order.

## Acceptance criteria

1. TestGame's client and server build in Debug, Profile, and Release.
2. The panel's Frigate button adds a member that appears in `query_frame`, stays
   within the patrol radius of its flagship, and follows it to another cell with
   its health unchanged.
3. Injected Frigates of both controllers circle an enemy in range for 60
   simulated seconds beside an island, and the server log has no terrain
   start-overlap warning for a Frigate after its first second.
4. Blaster hits kill a Frigate. A fleet one is a member marked dead, then alive
   again after the respawn delay.
5. With Frigates in a fleet, enemy waves contain Frigates.
6. A replay recorded with Frigates of both sides, including one cell transfer,
   passes the determinism check, and a save made with them loads.
7. The user confirms the look, turning, and death
   (`.agents/references/visual-verification.md`).
