# `/Engine/Source/Ui/Screens/` - Engine ImGui Screens

Engine-owned ImGui screens: the seven standard player-facing menus — Main Menu,
Pause, Graphics, Sound, Game Settings, Keybinds, and Modal — plus `MapScreen`,
the in-game `ChatScreen`, and the `TweaksScreen/` debug family. `UiScreens.cpp`
owns the gameplay client's construction and per-frame invocation of every screen
except Tweaks through the UI functions `ImGuiManager` calls, and draws only the
map screen and Modal while Tweaks is open, and only the map screen while a
Tweaks slider is dragged; Main Menu is still called then and keeps its
discovery and auto-connect running without drawing. It draws the map screen
first and in every UI state, because a world-hidden frame
(`../../Graphics/AGENTS.md` `## Frame and Resource Lifecycle`) shows nothing
else of the world; `ImGuiManager` owns the Tweaks screen, its settings load and
save, and submission (`../../Graphics/Managers/AGENTS.md` `### ImGuiManager`).
The HUD, what a game adds to the map, and the game's Tweaks content stay in the
game project. This document owns the runtime contracts that code changes must
preserve.

## Standard Menu Contract

- A standard screen takes `Render()`, reaches the game through `game::gpGame`,
  and never names a game session type. It uses the engine-owned `meUiState`,
  `mpcModalMessage`, `mGameFlags`, and the `GameFlags::kMainMenu` bit through
  `game::gpGame`, including the quit flag; calls `GetStandardMenuModel()` for
  the title, offered features, and live client/discovery state; and routes each
  `StandardMenuAction` through the `GameBase` member
  `ApplyStandardMenuAction()`. Engine-owned game, sound, and graphics settings
  reset is called directly, and a settings screen's Back and the pause input
  leave through `GameBase::LeaveSettingsScreen`, which saves that screen's
  settings; neither is an action.
- `StandardMenuModel` is a snapshot taken at entry, so a screen rereads the
  model after any action a later decision in the same render pass depends on;
  Main Menu does that after starting discovery and after connecting.
- `StandardMenuModel::pcTitle` must point to storage that outlives the render
  pass; a workbuffer allocation would dangle.
- Missing `StandardMenuFeature::kLocalServer` suppresses discovery,
  auto-connect, the scanning placeholder, and the Local Server entry; missing
  `kRemoteServer` hides its disabled placeholder.
- Screen constructors stay implicit and inert: no body, game dereference,
  filesystem work, or allocation. Screens are constructed with `ImGuiManager`,
  which is built before `game::Game`, so only `Render` may assume a game exists.
- Screens gate themselves from authoritative game/UI state; `RenderUiScreens`
  invokes main and modal surfaces independently of in-game screen gating.
- Auto-connect keeps render-local state so a succeeded connection is not retried
  and a lost connection rearms it, while a deliberate return to the main menu
  does not; the model reports only what the session can observe.

## Map Screen

Every game project has this map without map code of its own.

- `MapScreen` (`MapScreen.h`) owns the overlay's composition. It also labels the
  hovered cell with its coordinate, and projects everything at ground level. The
  island placements come from its own island-chain generation per shown cell,
  never from the client's cells. Each cell draws only its `CentredIslands`, so
  an island listed in several cells draws once with no double blend;
  `MapScreen::RenderCells` owns the culling this needs.
- `GameBase::MapOpen` owns the open state; no separate open flag exists.
  `GameBase::ToggleMap` eases the camera's framing override out to the map
  framing, or releases it back to the world framing, which the map never
  changes, so cells and islands load for the gameplay view.
  `CameraBase::ResetForSession` closes an open map with no ease.
- `KeyAction::kToggleMap` toggles the map in gameplay with no menu open and, in
  `kbDebugInput` builds, on the main menu in `UiState::kPause`. In
  `UiState::kNone` the pause input (`MenuInputFlags::kPauseMenu`) closes an open
  map the same way instead of opening the Pause Menu.
- `GameBase::MapOpacity` is zero while the framing override is inactive, and
  applies through the override's release, so the fade matches the camera through
  a reversal mid-ease. At full opacity the frame is a world-hidden frame.
- The `../MapWrappersBase.h` wrappers are unpersisted;
  `kfMapOpaqueFramingMinimum` and `gMapOpaqueFraming` own the opaque framing's
  bounds. A `gMapFraming` or `gMapBlendSeconds` change applies at the next
  toggle.
- A game changes the map by declaring either of two optional `Game` functions;
  `GameBase.h` owns how they replace the `GameBase` ones and how engine code
  calls them.
  - `RenderMap(engine::MapScreen&)` draws a game's own things on the map, and
    calls the drawing steps itself, in the order `MapScreen.h` declares.
    `MapScreen::Render` calls it only while the map opacity is above zero and
    inside its allocation-tracking suppression.
  - `ToggleMap()` does more when the map opens or closes, and calls
    `GameBase::ToggleMap`.

## Screen-Specific Contracts

- Players see the audio menu labeled AUDIO, while its screen, UI state,
  wrappers, and settings file keep the internal Sound name; renaming the
  internals would rewrite a persisted filename.
