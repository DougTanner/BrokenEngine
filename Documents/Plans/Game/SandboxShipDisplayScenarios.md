<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T13:34:51.949Z","dependsOn":["Documents/Plans/Game/SandboxScenarioMenuAndBattles.md"],"tier":3} -->
# Sandbox ship display scenarios

## Context

Looking closely at a ship's materials or shadow needs ships that stay where they
are, a camera that can be placed, and control over the time of day. None of
these exist for a scenario today:

- No order or flag stops a ship (`ShipOrders` in `ShipTypes.h`).
- The camera follows the focused ship, or keeps the menu pose when there is
  none. No function or command looks at a chosen point.
- People can move the sun with the Tweaks `Sun Angle` slider, but agents have no
  command for it.

Later weapon and effect scenarios need all three as well. This Plan adds them
with the two scenarios that use them first.

User decisions this Plan follows: people and agents use Sandbox equally, and the
scenarios together cover the Tweaks tabs that are not global. This Plan covers
**Pbr, Model** and **Shadow, Object Shadows**.

## Design

- **Hold still:** add one `ShipOrders` bit, `kHoldPosition`. A ship with it gets
  no thrust, steering, or push from other ships, but still aims, fires, takes
  damage, and dies as usual. It applies to all three ship types and is set
  through the spawn payload. TestGame never sets it.
- **Camera placement:** one client function looks at a point in the origin cell
  with a given framing. A scenario row may carry a start view, applied when the
  scenario loads. The client command `look_at {x, y, framing}` calls the same
  function. Panning and zooming work as usual afterwards.
- **Sun angle:** the client command `set_sun_angle` sets the value the Tweaks
  slider sets. A scenario row may carry a starting angle.

Scenarios, in the Lighting category:

| Scenario | Setup |
| --- | --- |
| Ship Showcase | Both models of every ship type, side by side and holding still, over open water, framed close |
| Day and Night | Holding ships over deep water, shallow water, beach, and hillside, with a sun angle slider in the scenario panel |

Choose the positions by sampling the origin cell's terrain, so they stay correct
if an island template changes.

## Critical files

- `Projects/TestGame/Source/Frame/Collections/Ships/ShipTypes.h`
- The movement code of `Fighters`, `Omnis`, and `Battleships` under
  `Projects/TestGame/Source/Frame/Collections/`
- `Projects/TestGame/Source/Graphics/Camera.h` and `.cpp`
- `Engine/Source/Agent/AgentCommandsClientGeneric.cpp`
- `Projects/Sandbox/Source/Scenario/`

## In scope

- `kHoldPosition`, its effect on the three ship types, and its place in
  `inject_payload`.
- The camera function, `look_at`, and `set_sun_angle`.
- The two scenarios and the documents that list ship orders and commands.

## Out of scope

- A TestGame control or button that holds ships.
- Holding fire, or making ships indestructible.
- Changes to materials, shadows, the sun cycle, or their defaults.
- The global parts of the Shadow, Sun/Moon, and Pbr Post Processing tabs.

## Risk triggers and invariants

Tier 3: shared deterministic ship movement changes.

- Simulation results for ships without `kHoldPosition` are unchanged.
- The bit is part of the existing checksummed orders. Bump `Frame::kiVersion`,
  because a saved frame with the bit would behave differently in an older build.
- Camera and sun state stay on the client and are never read by the simulation.

## Acceptance criteria

1. A held ship of each type keeps its position for 60 simulated seconds, with
   another ship pushed against it, and still fires at an enemy in range.
2. A replay recorded in TestGame with fleets fighting passes the determinism
   check, and one recorded in Ship Showcase does too.
3. `look_at` followed by a query reports the requested view center and framing.
4. `set_sun_angle` and the Tweaks slider change the same value.
5. The user confirms that both scenarios show their subject clearly
   (`.agents/references/visual-verification.md`).
