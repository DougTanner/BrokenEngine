<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T18:19:20.632Z","dependsOn":[],"tier":1} -->
# Replace line-number citations in UserInterfaceDesign.txt with symbol names

## Context

`Documents/UserInterfaceDesign.txt` ends most numbered sections with a
`Files:` list whose entries cite code as `path:line` or `path:first-last`
followed by a description. The cited code has moved, so nearly every line
number is stale. Observed at revision 920b0a592 (none of the cited code files
were changed after it by the session that found this):

- Section 2 entries cite `Engine/Source/Graphics/Managers/ImGuiManager.cpp:15`
  for `kfMinimumStyleGeometryFactor` (now line 17), `:160` for
  `ImGuiManager::SetupThemeGeometry` (now 172), and `:187` for the
  `rStyle.ScaleAllSizes(...)` call (now 199);
  `Engine/Source/Graphics/Managers/ImGuiManager.h:112` for `UiScale()` (now
  113); `Engine/Source/Ui/MenuUtils.h:8` for `kfMenuUiScale` (now 10).
- Section 3 cites `Engine/Source/Ui/MenuUtils.cpp:288` for `MenuButtonsWidth`
  (now 287) and `Projects/BrokenEngineSandbox/Source/Ui/Screens/HudScreen.cpp:134`
  for `HudScreen::PanelWidth` (now 139).
- Section 4 cites the ranges `Engine/Source/Ui/MenuUtils.h:8-31` (the constants
  now span 10-33) and `HudScreen.cpp:15-17`.
- The pivot-centering, size-to-content, table, themed-button, heading, and
  hover-zone lists cite `PauseMenuScreen.cpp:31`,
  `GraphicsMenuScreen.cpp:63`/`:122`, `ModalScreen.cpp:31`,
  `SoundMenuScreen.cpp:34`, `GameSettingsScreen.cpp:32`,
  `HudScreen.cpp:221`/`:17`/`:120-121`, `MenuUtils.cpp:323`/`:300`/`:241`, and
  `MenuUtils.h:30-31`/`:28`; each points at a neighbouring or unrelated line
  (for example `HudScreen.cpp:17` is `kForceOpenGracePeriod`, not
  `kfHudPanelHeightFraction`, and `MenuUtils.h:28` is `kfModalAnchorFractionY`,
  not `kfHeadingGapPixels`).

Root cause: a line number is not maintained when the cited file changes, and
nothing checks it. Several entries also quote the cited initializer value
(`kfMinimumStyleGeometryFactor = 0.25f;`, `kfMenuUiScale = 2.0f;`,
`kfUiScale = 1.5f;`, and the section 4 constant values), which goes stale the
same way and copies values code owns, contrary to the root `AGENTS.md`
progressive-disclosure directive.

## Design

Recommended: rewrite each `Files:` entry in `Documents/UserInterfaceDesign.txt`
to name the repository-relative file path followed by the symbol it points at
(a function such as `HudScreen::RenderFleetPanel`, a constant name, or a
distinctive call such as `ImGui::BeginTable("GraphicsColumns", ...)` inside its
enclosing function), keeping the entry's existing parenthetical role note.
Rationale: symbols survive unrelated edits and are found by search, so the
list stops drifting without a checker. Drop quoted initializer values from the
rewritten entries and their indented sub-lines so the list names constants
only. Entries that already cite a path without a line number, or a section of
another document, stay as they are.

Symbols the current entries mean, confirmed by search:

- `ImGuiManager.h` `UiScale()`; `ImGuiManager.cpp`
  `kfMinimumStyleGeometryFactor`, `ImGuiManager::SetupThemeGeometry`, and its
  `rStyle.ScaleAllSizes(...)` call.
- `MenuUtils.h` `kfMenuUiScale`, `kfHeadingGapPixels`,
  `kfPrimaryButtonMinimumWidthPixels`, `kfModalButtonMinimumWidthPixels`, and
  the section 4 constant names; `MenuUtils.cpp` `MenuButtonsWidth`,
  `MenuButton`, `MenuHeading`, `ComputeMouseOpennessTarget`.
- `TweaksScreen.cpp` local `kfUiScale`.
- `PauseMenuScreen::Render`, `GraphicsMenuScreen::Render`,
  `ModalScreen::Render`, `SoundMenuScreen::Render`,
  `GameSettingsScreen::Render` for pivot centering (their
  `ImGui::SetNextWindowPos` call); `PauseMenuScreen::Render`
  `ImGuiWindowFlags_AlwaysAutoResize`; `GraphicsMenuScreen::Render`
  `BeginTable("GraphicsColumns", ...)`; `ModalScreen::Render`
  `MenuButton("OK", ...)`.
- `HudScreen.cpp` `HudScreen::PanelWidth`, `HudScreen::RenderFleetPanel` (left
  panel fixed size), `HudScreen::RenderFocusedOwnedEntityPanel` (right panel
  fixed size), `kfHudEdgeMarginFraction`, `kfHudPanelTopFraction`,
  `kfHudPanelHeightFraction`, and the `ComputeMouseOpennessTarget` calls in
  `HudScreen::Render` (left/right hover targets).

Re-confirm each symbol at execution time; where a cited symbol no longer
exists, cite its current replacement or drop the entry and name it in the
landing summary.

## Critical files

- `Documents/UserInterfaceDesign.txt`

## In scope

- Every `Files:` list entry (and its indented sub-lines) in
  `Documents/UserInterfaceDesign.txt` that cites `path:line` or
  `path:first-last`: replace the line number or range with the symbol name(s)
  and remove quoted initializer values.

## Out of scope

- Section prose outside the `Files:` lists, including values the prose itself
  mentions.
- Any code change; any other document's citations.
- Adding a static check for line citations.

## Acceptance criteria

- `Select-String -LiteralPath 'Documents/UserInterfaceDesign.txt' -Pattern
  '\.(cpp|h):\d'` returns no match.
- Each symbol named in a rewritten entry is found by search in the file that
  entry names.

## Risk

Tier 1 trigger: documentation-only change with no code, invariant, or
behavior exposure. No determinism/CRC, serialization, wire, replay, affinity,
threading, shader, build, or live-verification exposure.

## Notes

- Found as a pre-existing leftover during a review round of an unrelated
  change that edited a different entry of the section 2 `Files:` list.
