<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T14:16:21.991Z","dependsOn":[],"tier":2} -->
# Settle whether Keybinds button widths must count key names

## Context

Section 8 of `Documents/UserInterfaceDesign.txt` ("Every Menu Button Is
Themed") takes a button group's width from the widest of its labels, and says a
button whose label can change "takes its width from its full label set". The
Keybinds screen does not do that:

- `KeybindsScreen::Render` (`Engine/Source/Ui/Screens/KeybindsScreen.cpp:110`)
  measures the keyboard buttons from the "press a key" prompt, the unbound text,
  and the two column headings, with a floor of
  `kfKeybindKeyboardButtonMinimumWidthPixels`. Line `:111` does the same for the
  gamepad buttons, with `kfKeybindGamepadButtonMinimumWidthPixels`.
- `RenderKeybindCell` (`:35`) draws the name of the bound key or gamepad button
  as the label. `FormatVirtualKeyName` and `FormatGamepadButtonName`
  (`Engine/Source/Input/Keybinds.cpp:95`, `:216`) supply those names, and
  neither measurement includes them.

So the document and the code disagree. No visible defect has been shown:

- Every bindable gamepad button name (`kpBindableGamepadButtons`,
  `Engine/Source/Input/Keybinds.cpp:195-202`) is one or two characters, far
  shorter than the measured prompt.
- `IsBindableKey` (`Engine/Source/Input/Keybinds.cpp:54`) admits a small set of
  keys. The engine names most of them itself, and "PAGE DOWN" and "CAPS LOCK"
  are the longest of those names.
- The remaining `VK_OEM_*` keys take their name from Windows
  (`GetKeyNameTextW`), so it depends on the keyboard layout. On an English
  (Canada) system all of these names were short. Other layouts, whose accent
  keys may have long names, were not checked.

If a name were wider than its button, `MenuButton`
(`Engine/Source/Ui/MenuUtils.cpp:360-361`) would draw it past both edges,
because it centers the text without clipping it.

## Unresolved decisions

**D-1. Which side changes: the document or the screen?**

- **Option A (recommended): change the document.** Section 8 says that a button
  showing the name of a bound key or gamepad button is sized from its group's
  fixed labels and floor, not from every possible name. No screen changes. The
  cost is that a very long Windows key name could still run past its button.
- **Option B: change the screen.** `KeybindsScreen::Render` also measures the
  name of every key `IsBindableKey` accepts and every bindable gamepad button.
  The rule then holds as written, and any name fits. The cost is more code and
  extra measuring while the screen is open, for a problem nobody has seen.
  Columns grow only on a layout whose names are wider than today's buttons.

Option A is recommended because it is the smaller change and no overflow is
known. Before asking, check the names Windows gives the `VK_OEM_*` keys on
layouts with accent keys, such as French and German. If one is wider than the
keyboard button, recommend Option B instead, since the screen then has a real
defect.

## Design

Make the check above, put D-1 to the user with its result, then make only the
chosen change. For either option, keep the widths independent of the current
bindings, so that a click or a rebind never moves a column. For Option B, reuse
`FormatVirtualKeyName`, `FormatGamepadButtonName`, `IsBindableKey`, and
`IsBindableGamepadButton` rather than listing names a second time, and keep the
padding `MenuButtonsWidth` adds.

## Critical files

- `Documents/UserInterfaceDesign.txt`
- `Engine/Source/Ui/Screens/KeybindsScreen.cpp`

## In scope

Nothing changes until the user answers D-1. Then only one of these:

- Option A: in `Documents/UserInterfaceDesign.txt` section 8, the sentence that
  sizes a group from its labels and the sentence beginning "A button whose label
  or availability can change".
- Option B: in `KeybindsScreen::Render`, how `fKeyboardButtonWidth` and
  `fGamepadButtonWidth` are computed, with the comment above them.

## Out of scope

- One width per button group, tables grouped by column, and the rest of
  section 8.
- Both Keybinds floor constants, the footer buttons, and the action column.
- `MenuButton`, `MenuButtonsWidth`, and every other screen.
- Which keys can be bound, and the names the engine gives them.

## Risk triggers and invariants

Tier 2, because Option B changes what one screen shows; Option A alone would be
Tier 1. The change is client-only user interface and touches no simulation,
CRC, saved binding, or network data. Under either option, the bind buttons keep
their present widths wherever every name already fits, and widget labels stay
unchanged.

## Acceptance criteria

1. Section 8 and `KeybindsScreen::Render` agree on which labels size a bind
   button.
2. Option A: the diff changes only the named sentences, and section 8 still
   sizes every other changing button, such as the Main Menu's "SCANNING..."
   button, from its full label set.
3. Option B: every name a bindable key or gamepad button can show on the active
   keyboard layout fits its button; rebinding a key moves no column; and on an
   English layout the columns look the same as before, confirmed by the user
   through `.agents/references/visual-verification.md`.

## Notes

This mismatch came from code reading. No live run showed an overflow, so there
is no reproduction to repeat.
