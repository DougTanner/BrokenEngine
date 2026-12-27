<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T13:34:48.803Z","dependsOn":["Documents/Plans/Game/CreateSandboxProject.md"],"tier":3} -->
# Sandbox scenario menu and battles

## Context

Sandbox runs but is empty. This Plan adds the way scenarios are listed and
started, and the first category.

User decisions this Plan follows:

- The user interface lists high-level categories, then the individual test
  scenarios inside each category.
- People and agents use Sandbox equally. Agents also set up scenes of their own
  as their testing needs.
- The battle example: a huge battle between two fleets of different ship types.
- Except for global things such as water and terrain, the scenarios together
  cover everything in the Tweaks screens. Each scenario Plan names the Tweaks
  tabs it covers, and the effects Plan checks the whole.

Facts from a code read at commit 97948b875, with paths after the rename:

- `ServerTransferManager::QueueSpawn` adds ships and shots between ticks, stays
  deterministic, and is recorded by replays. `inject_payload` uses it.
- `ServerSaveLoad::ServerReset` starts a fresh world and is already called from
  both a client packet and an agent command.
- A client with no living flagship subscribes only to the origin cell, so every
  scenario runs there. The origin has islands.
- The combat code knows two sides, by alignment. `RandomSpawn` ships choose
  enemies by alignment, but nobody has confirmed that they fight well when they
  are on the fleet side.

## Design

### First check, before any edit

In TestGame, use `inject_payload` to spawn `RandomSpawn` ships of all three
types on both alignments. Confirm that both sides seek and damage each other. If
one side does not, stop and return the finding to the user, because the battle
design depends on it.

### Scenario list

`Projects/Sandbox/Source/Scenario/Scenarios.h`, compiled by client and server,
holds one table. Each row has a category, a name, a one-sentence description,
and the Tweaks tabs it is useful for. The categories are Battles, Lighting,
Weapons, and Effects. A category appears once it has a scenario.

### Running a scenario

A server-only `ScenarioManager`:

- `LoadScenario(id)` resets the world with `ServerReset`, sets the frame's random
  engine from a fixed per-scenario seed so each run starts the same, and calls
  the scenario's setup function. It refuses during replay recording or playback.
- `UpdateScenario` runs once per simulated tick for scenarios that keep acting,
  such as replacing a destroyed ship.
- Setup spreads its spawns over ticks so that no tick exceeds
  `kiMaximumStatusChangesPerCell`.
- A save load or an ordinary reset ends the active scenario.

Adding a scenario means adding a table row and a setup function. Nothing else
lists scenarios.

### Two ways in, one function

- **People:** Sandbox's `HudScreen.cpp` shows a scenario panel: categories, the
  scenarios inside each, the active one marked, and its description and Tweaks
  tabs. A restart button reloads the active scenario. Clicking sends a load
  request holding only the scenario id. The panel works in every build
  configuration and stays visible in Observer mode, where a person pans.
- **Agents:** server commands `list_scenarios` and
  `load_scenario {category, scenario}`, by the names the panel shows.

Both call `LoadScenario`. The server sends the active scenario to every client
on change and on connect, so the panel is right after an agent loads one.

### New hooks

Extend `ApplicationHooks` with what this needs, empty in TestGame:

- a per-program range of packet types after TestGame's last, with its packet
  contract and its handlers on both sides, called from the shared packet code's
  default case;
- a per-tick server update;
- per-program agent commands, tried after the shared game commands.

### Battles

| Scenario | Setup |
| --- | --- |
| Fleet Clash | Two large mixed fleets of Fighters, Omnis, and Battleships advance on each other |
| Swarm | Many Fighters against a few Battleships |
| Crowd Crush | Many ships of all types spawned in one spot push apart |

Choose the Fleet Clash size by measurement: the largest that keeps the server at
its tick rate in a Profile build on the user's machine.

### Agent guidance

`Projects/Sandbox/Documents/AgentHarness.md` documents the commands, how to add
a scenario, and how to compose a one-off scene from an empty world with
`inject_payload` and `edit_frame`. `.agents/skills/agent-harness/references/worker.md`
step 3 chooses Sandbox when nothing names a project and the check needs a scene
set up.

## Critical files

- `Projects/Sandbox/Source/Scenario/` (new)
- `Projects/Sandbox/Source/Application/`
- `Projects/Sandbox/Source/Ui/Screens/HudScreen.cpp`
- `Projects/TestGame/Source/Application/`
- `Projects/TestGame/Source/Network/GamePacketType.h`
- `Projects/TestGame/Source/Network/Server/ServerSession.cpp`
- `Projects/TestGame/Source/Network/Client/ClientSession.cpp`
- `Projects/TestGame/Source/Agent/AgentCommands.cpp`
- `Projects/Sandbox/Documents/AgentHarness.md`
- `Documents/Architecture/Network.md`

## In scope

- The scenario table, `ScenarioManager`, the panel, the two packets, the two
  agent commands, the hooks above, and the three battle scenarios.
- The documents named above, and `AGENTS.md` files the new files need.

## Out of scope

- Mouse actions in the world, lights, holding ships still, and camera placement.
- More than two sides, or changes to ship AI, combat, or tuning.
- Scenarios in cells other than the origin.
- Saving scenario state, or loading scenarios from files.
- Commands that judge whether a test passed: the agent channel sets up and
  observes only (`Engine/Source/Agent/AGENTS.md` `## Overview`).
- The engine limit of 255 world resets in one server run, which scenario loads
  use up. State it in the harness document; restarting the server clears it.

## Risk triggers and invariants

Tier 3: new client-to-server and server-to-client packets.

- The server validates the scenario id under
  `Engine/Source/Network/AGENTS.md` `## Corrupt Input Policy`.
- Everything a scenario changes in the simulation goes through the reset or
  through recorded status changes, never through client state.
- TestGame accepts no packet it did not accept before.

## Acceptance criteria

1. The panel shows categories with scenarios inside, and marks the active one
   (user check, `.agents/references/visual-verification.md`).
2. `load_scenario` for each battle spawns the ships its setup states, and both
   sides take losses in Fleet Clash and Swarm.
3. A click on a scenario through the harness and the same `load_scenario`
   command give the same ship counts at the same tick after loading.
4. Loading one scenario twice gives the same server frame checksum at the same
   tick after loading, with no client input.
5. A second client sees the active scenario marked after an agent loads one.
6. An out-of-range scenario id is refused, and the server keeps running.
7. A replay recorded during Fleet Clash passes the determinism check.
8. In TestGame, `list_scenarios` returns `unknown command`.
