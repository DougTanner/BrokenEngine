<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-02T22:42:19.758Z","dependsOn":[]} -->
# Disable ImGui Win32 Gamepad Backend

## Context

Dear ImGui currently receives gamepad input from two independent XInput
producers:

- `ImGui_ImplWin32_NewFrame` (`ThirdParty/imgui/backends/imgui_impl_win32.cpp`,
  lines 344-400 and 434, compiled via
  `ThirdParty/Prebuilts/Source/Engine/ImGui.cpp:28`) polls XInput slot 0
  directly, sets `ImGuiBackendFlags_HasGamepad`, and submits every
  `ImGuiKey_Gamepad*` key and analog event.
- `Input::BeginPoll` (`Engine/Source/Input/Input.cpp:647-664`) separately sets
  `ImGuiBackendFlags_HasGamepad` and submits gamepad key and analog events from
  `RawInputManager::mRawInput` (`Engine/Source/Input/RawInputManager.cpp`,
  lines 161-207) whenever a menu is visible.

Because `ImGui_ImplWin32_NewFrame` polls XInput independently of
`Input::BeginPoll`, two workarounds exist solely to neutralize that second
producer:

- `Engine/Source/Input/Input.cpp` (lines 257-258, 319-333, 353-371, 394-397,
  426-429, and 475-482) and `Engine/Source/Input/Input.h` (lines 152 and 160)
  maintain `ImGuiKeyForGamepadButton`, `meSuppressedNavGamepadButton`,
  `InputStateFlags::kWaitForCaptureGamepadARelease`, an `InputEventsQueue`
  release drain, and per-frame toggling of `ImGuiConfigFlags_NavEnableGamepad`
  so Win32 backend polls cannot race keybind capture, activate menu items with
  a captured or cancelling button, or drive navigation during gameplay.
- `Engine/Source/Graphics/Managers/ImGuiManager.cpp:448-452` clears
  `ImGuiKey_GamepadStart..ImGuiKey_GamepadRStickDown` on every frame while
  `PhysicalInputSuppressed()` is true to undo `ImGui_ImplWin32_NewFrame`'s
  XInput poll, even though `RawInputManager::Update`
  (`Engine/Source/Input/RawInputManager.cpp:161`) already skips physical
  gamepad polling under `PhysicalInputSuppressed()`.

Originating design suggestion: Round 3 `/over-engineering-review` finder
`DS001` at `Engine/Source/Input/Input.cpp:353`, filed as a follow-up Plan by
user selection.

## Design

The recommended approach is to make `Input::BeginPoll` Dear ImGui's sole
gamepad producer, removing the dual-producer race and its workarounds:

1. Define `#define IMGUI_IMPL_WIN32_DISABLE_GAMEPAD` before
   `#include "imgui/backends/imgui_impl_win32.cpp"` in
   `ThirdParty/Prebuilts/Source/Engine/ImGui.cpp` so
   `ImGui_ImplWin32_UpdateGamepads` compiles to a no-op. This matches the
   repository's single-producer adaptation pattern in `ThirdParty/AGENTS.md`.
2. Audit and complete `Input::BeginPoll`'s ImGui gamepad forwarding
   (`Engine/Source/Input/Input.cpp:647-664`):
   - Verify which gamepad buttons and sticks Dear ImGui menu navigation uses
     (currently `A`, `B`, `Menu`/`Start`, `Dpad`, and `LStick` are forwarded)
     and add any missing navigation inputs if needed.
   - Clamp or zero each per-direction `AddKeyAnalogEvent` stick magnitude
     (`Input.cpp:660-663`) so every direction submits a nonnegative value
     (`0.0f` when neutral or deflected in the opposite direction, and a
     nonnegative `[0.0f, 1.0f]` magnitude in the active direction). Currently
     an opposite-direction negative value is passed to `AddKeyAnalogEvent`,
     which doubles ImGui's `GetKeyMagnitude2d` scroll/navigation vector.
   - Explicitly release forwarded `ImGuiKey_Gamepad*` keys (and clear or gate
     `ImGuiBackendFlags_HasGamepad` appropriately) when `!bMenuVisible`, during
     keybind capture, on focus loss, or on gamepad disconnect so a button held
     across a transition cannot remain stuck down in ImGui's key state.
