<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-26T19:38:28.869Z","dependsOn":[],"tier":1} -->
# Reference FindInvalidGraphicsSetting Static Assert in Ui Docs

## Context

`Engine/Source/Ui/AGENTS.md:110-113` repeats the `GraphicsSettingsFlags`
bit-coverage invariant and runtime-validation reminder already stated by the
`static_assert` in `FindInvalidGraphicsSetting`
(`Engine/Source/Ui/GraphicsSettings.cpp:136`), violating root `AGENTS.md`
progressive disclosure (deferred as accepted Medium
`/progressive-disclosure-review` Round 4 finding `PD006` from HDR compute bloom
review):

- `Engine/Source/Ui/AGENTS.md:110-113` currently reads that
  `FindInvalidGraphicsSetting` enforces via `static_assert` that
  `GraphicsSettingsFlags` covers every bit of its underlying type and says to
  restore a runtime undefined-bit check there if a flag bit is freed or the
  underlying type is widened.
- `Engine/Source/Ui/GraphicsSettings.cpp:135-136` already defines
  `kuiValidFlags` and owns both the invariant and diagnostic reminder:

```cpp
static_assert(kuiValidFlags == std::numeric_limits<uint8_t>::max(), "Every GraphicsSettingsFlags bit is defined; restore a runtime mask check if a bit is freed or widened");
```

## Design

The author recommends shortening the final sentence of the
`GraphicsSettings.bin` bullet in `Engine/Source/Ui/AGENTS.md:110-113` so it
references `FindInvalidGraphicsSetting` and its `static_assert` for
`GraphicsSettingsFlags` bit-coverage enforcement instead of repeating the
diagnostic's bit-freeing and widening guidance. Reflow only that edited bullet
within 80 columns.

## Critical files

- `Engine/Source/Ui/AGENTS.md:101-113` — `GraphicsSettings.bin` persistence
  bullet (final sentence at lines 110-113).
- `Engine/Source/Ui/GraphicsSettings.cpp:133-136` — read-only code owner
  (`FindInvalidGraphicsSetting` and its `static_assert` at line 136).

## In scope

- Updating the final sentence of the `GraphicsSettings.bin` bullet in
  `Engine/Source/Ui/AGENTS.md:110-113` to reference
  `FindInvalidGraphicsSetting` and its `static_assert` instead of repeating the
  diagnostic text, reflowing only that edited bullet within 80 columns.

## Out of scope

- Editing `Engine/Source/Ui/GraphicsSettings.cpp`,
  `GraphicsSettings::kiVersion`, or any other code or `AGENTS.md` file.
- Reflowing unedited bullets in `Engine/Source/Ui/AGENTS.md`.

## Acceptance criteria

1. `Engine/Source/Ui/AGENTS.md` references `FindInvalidGraphicsSetting` and its
   `static_assert` without repeating the diagnostic's bit-freeing/widening
   reminder.
2. `Invoke-StaticChecks.ps1`, `/progressive-disclosure-review`, and
   `/coherence-review` pass with zero findings.

## Notes

- **Risk tier**: Tier 1 (`.agents/references/risk-tiers.md`) — mechanical
  documentation deduplication reducing net text with unchanged runtime and
  agent behavior.
- **Exposure**: Documentation only; zero C++, GLSL, build, determinism/CRC,
  serialization/`.pack`/`kiVersion`, replay, wire, affinity, threading,
  allocation, or live-verification exposure.
