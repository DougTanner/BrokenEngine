<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T14:29:41.550Z","dependsOn":[],"tier":2} -->
# Take the Tweaks Section From the Draw Dispatch

## Context

Cleanup of existing code, confirmed in source at commit `6e422f20b`. No behavior
is wrong today: every call passes the correct section.

The section a Tweaks control belongs to has two sources:

- **The dispatch.** `TweaksScreen::RenderSectionWindow`
  (`Engine/Source/Ui/Screens/TweaksScreen/TweaksScreen.cpp:459-461`) sets the
  file-scope `siDrawingSection` around each section's `pRender`.
  `RecordTweakChange` (lines 37-51) reads it to name the section in the Export
  text. The `AGENTS.md` beside it already requires all section content to draw
  inside that `pRender`.
- **Every caller.** `TweaksScreen::BeginSubtab` (line 167) and
  `TweaksScreen::WrapperSlider` (line 186) take the same index as an `iSection`
  parameter, and use it for the saved active sub-tab and for the section that
  stays visible during a drag.

All 23 `BeginSubtab` calls and 542 `TweaksScreen::WrapperSlider` calls in the
engine, BrokenEngineSandbox, and ModelViewer sources pass the index the dispatch
already holds. A wrong argument would compile and tie the drag or saved sub-tab
to a different section from the exported change.

Unmet requirement: a Tweaks control's section has one source, the dispatch,
instead of also being supplied by every caller (root `AGENTS.md`
`## Directives`, DRY).

## Design

These are the author's recommendations.

- Remove the `iSection` parameter from `BeginSubtab` and `WrapperSlider`, and
  read `siDrawingSection` in their bodies instead. Keep the other parameters,
  their order, and the `fWidthMultiplier` default.
- Remove the `iSection` parameter from the Lighting, Smoke, and Wind extension
  functions, which only forward it to `BeginSubtab`. Keep `iFirstSubtab`.
  `RenderSoundTweakExtensions` has no such parameter.
- Update every caller and delete each section function's `iSection` local.
  Deleting the local matters: a three-argument slider call left as it was would
  otherwise turn the index into `fWidthMultiplier`.
- The curve widget in `RenderLightingSection`
  (`TweaksScreenLighting.cpp:105-109`) sets `miActiveSliderSection` itself and
  still needs an index. Assign `giTweakSectionLighting` there directly.
- Add no ASSERT for an unset `siDrawingSection`. No caller draws these controls
  outside a section, and `.agents/references/cpp-conventions.md` allows no check
  for a state no caller can produce.
- Update the `BeginSubtab` example signature in rule 40 of
  `Documents/C++StyleGuide.txt`, which would otherwise be out of date.
- Search every game project present under `Projects/`, including ignored ones,
  for these functions and update any caller or extension definition the same
  way.

## Critical files

- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreen.h`
- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreen.cpp`
- The eleven engine section files beside them, `TweaksScreen<Section>.cpp`:
  HexShield, Lighting, Misc, Pbr, Shadow, Smoke, Sound, SunMoon, Terrain, Water,
  and Wind
- `Projects/BrokenEngineSandbox/Source/Ui/Screens/TweaksScreen/Tweaks.cpp`
- The six game section files beside it, `TweaksScreen<Section>.cpp`:
  LightingEffects, Map, Particles, SmokeDeposits, SoundEffects, and WindDeposits
- `Projects/ModelViewer/Source/ModelViewerApplication.cpp`
- `Documents/C++StyleGuide.txt`

## In scope

- `TweaksScreen::BeginSubtab` and `TweaksScreen::WrapperSlider`: the `iSection`
  parameter and its uses in the body.
- `game::RenderLightingTweakExtensions`, `game::RenderSmokeTweakExtensions`, and
  `game::RenderWindTweakExtensions`: the `iSection` parameter in the
  declarations, both sets of definitions, and the engine calls.
- The section argument at every call of those five functions, and the `iSection`
  locals that supply it.
- The `miActiveSliderSection` assignment for the curve widget in
  `RenderLightingSection`.
- The `BeginSubtab` example in rule 40 of `Documents/C++StyleGuide.txt`.
- The same calls and definitions in any other game project present in the
  checkout.

## Out of scope

- `siDrawingSection` itself, `RenderSectionWindow`, `RecordTweakChange`, and the
  Export text.
- The `giTweakSection*` globals, section registration and its order, sub-tab
  numbering, and the persisted `TweakSectionState` layout.
- The toggle bar's Sun Angle slider, which draws outside any section and sets
  its own owner of `-1`.
- `ChevronIndexSelector`, `WrapperToggle`, `WrapperSeparatorText`, and the free
  `WrapperSlider` in `Engine/Source/Ui/MenuUtils.h`, none of which takes a
  section.
- Slider labels, order, ranges, and width multipliers.
- Sample code in `Documents/Features/`.

## Acceptance criteria

- `BeginSubtab`, `WrapperSlider`, and the three extension functions take no
  section parameter, and no section function keeps an `iSection` local.
- Apart from the removed section argument, every slider and sub-tab call keeps
  its label, wrapper, width multiplier, sub-tab index, and position.
- The ModelViewer and BrokenEngineSandbox clients compile, as does the client of
  any other game project whose source changed.

## Notes

- Tier 2: it changes public function signatures in the Tweaks screen and the
  hooks each client program defines for it, which Tier 1 excludes. The code is
  client-only debug UI drawn on one thread. There is no determinism, CRC, wire,
  serialization, save, threading, or shader exposure.
