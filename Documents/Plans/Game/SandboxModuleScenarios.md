<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T14:58:26.279Z","dependsOn":["Documents/Plans/Game/AddBomberShip.md","Documents/Plans/Game/ReplaceOmniShip.md","Documents/Plans/Game/SandboxWeaponScenarios.md"],"tier":3} -->
# Sandbox module scenarios

## Context

The user wants the new ships and their swappable **modules** (separate models on
a ship's hardpoints, such as turrets and launchers) in Sandbox for real-world
testing: a person or an agent picks a ship, swaps its modules, and watches it
fire. The user also asked that people and agents use Sandbox equally.

By the time this Plan runs, TestGame has four ship types with modules: Fighter
(two fixed hardpoints), Frigate (two turning), Bomber (one fixed, one with a
limited arc), and Omni (one with a full circle). `kUpdateShipModule` changes a
module on any row in the tick input. Sandbox has scenarios in categories, a
`ScenarioManager` on the server, held ships (`kHoldPosition`), target
replacement, start views, a scenario panel, and its own packet types and agent
commands.

An enemy with every hardpoint empty does not shoot, so targets need no new
hold-fire setting. A Battleship cannot be a target here, because its missile
tubes are part of its hull.

## Design

Both scenarios join the Weapons category.

| Scenario | Setup |
| --- | --- |
| Module Bench | One held ship in the middle and one held, unarmed enemy of each type that carries modules, around it at different bearings and distances. The panel picks the ship and the module on each of its hardpoints |
| Turret Arcs | The same picks, with one unarmed enemy at a time. It moves on to the next of eight bearings after a few seconds or when destroyed, so a full circle, a limited arc, and a fixed mount each show their limits |

- **One selection.** `ScenarioManager` holds the bench ship's type and modules.
  `SetBenchShip(type, modules)` checks them and applies the difference: a new
  type removes the bench ship and queues a new one, and a changed module queues
  `kUpdateShipModule` for the living one. The swap therefore takes the same path
  as in TestGame.
- **Two ways in.** One request packet and the server command
  `set_bench_ship {ship, modules}` both call it. The command uses the ship and
  module names that `query_collection` reports, and `Empty` for an empty
  hardpoint.
- **Panel.** Ship buttons, then one row of module buttons per hardpoint.
  TestGame's HUD already draws such rows; move that drawing into a file both
  projects compile and let each caller say what a click does.
- The bench ship has the fleet's alignment and the `RandomSpawn` controller, so
  it belongs to no fleet and starts no enemy wave.
- A start view frames the ship close enough to see its modules turn.

Update the scenario table's Tweaks tabs with the ones these scenes show:
Lighting Effects for the beam and bolts, Missiles in Smoke Deposits, and the
blaster wind deposits.

## Critical files

- `Projects/Sandbox/Source/Scenario/`
- `Projects/Sandbox/Source/Application/`
- `Projects/Sandbox/Source/Ui/Screens/HudScreen.cpp`
- `Projects/TestGame/Source/Ui/Screens/HudScreen.cpp`
- `Projects/Sandbox/Documents/AgentHarness.md`

## In scope

- The two scenarios and their table rows, `SetBenchShip`, the request packet
  with its contract and handler, `set_bench_ship`, and the panel section.
- The shared module-row drawing file, its two callers, and its place in both
  projects' files.
- The scenario, command, and packet documents.

## Out of scope

- New modules, ships, or changes to weapon values.
- Module selection in Sandbox's other scenarios.
- Moving, dragging, or steering the bench ship.
- Commands that judge whether a test passed.

## Risk triggers and invariants

Tier 3: a new client-to-server packet that changes simulation objects.

- The server refuses an unknown ship, a ship without hardpoints, an unknown
  module, one that does not fit, and any request while neither scenario is
  active, under `Engine/Source/Network/AGENTS.md` `## Corrupt Input Policy`.
- Everything the scenario changes goes through spawns and recorded status
  changes.
- TestGame's HUD looks and behaves as before.

## Acceptance criteria

1. In Module Bench, `set_bench_ship` with each ship and each module that fits
   destroys or damages at least one target, seen in `query_collection`.
2. Changing one module keeps the same ship row, and changing the ship replaces
   it.
3. A click in the panel and the same command give the same ship and modules.
4. In Turret Arcs, over one round of bearings, the Omni's turret fires at every
   one, the Bomber's rear turret only at those within its arc, and a fixed
   blaster only at the one ahead.
5. An empty hardpoint never fires, and unarmed targets never fire back.
6. Each invalid request above is refused, and the server keeps running.
7. A replay recorded while swapping passes the determinism check.
8. The user confirms both scenarios show the modules turning and firing clearly
   (`.agents/references/visual-verification.md`).
