# Input - Hardware Snapshot and Display Input

`RawInputManager` publishes one coherent `RawInput` snapshot per display frame;
`Input` turns that snapshot into menu commands, remappable key actions, and
camera input. All files here are client-only. The deterministic per-tick
`FrameInput` type is game-owned and lives in game `Source/Frame`, unrelated to
this directory.

Global: `gpInput` — constructed in `Main.cpp`, polled only from
`engine::GameBase::ProcessInput` through `engine::InputPoll`.

## Poll Lifetime

- One `ProcessInput` call is one poll: `InputPoll` is a non-copyable RAII guard
  that allocates nothing and must not outlive `ProcessInput`. Its constructor
  publishes `RawInput`, resolves active keybind capture, and fills
  `engine::MenuInput` and `engine::gpCamera->mCameraInput`; its destructor
  advances private `Input::mPreviousRawInput` last — after every edge consumer
  including `game::gpGame->ProcessGameMenuInput` and on the modal and open-chat
  early-return paths.
- Engine `KeyAction` and game action enums share one poll API through
  `InputPoll::Pressed` and `InputPoll::Held` (`Input.h`), which own slot query
  and suppression rules.
- `MenuInputFlags` is the generic menu vocabulary; game-specific actions poll
  their own bindings through `InputPoll`. `kSingleStep` (from Tab),
  `kMouseIsDown`, `kMouseClick`, `kGamepadButton`, `MenuInput::f2Mouse`, and
  `MenuInput::f2Gamepad` are produced and intentionally unconsumed.

## Device and Frame Boundaries

- Win32 Raw Input owns keyboard state for every binding; window events write
  scratch state and `Update()` publishes one coherent snapshot per display
  frame. The keyboard registers without `RIDEV_NOLEGACY`, so legacy keyboard and
  IME messages also reach ImGui for text entry; no binding reads them. Tab key
  and character messages are withheld from ImGui (reserving Tab for the map),
  and `ProcessMessages` and `WindowProcedure` (`../Main.cpp`) withhold the
  chat-opening keystroke via `mpSuppressedChatOpenKeys` so opening chat never
  types into it while menus, settings screens, and a text field being edited
  still receive the key. ImGui keyboard navigation stays off, so arrows, Space,
  Enter, and Esc never move, activate, or cancel menu focus. Gamepad navigation
  and agent-injected ImGui events use separate explicit paths.
- Mouse state comes from DirectXTK's Win32 message path and gamepad state from
  XInput. The DirectXTK mouse object must exist before window creation, because
  synchronous window messages call its static processing path.
- Wheel state is a lifetime accumulator consumers diff against the previous
  snapshot's baseline, seeded on the first poll so the first frame reports no
  delta. Mouse normalization uses the Vulkan framebuffer extent and may briefly
  leave the 0..1 range during resize.
- Keyboard handling stays hand-rolled on that Raw Input path: do not unify it
  onto DirectXTK's `Keyboard`. ThirdParty (`../../../ThirdParty/AGENTS.md`) owns
  the rationale.

## Bindings and Mode

- Remappable player-facing actions — engine `KeyAction` (`Keybinds.h`) and game
  `GameKeyAction` (game `Input/GameKeybinds.h`) — share one unified
  `ActionBindings` table and one versioned binary file `Keybinds.bin` owned by
  `Input.cpp`; `Keybinds.h` owns the binding layout, fixed-input exclusions,
  `IsGamepadBindableAction`, and the shared `IsBindableKey` and
  `IsBindableGamepadButton` allowlists. `Input::LoadAllKeybinds` atomically
  rejects invalid, duplicate, or forbidden bindings to defaults, and
  `Input::RebindSlot` steals any prior owner of the same device type across the
  unified table before assigning. During capture, normal bindings and menu-back
  are suppressed for the entire capture frame (including completion/cancel)
  while raw Alt+F4 quit stays live; an already-held gamepad A requires a fresh
  press before binding, Esc or B cancels, and Backspace/Delete unbinds.
  Remappable gamepad actions and ImGui gamepad navigation never share a press:
  `Input::BeginPoll` withholds any button already held when ImGui gamepad
  forwarding resumes until that button is released.
- Debug/profile/screenshot/debug-render keys compile in via `if constexpr` on
  `kbDebugInput` / `kbProfiling` / `kbScreenshots` / `kbDebugRender`, and
  free-camera movement on `kbFreeCamera`. New debug-only keys belong inside
  those blocks. Plain function keys belong to games: poll a new engine
  function-key shortcut through `InputPoll::ControlKeyPressed`, which fires when
  the key goes down while Ctrl is held and Alt is not. `Pressed` and `Held`
  report nothing for a bound function key that went down while Ctrl or Alt was
  held; every other bound key ignores both. The modifiers at the press
  (`RawInput::pModifiersAtPress`) decide until the key is released, whatever
  Ctrl and Alt do after it.
