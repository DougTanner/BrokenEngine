<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T00:40:15.716Z","dependsOn":[],"tier":2} -->
# Cancel the hold pick where the map closes

## Context

The HUD hold button stores its fleet in `FleetSelection::mHoldPickFleetGuid`
and opens the map, where the next click on a cell sends that cell as the fleet's
hold. `Projects/BrokenEngineSandbox/Source/Ui/Screens/AGENTS.md`
`## Shared Contracts` says closing the map by any path cancels the pick. That is
false when the map closes and reopens with no UI draw in between.

**Root cause.** The release branch of `Game::ToggleMap`
(`Projects/BrokenEngineSandbox/Source/Game.cpp:165-168`) closes the map without
clearing the pick. `MapScreen::Render`
(`Projects/BrokenEngineSandbox/Source/Ui/Screens/MapScreen.cpp:45-48`) clears it
later, only if it draws while the map is closed.

**How it is reached.** Each main-loop pass handles input, then renders
(`Engine/Source/Main.cpp:444`, `:465`). While a swapchain is being recovered,
`GameBase::Render` returns before drawing the UI
(`Engine/Source/GameBase.cpp:800-807`). If one pass closes the map, its draw is
skipped, and the next pass reopens the map, `MapScreen::Render` never sees it
closed. The next click on a cell can then send a hold order the player had
cancelled (`MapScreen.cpp:227-245`).

This is very rare: both key presses must fall around a skipped draw. It was
found by reading the code and has not been reproduced in a running game.

## Design

Recommended: clear the pick in the code that closes the map, so it no longer
depends on drawing.

- In `Game::ToggleMap`, set `mFleetSelection.mHoldPickFleetGuid = {}` in the
  release branch, and move the "closing the map by any path" comment there. The
  opening branch must not clear it, because the HUD button stores the fleet just
  before it calls `ToggleMap` (`HudScreen.cpp:434-435`).
- In `MapScreen::Render`, delete the `if (!gpGame->MapOpen())` block, keeping
  the `rSelection` reference. In the click branch, delete the clear at `:231`,
  now done by the `ToggleMap` call below it, and keep the saved
  `pickFleetGuid`, which is read after that call.

The only other way the map closes, `Game::ResetGameState`, already clears the
pick through `FleetSelection::Clear` (`Game.cpp:201`,
`FleetSelection.cpp:261`).

## Critical files

- `Projects/BrokenEngineSandbox/Source/Game.cpp`
- `Projects/BrokenEngineSandbox/Source/Ui/Screens/MapScreen.cpp`

## In scope

- `Game::ToggleMap`: the release branch.
- `MapScreen::Render`: the closed-map clear at the top and the clear in the
  hold-pick click branch.

## Out of scope

- The HUD hold button, `Game::ResetGameState`, map input, the camera and
  swapchain recovery.
- `Ui/Screens/AGENTS.md`: its contract is already right.
- New guards, options, tests or harness commands.

## Acceptance criteria

- Every path that closes the map clears `mHoldPickFleetGuid` as it closes,
  without waiting for a UI draw.
- Opening the map from the hold button keeps the pick, and clicking a cell still
  sends the hold for the fleet that started it.

No existing harness command can force the skipped draw, so check both by reading
the code, and build the client and server.

## Notes

- Tier 2: runtime behavior of one client subsystem. No determinism, wire,
  serialization, replay, threading or shader exposure.
- Build: BrokenEngineSandbox client and server; `Game.cpp` is compiled into
  both, and `ToggleMap` is client-only code.
