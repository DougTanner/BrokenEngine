<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T18:19:15.585Z","dependsOn":[],"tier":2} -->
# Settle which button widths one menu screen may use

## Context

The UI layout contract and the Keybinds screen disagree about button widths, and
nothing yet says which one is right.

The document's side, `Documents/UserInterfaceDesign.txt`:

- Section 8 (`:227-232`) says all buttons on one screen share one text-driven
  width, floored to one per-screen minimum where a floor constant exists, and
  names `kfPrimaryButtonMinimumWidthPixels` and
  `kfModalButtonMinimumWidthPixels` as the floors.
- Section 11 (`:299-300`) passes a layout change only when every menu button is
  "themed and uniform-width".

The screen's side, `KeybindsScreen::Render` in
`Engine/Source/Ui/Screens/KeybindsScreen.cpp`:

- It uses three widths: `fKeyboardButtonWidth` (`:110`) for the two keyboard
  columns, `fGamepadButtonWidth` (`:111`) for the gamepad column, and
  `fFooterButtonWidth` (`:144`) for Defaults and Back.
- The two column widths have their own floors,
  `kfKeybindKeyboardButtonMinimumWidthPixels` and
  `kfKeybindGamepadButtonMinimumWidthPixels` (`:17-18`), which section 8 does
  not name.
- `Engine/Source/Ui/Screens/AGENTS.md:78-83` records the fixed keyboard and
  gamepad column widths as intended, so that clicking or rebinding never reflows
  the table.

Two facts bear on the answer without settling it:

- `GameSettingsScreen::Render` also uses two widths, one for the language row
  and one for Defaults and Back
  (`Engine/Source/Ui/Screens/GameSettingsScreen.cpp:71`, `:94`). Section 11
  (`:330-332`) already describes that screen as having "one shared width for the
  Defaults and Back actions", so the document is not consistent with its own
  section 8 there.
- The name dialog in `ChatScreen::Render` has a floor section 8 does not name
  either, `kfNameDialogButtonMinimumWidthPixels`
  (`Engine/Source/Ui/Screens/ChatScreen.cpp:19`).

## Design

Get the user's answer to `## Unresolved decisions` first, then make only the
change that answer selects.

## Unresolved decisions

May one menu screen use a different button width for each group of buttons, or
must all its buttons share one width?

- **Option A, a width per group: the document changes.** Section 8 says that
  buttons in one group, meaning one action row or column or one kind of table
  column, share one text-driven width, and that each group may have its own
  floor, a named constant. Section 11 asks for uniform width within a group. No
  screen changes. The cost is a looser rule: a reviewer must judge what counts
  as a group.
- **Option B, one width per screen: the screens change.** Keybinds measures all
  its button labels together, uses one floor, and gives every column and both
  footer buttons that width. `Engine/Source/Ui/Screens/AGENTS.md` then describes
  one fixed width. Game Settings needs the same treatment for its language row
  or a stated exception in section 8. The rule stays simple, but the gamepad
  column and the Keybinds footer buttons grow to the widest group's width, and a
  shared width on Game Settings works against section 2, which keeps the
  language row deliberately smaller.

Recommendation: Option A. Two of the document's own statements about Game
Settings already assume it, and it keeps every shipped layout. This is the
authoring agent's recommendation, not a user choice.

## Critical files

- `Documents/UserInterfaceDesign.txt`
- `Engine/Source/Ui/Screens/KeybindsScreen.cpp` (Option B)
- `Engine/Source/Ui/Screens/GameSettingsScreen.cpp` (Option B)
- `Engine/Source/Ui/Screens/AGENTS.md` (Option B)

## In scope

No edit is authorized until the user answers. After that, only the chosen
option's regions:

- Option A: in `Documents/UserInterfaceDesign.txt`, section 8's shared-width and
  floor sentences with its `MenuUtils.h` "Files:" row, and section 11's
  "uniform-width" clause.
- Option B: the width constants, the three width calculations, and their uses in
  `KeybindsScreen.cpp`; the sentence about fixed column widths in
  `Engine/Source/Ui/Screens/AGENTS.md`; section 8's floor list; and, for Game
  Settings, either `fLanguageButtonWidth` and `fButtonWidth` in
  `GameSettingsScreen::Render` or one exception sentence in section 8, whichever
  the user picks.

## Out of scope

- `MenuButton`, `MenuButtonsWidth`, and button chrome.
- Every other screen, including the chat name dialog's layout.
- Section 8's second paragraph: under either option no click or rebind may move
  or resize a button.
- The document's other sections, including its lists of screens.

## Risk triggers and invariants

Tier 2, from Option B, which changes one subsystem's visible client behavior;
Option A alone is documentation. Both options are client-only and touch no
simulation, CRC, serialization, wire, replay, or shader surface. Widget labels
are the harness automation API and stay unchanged. Option B needs a client
build.

## Acceptance criteria

1. The user's answer is recorded in the change's approval, and only the chosen
   option's regions changed.
2. Sections 8 and 11 of the document, `Engine/Source/Ui/Screens/AGENTS.md`, and
   the widths in `KeybindsScreen::Render` and `GameSettingsScreen::Render` agree
   with each other.
3. Every button floor those two screens use is allowed by section 8's wording.
4. Option B only: rebinding a key and starting a capture move or resize no
   button, and the screens pass
   `.agents/references/visual-verification.md` at the smallest and largest Font
   Size. The evidence behind this Plan is source reading and records no harness
   setup; the Keybinds button on the main menu or the pause menu opens the
   screen.
