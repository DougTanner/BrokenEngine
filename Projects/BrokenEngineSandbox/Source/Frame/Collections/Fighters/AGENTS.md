# Fighters - Heading-Steered Combat Ships

Fighters combine heading-based steering, health and damage, a hit-scan beam, and
client skeletal rendering. Battleships mirror this collection
(`../Battleships/AGENTS.md`).

## Behavior Invariants

- A fleet-controlled fighter in its flagship's cell steers by its fleet's
  stance (`../Ships/AGENTS.md` `## Fleet Coordination Invariants`): in escort
  it closes on and holds its own slot on the fleet's escort clock
  (`../Ships/FleetCoordination.cpp`), a point `kfEscortDistance`
  (`../Ships/FleetCoordination.h`) from the flagship. The fleet's non-dying Fighters in the cell's previous frame share
  the circle evenly in global-ID order, and the clock turns clockwise once per
  `kiEscortLapTicks` as a pure function of the frame tick, never stored. It aims
  ahead of its slot along the slot's path under the escort tactic's own maximum
  speed, `ShipTactic::fMaximumSpeed` from `ChooseFleetTactic`, which rises while
  it trails its slot and falls while it is ahead; every other tactic keeps
  `kFighterMovement`'s. Weapons free it attacks. Outside that cell it keeps the
  shared fleet navigation. A random-spawn fighter attacks whenever its cell's
  previous frame holds an enemy ship, finishes a veer-off in progress even when
  none remains, and otherwise heads for the nearest island center, setting the
  return-to-island state with distance hysteresis, or only ramps its turn rate
  to zero in a cell with no island candidates.
- A fleet fighter follows its squadron's two settings, `ShipOrders` bits on its
  row written only as `../Ships/AGENTS.md` `## Ship Invariants` defines, so
  client, server, and replay agree (`../../../Network/Server/AGENTS.md`
  `## State Ownership`). Patrol (`kSeekAndDestroy` clear) is the fleet
  behaviour above. Seek and Destroy, in any cell and ignoring its flagship and
  the fleet's wanted cell, attacks as a random-spawn fighter does but with its
  pick imposed even while hidden; with no enemy in its cell it idles in place
  (`../Ships/AGENTS.md` `## Turning Invariants`). It stays roaming either way,
  so a switch back to Patrol recomputes its path. Same Target (`kSharedTarget`)
  gives every row in a cell of the squadron `kSquadron1` names one
  shared target, chosen without line of sight (`FindSquadronTarget`,
  `../Ships/FleetCoordination.cpp`). In Patrol it applies only while weapons
  free; Seek and Destroy with Same Target off picks from the row itself. Both
  picks run before a veer-off continues, so a veering row also stores the
  current target.
- Attack heads for its target's aim point, the target's `ShipAimPoint` for
  the fighter's registry id (`../Ships/AGENTS.md` `## Ship Invariants`), while
  the target is in sight; a hidden target's route still leads to its origin.
  Its target is its kept attack target (`../Ships/AGENTS.md`
  `## Ship Invariants`), picked from itself in x/y for a random-spawn fighter,
  by the squadron settings above, or the enemy flagship for a
  `kTargetFlagship` row. Within the `kfVeerOffStartDistanceSquared` x/y
  distance of the aim point it sets `ShipFlags::kVeerOff`, stores the aim
  point, shifted so the fighter turns to the clear side when only one side is
  blocked (`AttackOrStartVeerOff`), in `pVecVeerOffPoints`, and routes away
  from that veer-off point (`FleeRouteWaypoint`) until the
  `kfVeerOffEndDistanceSquared` x/y distance from it, then attacks again while
  an enemy remains. A fleet fighter's attack, veer-off, or escort tick leaves
  the row roaming (navigation direction -1). `kVeerOff` clears in escort, for
  a Patrol fighter outside the flagship's cell, and on spawn and transfer
  arrival.
- Steering turn rate crosses cell boundaries with the ship rather than
  restarting on arrival.