3. Simplify `Engine/Source/Input/Input.cpp` and `Engine/Source/Input/Input.h`:
   - Remove the `ImGui_ImplWin32_NewFrame` race workarounds:
     `ImGuiKeyForGamepadButton`, the `InputEventsQueue` drain and
     `ImGui::IsKeyDown` release cleanup (`Input.cpp:355-370`), and the
     `ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown)` /
     `kWaitForCaptureGamepadARelease` race guard (`Input.cpp:257-258, 394-397,
     426-429`, `Input.h:152, 160`). Confirm during implementation that opening
     capture with gamepad A still cannot immediately bind A on the opening or
     held frames (because `GamepadPressed` uses rising-edge detection on
     `RawInput`, and `Input::BeginPoll` is the sole producer).
   - Preserve physical-release suppression for a captured or cancelling gamepad
     button (for example by retaining `meSuppressedNavGamepadButton` or an
     equivalent `RawInput` release gate in `Input::BeginPoll`) so holding a
     button across capture completion or cancellation keeps that button
     withheld from ImGui navigation forwarding until it is physically released
     in `RawInput` or focus is lost.
   - Remove the per-frame `ImGuiConfigFlags_NavEnableGamepad` toggle
     (`Input.cpp:475-482`), leaving `ImGuiConfigFlags_NavEnableGamepad` set at
     initialization (`Engine/Source/Graphics/Managers/ImGuiManager.cpp:107`),
     and verify that `Engine/Source/GameBase.cpp:92` (gameplay chat dismiss on
     B) remains accurate and update its comment if needed.
4. Remove the redundant `ImGuiKey_GamepadStart..ImGuiKey_GamepadRStickDown`
   clear loop in `Engine/Source/Graphics/Managers/ImGuiManager.cpp:448-452`.
5. Update `Engine/Source/Input/AGENTS.md`,
   `Engine/Source/Graphics/Managers/AGENTS.md`, and `ThirdParty/AGENTS.md` to
   document the single-producer contract.

`ModelViewer` links the shared `ThirdParty.<Config>.lib`, reaches the shared
ImGui frame (`Projects/ModelViewer/Source/ModelViewerApplication.cpp:945`) with
`ImGuiConfigFlags_NavEnableGamepad` enabled (`ImGuiManager.cpp:107`), and does
not compile `Input.cpp`. Defining `IMGUI_IMPL_WIN32_DISABLE_GAMEPAD` in the
shared wrapper therefore removes existing `ModelViewer` controller navigation.
Because this is a Tier-3 change, the executing session's `/external-grill-plan`
and implementation approval must record an explicit user decision on whether to
remove `ModelViewer` controller navigation (recommended, since `ModelViewer` is
a mouse/keyboard desktop tool and one shared wrapper avoids a second
`ThirdParty` build variant) or preserve it, and verify the chosen outcome.

## Critical files

- `ThirdParty/Prebuilts/Source/Engine/ImGui.cpp`
- `Engine/Source/Input/Input.h`
- `Engine/Source/Input/Input.cpp`
- `Engine/Source/Graphics/Managers/ImGuiManager.cpp`
- `Engine/Source/GameBase.cpp`
- `Engine/Source/Input/AGENTS.md`
- `Engine/Source/Graphics/Managers/AGENTS.md`
- `ThirdParty/AGENTS.md`

## In scope

- Adding `#define IMGUI_IMPL_WIN32_DISABLE_GAMEPAD` in
  `ThirdParty/Prebuilts/Source/Engine/ImGui.cpp`.
- Auditing and updating `Input::BeginPoll` gamepad-to-ImGui forwarding,
  nonnegative per-direction stick magnitudes, and key release/suppression in
  `Engine/Source/Input/Input.cpp` and `Engine/Source/Input/Input.h`.
- Removing the `ImGui_ImplWin32_NewFrame` race workarounds in
  `Engine/Source/Input/Input.cpp` (`BeginKeybindCapture`,
  `ImGuiKeyForGamepadButton`, the `InputEventsQueue` drain,
  `kWaitForCaptureGamepadARelease`, and per-frame
  `ImGuiConfigFlags_NavEnableGamepad` toggling) and
  `Engine/Source/Input/Input.h`, while preserving physical-release suppression
  for captured or cancelling gamepad buttons.
