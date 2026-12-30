<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T13:34:54.904Z","dependsOn":["Documents/Plans/Game/SandboxShipDisplayScenarios.md"],"tier":3} -->
# Sandbox weapon scenarios

## Context

User decision this Plan follows, from the user's example: blaster and missile
test firing at various objects and terrains, where a person selects the type,
right-clicks to position the source, then left-clicks to fire. Everything a
person does with the mouse, an agent can do with a command.

Tweaks tabs covered:

- **Hex Shield**, all of it.
- **Lighting, Effects:** every entry.
- **Smoke, Deposits:** Blasters - Terrain Puff, Omnis - Impact Puff, and
  Missiles - Trail.
- **Wind, Deposits:** Omni Blasters.

Facts from a code read at commit 97948b875, with paths after the rename:

- `kSpawnBlaster` and `kSpawnMissile` need no owner ship. Shots hit enemy ships
  and terrain, and pass over water.
- There are two blaster bolt types and one missile kind. A queued missile has no
  target, so it flies unguided; a Battleship's own missiles are guided.
- A Fighter's weapon is an instant beam, not a projectile, so only a Fighter can
  show it.
- Queued shots make no launch sound, because the firing ship plays it.
- A healing beam appears only for a fleet Omni at zero armor near its living
  flagship.
- The client has no function that turns a mouse position into a world position.
  Left and right clicks over the world are unused. ModelViewer's `PickHardpoint`
  shows the unprojection step.

## Design

- **Pointing:** a client function turns the mouse position into a point on
  terrain or water in the origin cell, for tilted and orthographic cameras. A
  world click counts only when no menu, Tweaks window, or chat is open and the
  user interface is not using the mouse, as `Game::RenderMap` already checks.
- **Firing:** `ScenarioManager::Fire(type, source, target)` checks the request and
  uses `QueueSpawn`. The packet and the server command `fire_weapon` both call
  it. Shots leave at the base height, at the type's normal speed, toward the
  target, on the side opposed to the scenario's targets.
- **Targets:** ships hold still (`kHoldPosition`). `ScenarioManager` replaces a
  destroyed target after a short delay, so a range never empties and death
  effects stay visible.

| Scenario | Setup |
| --- | --- |
| Firing Range | One held ship of every type, with a cliff, a beach, and open water in reach. The panel selects the weapon; right-click places the source, shown by a marker; left-click fires |
| Shield Wall | Bolts strike a held Omni from every side in turn, dropping its shield and then its armor |
| Missile Maze | A held Battleship fires guided missiles at held targets behind island peaks |
| Blast Ladder | Missiles strike at growing distances from a row of held ships |
| Fighter Beam | A held Fighter fires at a held enemy Fighter |
| Heal Beam | A fleet Battleship and a fleet Omni, both held, with the Omni brought to zero armor again each time it finishes healing |

## Critical files

- `Projects/Sandbox/Source/Scenario/`
- `Projects/Sandbox/Source/Application/`
- `Projects/Sandbox/Source/Ui/Screens/HudScreen.cpp`
- `Projects/TestGame/Source/Graphics/Camera.h` and `.cpp`
- `Projects/Sandbox/Documents/AgentHarness.md`

## In scope

- The pointing function, the fire request packet, `Fire`, `fire_weapon`, target
  replacement, and the six scenarios.
- Documents for the command and the packet.

## Out of scope

- Guided missiles from `Fire`: Missile Maze covers guidance through a real
  shooter, and a target field would change the shared missile payload.
- New weapons, or changes to damage, speed, collision, or effects.
- Launch sounds for queued shots; the Sound Range scenario covers sounds with
  real ships.
- Selecting or dragging ships with the mouse.
- World clicks through the agent mouse, which stays limited to the user
  interface.

## Risk triggers and invariants

Tier 3: a new client-to-server packet that adds simulation objects.

- The server checks that both points are finite and inside the origin cell, that
  they are not the same point, that the type is known, and that a scenario is
  active, under `Engine/Source/Network/AGENTS.md` `## Corrupt Input Policy`. The
  packet contract bounds requests per tick.
- Shots enter the simulation only through `QueueSpawn`, so replays include them.
- Only the client reads the mouse, and the simulation reads only the validated
  request.

## Acceptance criteria

1. `fire_weapon` with each type at each held ship lowers its shield, armor, or
   health. At the cliff the shot ends on the terrain, and over open water it
   passes on.
2. The mouse path and the command produce the same spawned shot for the same two
   points.
3. A point just outside the cell, a non-finite value, and an unknown type are
   each refused, and the server keeps running.
4. In Missile Maze, missiles reach targets that have no straight line of sight.
5. In Heal Beam, the Omni's armor rises and falls repeatedly, and no enemy wave
   appears.
6. A replay recorded while firing passes the determinism check.
7. The user confirms the mouse controls, the marker, and that every listed
   Tweaks tab has a visible effect in its scenario
   (`.agents/references/visual-verification.md`).
