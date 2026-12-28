<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T14:58:01.978Z","dependsOn":["Documents/Plans/Engine/StoreModuleHardpoints.md","Documents/Plans/Game/AddFrigateShip.md"],"tier":3} -->
# Mount and turn modules on the Frigate

## Context

A **module** is a separate model mounted on a hull's hardpoint. Model files now
carry `module` hardpoints (position, facing, arc, size) on hulls and `barrelTip`
hardpoints on modules, and TestGame has a Frigate with two `module` hardpoints
and no weapons. This Plan puts the twin blaster turret and the beam turret on
it, draws them, and makes them follow enemies. The next Plan makes them fire.

Recommendations this Plan follows, which the user saw and did not object to: the
simulated angle of a turret, not a drawn one, decides where shots will go; and a
module cannot be hit or destroyed separately from its ship.

Facts from the code:

- No weapon aims apart from its hull today.
- `Interpolate` update also runs at render rate with any time step, zero
  included, so it may only integrate. Velocity shows the pattern: `PostRender`
  update writes it, and `Interpolate` update turns it into a position.
- A game collection cannot be owned by a ship row, so turrets are columns on the
  ship, not rows of their own.
- Collection columns may be arrays of pointers (`T* p[N]`), and allocation,
  checksum, copy, and streams already handle them. The status-change codec has
  no array form, and `edit_frame` takes only time arrays.
- One status-change payload may hold 128 bytes. A Frigate spawn uses 93.

## Design

### Engine: generic hardpoint code

No game type appears here.

- `Engine/Source/Frame/HardpointPose.h` (new): the world position and horizontal
  direction of a hardpoint on a posed parent, of a barrel tip on a posed module,
  and of a point's bearing from a hardpoint; the turn rate toward a wanted
  angle; and one step of the angle.
- Angle 0 is the hardpoint's facing, positive is counter-clockwise, in radians.
  With an arc below 360 degrees the angle stays within half the arc to each side
  and a turn never crosses the closed part. With a full arc it wraps and takes
  the shorter way.
- Angles come from `DeterministicAngle`, now private to
  `IslandChainPlacement.cpp`, and headings from `RotateByHeading`, now in the
  game's `ShipBehaviours`. Move both to `Common/Math/MathUtils.h`.
- `FillAttachedModelLayout`, beside `FillModelLayout` in `Render.h`: module
  alignment, then the mounted yaw, then the packed hardpoint position, then the
  parent's instance transform. It passes the parent's position as the layout
  position: the shader measures height above the base from it, and a raised
  module would otherwise be shaded as a flying one. Packed positions already
  include the parent's alignment.
- `StatusChangeFields.h` and the frame-edit commands accept arrays of any
  element type they already support.

### TestGame: one module implementation for every ship

`ShipModules.h/.cpp` and `ShipModulesRender.cpp` in `Frame/Collections/Ships/`,
written as templates over a ship's two collections, as `AddShipCollisionLayer`
is.

- `ModuleType`: `kNone` (an empty hardpoint), `kTwinBlasterTurret`,
  `kBeamTurret`. A `constexpr` table gives each type its model, size, turn rate,
  range, and aim angle: how far the target may be off the barrel. A turn rate of
  zero never turns.
- A module fits a hardpoint of its own size or larger. Both turrets are
  `medium`, as are the Frigate's two hardpoints.
- `kShipHardpointCounts` per `ShipType` is 2 for the Frigate and 0 for the rest.
  `InitializeShipHitboxes` stores each hull's `module` records and asserts that
  the model has that many.
- `kDefaultModules` per ship type. Frigate: twin blaster turret in front, beam
  turret behind. `SpawnInfo` starts from it, so waves, fleets, and injected
  ships are armed without extra code.

Columns on `Frigates`, one per hardpoint:

| Half | Column | Notes |
| --- | --- | --- |
| Interpolate | `pfModuleAngles` | Integrated from the turn rate |
| PostRender | `pModules` | Persistent; changes only by spawn |
| PostRender | `pfModuleTurnRates` | Recomputed every tick |
| PostRender | `pRegistryModuleTargets` | Zero for none; recomputed every tick |

All are checksummed. A spawn or transfer carries the module types and angles, 10
bytes for a Frigate; rate and target restart at zero.

### Choosing and following a target

