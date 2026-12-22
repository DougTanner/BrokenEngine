<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:38:08.292Z","dependsOn":[],"tier":2} -->
# Withhold held D-pad directions when menu gamepad input resumes

## Context

`Engine/Source/Input/AGENTS.md` `## Bindings and Mode` requires `Input::BeginPoll`
to withhold "any button already held when ImGui gamepad forwarding resumes until
that button is released". The D-pad does not follow that rule:

- `RawInputManager::Update` (`Engine/Source/Input/RawInputManager.cpp:177-178`)
  stores the D-pad in `RawInput::f2DirectionalPad`, apart from the
  `RawInput::gamepadButtons` mask.
- When forwarding resumes, `Input::BeginPoll`
  (`Engine/Source/Input/Input.cpp:589-598`) records the held buttons in
  `mSuppressedNavigationGamepadButtons`, and forwards each one only after its
  release. That covers the mask only.
- Lines 608-611 pass all four D-pad directions to ImGui straight from
  `f2DirectionalPad`, with no suppression.

When forwarding stopped, `BeginPoll` cleared ImGui's gamepad key state, so a
direction still held at resumption reaches ImGui as a new press.
`NavUpdateCreateMoveRequest` (`ThirdParty/imgui/imgui.cpp:14346-14349`) starts a
focus move from that press.

Example: hold D-pad Down in gameplay and press Esc. `GameBase::ProcessInput`
(`Engine/Source/GameBase.cpp:113-122`) opens the pause menu after that poll. The
next poll sees a visible menu, starts forwarding, and sends Down, so the menu
focus moves without a fresh press. Completing or cancelling a keybind capture
resumes forwarding the same way.

This root cause was proven by reading the engine code and the vendored ImGui
source. It has not been reproduced at runtime. It was found by a findings-only
code analysis of `Engine/Source/Input` that changed no code, so it is existing
debt.

## Design

Required behavior, applied to each of the four D-pad directions independently:

- A direction held on the poll where forwarding resumes is not forwarded as
  down until a later forwarding poll sees that direction released.
- After that release, the next press of the direction is forwarded normally.
- A direction not held at resumption is forwarded normally from the start, even
  while another direction is still withheld.

"Resumes" keeps its current meaning: any poll that forwards after one that did
not, whether the cause was a closed menu, a capture, lost focus, or a
disconnected pad.

How to hold the suppression state is left to the implementing session. One fact
limits it: `GamepadButtons` (`Engine/Source/Input/RawInputManager.h:19`) is a
`uint8_t` with all eight bits used, and `Keybinds.bin` stores that type, so the
D-pad does not fit in the existing mask without changing a saved format. The
author's recommendation is to keep the D-pad out of `GamepadButtons` and hold
its suppression state privately in `Input`, which stays inside this Plan's
scope.

Risk: Tier 2, for one subsystem's runtime behavior (client input). The code is
`BT_CLIENT` only and affects menu navigation, so determinism, CRC, replay, wire,
and saved files are untouched. Threading does not change, and the poll must
still allocate nothing.

## Critical files

- `Engine/Source/Input/Input.cpp`
- `Engine/Source/Input/Input.h`

## In scope

- `Input::BeginPoll`: the gamepad navigation forwarding block, for the D-pad
  directions and their suppression only, including its comment if the change
  makes the comment wrong.
- `Input` private members in `Input.h`: the navigation suppression state only.

## Out of scope

- The left stick. It is analog input outside the button rule, and its four
  `AddKeyAnalogEvent` calls stay as they are.
- The existing suppression of the mask buttons, and the clearing of ImGui
  gamepad state when forwarding stops.
- `GamepadButtons`, `RawInput`, `RawInputManager`, and the `Keybinds.bin` format.
- Making the D-pad bindable.
- Adding a harness command or a test to observe the result.
- Any other cleanup in `Engine/Source/Input`.

## Acceptance criteria

1. By code reading, a D-pad direction held when forwarding resumes is not
   forwarded as down until it is released, and its next press is forwarded.
   This holds for each of Up, Down, Left, and Right, and for resumption after
   both a menu opening and a keybind capture ending.
2. By code reading, withholding one direction does not block a fresh press of
   another.
3. The left stick calls, the mask button suppression, and the
   forwarding-stopped branch behave as before.
4. The BrokenEngineSandbox client builds through `/compile`.

No harness check applies: an agent-mode client suppresses physical gamepad
input, and synthetic input has no gamepad path. The supplied evidence records no
reproducing setup.

## Notes

- Optional check for a person with a gamepad, not required for completion: hold
  D-pad Down in gameplay, press Esc, and watch the pause menu. Focus should not
  move until Down is released and pressed again.
- `Engine/Source/Input/AGENTS.md` already states the required behavior, so it
  needs no edit for this fix.
