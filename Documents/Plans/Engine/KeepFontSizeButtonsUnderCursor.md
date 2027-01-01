<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-01T15:38:27.026Z","dependsOn":[],"tier":2} -->
# Keep the cursor on the Font Size - and + buttons

## Context

The user asked that the Font Size `-` or `+` button can be clicked several times
in a row without moving the cursor again. Two mechanisms were named, with no
choice between them: hold the pressed button at the same screen position, or
move the mouse to the center of the button's new position.

Today a click moves both buttons away from the cursor:

- `GameSettingsScreen::Render` (`Engine/Source/Ui/Screens/GameSettingsScreen.cpp`)
  draws the row with `WrapperPlusMinus("Font Size", &gUiFontScale)`. A click on
  either button calls `Set` on `gUiFontScale`
  (`WrapperPlusMinus` in `Engine/Source/Ui/MenuUtils.cpp`).
- On the next frame `ImGuiManager` copies `gUiFontScale` into
  `ImGui::GetStyle().FontScaleMain`, which resizes all menu text.
- The `GameSettingsMenu` window is pinned by its center to the screen center
  and uses `ImGuiWindowFlags_AlwaysAutoResize`, so its top left corner moves as
  the text resizes. The heading and language row above the Font Size row, and
  the `Font Size` text left of the buttons, also change size. Both buttons
  therefore move vertically and horizontally.
- `+` has one more cause: it follows the percentage text, whose width changes
  with the value and its digit count.
- Auto-resize uses the previous frame's content size, so the buttons reach
  their final position a frame after the new font size is first drawn.

At either end of its range `gUiFontScale` is clamped, so a further click moves
nothing.

Font Size is the only caller of `WrapperPlusMinus`, so these two buttons are
the only `-` and `+` buttons that move when pressed.
`Engine/Source/Ui/Screens/AGENTS.md` `## Shared Authoring Rules` also lists the
Game Settings language buttons and Defaults as clicks that rescale or
relocalize the UI; they are not stepped repeatedly, so this Plan leaves them
out.

## Unresolved decisions

Which mechanism keeps the cursor on the pressed button:

1. Move the mouse to the center of the pressed button's new position
   (recommended).
   - For: the menu stays centered and keeps its layout at every size. Dear
     ImGui and its Win32 backend already support it: `ImGui::TeleportMousePos`
     (`imgui_internal.h`) sets `io.WantSetMousePos`, and the backend's mouse
     update then calls `SetCursorPos` while the game window has focus.
   - Against: the program moves the user's cursor, and the cursor visibly
     jumps on each click.
2. Hold the pressed button at the same screen position by offsetting the menu
   window while the cursor stays on the button.
   - For: the cursor never moves by itself.
   - Against: the menu leaves the centered position that
     `Documents/UserInterfaceDesign.txt` section 5 requires, can run off the
     screen edge at large sizes, and jumps back to the center once the cursor
     leaves the button. It also needs a correction for the auto-resize frame
     delay.

The recommendation is option 1, because it is the smaller change and keeps the
layout contract intact. Ask the user to choose before editing.

## Design

For option 1, the author recommends:

- When a mouse click on `-` or `+` changes the value, remember which button was
  pressed. Once the menu has settled at its new size, move the mouse once to
  the center of that button's item rectangle, then forget it. Keep this state
  with the screen, as the hover animation state is kept.
- Act only on a real mouse click. A gamepad activation or an agent harness
  `click` must not move the cursor; the harness activates items without a mouse
  position, and agent launches suppress physical input.
- Do nothing when the value did not change, as at either end of the range.

For option 2, offset the position passed to `SetNextWindowPos` so the pressed
button's center keeps the screen position it had when pressed, and return to
the centered position when the cursor leaves the button or the screen closes.
Record the exception in `Documents/UserInterfaceDesign.txt` section 5.

Risk trigger: Tier 2, scoped runtime behavior in one subsystem (client UI). The
change is client-only presentation: no determinism or CRC, wire, settings file
format, replay, or threading exposure. It runs in the main loop, so it must not
allocate.

## Critical files

- `Engine/Source/Ui/MenuUtils.cpp`
- `Engine/Source/Ui/MenuUtils.h`
- `Engine/Source/Ui/Screens/GameSettingsScreen.cpp`
- `Engine/Source/Ui/Screens/GameSettingsScreen.h`
- `Engine/Source/Ui/Screens/AGENTS.md`
- `Documents/UserInterfaceDesign.txt` (option 2 only)

## In scope

Until the user chooses, no edit is authorized. After the choice, only the
chosen option's edits in:

- `WrapperPlusMinus` in `MenuUtils.cpp` and its declaration in `MenuUtils.h`.
- `GameSettingsScreen::Render` and the members of `GameSettingsScreen`.
- The Font Size exception in `Engine/Source/Ui/Screens/AGENTS.md`
  `## Shared Authoring Rules`.
- Option 2 only: `Documents/UserInterfaceDesign.txt` section 5.

## Out of scope

- The language buttons, Defaults, and every other menu control.
- The range, step, default, or saved format of `gUiFontScale`.
- The labels, look, and order of the Font Size row.
- Holding a button down to repeat it.
- Changes to Dear ImGui or its backend under `ThirdParty/`.

## Acceptance criteria

- With the mouse on `+`, repeated clicks step Font Size from its minimum to its
  maximum without the user moving the mouse; the same holds for `-` from
  maximum to minimum. This includes the step where the percentage gains or
  loses a digit.
- It works from the Main Menu and from the Pause Menu, windowed and fullscreen.
- Further clicks at either end of the range move neither the cursor nor the
  menu.
- Gamepad and agent harness activation of either button still changes the value
  and does not move the mouse cursor.
- The client builds.

The harness activates items by label and cannot place the mouse, so the user
checks the mouse criteria by hand under
`.agents/references/visual-verification.md`.

## Notes

The cause was confirmed by reading the code; no harness run was recorded for it.
