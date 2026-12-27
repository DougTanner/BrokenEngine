<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T19:07:23.496Z","dependsOn":[],"tier":2} -->
# Draw nested menu text at its documented size

## Context

`Documents/UserInterfaceDesign.txt` sections 2 and 9 and the comments in
`Engine/Source/Ui/MenuUtils.h` state every menu text scale relative to the
default font size: `MenuHeading` draws at
`kfMenuUiScale * kfMainMenuHeadingScale`, so a title is `kfMainMenuHeadingScale`
times the menu text beside it.

`ScopedMenuFont::ScopedMenuFont` (`Engine/Source/Ui/MenuUtils.cpp:277-280`)
instead pushes `ImGui::GetStyle().FontSizeBase * fScale`. ImGui writes each
pushed size back into `Style.FontSizeBase` (`ImGui::UpdateCurrentFontSize` in
`ThirdParty/imgui/imgui.cpp`), so a `ScopedMenuFont` built while another is
alive scales the already scaled size. Its header comment, which says the scale
multiplies the default font's base size, is false there.

Every nested use is wrong:

- `MenuHeading` (`Engine/Source/Ui/MenuUtils.cpp:299-306`), called with the menu
  font pushed by the Main Menu, Pause, Game Settings, Sound, and Keybinds
  screens and the `ChatScreen` player-name dialog. Titles draw at
  `kfMenuUiScale * kfMainMenuHeadingScale` (2.6) times the menu text instead of
  1.3 times.
- The matching title measurements in `MainMenuScreen.cpp:101` and
  `PauseMenuScreen.cpp:40`.
- The modal message in `ModalScreen.cpp:41`.
- The Graphics title in `GraphicsMenuScreen.cpp:89`.
- The Game Settings language row in `GameSettingsScreen.cpp:51`.
  `kfLanguageMenuFontScale` is documented as an absolute scale that keeps the
  row below the primary controls, but the row draws at the full menu text size.

The cause was found by reading the code after oversized panel titles were seen
to break inside a word at larger Font Size settings.

## Unresolved decisions

The code and the documents disagree, and any fix visibly changes menus the user
has already seen. The options are:

1. **Fix `ScopedMenuFont` (recommended).** Multiply the default font's unscaled
   base size, so nesting no longer matters. This is one change at the root
   cause and makes every site above match its documented size. Titles and the
   modal message become half as tall, the language row becomes half as tall,
   and the Graphics title shrinks by its local menu scale.
2. **Fix titles only.** Change `MenuHeading` and the Main Menu and Pause
   measurements to a relative scale. The modal message, Graphics title, and
   language row keep their present size and stay different from the documents.
3. **Keep the present look.** Change no code, and correct the scale statements
   in `UserInterfaceDesign.txt` and `MenuUtils.h` to describe what is drawn.

## Design

For option 1, `ScopedMenuFont` multiplies the size ImGui itself uses as the
initial `FontSizeBase`: the default font's `LegacySize`
(`ImGui::UpdateFontsNewFrame`). The engine loads one default font in
`ImGuiManager`. A push with no other menu font alive then draws exactly as
today. No call site changes, because each already passes a scale relative to the
default size.

For option 2, `MenuHeading` pushes `kfMainMenuHeadingScale` alone, and the two
measurements use the same expression so centering stays correct. Section 9 and
the `MenuHeading` comment then describe the relative scale.

## Critical files

- `Engine/Source/Ui/MenuUtils.cpp`
- `Engine/Source/Ui/MenuUtils.h`
- `Documents/UserInterfaceDesign.txt`
- `Engine/Source/Ui/Screens/MainMenuScreen.cpp` and `PauseMenuScreen.cpp`
  (option 2 only)

## In scope

Nothing until the user picks an option; then only that option's edits:

- Option 1: the `ScopedMenuFont` constructor and its comment.
- Option 2: `MenuHeading` and its comment, the `headingFont` measurement in the
  Main Menu and Pause screens, and the scale wording in
  `UserInterfaceDesign.txt` sections 2 and 9.
- Option 3: the scale wording in `UserInterfaceDesign.txt` sections 2 and 9 and
  the scale comments in `MenuUtils.h`.

## Out of scope

- The scale constants' values and `kfMainMenuOpticalOffsetYPixels`, unless the
  user asks for an adjustment at visual sign-off.
- `TweaksScreen`, which pushes its own font as a documented exception.
- Screen layout, padding, and `ScopedMenuScale`.

## Risk triggers and invariants

Tier 2: client user-interface behavior in one subsystem. No simulation, CRC,
wire, serialization, or shader exposure. Font pushes stay balanced within their
window, widget labels do not change, and the user's Font Size preference still
applies exactly once.

## Acceptance criteria

1. For options 1 and 2, `MenuHeading` draws at `kfMainMenuHeadingScale` times
   the menu text size on every screen that calls it, and the Main Menu and
   Pause titles stay centered.
2. For option 1, text drawn under a single `ScopedMenuFont` keeps its size.
3. For options 1 and 2, the TestGame client builds in Debug without errors or
   warnings.
4. For options 1 and 2, the user signs off the appearance of the affected
   screens under `.agents/references/visual-verification.md`, at the default
   and the largest Font Size: Main Menu, Pause, Game Settings, Sound, Keybinds,
   and the player-name dialog, and for option 1 also Graphics and Modal.
5. For option 3, the documents and comments state the sizes the code draws.
