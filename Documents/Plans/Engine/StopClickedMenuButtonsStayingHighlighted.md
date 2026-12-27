<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T19:07:26.014Z","dependsOn":[],"tier":2} -->
# Stop clicked menu buttons staying highlighted

## Context

`UpdateItemHoverAnimation` (`Engine/Source/Ui/MenuUtils.cpp:227-232`) treats an
item as hovered when `ImGui::IsItemHovered() || ImGui::IsItemFocused()`. The
focus term is there to show gamepad navigation.

A mouse click also gives an item focus: `ImGui::ButtonBehavior` calls
`SetFocusID` on mouse down (`ThirdParty/imgui/imgui_widgets.cpp`), and
`ImGui::IsItemFocused` tests only the focused ID. After a click, a `MenuButton`
whose window stays open therefore keeps its full hover fill, border, and accent
bar once the mouse has moved away, until something else takes focus. The
highlight looks the same as `bSelected`, so an inactive button looks selected.
The `##EditPlayerName` button in `ChatScreen.cpp` uses the same helper.

ImGui already separates the two cases: `SetFocusID` hides the navigation cursor
for a mouse click, and `SetNavCursorVisibleAfterMove` shows it after a
navigation move. This was found by reading the code; no physical-mouse run was
recorded.

## Unresolved decisions

This changes every menu in every game, so the user picks:

1. **Count focus only while ImGui shows its navigation cursor (recommended).**
   A clicked button stops being lit when the mouse leaves, and gamepad
   navigation still highlights. One visible cost: when a menu opens and ImGui
   focuses its first item without a navigation move, that item is not lit until
   the first gamepad move, unless the cursor was already visible.
2. **Keep the present behavior.** The last clicked button stays lit, which also
   shows where gamepad navigation would continue from.

## Design

For option 1, the focus term becomes
`ImGui::IsItemFocused() && ImGui::IsAnyItemFocused()`. The second function is
public ImGui API that returns true only while an item is focused and the
navigation cursor is visible, so no internal ImGui state is read. The existing
comment and the `UpdateItemHoverAnimation` comment in `MenuUtils.h` are updated
to say so. No caller changes.

## Critical files

- `Engine/Source/Ui/MenuUtils.cpp`
- `Engine/Source/Ui/MenuUtils.h`

## In scope

Nothing until the user picks an option. For option 1:

- The `bHovered` expression and its comment in `UpdateItemHoverAnimation`.
- The `UpdateItemHoverAnimation` comment in `MenuUtils.h`.

Option 2 changes nothing.

## Out of scope

- Focus itself, `ImGuiItemFlags`, and window focus after a click.
- `MenuButton` drawing, `bSelected`, and animation rate.
- Stock ImGui widgets.

## Risk triggers and invariants

Tier 2: client user-interface behavior in one subsystem. No simulation, CRC,
wire, serialization, or shader exposure. Mouse clicks, gamepad activation, and
agent-harness clicks still press buttons as before.

## Acceptance criteria

For option 1:

1. The TestGame client builds in Debug without errors or warnings.
2. The user confirms with a physical mouse that, on the Graphics screen,
   clicking `Defaults` and moving the mouse away fades that button back to its
   normal look. The agent harness cannot check this, because it presses items
   without moving or clicking the ImGui mouse.
3. The user confirms with a gamepad that navigation still highlights the
   focused button. Without a gamepad, the diff settles this and the gap is
   reported.
