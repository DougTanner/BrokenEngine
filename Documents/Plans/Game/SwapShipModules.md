<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T14:58:09.883Z","dependsOn":["Documents/Plans/Game/FireShipModules.md"],"tier":3} -->
# Choose and swap ship modules during play

## Context

The Frigate's two hardpoints carry **modules**: a twin blaster turret and a beam
turret that turn and fire. Which module a hardpoint carries is fixed at spawn by
`kDefaultModules`. The user wants modules swapped by loadout.

Recommendation this Plan follows, which the user saw and did not object to: a
module can be swapped at any time during play.

Facts from the code:

- A fleet stores one record per ship, `FleetMember`, which outlives the ship's
  death. `QueueFleetSpawn` is the only place where fleet values reach a new row.
- Squadron settings show the path for a live change: a request packet, a
  validated queue, a status change in the tick input, and its application after
  the ships' update.
- An agent can add tick-input status changes to any row with `inject_payload`,
  whose fields follow each payload's `Fields()` list.

## Design

### Storage

`FleetMember` gains one `ModuleType` per hardpoint, at most two per ship. A new
member starts with its type's `kDefaultModules`; unused places hold `kNone`.
`QueueFleetSpawn` copies them into the spawn, so a respawn keeps the loadout.
They join the fleet sync, the grid save, and replay fleet records. Fleet data
has no version of its own, so bump the `Frame::kiVersion` base.

### Request

`kClientShipModuleRequest`, after the last existing packet type: the ship's
global ID, the hardpoint, and the module.

- The server drops a packet whose ID is not positive, whose hardpoint is past
  the maximum, or whose module is unknown, under
  `Engine/Source/Network/AGENTS.md` `## Corrupt Input Policy`. Its contract row
  allows 8 per tick.
- A queued request is ignored when the sender does not own the ship, the type
  has no such hardpoint, the module does not fit, or nothing would change.
- An accepted one updates the member and, when the ship is alive, queues the
  status change. It drains where squadron settings do, so a paused server
  applies it at the next tick.

### Live change

`kUpdateShipModule`, after the last existing status-change type: ship type, row
ID, hardpoint, module. Applying it sets the module, keeps the angle, clears the
turn rate and target, and starts the new module's fire countdown at its full
interval, so swapping never fires faster. The client releases a beam line the
old module still shows. A payload with an unknown module or hardpoint, or one
that does not fit, is refused wherever other payloads are checked.

### Interface

With a focused fleet ship that has hardpoints, the HUD's right panel shows one
row per hardpoint: a button for each module that fits, and `Empty`, with the
current one disabled. One pending mark covers the rows and clears at the next
fleet sync, like the squadron settings. Buttons with a label per hardpoint let
agents click them as people do.

Agents change any other ship with an `UpdateShipModule` entry of
`inject_payload`. On a fleet ship that changes the row only, and a respawn
brings the stored loadout back, as `UpdateSquadronOrders` entries already
behave. Document it.

### Sandbox, if it exists or is still planned

Sandbox is a planned second project that compiles TestGame's sources in place
and has its own HUD file. If `Projects/Sandbox/` exists, add new source files to
its project files, and keep its own packet types after TestGame's last one. No
scenario or queued Sandbox Plan changes.

## Critical files

- `Projects/TestGame/Source/Fleet.h`
- `Projects/TestGame/Source/FleetSelection.h` and `.cpp`
- `Projects/TestGame/Source/Network/GamePacketType.h` and `GameMessages.h`
- `Projects/TestGame/Source/Network/Server/ServerSession.cpp`,
  `ServerFleetManager.h`, `ServerFleetManager.cpp`, `FleetRows.cpp`, and
  `ServerFleetSerialization.cpp`
- `Projects/TestGame/Source/Network/Client/ClientSession.h` and `.cpp`
- `Projects/TestGame/Source/Frame/StatusChange.h` and `.cpp`
- `Projects/TestGame/Source/Frame/Collections/Ships/ShipModules.cpp` and
  `ShipStatusChanges.cpp`
- `Projects/TestGame/Source/Ui/Screens/HudScreen.cpp`
- `Projects/TestGame/Source/Agent/Commands/ServerSimulationHarnessRigs.cpp`

## In scope

- The `FleetMember` modules and their default in `AddFleetMember`,
  `FleetSyncMessage`, `WriteFleet`, `ReadFleet`, and `QueueFleetSpawn`.
- The request message, contract row, handler, pending queue, its drain and
  clearing, and `ClientSession::SendShipModuleRequest`.
- `UpdateShipModuleData`, its type name and default, `ApplyUpdateStatusChanges`,
  `IsAdoptableStatusChange`, and the `inject_payload` entry.
- The module rows of `RenderFocusedOwnedEntityPanel` and their pending mark, and
  the members' modules in `describe_scene`.
- Protocol, `FrameInput`, and frame version bumps, and the `AGENTS.md`, harness,
  and `Documents/Architecture/Network.md` text for all of it.

## Out of scope

- Costs, unlocks, cooldowns, or time to swap a module.
- Loadouts per squadron or fleet, saved presets, and choosing before a ship is
  added.
- Changing the modules of enemy ships from the HUD.
- New modules.

## Risk triggers and invariants

Tier 3: a new client request, a new recorded status change, and fleet save data.

- Every loadout change reaches the simulation as a recorded status change or a
  spawn, never directly.
- The save and replay reader rejects an unknown module, one that does not fit,
  and a module in a place the ship type does not have.
- One request changes one hardpoint of one ship.

## Acceptance criteria

1. Clicking a module button in the HUD changes the row's module, seen in
   `query_collection`, and the other hardpoint is unchanged.
2. After the ship dies and respawns, and after a save and load, it carries the
   chosen modules.
3. `Empty` leaves a hardpoint that never targets or fires.
4. Swapping back and forth every tick for ten seconds produces no shot sooner
   than one interval after a swap.
5. A request for another client's ship, an unknown module, and an out-of-range
   hardpoint change nothing, and the server keeps running.
6. A request sent while paused applies at the first tick after resuming.
7. A replay with several swaps passes the determinism check and shows them.
8. The user confirms the panel and that the model changes at once
   (`.agents/references/visual-verification.md`).
