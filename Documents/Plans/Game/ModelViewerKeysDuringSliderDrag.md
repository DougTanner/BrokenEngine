<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T23:45:00.883Z","dependsOn":[],"tier":2} -->
# Let ModelViewer keys work while a slider is being dragged

## Context

`Projects/ModelViewer/AGENTS.md` `## Application contracts` says SPACE, F3, Q
and W/E/R/Backspace stop acting only during text editing. They also stop while
any slider is dragged: for example, SPACE does not pause while Sun angle is held.

**Root cause.** Their four guards in `WindowProcedure`
(`Projects/ModelViewer/Source/Main.cpp:70`, `:77`, `:88`, `:92`) test
`io.WantCaptureKeyboard`. ImGui sets that whenever any item is active
(`ThirdParty/imgui/imgui.cpp:5651-5652`), which includes a mouse-dragged slider,
even one with `ImGuiSliderFlags_NoInput` such as Sun angle
(`ModelViewerUi.cpp:170`). The TAB and Left/Right guards (`Main.cpp:47`, `:55`)
test `io.WantTextInput` and do act during a drag.

**Timing.** `io.WantTextInput` is copied in `NewFrame` from the previous frame's
value (`imgui.cpp:5660`, `:6213`), so a key handled just after a field enters
text editing still reads false. `PlatformImeData.WantTextInput` is set by the
active text field during the frame itself (`imgui_widgets.cpp:5769-5773`), and
`Engine/Source/Input/Input.cpp:340-343` already reads it for this reason.

This is existing behavior found by source reading; it was not reproduced in a
running viewer.

## Design

Recommended: add one file-local helper in `Main.cpp` that returns true when an
ImGui context exists and its `PlatformImeData.WantTextInput` is set, and use its
negation in place of the `WantCaptureKeyboard` test in the four guards. Change
nothing else in the conditions: the calls stay after
`ImGui_ImplWin32_WndProcHandler`, SPACE, F3 and W/E/R/Backspace keep acting once
per non-repeat press, and Q keeps acting on repeats.

A lighting slider being dragged needs no extra handling. A preset load or reset
changes `muiLightingRevision`, and Q changes the slider's ID and disables it, so
the old drag cannot overwrite the new values.

## Critical files

- `Projects/ModelViewer/Source/Main.cpp`

## In scope

- `WindowProcedure`: the four `WantCaptureKeyboard` tests, plus the one helper
  they share.

## Out of scope

- The TAB and Left/Right guards, F4, F9, key-up and focus-loss handling, and
  which events ImGui receives.
- `ModelViewerUi.cpp`, `Input.cpp` and `ThirdParty/`.
- New tests or harness commands.

## Acceptance criteria

- While Sun angle is dragged, SPACE toggles pause, F3 toggles Tweaks (Debug and
  Profile), Q compares until release, W/E/R load their preset, and Backspace
  resets the selected preset.
- While a slider's or exact entry's text field is being edited, none of these
  keys act and typing works, including a key pressed right after the field opens.
- Holding SPACE, F3, W/E/R or Backspace acts once.

The evidence records no reproducing run, so there is no recorded setup to
repeat.

## Notes

- Tier 2: runtime input behavior of one subsystem. No determinism,
  serialization, wire, threading or shader exposure.
- Build: ModelViewer.
