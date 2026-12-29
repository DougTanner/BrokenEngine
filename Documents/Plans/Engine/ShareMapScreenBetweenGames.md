<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T18:07:36.840Z","dependsOn":[],"tier":2} -->
# Share the map screen between game projects

## Context

The full-screen map (the TAB map) exists only in TestGame. The engine constructs
and draws `game::MapScreen` (`Engine/Source/Ui/Screens/UiScreens.cpp`) and asks
`Game::MapOpen` and `Game::MapOpacity` whether the map shows
(`Engine/Source/GameBase.cpp`, `Engine/Source/Input/Input.cpp`), but each game
project has to supply all of the map itself. A game project other than TestGame
is to show the same map next. Without this Plan it would need its own copy of
about 200 lines.

Almost all of that code knows nothing about TestGame. The comment above
`MapScreen::Render` (`Projects/TestGame/Source/Ui/Screens/MapScreen.cpp`) says
so: the background, island pictures, cell hexagons, and hovered-cell label read
only engine data, and only the fleet markers and the hold pick belong to the
game. The same holds for:

- `Game::MapOpen`, `Game::ToggleMap`, and `Game::MapOpacity`
  (`Projects/TestGame/Source/Game.cpp`), apart from the line in `ToggleMap` that
  cancels a hold pick;
- the three values in `Projects/TestGame/Source/Ui/MapWrappers.h`;
- the line in TestGame's `Game::ResetGameState` that closes the map without an
  ease.

## Design

Move the shared part into the engine and leave TestGame's map looking and
working exactly as it does now. The names the engine calls (`game::MapScreen`
with `Render`, `Game::MapOpen`, `Game::MapOpacity`) stay the same, so a game
project whose map screen draws nothing keeps building with no source change and
adopts the shared map when it wants to.

- **Values:** move `gMapFraming`, `gMapOpaqueFraming`, and `gMapBlendSeconds`
  unchanged into a new `Engine/Source/Ui/MapWrappersBase.h`, in the style of the
  other `*WrappersBase.h` headers, and delete TestGame's `Ui/MapWrappers.h`. The
  opacity formula needs the lowest opaque framing to be above
  `game::kfFramingMaximum`, which every game now sets for itself, so check that
  with a `static_assert` beside the value.
- **Opening and closing:** `engine::GameBase` gets client-only, non-virtual
  `MapOpen`, `ToggleMap`, and `MapOpacity` with today's bodies. The engine keeps
  calling them through `game::gpGame`, so a game that still declares its own
  keeps using its own. TestGame drops its `MapOpen` and `MapOpacity` and keeps a
  short `Game::ToggleMap` that calls the `GameBase` one and cancels the hold
  pick when the map closed.
- **Session reset:** `CameraBase::ResetForSession` closes the map without an
  ease, and the line leaves TestGame's `Game::ResetGameState`.
  `GameBase::ResetSession` calls both one after the other, so nothing changes on
  screen.
- **Drawing:** a new `engine::MapScreenBase`
  (`Engine/Source/Ui/Screens/MapScreenBase.h` and `.cpp`) owns the font-atlas
  rectangles, the per-cell placement cache, `ProjectGroundPoint`, and the colors
  and sizes, and offers three steps to the class derived from it:
  1. draw the background, island pictures, cell hexagons, and hover fill, and
     return the hovered cell, if any. A parameter names a cell that cannot be
     hovered, which the hold pick uses for the origin;
  2. draw one fleet dot at a position in a cell, in the own-fleet or the
     other-fleet color;
  3. draw the hovered cell's coordinate label.

  `game::MapScreen` in TestGame derives from it. Its `Render` calls the steps in
  today's order: cells, then its fleet dots, then its hold-pick click, then the
  label.

These stay in TestGame: the map key and pause handling in
`Game::ProcessGameMenuInput`, because the key is a `GameKeyAction` and each game
decides what else a press closes; the fleet marker packets; the hold pick; and
the Tweaks Map section, which now reads the engine values.