In `PostRender` update, for each module on a ship that is alive and past its
arrival grace, reading enemies from the previous frame:

- An enemy qualifies when its `ShipAimPoint` is inside the module's range of the
  hardpoint, its bearing is within the arc widened by the aim angle, and
  `HasShipLineOfSight` is clear from the hardpoint. A module or hardpoint that
  cannot turn reaches only its facing, widened the same way. Range, bearing, and
  sight are measured from the hardpoint and not from a barrel tip, so turning
  never changes what a module can reach.
- The ship's kept attack target wins when it qualifies, else the nearest one, as
  the Omni blaster and the Fighter beam choose.
- The rate turns the module toward the target, or back to angle 0 without one,
  at no more than its turn rate, and stops exactly on the wanted angle.

### Drawing

One pipeline pair per module type, filled once per frame from every ship
collection with hardpoints, over all cells. A type's render file exposes the
instance transform it already computes for its hull, so a module tilts, shrinks,
and disappears with the hull. The capacity is the ship capacity times the
hardpoint count. Textures are requested for module types mounted on a row in an
active cell.

`query_collection` ship rows with hardpoints gain `modules`: type, angle, and
target per hardpoint.

### Sandbox, if it exists

Sandbox is a planned second project that compiles TestGame's sources in place.
If `Projects/Sandbox/` exists, add the new source files to its project files
too; its pair check names a missing one. No scenario or queued Sandbox Plan
changes.

## Critical files

- `Engine/Source/Frame/HardpointPose.h` (new)
- `Engine/Source/Graphics/Render/Render.h`
- `Engine/Source/Network/StatusChangeFields.h`
- `Engine/Source/Agent/Commands/FrameEdit.h`
- `Common/Math/MathUtils.h`
- `Projects/TestGame/Source/Frame/Collections/Ships/ShipModules.h`, `.cpp`, and
  `ShipModulesRender.cpp` (new)
- `Projects/TestGame/Source/Frame/Collections/Ships/ShipHitboxes.h` and `.cpp`
- `Projects/TestGame/Source/Frame/Collections/Frigates/`
- `Projects/TestGame/Source/Frame/Frame.cpp`
- `Projects/TestGame/Source/Agent/`

## In scope

- The engine functions, moves, and array forms above.
- `ModuleType`, its table, the fit rule, the counts, the defaults, and the
  module shapes read at startup.
- The four Frigate columns, `SpawnInfo` members, `Transfer`, `Spawn`,
  `PostRead`, and difference logging; the module calls in both `Update`
  functions.
- Module drawing and texture requests from
  `FrameInterpolate::GraphicsResources`, `BeginRender`, and `UpdateWorldHidden`,
  and the Frigate's instance transform.
- `IsAdoptableStatusChange`, `query_collection`, `inject_payload`, and
  `edit_frame` for the new values.
- Version bumps, and the `AGENTS.md`, harness, and architecture documents that
  state these contracts.

## Out of scope

- Firing, muzzle effects, and sounds.
- Changing a ship's modules after it spawns.
- Modules on other ships, barrels that rise, and recoil.
- Making a module block sight, collide, or take damage.

## Risk triggers and invariants

Tier 3: checksummed columns, wire payloads, and a codec change.

- The simulation uses the ship's heading only. Bank and tilt are drawn, never
  simulated.
- A read rejects, and never corrects, an unknown module, one too large for its
  hardpoint, an angle outside the arc, and a rate above the module's.
- Existing payloads keep their bytes, and ships without hardpoints are
  unchanged.
- No random draw is added.

## Acceptance criteria

1. TestGame's client and server build, and the moved functions have one copy.
2. An injected Frigate with one enemy abeam reports both turrets targeting it,
   and each barrel bearing comes within 3 degrees of the enemy's and stays
   there.
3. Stepping tick by tick, no angle changes by more than turn rate times tick
   time, and none leaves its arc.
4. An enemy straight behind is not targeted by the front turret while it is
   outside that arc, and the turret returns to angle 0.
5. A cell transfer keeps both modules and angles.
6. `edit_frame` and `inject_payload` refuse an unknown module and an angle
   outside the arc, and the server keeps running.
7. A replay with fighting Frigates passes the determinism check, and a save
   loads.
8. The user confirms that turrets sit on the hull, turn smoothly, cast shadows,
   and vanish with the ship (`.agents/references/visual-verification.md`).
