<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T18:07:36.840Z","dependsOn":[],"tier":3} -->
# Give every game project the map screen on TAB

## Context

The full-screen map (the TAB map) works only in TestGame. The user wants its
base part to belong to the engine: "oh that should really be an engine feature,
at least the base part of it with the island images + hexagons, that the games
can customize with extras later". They also confirmed that every game should get
the base map on TAB automatically, with game code needed only for extras.

Today the engine calls the map by name but each game project has to supply all
of it: `game::MapScreen` (constructed and drawn in
`Engine/Source/Ui/Screens/UiScreens.cpp`), `Game::MapOpen` and
`Game::MapOpacity` (asked in `Engine/Source/GameBase.cpp` and
`Engine/Source/Input/Input.cpp`), and the key. A game project without its own
map has to declare empty versions of them.

Almost all of TestGame's map knows nothing about TestGame. The comment above
`MapScreen::Render` (`Projects/TestGame/Source/Ui/Screens/MapScreen.cpp`) says
so: the background, island pictures, cell hexagons, and hovered-cell label read
only engine data. Only these parts belong to TestGame:

- the fleet dots, which come from its own packets;
- the hold pick, which chooses a cell for a fleet: it takes a click, keeps the
  origin from being hovered, and is canceled when the map closes;
- the Map section of its Tweaks screen.

## Design

The engine owns the map, its key, and its values. A game adds extras by
declaring one or both of two optional functions. TestGame's map keeps looking
and working as it does now.

### The map screen

- `engine::MapScreen` (`Engine/Source/Ui/Screens/MapScreen.h` and `.cpp`) takes
  over TestGame's files of that name, and `UiScreens.cpp` constructs it in place
  of `game::MapScreen`.
- `engine::GameBase` gets four client-only, non-virtual functions, which the
  engine calls through `game::gpGame`: `MapOpen`, `MapOpacity`, and `ToggleMap`
  with today's bodies, and `RenderMap`, which draws the base map.
- `MapScreen` offers three drawing steps. `RenderMap` calls the first and the
  last:
  1. draw the background, island pictures, cell hexagons, and hover fill, and
     return the hovered cell, if any. An optional parameter names one cell that
     cannot be hovered;
  2. draw a dot at a position in a cell, in a color the caller gives;
  3. draw the hovered cell's coordinate label.
- `gMapFraming`, `gMapOpaqueFraming`, and `gMapBlendSeconds` move unchanged from
  TestGame's `Ui/MapWrappers.h` into `Engine/Source/Ui/MapWrappersBase.h`. The
  opacity formula needs the lowest opaque framing to be above
  `game::kfFramingMaximum`, which each game sets for itself, so a
  `static_assert` beside the value checks it.
- `CameraBase::ResetForSession` closes the map without an ease, in place of the
  line in TestGame's `Game::ResetGameState`. `GameBase::ResetSession` calls both
  one after the other, so nothing changes on screen.

### The key

- A new `KeyAction::kToggleMap`, right after `kToggleObserver`, has the default
  key TAB. The Keybinds screen lists it as TOGGLE MAP, a new standard string,
  and the player can change it.
- Its row ID is `KeybindMap`. TestGame's own map key uses `KeybindToggleMap`,
  and a game project that copied that key would get two rows with one ID.
- `GameBase::ProcessInput` handles the map right before it calls
  `Game::ProcessGameMenuInput`, with TestGame's conditions and order: first the
  key, then the pause input, which closes an open map instead of opening the
  Pause Menu.
- Raise `KeybindsFile::kiVersion`, because the new action moves the position of
  every binding stored after it. A `Keybinds.bin` from before is rejected, so
  keys a player had changed go back to their defaults once.

### Extras

A game adds to the map by declaring a function of the same name in `game::Game`,
which the engine's call through `game::gpGame` then picks:

- `RenderMap`, to draw more. It calls the three steps and draws its own things
  between them.
- `ToggleMap`, to do more when the map opens or closes. It calls
  `GameBase::ToggleMap`.

This needs no virtual function, callback, or registration, which
`Engine/Source/AGENTS.md` `## Hub Conventions` rules out.

TestGame uses both. Its `Game::RenderMap`, in a new `Ui/Screens/MapExtras.cpp`,
draws the cells, then the fleet dots, then handles the hold-pick click, then
draws the label, as today. Its `Game::ToggleMap` cancels the hold pick when the
map closed. Its own map key action goes away, which leaves TestGame without key
actions of its own, so its `GameKeybinds.h` keeps only the empty lists that the
engine reads by name.

### Every other game project

Take out the `MapScreen` files, `Game::MapOpen`, and `Game::MapOpacity` that a
game project had to declare until now. Left behind, the two functions would hide
the engine's, and the files would share their names with the engine's in one
build. The base map then works there. Everything else in such a project stays
as it is.

## Critical files

