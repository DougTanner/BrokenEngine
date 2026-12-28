<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T18:19:11.426Z","dependsOn":[],"tier":1} -->
# Bring the UI layout contract's stale screen lists up to date

## Context

`Documents/UserInterfaceDesign.txt` is the layout contract for player-facing
screens. Several of its lists name individual screens by hand, and nobody
extended them when screens were added, so each now leaves out screens the
contract governs:

- The "Scope:" paragraph (`Documents/UserInterfaceDesign.txt:13-16`) names the
  standard menus, Chat, and the HUD. Section 1 (`:21-23`) says every pixel the
  player sees is drawn through the standard menus, ChatScreen, and the HUD, and
  its "Files:" row for `Projects/TestGame/Source/Ui/Screens/` (`:30`) says only
  "(HUD)". All three leave out the game's map screen. `RenderUiScreens` draws
  that screen in every UI state
  (`Engine/Source/Ui/Screens/UiScreens.cpp:47-48`), and
  `Projects/TestGame/Source/Ui/Screens/AGENTS.md:3` and `:8-10` already place
  its visual placement under this document.
- The section 4 "Files:" list (`:141-146`) gives the local layout constants of
  Graphics, Sound, and Modal only. Keybinds
  (`Engine/Source/Ui/Screens/KeybindsScreen.cpp:15-18`), Game Settings
  (`Engine/Source/Ui/Screens/GameSettingsScreen.cpp:15`), Chat
  (`Engine/Source/Ui/Screens/ChatScreen.cpp:13-19`), and the map screen
  (`Projects/TestGame/Source/Ui/Screens/MapScreen.cpp:13`, `:17`, `:23`) also
  have them.
- Section 6 (`:186-190`) allows a display-relative fraction as a text-wrap width
  "(Modal)" or as a bounded responsive constraint "(Graphics)". Keybinds caps
  its height with a display fraction the same way Graphics does
  (`Engine/Source/Ui/Screens/KeybindsScreen.cpp:80`), and the chat history wraps
  its text at a display-fraction width and caps its height
  (`ChatHistory` in `ChatScreen::Render`). Read literally, "permitted only"
  forbids both.

The code is right in each case; the prose is behind it. A reader can wrongly
conclude that a rule does not cover a screen, or that a screen breaks one.

## Design

Recommended: state the rule or the location instead of copying screen names, so
the next new screen needs no edit here. The map screen is the exception: no list
elsewhere owns it, so name it.

1. "Scope:" paragraph and section 1: add the map screen beside Chat and the HUD.
   Change the section 1 "Files:" note to "(HUD, map screen)".
2. Section 4 "Files:" list: replace the three per-screen entries (Graphics,
   Sound, Modal) with one entry saying that each screen's `.cpp` under
   `Engine/Source/Ui/Screens/` and `Projects/TestGame/Source/Ui/Screens/` names
   its own composition constants at the top of the file. Keep the `MenuUtils.h`
   and `HudScreen.cpp` entries, which name constants the section's prose
   discusses. Adding a row per missing screen would also work, but goes stale
   the same way.
3. Section 6: remove the "(Modal)" and "(Graphics)" qualifiers, so each allowed
   use is decided by its stated condition. Keep the paragraph that explains the
   Graphics width.

## Critical files

- `Documents/UserInterfaceDesign.txt`

## In scope

All in `Documents/UserInterfaceDesign.txt`:

- The "Scope:" paragraph.
- Section 1: the first sentence and the
  `Projects/TestGame/Source/Ui/Screens/` "Files:" row.
- Section 4: the "Files:" entries for `GraphicsMenuScreen.cpp`,
  `SoundMenuScreen.cpp`, and `ModalScreen.cpp`.
- Section 6: the sentence beginning "Display-relative fractions are permitted
  only".

## Out of scope

- All source code and every `AGENTS.md` file. No screen looks or behaves
  differently.
- Section 8 and the matching uniform-width statement in section 11: which button
  widths one screen may use is a separate question.
- The per-screen commitments in section 11, which are promises about particular
  screens, not a list of all of them.
- The rules themselves: no sizing, scale, or placement rule changes meaning for
  a screen that already follows it.

## Risk triggers and invariants

Tier 1: documentation only, and the file is not one of the instruction files
that raise a wording change to Tier 2. The TweaksScreen exception and the note
that Audio is the player-facing name of Sound keep their meaning. The file keeps
LF line endings, no BOM, and its final newline.

## Acceptance criteria

1. The "Scope:" paragraph, section 1's opening sentence, and section 1's
   "Files:" row all include the map screen.
2. Section 4's "Files:" list covers the local constants of Graphics, Sound,
   Modal, Keybinds, Game Settings, Chat, and the map screen without naming each
   screen, and still lists the `MenuUtils.h` and `HudScreen.cpp` constants.
3. Section 6's permitted uses, read against `KeybindsScreen::Render`,
   `GraphicsMenuScreen::Render`, `ModalScreen::Render`, and the `ChatHistory`
   window in `ChatScreen::Render`, allow each one's display fractions.
4. The diff changes no other region of the document and no source file.

## Notes

The map's hovered-cell label takes its font size from the hexagon's width
(`Projects/TestGame/Source/Ui/Screens/MapScreen.cpp:248-257`). Section 3's hard
rule is about dimensions that exist to fit text, while this fits text to a map
cell, so this Plan does not treat the label as a conflict.
