<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T15:40:17.366Z","dependsOn":[],"tier":1} -->
# Drop the stale title list from the MenuHeading scale rule

## Context

`Documents/UserInterfaceDesign.txt` section 2 says `MenuHeading` applies
`kfMainMenuHeadingScale` "to the titles it draws (Main Menu, Pause, Game
Settings, and Sound)". The list is incomplete. `MenuHeading` also draws:

- the Keybinds title, in `Engine/Source/Ui/Screens/KeybindsScreen.cpp`
  (`kStringKeybinds`);
- the title of the player-name dialog, in
  `Engine/Source/Ui/Screens/ChatScreen.cpp` (`kStringPlayerName`).

Root cause: the list was written in commit cc8399a97, before either call
existed. The Keybinds call arrived in 81c17f92c and the dialog's in 09bd14896,
and neither commit extended the list. This document is the source of truth for
menu geometry, so a reader can take the two missing titles for undocumented
exceptions to the scale rule.

This was found while checking the document against the code during another menu
text change, whose approved scope did not cover it.

## Design

Recommended: delete the parenthetical list, so the sentence reads that
`MenuHeading` always applies `kfMainMenuHeadingScale` to the titles it draws, so
they lead without overwhelming their actions. The rule holds for every caller,
so the list adds nothing and goes stale with each new one. Adding the two
missing names would be correct today but would leave the same cause in place.

Rewrap only that paragraph.

## Critical files

- `Documents/UserInterfaceDesign.txt`

## In scope

- The first sentence of the paragraph in section 2 that begins "MenuHeading
  always applies kfMainMenuHeadingScale", and the rewrap of that paragraph.

## Out of scope

- The documented exceptions in the same paragraph (the Game Settings language
  row and Graphics), which keep their meaning.
- The section that describes `MenuHeading` as the one heading helper, which has
  no such list and is correct.
- All source code, including the scale constants.

## Risk triggers and invariants

Tier 1: documentation only. No build, runtime, or data exposure.

## Acceptance criteria

1. The sentence names no list of screens and still states that `MenuHeading`
   always applies `kfMainMenuHeadingScale`.
2. The diff changes only that paragraph, and its exceptions still say the same
   thing.

## Notes

The changed sentence is the whole deliverable; the diff settles both criteria.