- `Engine/Source/Ui/Screens/MapScreen.h` (new)
- `Engine/Source/Ui/Screens/MapScreen.cpp` (new)
- `Engine/Source/Ui/Screens/UiScreens.cpp`
- `Engine/Source/Ui/Screens/AGENTS.md`
- `Engine/Source/Ui/MapWrappersBase.h` (new)
- `Engine/Source/Ui/LocalizationBase.h`
- `Engine/Source/Ui/LocalizationBase.cpp`
- `Engine/Source/Input/Keybinds.h`
- `Engine/Source/Input/Keybinds.cpp`
- `Engine/Source/Input/Input.cpp`
- `Engine/Source/Input/AGENTS.md`
- `Engine/Source/GameBase.h`
- `Engine/Source/GameBase.cpp`
- `Engine/Source/Graphics/CameraBase.cpp`
- `Engine/Source/Graphics/AGENTS.md`
- `Projects/TestGame/Source/Game.h`
- `Projects/TestGame/Source/Game.cpp`
- `Projects/TestGame/Source/Input/GameKeybinds.h`
- `Projects/TestGame/Source/Ui/MapWrappers.h` (deleted)
- `Projects/TestGame/Source/Ui/Screens/MapScreen.h` (deleted)
- `Projects/TestGame/Source/Ui/Screens/MapScreen.cpp` (deleted)
- `Projects/TestGame/Source/Ui/Screens/MapExtras.cpp` (new)
- `Projects/TestGame/Source/Ui/Screens/HudScreen.cpp`
- `Projects/TestGame/Source/Ui/Screens/TweaksScreen/TweaksScreenMap.cpp`
- `Projects/TestGame/Source/AGENTS.md`
- `Projects/TestGame/Source/Ui/Screens/AGENTS.md`
- `Projects/TestGame/Platforms/VisualStudio2026/TestGame.vcxproj`
- `Projects/TestGame/Platforms/VisualStudio2026/TestGame.vcxproj.filters`
- `Documents/Architecture/FrameUpdatePipeline.md`
- `Documents/Investigations/Engine/RefactorCandidates.md`

## In scope

- `engine::MapScreen` with its three steps, and its construction in
  `UiScreens.cpp`.
- `GameBase::MapOpen`, `ToggleMap`, `MapOpacity`, and `RenderMap`.
- The three moved values, with the `static_assert`.
- The map-closing line in `CameraBase::ResetForSession`, and the clause about
  that line in the `Projects/TestGame/Source/Network/Client/ClientSession.cpp`
  row of `RefactorCandidates.md`, which this makes out of date.
- `KeyAction::kToggleMap` with its default, row, and string; the
  `KeybindsFile::kiVersion` raise; and the map key and pause handling in
  `GameBase::ProcessInput`.
- TestGame's `Game::RenderMap` and `Game::ToggleMap`, and taking out everything
  of its map that the engine now does. In `HudScreen.cpp` only the comment that
  names `MapScreen::Render` changes. The comment about a future project goes
  away.
- In every other game project in the worktree: taking out its `MapScreen` files,
  `Game::MapOpen`, and `Game::MapOpacity`.
- Project and filter entries for the new, moved, and deleted files, in every
  game project `/update-vcxproj` maintains.
- Moving the general part of the map contract from TestGame's
  `Ui/Screens/AGENTS.md` to the engine's, with the two optional functions; the
  other listed `AGENTS.md` files where they describe the map or its key; and the
  input order in `FrameUpdatePipeline.md` `## Client Main Loop`.

## Out of scope

- Any change to how TestGame's map looks, its zoom, its ease, its extras, or
  what opens and closes it.
- Extras or any further change in other game projects.
- Moving the fleet marker packets, the hold pick, or the Tweaks Map section into
  the engine.
- New map features, and a way for a game to turn the base map off.

## Risk triggers and invariants

Tier 3: the format of the saved `Keybinds.bin` changes, and the change spans
input, camera, user interface, and every game project. All of it is client-only;
no simulation, CRC, packet, server save, replay, or threading code changes.

- The map is open exactly while the camera's framing override is set and not
  releasing; no separate open flag is added.
- The map always reaches full opacity, because the highest opaque framing is at
  or below the lowest map framing.
- `engine::MapScreen` has no constructor of its own, because screens are
  constructed before `game::Game` (`Engine/Source/Ui/Screens/AGENTS.md`
  `## Standard Menu Contract`).
- The map key is read before the pause input, so a map opened in the same poll
  does not end up under the Pause Menu.
- Closing the map in any way still cancels a TestGame hold pick.
- Engine names stay free of game ideas such as fleets.

## Acceptance criteria

Checks 2 to 5 run through `/agent-harness` with default key bindings.

1. The client and server of every game project in the worktree build in
   `Debug|x64`.
2. In a joined TestGame game, `key` `TAB` raises `describe_scene` `camera.eye`
   to the map height, and a second `TAB` brings it back to the height it had
   before. `ESC` with the map open closes the map and leaves `uiState` as it
   was.
3. A game project with no map code of its own has the map. In every other game
   project in the worktree, the source has no `MapScreen` class and no
   `MapOpen`, `MapOpacity`, `ToggleMap`, or `RenderMap` function, the steps of
   check 2 give the same results, and a screenshot with the map open shows the
   dark background, island pictures, and cell outlines. If the worktree has no
   other game project, use a local TestGame build without its `Game::RenderMap`
   and `Game::ToggleMap`.
4. In each of those games, leaving to the main menu with the map open and
   joining again shows the world, not the map.
5. The Keybinds screen has one row TOGGLE MAP with TAB in TestGame. After
   binding another key there, that key opens the map and TAB does not, also
   after a restart. A `Keybinds.bin` from before this change is rejected with a
   warning in the log, and TAB opens the map.
6. `Projects/TestGame/Source` no longer draws the map background, island
   pictures, cell hexagons, or hover label itself, and no longer handles the map
   key or the pause input for the map.
7. The user confirms in TestGame that the map, its fleet dots, the hover label,
   and choosing a hold cell look and work as before
   (`.agents/references/visual-verification.md`).
