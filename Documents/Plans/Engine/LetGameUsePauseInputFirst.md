<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T19:07:28.524Z","dependsOn":[],"tier":3} -->
# Let the game use the pause input before the Pause Menu opens

## Context

`GameBase::ProcessInput` (`Engine/Source/GameBase.cpp:113-127`) handles
`MenuInputFlags::kPauseMenu` before it calls
`game::gpGame->ProcessGameMenuInput`. In gameplay with no menu open, it always
changes `meUiState` from `UiState::kNone` to `UiState::kPause`. The flag is set
by Esc, the middle mouse button, and the gamepad Menu and B buttons
(`Engine/Source/Input/Input.cpp:483`).

A game therefore cannot use that press to close its own open surface. By the
time its input function runs, the Pause Menu is already open, so the game would
have to detect that case and undo it.

TestGame shows the effect with its map: pressing Esc while the map is open in
gameplay opens the Pause Menu over the map, and the map stays open underneath.
The engine already asks the game about that same surface through
`Game::MapOpen()` before the Observer toggle later in `ProcessInput`.

This was found by reading the code. No live run of the TestGame case was
recorded.

## Unresolved decisions

This changes what a basic input does, so the user picks:

1. **Ask the game first (recommended).** Before opening the Pause Menu from
   gameplay, the engine asks the game whether it used the press. TestGame
   closes its open map on that press; a second press opens the Pause Menu. The
   cost is one more function every game must provide.
2. **Keep the present behavior.** The pause input always opens the Pause Menu
   from gameplay, and a game that wants otherwise undoes it afterwards.

## Design

For option 1, add one client-only `Game` member function that returns whether
the game used the press, for example `bool ConsumePauseInput()`. The
`meUiState == UiState::kNone` branch calls it and sets `UiState::kPause` only
when it returns false. TestGame's version closes the map through `ToggleMap()`
when `MapOpen()` is true and returns true; otherwise it returns false. The
direct call follows the existing `MapOpen()` pattern and needs no registration
or virtual function.

The call keeps the present position in `ProcessInput`, so the modal and chat
gates still run first and an open menu or settings screen still backs out
exactly as today.

## Critical files

- `Engine/Source/GameBase.cpp`
- `Projects/TestGame/Source/Game.h`
- `Projects/TestGame/Source/Game.cpp`
- `Projects/TestGame/Source/Ui/Screens/AGENTS.md`
- `Documents/Architecture/FrameUpdatePipeline.md`

## In scope

Nothing until the user picks an option. For option 1:

- The `UiState::kNone` branch of the `kPauseMenu` handling in
  `GameBase::ProcessInput`, and that function's order comment.
- The new `Game` member in TestGame, and the same member in every other game
  project present when this Plan runs, returning false where the game has no
  surface to close.
- The map input contract in `Projects/TestGame/Source/Ui/Screens/AGENTS.md` and
  the `ProcessInput` order in `FrameUpdatePipeline.md`.

Option 2 changes nothing.

## Out of scope

- Which inputs set `kPauseMenu`, and making them remappable.
- The main menu, including Esc there quitting the game and the Debug main-menu
  map.
- Moving `ProcessGameMenuInput` or the engine toggles.

## Risk triggers and invariants

Tier 3: the change spans independently owned subsystems, the engine input
policy and each game's input contract. It is client-only, with no simulation,
CRC, wire, serialization, or shader exposure. `ProcessInput` still runs its
`InputPoll` guard to the end on every path.

## Acceptance criteria

For option 1:

1. In TestGame gameplay with the map open, one Esc press closes the map and
   leaves `UiState::kNone`; the next Esc press opens the Pause Menu.
2. With no map open, one Esc press opens the Pause Menu, and another closes it.
3. Esc in a settings screen still returns to the menu below it.
4. The client and server of every game project present build in Debug without
   errors or warnings.

Criteria 1 to 3 are checked through `/agent-harness`: enter TestGame gameplay,
press `TAB` and wait for the map to open, press `ESC`, and read the UI state
after each press. The supplied evidence records no earlier run of these steps.
