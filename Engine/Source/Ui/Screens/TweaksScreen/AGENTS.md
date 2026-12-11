# TweaksScreen - Runtime Parameter UI Base

Client-only, debug-input-gated ImGui screen for engine and game wrapper
settings. It persists section visibility, positions, collapse state, and active
subtabs; engine Ui `TweaksSettings.cpp` owns disk I/O.

## Registration and Layout Contracts

- Sections register once at startup — engine sections first, then game — before
  the graphics device builds the ImGui screen and before persisted settings
  load. Registration assigns the dense index identifying a section's window, its
  bit in the visibility and collapse masks, and its persisted layout slot; the
  32-bit mask backing caps the section count. Registration stays out of the
  screen constructor because device loss reconstructs that object in place.
- The registry is written only during that startup pass and is immutable while
  rendering, so render dispatch and label lookup need no synchronization. A
  section's display label is separate from its persisted stable key, so
  relabeling a section never discards saved layout.
- Section layout persists as a POD embedded by value in the engine Tweaks
  settings struct, gated by a CRC over the registered stable keys in order. A
  mismatch discards the saved layout and keeps constructor defaults, so adding,
  removing, or reordering sections resets window layout instead of misapplying
  it.
- Whole game-owned sections enter through registration. Game content inside an
  engine section comes from a game function the section calls by name where that
  content draws — after the section's own sub-tabs, passed the next sub-tab
  index, or inline. The game function opens and closes each sub-tab it adds,
  numbering on from that index, so a saved active sub-tab keeps selecting the
  same content only while that order holds.
- Section content, including game content a section calls, draws only inside
  that section's `pRender`. Every `WrapperSlider`, `ChevronIndexSelector`, and
  `WrapperToggle` label there is a string literal, as `RecordTweakChange`
  requires. A slider's label is its only name and its ImGui ID, unique inside
  its window under `../AGENTS.md` `## Shared Authoring Rules`.
- The toggle bar's Export copies every wrapper those three controls changed
  while a section was drawing this run and that differs from its default, so a
  Tweaks control that changes a wrapper goes through one of them.
- Wrapper declaration order and each section's slider order stay aligned; a
  wrapper shown on a second subtab keeps its aligned control and places the
  second where that subtab needs it.
- Tabbed sections persist their active tab. Loading force-selects the saved tab
  for one frame, after which normal rendering updates the stored selection.
- A render path uses at most one ImGui table. When game content an engine
  section calls owns a table, that section renders outside one. Sliders inside
  multi-column tables use the cell-width multiplier rather than the full-window
  default.
- While a slider is dragged, only its owning section remains visible, or only
  the Sun Angle slider when that is the one dragged; the rest of the toggle bar
  keeps its layout while drawn invisibly, and saved window layouts stay stable.

## See Also

- Game screens (the game project's own `Source/Ui/Screens/AGENTS.md`) - Screen
  conventions
- Game Tweaks implementation (the game project's own
  `Source/Ui/Screens/TweaksScreen/`) - Game sections and extension functions