- Removing the redundant physical-input-suppression gamepad clear loop in
  `Engine/Source/Graphics/Managers/ImGuiManager.cpp:448-452` and updating the
  comment at `Engine/Source/GameBase.cpp:92` if stale.
- Synchronizing `Engine/Source/Input/AGENTS.md`,
  `Engine/Source/Graphics/Managers/AGENTS.md`, and `ThirdParty/AGENTS.md`.

## Out of scope

- Editing upstream files under `ThirdParty/imgui/`.
- Changing `RawInputManager`'s DirectXTK `GamePad` polling, `Keybinds.bin`
  layout or version, keybind capture UX rules, or deterministic `FrameInput`.
- Preserving or re-implementing `ModelViewer` controller navigation unless the
  user selects preservation during Tier-3 plan grill/approval.
- Adding new `/agent-harness` gamepad-injection commands.

## Acceptance criteria

- `ThirdParty/Prebuilts/Source/Engine/ImGui.cpp` defines
  `IMGUI_IMPL_WIN32_DISABLE_GAMEPAD` before including
  `imgui/backends/imgui_impl_win32.cpp`.
- `Input::BeginPoll` is Dear ImGui's sole gamepad producer: it forwards the
  gamepad controls ImGui menu navigation needs when menus are visible and not
  capturing, submits nonnegative per-direction `AddKeyAnalogEvent` magnitudes
  for `ImGuiKey_GamepadLStick*`, and releases forwarded keys when menus hide,
  capture starts, focus is lost, or the gamepad disconnects.
- Stick forwarding is verified for neutral, partial, and full deflection on
  both axes so opposite directions submit `0.0f` and active directions stay
  within `[0.0f, 1.0f]` (physical-gamepad paths not reachable by existing
  harness commands are verified by code inspection).
- The `ImGui_ImplWin32_NewFrame` race workarounds (`ImGuiKeyForGamepadButton`,
  the `InputEventsQueue` drain, `kWaitForCaptureGamepadARelease`, per-frame
  `ImGuiConfigFlags_NavEnableGamepad` toggling, and `ImGuiManager::Prepare`'s
  `ImGuiKey_Gamepad*` clear loop) are removed without leaving stuck ImGui
  gamepad keys or leaking capture or gameplay presses into menu navigation.
- Held-button capture/cancel boundary: holding a captured or cancelling gamepad
  button (such as `A` or `B`) continuously through capture completion or
  cancellation into the first capture-free poll does not submit a fresh ImGui
  navigation activation while the button remains held, and resumes normal
  forwarding only after physical release in `RawInput` or focus loss (verified
  by code inspection where unreachable by existing harness commands).
- Explicit user approval for removing `ModelViewer` controller navigation (or
  implementing preservation if chosen during Tier-3 grill/approval) is
  recorded, and the chosen `ModelViewer` outcome is verified.
- `ThirdParty` (worktree session candidate), `BrokenEngineSandbox` client, and
  `ModelViewer` build cleanly via `/compile`.
- An `/agent-harness` client verification run confirms menus and UI
  interactions continue to work cleanly under `PhysicalInputSuppressed()` (no
  prior failing harness command sequence was recorded by the originating design
  suggestion).

## Notes

- **Change Workflow tier**: Tier 3 — spans independently owned subsystems
  (`ThirdParty` shared static library wrapper, `Engine/Source/Input`, and
  `Engine/Source/Graphics/Managers/ImGuiManager`) and modifies
  `ThirdParty/Prebuilts/Source/Engine/ImGui.cpp`, which builds into the shared
  `ThirdParty.<Config>.lib` linked by both `BrokenEngineSandbox` client and
  `ModelViewer`.
- **Surface exposure**: Client-only UI/input and shared `ThirdParty` static
  library build (`ThirdParty/Prebuilts/Platforms/VisualStudio2026/AGENTS.md`).
  No determinism/CRC, serialization/`.pack`/`kiVersion`, save/replay, wire,
  threading, allocation, shader, or trust-boundary exposure.