## Critical files

- `Engine/Source/Ui/MapWrappersBase.h` (new)
- `Engine/Source/Ui/Screens/MapScreenBase.h` (new)
- `Engine/Source/Ui/Screens/MapScreenBase.cpp` (new)
- `Engine/Source/Ui/Screens/AGENTS.md`
- `Engine/Source/GameBase.h`
- `Engine/Source/GameBase.cpp`
- `Engine/Source/Graphics/CameraBase.cpp`
- `Projects/TestGame/Source/Game.h`
- `Projects/TestGame/Source/Game.cpp`
- `Projects/TestGame/Source/Ui/MapWrappers.h` (deleted)
- `Projects/TestGame/Source/Ui/Screens/MapScreen.h`
- `Projects/TestGame/Source/Ui/Screens/MapScreen.cpp`
- `Projects/TestGame/Source/Ui/Screens/AGENTS.md`
- `Projects/TestGame/Source/Ui/Screens/TweaksScreen/TweaksScreenMap.cpp`
- `Projects/TestGame/Platforms/VisualStudio2026/TestGame.vcxproj`
- `Projects/TestGame/Platforms/VisualStudio2026/TestGame.vcxproj.filters`

## In scope

- The three moved values, with the `static_assert`.
- `GameBase::MapOpen`, `GameBase::ToggleMap`, `GameBase::MapOpacity`, and what
  is left of TestGame's `Game::ToggleMap`.
- The map-closing line in `CameraBase::ResetForSession`, and the clause about
  that line in the `Projects/TestGame/Source/Network/Client/ClientSession.cpp`
  row of `Documents/Investigations/Engine/RefactorCandidates.md`, which this
  makes out of date.
- `engine::MapScreenBase` and TestGame's `MapScreen` derived from it. The
  comment above `MapScreen::Render` about a future project goes away.
- Project and filter entries for the new and deleted files, in every game
  project `/update-vcxproj` maintains.
- Moving the game-independent part of the map screen contract from
  `Projects/TestGame/Source/Ui/Screens/AGENTS.md` to
  `Engine/Source/Ui/Screens/AGENTS.md`.

## Out of scope

- Any change to how the map looks, its zoom, its ease, or which keys open and
  close it in TestGame.
- Turning the map on in any other game project.
- Moving the map key handling, the fleet marker packets, the hold pick, or the
  Tweaks Map section into the engine.
- New map features.

## Risk triggers and invariants

Tier 2: client-only user interface code changes its owner and keeps its
behavior. No simulation, CRC, packet, save, or threading code changes.

- The map is open exactly while the camera's framing override is set and not
  releasing; no separate open flag is added.
- The map always reaches full opacity, because the highest opaque framing is at
  or below the lowest map framing.
- `engine::MapScreenBase` has no constructor of its own, because screens are
  constructed before `game::Game` (`Engine/Source/Ui/Screens/AGENTS.md`
  `## Standard Menu Contract`).
- Closing the map in any way still cancels a TestGame hold pick.

## Acceptance criteria

1. The TestGame client and server, and the client of every other game project in
   the worktree, build in `Debug|x64`. The other projects change only in their
   project file lists.
2. Through `/agent-harness`, in a joined TestGame game: `key` `TAB` raises
   `describe_scene` `camera.eye` to the map height, and a second `TAB` brings it
   back to the height it had before. `ESC` with the map open closes the map and
   leaves `uiState` as it was.
3. Leaving to the main menu with the map open and joining again shows the world,
   not the map.
4. `Projects/TestGame/Source` no longer draws the map background, island
   pictures, cell hexagons, or hover label itself.
5. The user confirms in TestGame that the map, its fleet dots, the hover label,
   and choosing a hold cell look and work as before
   (`.agents/references/visual-verification.md`).