- Direct blaster hits arrive through collision; missile splash damage arrives
  through the area-damage phase; a beam hit arrives in the shooting Fighter's
  PostCollision hook (`## Weapon Invariants`). Destruction applies horizontal
  knockback and a staged explosion sequence. Separation and pusher death
  ownership follow the [shared ship policy](../Ships/AGENTS.md#ship-invariants).
- Live Fighter vertical speed lives in `FightersPostRender::pVecVelocities` Z,
  bounded by `FightersPostRender::IsVerticalSpeedInRange`: it carries across
  transfer and is zeroed on genuine spawn (transfer-marker selection follows
  `../AGENTS.md` `## Game-Specific Rules`) and for rows already dying when
  PostRender Update runs. Velocity Z is excluded from horizontal velocity
  calculations (horizontal movement, pusher push, and terrain bounce). Live
  Fighters exclude `engine::PusherFlags::kTypeObstacle` in `ApplyPusherPush` and
  climb over blockers (under the shared `NavRectangleBoard` rule in
  `../Ships/AGENTS.md` `## Ship Invariants`) using the previous-frame
  `NavigationBlockerBoard` snapshot (`../Ships/ShipBehaviours.h` and
  `../Ships/ShipBehaviours.cpp` own blocker selection and inflated box
  construction). Non-launching live rows climb proactively over upcoming
  blockers and stay clear through linear render interpolation without a blocker
  pass in `FightersInterpolate::Update` or `FramePostRender::Update`;
  `FightersPostRender::Update` (`Fighters.cpp`) owns the lookahead clip,
  clearance calculation, floor enforcement, and vertical-speed clamping. Terrain
  lookahead (`kfFighterTerrainLookaheadTime`,
  `kiFighterTerrainLookaheadSamples`) and capital-ship blocker lookahead
  (`kfFighterBlockerLookaheadTime`) are separate; terrain lookahead samples the
  current cell's elevation grid through `CellElevationSampler::Sample`, bounded
  by `kfCellLandMarginMeters` under the
  [engine elevation-grid contract](../../../../../../Engine/Source/Frame/AGENTS.md#architecture),
  so neighboring-cell terrain takes effect after transfer switches to the
  destination cell's grid. The blocker lookahead clip loop uses Fighter velocity
  relative to each blocker to collect proactive climb and next-tick clearance
  heights; after applying any launch exemption, floor enforcement combines the
  flight, terrain, and blocker floors and clears downward vertical speed when a
  live Fighter is at or below that combined floor before vertical steering runs.
  Genuine fleet Fighter spawns (`!bTransfer` and `ShipController::kFleet`) set
  `ShipFlags::kLaunching` in `FightersPostRender::Spawn`; for live rows (dying
  rows skip the launch check), `FightersPostRender::Update` tests the
  post-correction position against every blocker's inclusive horizontal
  footprint in its blocker clip loop. While `kLaunching` is set and the live row
  lies inside or on any horizontal blocker footprint, capital-ship blocker floor
  and lookahead are suppressed while terrain floor and lookahead still apply,
  and on the first live tick outside all horizontal blocker footprints
  `kLaunching` clears and that tick's blocker clip values take effect. Launch
  mode is local to the spawn cell (`bTransfer` transfers do not carry
  `kLaunching`), and saved-row eligibility follows the
  [shared ship policy](../Ships/AGENTS.md#ship-invariants). For a non-launching
  Fighter arriving over a blocker (starting height follows the same
  [shared ship policy](../Ships/AGENTS.md#ship-invariants)), its first
  `FightersPostRender::Update` enforces the blocker floor and raises it if its
  height is below that floor when its post-movement, post-correction clip hits a
  blocker within the next tick; similarly, a blocker spawned or transferred onto
  an existing non-launching Fighter is seen by `NavigationBlockerBoard` on the
  next tick's `FightersPostRender::Update`, so overlap can persist for that
  single rendered interval. Interpolate Update integrates `pVecVelocities`,
  clamping live rows to `EffectiveShipFlightHeight` and `RaiseAboveTerrain` as
  the last-resort hard floor, while dying rows overwrite Z from previous Z
  toward `EffectiveShipFlightHeight` at `kfFighterClimbRate` via
  `StepHeightTowards` and skip `RaiseAboveTerrain` so elevated dying Fighters
  descend into `ApplyTerrainBounce`. See `FightersPostRender::Update` and
  `FightersInterpolate::Update` (`Fighters.cpp`) for the exact sampling,
  braking, clamping, and write sequence.
- Render computes nose pitch directly from `FightersPostRender::pVecVelocities`
  Z (`kfFighterClimbRate` and `kfFighterClimbTilt`) with no stored client tilt
  column, while the simulated heading stays yaw-only.
- Effect lengths and collision dimensions follow the
  [shared ship policy](../Ships/AGENTS.md#ship-invariants).
- The simulation keeps the Interpolate `pDestroyedTimes` at the -1 spawn
  sentinel or in [0, `kFighterDestroyTime`]. The Interpolate `PostRead` rejects
  any other row on every Frame read.
- Arrival grace and the beam cooldown count down unconditionally before
  behavior gating. While the decremented grace remains positive, a non-exploding
  fighter retains carried motion, pusher response, and live terrain lookahead
  and vertical steering while skipping navigation and AI steering, horizontal
  acceleration, drag, terrain avoidance, and firing. Ordinary behavior resumes
  in the same tick that grace reaches zero; exploding fighters continue through
  the existing death path.
- The PostRender Spawn phase hook never creates fighters, despite the name: it
  only emits the staggered death explosions. Creation is the separate
  `SpawnInfo` overload of `Spawn`, called from the frame's random-spawn waves
  and from the post-tick batch's spawn and transfer status changes. It is an
  asserting overload of the engine bounds rule
  (`../../../../../../Engine/Source/Frame/AGENTS.md` `## Architecture`).
  Creation logic belongs in that overload, not in the phase hook, which runs per
  tick per ship.
- Cross-phase field ownership: the steering delta rotation (this tick's turn
  amount) lives in the Interpolate struct and is read by Interpolate Update and
  by Render, but it is ramped and written from PostRender Update. That crossing
  is deliberate — do not "fix" it by moving the field to PostRender, which would
  change the CRC member set and the render read path. The position, corrected
  under the shared ship policy, and the client-only beam light handle
  `pBeamAreaLights`, which it releases and clears (`## Weapon Invariants`), are
  the only other Interpolate fields PostRender Update writes; do not treat any
  other Interpolate field as writable from PostRender Update.

## Weapon Invariants

- The beam fires at the end of the PostRender PostCollision hook, in one
  sequential pass over the rows in ascending order. Fighters' PostCollision
  runs after the Blasters' and Missiles' and before the Omnis' and Battleships'
  (`../../FrameCollections.h`), so a shot sees neither this tick's collision
  results for Omnis and Battleships nor this tick's area damage. A row fires
  when it is neither dying nor transferring, its arrival grace has run out, and
  its `pNextBeamFireTimes` cooldown is below zero; a shot resets the cooldown
  to `kFighterBeamCooldown`, and the cooldown transfers with the ship. The
  simulation keeps the cooldown finite and at most `kFighterBeamCooldown`, with
  no lower clamp; `PostRead` rejects any other row on every Frame read.
- The beam hits the shooter's kept attack target when it qualifies, else the
  nearest qualifying enemy ship by the 3D distance of its `ShipAimPoint`. A
  qualifying ship lies inside the cell, and its `ShipAimPoint` is in line of
  sight (`../Ships/AGENTS.md` `## Ship Invariants`), within
  `kfFighterBeamRange`, and at a horizontal offset within
  `kfFighterBeamAimAngle` of the heading; with none the beam holds fire. A
  `kTargetFlagship` shooter's kept attack target is the enemy flagship. An
  exact distance tie keeps the first row in `ForEachShipType` order, and a
  later shooter sees an earlier shooter's kill.
- A hit deals `kfFighterBeamDamage` at once through the target type's
  `ApplyHitDamage` death path, and a Fighter's death knockback pushes it away
  from the shooter.
- The beam line is client-only: the shot syncs the `pBeamAreaLights` area light
  toward the stored `pVecBeamEnds`, and Interpolate Update fades it from the
  shared cooldown alone. PostRender Update releases that light and clears its
  handle once the fade ends, before the next shot. A transfer arrival draws no
  line until its next shot. The light it casts is divided by its current length,
  so a longer beam casts no more light; the visible line is not.
- The client beam end is the `ShipAimPoint` the chosen target's qualification
  read, captured before damage; no contact ray runs. The stored endpoint stays
  fixed during the fade. A separate self-destroying impact point light places
  a rotating particle-library star and local illumination at that point.

## Rendering Invariants

- The per-pipeline call
  (`../../../../../../Engine/Source/Frame/Collections/AGENTS.md`
  `## Runtime Rules`) loops over the active coordinates sequentially on the
  main thread, each coordinate's rows following the previous one's at a running
  offset local to that call. Do not parallelize the per-coordinate loop.
- Each controller draws through its own model pipeline. Within one coordinate
  and pipeline, culling and the controller partition happen first, followed by
  one up-front bulk reservation each for the mesh-data and joint-matrix blocks;
  workers then write disjoint mesh-data and joint-matrix slabs. Preserve those
  non-overlapping reservations when changing dispatch.
