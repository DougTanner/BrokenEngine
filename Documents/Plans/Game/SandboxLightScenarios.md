<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T13:34:57.832Z","dependsOn":["Documents/Plans/Game/SandboxWeaponScenarios.md"],"tier":2} -->
# Sandbox light scenarios

## Context

User decision this Plan follows, from the user's example: an area with many
differently shaped light sources placed around objects and terrain to test
lighting, where people click and drag the lights to move them. Agents can do the
same with commands.

Tweaks tab covered: **Lighting**, the Write, Combine, and Read tabs.

Facts from a code read at commit 97948b875, with paths after the rename:

- The engine places two kinds of light, both on the client only and outside the
  simulation. `PointLights` are textured squares. `AreaLights` have any four
  corners, and a thin one serves as a line light. Other shapes come from the
  texture. There are no spot lights.
- A light's color belongs to its registered type, so lights with their own color
  need their own type. A collection holds fewer than 255 types.
- Render copies hold only part of a frame, so lights added while drawing would
  not appear. The `Wrecks` collection shows how client-only objects live in the
  frame. A client that takes a full state from the server loses client-only
  rows, so lights must be put back afterwards.

## Design

- A client-only collection owned by Sandbox holds the placed lights and gives
  them to `PointLights` and `AreaLights` each frame, on the `Wrecks` pattern.
  Shared code gains one hook, a list of client-only collections each program
  adds; TestGame's list is empty.
- The light list itself is client scenario state outside the frame: shape,
  position, size, rotation, color, and brightness. The collection rebuilds its
  rows from it, so a full state from the server does not lose lights. Loading a
  scenario replaces the list.
- **Dragging:** pressing the left button on a light picks the nearest one under
  the mouse, found by its projected outline. The light follows the pointing
  function from the weapons Plan until release, also while the simulation is
  paused.
- **Panel:** the selected light's shape, size, rotation, color, and brightness,
  with add and remove buttons.
- **Agents:** the client commands `list_lights` and
  `set_light {index, ...}`, `add_light`, and `remove_light`. The drag, the panel,
  and the commands change the list through the same functions.

| Scenario | Setup |
| --- | --- |
| Light Garden | One light of every shape: square, ring, star, long line, wide panel, and skewed quad, placed at a cliff, a beach, open water, and beside held ships, at night |
| Color Mixing | Red, green, and blue lights overlapping in three groups, over water, beach, and cliff, at night |

Lights affect the world through one layer at the base height, so a light's own
height changes how it looks but barely changes what it lights. Say so in the
Light Garden description.

## Critical files

- `Projects/Sandbox/Source/Frame/Collections/SandboxLights/` (new)
- `Projects/Sandbox/Source/Scenario/`
- `Projects/Sandbox/Source/Ui/Screens/HudScreen.cpp`
- `Projects/Sandbox/Source/Application/`
- `Projects/TestGame/Source/Frame/FrameCollections.h` and `Frame.h`
- `Projects/Sandbox/Documents/AgentHarness.md`

## In scope

- The Sandbox light collection, the client-only collection hook, the light list,
  dragging, the panel controls, the four commands, and the two scenarios.

## Out of scope

- New light types such as spot lights, or any change to the lighting method,
  shaders, or defaults.
- Sharing placed lights between clients, or saving them.
- Undo, multi-select, and snapping.

## Risk triggers and invariants

Tier 2: client-only visual behavior in one project.

- Lights, drag state, and the light list stay out of the simulation, its
  checksum, saves, replays, and packets. No shared or server code reads them.
  If the hook would change anything the server compiles or the checksum covers,
  stop and raise the tier.
- TestGame's collection lists are unchanged in both builds.

## Acceptance criteria

1. `list_lights` in Light Garden reports one light of each shape in the table.
2. After `set_light` moves a light, `list_lights` reports the new position, and
   the light keeps it after an `edit_frame` call makes the client take a full
   state.
3. The server frame checksum at a given tick after loading is the same with and
   without light changes.
4. A TestGame replay determinism check passes.
5. The user confirms that dragging feels immediate, also while paused, and that
   both scenarios light water, beach, cliff, and ships as described
   (`.agents/references/visual-verification.md`).
