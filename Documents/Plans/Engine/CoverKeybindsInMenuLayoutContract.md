<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T17:56:38.930Z","dependsOn":[],"tier":1} -->
# Cover the Keybinds screen in the menu layout contract

## Context

`Documents/UserInterfaceDesign.txt` is the source of truth for menu geometry,
but it never mentions the Keybinds screen. Three lists should cover it:

- the "Scope:" paragraph before section 1 (`:13-16`), which names the
  player-facing screens the contract covers;
- the section 5 paragraph beginning "Pause, Audio, and Game Settings center via
  the pivot convention" (`:168-170`), which names the menus centered by pivot;
- the section 5 "Files:" list (`:172-177`), which has one row per
  pivot-positioned menu.

Keybinds belongs in all three. `Engine/Source/Ui/Screens/AGENTS.md:3-5` names it
as one of the seven standard player-facing menus, and `KeybindsScreen::Render`
centers its window with the same pivot call the other menus use
(`Engine/Source/Ui/Screens/KeybindsScreen.cpp:78`).

Root cause: the document copies the screen list instead of stating a rule or
naming its owner. Commit 81c17f92c added `KeybindsScreen.cpp` and edited another
part of the document without extending these lists. The section 5 sentence also
leaves out Graphics, which centers by pivot
(`Engine/Source/Ui/Screens/GraphicsMenuScreen.cpp:57`) and already has its row
in the "Files:" list.

The effect is that a reader can take Keybinds as outside the layout contract.
This was found while checking the document against the code during another
wording change to it, whose approved scope covered only a different paragraph.

## Design

Recommended, because a list copied from its owner goes stale with each new
screen:

- "Scope:" paragraph: replace the names of the individual standard menus with
  "the standard menus that `Engine/Source/Ui/Screens/AGENTS.md` lists", and keep
  Chat and the HUD named. Keep the TweaksScreen exception and the note that
  Audio is the player-facing name of the screen the code calls Sound.
- Section 5 paragraph: say that every standard menu other than MainMenu and
  Modal centers via the pivot convention. MainMenu's anchor is described in the
  paragraphs above it, and Modal's in the sentence after it, which stays as it
  is. The rule holds for Pause, Graphics, Sound, Game Settings, and Keybinds.
- Section 5 "Files:" list: add a row for
  `Engine/Source/Ui/Screens/KeybindsScreen.cpp`, naming
  `ImGui::SetNextWindowPos in KeybindsScreen::Render` and "(pivot centering)",
  in the form of the rows beside it.

Rewrap only the two edited paragraphs.

## Critical files

- `Documents/UserInterfaceDesign.txt`

## In scope

- The "Scope:" paragraph before section 1.
- The section 5 paragraph beginning "Pause, Audio, and Game Settings center via
  the pivot convention".
- One new row in the section 5 "Files:" list.

## Out of scope

- Every other section, including the section 11 screen-specific commitments,
  which are per-screen promises and not a list of all screens.
- `Engine/Source/Ui/Screens/AGENTS.md`, whose list is correct.
- All source code, including the placement of any window.

## Risk triggers and invariants

Tier 1: documentation only, with no build, runtime, or data exposure. The
trigger is the documentation entry of the Tier 1 definition.

The file keeps its LF line endings, no BOM, and its final newline.

## Acceptance criteria

1. The "Scope:" paragraph covers Keybinds and still covers every screen it
   covers today, with the TweaksScreen exception and the Audio naming note
   unchanged in meaning.
2. The section 5 paragraph is true of `ImGui::SetNextWindowPos` in every
   standard menu, Keybinds and Graphics included, and still states Modal's
   `kfModalAnchorFractionY` anchor.
3. The section 5 "Files:" list has a `KeybindsScreen.cpp` row.
4. The diff changes only those three places.

## Notes

No build or live run is needed: reading the diff beside the
`ImGui::SetNextWindowPos` calls in `Engine/Source/Ui/Screens/` settles every
criterion.
