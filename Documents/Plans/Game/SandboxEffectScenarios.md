<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T13:35:00.897Z","dependsOn":["Documents/Plans/Game/SandboxWeaponScenarios.md"],"tier":3} -->
# Sandbox effect scenarios

## Context

This is the last scenario Plan. It adds the Effects category and then checks the
user's coverage decision: except for things that are global, such as water and
terrain, the scenarios cover everything in the Tweaks screens.

Tweaks tabs this Plan covers:

- **Particles:** Missile, Omni, Fighter, and Flipbook, plus the explosion
  particle texture in Misc.
- **Smoke:** the Smoke tab, and in Deposits every Explosions group and Trails.
- **Smoke Shadow Intensity** in Shadow.
- **Wind:** the Wind tab, and in Deposits Omni, Fighters, and Explosions.
- **Sound, Tweaks:** every effect volume and pitch, and the listener distance
  settings.

Facts from a code read at commit 97948b875, with paths after the rename:

- Destroying a Fighter or Omni with `kDestroyShip` gives the same explosion as a
  combat death. A Battleship leaves a wreck only when combat destroys it.
- The Shield Hit, Armor Hit, and Fighter Hit sounds, and all launch sounds, come
  only from real ships and real hits.
- The server can stop at a chosen tick (`miPauseAtTick`, the agent command
  `pause_at_tick`). People have no single-step control.

## Design

| Scenario | Setup |
| --- | --- |
| Explosion Gallery | Fighter, Omni, and missile explosions repeat in three lanes, over water and over land |
| Smoke and Wind | Ships fly repeated passes beside and through standing smoke in daylight |
| Wreck Yard | Battleships are destroyed by missiles over deep water, beach, and a peak |
| Effects Storm | Hundreds of shots strike one cliff, to find the point where effects slow the frame |
| Slow-Motion Duel | Two Fighters fight at 1/32 speed, starting paused |
| Sound Range | Every sound source repeats in turn at rising distances from the camera, with the current one named in the panel |

- Repeating scenarios use `ScenarioManager`'s per-tick update and count time in
  ticks, so a pause also stops them.
- **Speed controls:** the scenario panel gets pause, step one tick, slower,
  faster, and normal, in every scenario and build configuration. They use one
  new request, handled by the same server functions the agent commands use.
- Choose the Effects Storm rate by measurement: it should pass the frame budget
  on the user's machine at its peak without hitting an engine limit.

### Coverage check

After the scenarios work, compare every Tweaks tab and group in the code with
the Tweaks tabs the scenario table names. Each group is either named by a
scenario or global. The global ones are Terrain, Water, Sun/Moon, Map, the
terrain groups of Shadow, Pbr Post Processing, the camera groups of Misc, and
Sound Volumes. If a group is neither, extend the closest scenario; report to the
user if that needs a new mechanism.

## Critical files

- `Projects/Sandbox/Source/Scenario/`
- `Projects/Sandbox/Source/Ui/Screens/HudScreen.cpp`
- `Projects/Sandbox/Source/Application/`
- `Projects/Sandbox/Documents/AgentHarness.md`

## In scope

- The six scenarios, the speed request and its panel buttons, and the coverage
  check with the small scenario extensions it calls for.

## Out of scope

- Changes to any effect, sound, tuning value, or Tweaks control.
- Performance fixes for what Effects Storm reveals; file them separately.
- Speed controls in TestGame.
- Drawing Tweaks sliders inside the scenario panel: the Tweaks screen is already
  available beside it in builds that have it.

## Risk triggers and invariants

Tier 3: a new client-to-server request that controls simulation time.

- The server accepts only known speed actions, under
  `Engine/Source/Network/AGENTS.md` `## Corrupt Input Policy`, and keeps the
  engine's existing speed limits.
- Explosions, hits, and deaths come from recorded status changes or normal
  combat, never from client-only effects.

## Acceptance criteria

1. Each scenario runs for five simulated minutes with no server error and no
   engine limit reached.
2. Wreck Yard leaves a wreck at each of the three sites.
3. The step button advances exactly one tick, as `status` reports.
4. A replay recorded in Explosion Gallery passes the determinism check.
5. The coverage check lists every Tweaks group as covered by a named scenario or
   global, with none left over.
6. The user confirms each scenario, and that changing a covered Tweaks slider
   visibly or audibly changes it (`.agents/references/visual-verification.md`).
