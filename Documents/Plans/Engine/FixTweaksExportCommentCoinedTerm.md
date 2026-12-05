<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T23:24:43.411Z","dependsOn":[],"tier":1} -->
# Use "toggle buttons" in the Tweaks Export layout comment

## Context

A comment review of the Tweaks toggle bar's Export button found a coined term
(Medium, class: coined term, `Documents/C++StyleGuide.txt` rule 64). In
`Engine/Source/Ui/Screens/TweaksScreen/TweaksScreen.cpp`, inside
`TweaksScreen::RenderToggleBar`, the two-line `//` comment directly above the
`ImGui::SameLine()` that places the `Export` button (lines 352-353 when this
Plan was written) reads:

```cpp
// Export shares the Sun Angle row so the section buttons keep their full width, and hides during any drag, the Sun
// Angle slider's included.
```

The same function names those buttons "toggle buttons" in its earlier comment
(`// Render toggle buttons, and the Sun Angle slider ...`, line 303), and
`Engine/Source/Ui/Screens/TweaksScreen/AGENTS.md` calls the bar "the toggle
bar". "section buttons" occurs nowhere else in the repository, so it is a
second name for one concept, against the root `AGENTS.md` one-term rule.

## Design

Replace the comment text with the reviewer's wording, keeping it a `//`
comment at the same place and wrapping it like the surrounding code:

```cpp
// Export shares the Sun Angle row so the toggle buttons keep their full width, and hides during any drag, the Sun
// Angle slider's included.
```

## Critical files

- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreen.cpp`

## In scope

- The `//` comment above the Export button's `ImGui::SameLine()` in
  `TweaksScreen::RenderToggleBar`: replace "section buttons" with "toggle
  buttons".

## Out of scope

- Any code, other comment, or `AGENTS.md` change.
- Renaming code identifiers that use "section" (`msiSectionCount`,
  `mSectionVisible`, `SectionFlag`), which name the sections the buttons toggle.

## Acceptance criteria

- `rg "section buttons"` over the repository finds no match, and the comment
  reads as the Design shows.

## Notes

- Tier 1 — trigger: comment-only edit, mechanical, no behavior, signature, or
  invariant exposure. A build is not required by the change itself; no
  determinism, CRC, serialization, wire, threading, or live-verification
  exposure.