- Sun Angle Override stays visible and enabled while the Graphics screen is
  open, and the camera keeps returning that override. The main-menu entry point
  seeds it from the live camera; the pause-menu entry point does not, so opening
  Graphics in game reuses the retained override and may snap the sun. A new
  entry point must pick one of the two behaviors.
- Disabling a Graphics parent control never resets its child values, with one
  exception: turning Multisampling off also turns Sample Shading off, which has
  no effect at one sample per pixel. The ModelViewer's Render quality panel does
  the same.
- Water quality keeps the mesh-detail scale fixed at the `gWaterShapeDetail`
  default and applies its cascade preset via `ApplyWaterLevel()` under the
  apply-on-change contract (`../AGENTS.md` `## Graphics Quality Levels`):
  reselecting the current level in `GraphicsMenuScreen` preserves a live Tweaks
  override of `gWaterMediumCascadeTwoEnabled`, whereas Defaults
  (`ResetGraphicsSettings()`) always reapplies the preset.
- Anisotropy applies to visible image passes such as models, terrain, and water;
  TextureManager (`../../Graphics/Managers/AGENTS.md` `### TextureManager`)
  lists which samplers omit anisotropy.
- Compare GPU timers in Immediate mode or with fixed GPU clocks; FIFO
  down-clocking and boosting around the refresh cap makes per-pass times
  workload-dependent.
- The Graphics header's Defaults action calls `ResetGraphicsSettings()`
  immediately and stays on the screen.
- The Game Settings language buttons stay in their own language and are never
  routed through the translation table.
- `KeybindsScreen` renders engine and game keybinds in one flat table (action,
  primary keyboard, secondary keyboard, gamepad; omitting the gamepad button on
  `!IsGamepadBindableAction` rows), caps root-window height with
  `SetNextWindowSizeConstraints` instead of `BeginChild` so Input's root-window
  scroll gate (`../../Input/AGENTS.md` `## Scroll Ownership`) stays intact, and
  uses fixed keyboard and gamepad button column widths so clicking or rebinding
  never reflows the table. Leaving `UiState::kKeybinds` (Back, Esc, frame
  transition, connection modal, or shutdown) goes through
  `GameBase::LeaveSettingsScreen`, which cancels active capture and calls
  `gpInput->SaveAllKeybinds()`.
- `ChatScreen` draws the chat state in `GameBase::mChatLog` only in game with
  `UiState::kNone`; anywhere else it closes both editors and clears `pcInput`.
  `RenderUiScreens` calls it only while Tweaks is hidden, and
  `GameBase::ProcessInput` opens the chat box only then, so an open editor is
  always drawn. Every Enter in the chat box passes the text to
  `Client::SendChat`, which owns every send check, then clears and closes the
  box; deactivating the field without Enter (Esc or a click elsewhere) also
  clears and closes it, and `GameBase::ProcessInput` clears and closes an open
  chat box on gamepad B and skips `kPauseMenu` handling for that poll
  (`../../Input/AGENTS.md` `## Bindings and Mode`). When the client has an
  accepted connection, `ChatInput` shows `##EditPlayerName`, which closes chat
  input, seeds `pcInput` from `Client::mpcPlayerName`, and opens the root-scope
  `EditPlayerName` `BeginPopupModal` with `ImGuiWindowFlags_NoScrollWithMouse`
  (matching `../../Input/AGENTS.md` `## Scroll Ownership`; `ChatScreen::Render`
  owns the modal widgets). History lines fade out over `kChatFadeDuration` from
  arrival and stay unfaded while the chat box is open.

## Shared Authoring Rules

These apply to every ImGui screen, engine or game.

- General ImGui layout mechanics - scale, sizing, placement, rhythm, and
  primitives - live in the layout contract
  (`../../../../Documents/UserInterfaceDesign.txt`).
- A screen registers its rendered rectangle for world-render occlusion only
  while its background is fully opaque; a screen that picks its own background
  alpha independently of the opaque-UI setting stays unregistered even at full
  alpha.
- Control and header label text is the harness automation API. A label whose
  visible text repeats within one window carries a hidden `##<section>` suffix,
  as the Graphics quality rows' `RadioRow` options carry their row header, so
  the harness names each item by its window and full label.
- Menu font pushes must be balanced within the owning ImGui window. Construct
  scoped font helpers before `Begin` or entirely inside the window so `End` sees
  the expected stack.
- Hover animation is caller-owned state and composes ImGui alpha, including
  disabled controls, without heap allocation.
- Clicking a button never moves or resizes it; the layout contract section
  `8. Every Menu Button Is Themed` owns how. The one exception is a press whose
  purpose is to rescale or relocalize the whole UI: Font Size `+`/`-` by gamepad
  or harness, the Game Settings language buttons, and Game Settings Defaults,
  which resets font scale and language. A Font Size change by mouse takes effect
  once the mouse leaves that row.
- Settings controls bind through the shared menu helpers. Tweaks sliders instead
  follow the engine TweaksScreen contract (`TweaksScreen/AGENTS.md`).

## See Also

- `TweaksScreen/AGENTS.md` - Tweaks runtime parameter UI
- The game project's own `Source/Ui/Screens/AGENTS.md` - Game HUD, what the game
  adds to the map, and game Tweaks content
- `../../Graphics/Managers/AGENTS.md#imguimanager` - UI function call points,
  submission, and opaque regions