- Gameplay Observer mode (`CameraBase::ObserverState::kObserving`) is toggled
  by `KeyAction::kToggleObserver` in `GameBase::ProcessInput` (order in
  `../../../Documents/Architecture/FrameUpdatePipeline.md`
  `## Client Main Loop`) only in gameplay with `UiState::kNone` and a closed
  map, requiring UI-free keyboard ownership on the triggering keyboard slot
  (including `VK_TAB`) while accepting gamepad bindings normally. While
  observing, `kDebugTextureNext` and
  `kDebugTexturePrevious` are suppressed (even with a menu or map open). Arrow
  keys (fixed inputs) and mouse edge-scroll feed `mCameraInput.f2Move` while
  observing; both require no open menu or map, arrow keys also require UI-free
  keyboard ownership and window focus (unless an agent script is active), and
  edge-scroll requires a positive `gObserverEdgeScrollMargin` (its disable
  setting), retains proportional strength, and is separately blocked by focus
  loss, physical-input suppression, gamepad mode, or a hovered ImGui window.
  The combined vector scales down only when its length exceeds 1.
- The map screen is toggled by `KeyAction::kToggleMap`, also in
  `GameBase::ProcessInput`; `../Ui/Screens/AGENTS.md` `## Map Screen` owns when
  that key and the pause input act on the map.
- Gamepad mode engages when either thumbstick's `|x| + |y|` exceeds the
  threshold; mouse movement or a KBM whitelist key (configured camera-move
  bindings, arrows, numpad 1/2/3/5, LMB/RMB) flips back. New movement keys must
  extend the whitelist or mode detection misses them.
- `Input::BeginPoll` is Dear ImGui's sole gamepad producer (wrapper
  configuration: `../../../ThirdParty/AGENTS.md`) and owns
  `ImGuiBackendFlags_HasGamepad` and forwarded `ImGuiKey_Gamepad*` events,
  leaving `ImGuiConfigFlags_NavEnableGamepad` set from initialization. While a
  menu is up, the window is focused, `RawInputManager::IsGamePadConnected()` is
  true, and the poll is outside the keybind-capture suppression interval defined
  above, it sets `HasGamepad` and forwards gamepad navigation into ImGui's IO;
  otherwise it clears `HasGamepad` and discards queued and processed gamepad
  state when forwarding stops. `GameBase` supplies menu visibility as an
  `InputPoll` constructor argument, so the engine never reads a game global to
  decide it.
- While an ImGui text field is being edited
  (`ImGuiContext::PlatformImeData.WantTextInput` from the last rendered frame),
  the keyboard belongs to the UI: `KeyboardPressed` reports no press except for
  Tab, and free-camera keys add no movement. The Tab exception retains raw
  rising-edge detection and each action's eligibility, modal, and chat gates.
  Mouse, gamepad, the KBM-mode whitelist, and scroll ownership are unaffected,
  and the previous snapshot still advances. A key pressed before the field's
  first rendered active frame can still reach a binding.

## Scroll Ownership

- The wheel belongs to the UI when an ImGui key owner claims
  `ImGuiKey_MouseWheelY`, while the cursor hovers an ImGui window that can
  consume it on the effective wheel axis, or while
  `ImGuiContext::WheelingWindow` still holds an earlier target
  (`Input::BeginPoll` owns the predicate). Everything else, including an open
  but non-scrolling menu or modal, gives the delta to the camera. The test
  mirrors ImGui's own `UpdateMouseWheel` routing and reads `ImGuiContext` from
  the client-only `imgui_internal.h` view.
- Two accepted timing tolerances: hover is one frame stale (ImGui resolves it in
  `NewFrame`, after input polling), so a notch on the frame the cursor crosses a
  panel edge may be double-handled or lost; and ImPlot's `MouseWheelY` ownership
  stays visible for two input polls after leaving a plot, which may suppress an
  immediate background notch.
- The hovered-window test assumes no child-window wheel bubbling
  (`ImGuiWindowFlags_ChildWindow`); if a `BeginChild`, or a widget backed by a
  `ChildWindow` (combo, list box, or scrolling table), is ever added, the gate
  must grow ImGui's `ParentWindow` bubble logic from `FindBestWheelingWindow`.
- The previous-snapshot assignment always advances the wheel baseline, including
  when input is swallowed, so a suppressed notch cannot surface later as zoom
  applied after the fact.

## Focus and Agent Input

- Focus gain registers the keyboard and clears scratch state; focus loss
  unregisters it and freezes the published snapshot. Gamepad suspend/resume
  follows focus.
- An active agent script may publish synthetic input while unfocused; agent-port
  clients suppress physical keyboard, mouse, gamepad, and cursor trapping for
  the process lifetime, preserving window close handling. The one exception is
  IME: `WM_IME_*` messages are not stripped, so IME result characters a human
  composes on a focused agent window still reach an active ImGui text field.
- Cursor trapping uses Win32 `ClipCursor`, follows game policy while focused,
  and is forced off on focus loss or physical-input suppression.
- Synthetic keys overlay the published snapshot only while a script runs; the
  synthetic wheel offset is added to the lifetime wheel value on every publish,
  script or not. Keep these sinks separate because their lifetimes differ.
- Gamepad construction may fail; polling and vibration paths tolerate a null
  gamepad object and clear the published pad state on disconnect.

## See Also

- Engine Agent (`../Agent/AGENTS.md`) - Synthetic input
- Game source (the game project's own `Source/AGENTS.md`) - Game menu input
- Game frame (the game project's own `Source/Frame/AGENTS.md`) - `FrameInput`
- `../../../Documents/Architecture/FrameUpdatePipeline.md` - Main-loop order
