<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T03:02:26.789Z","dependsOn":[],"tier":1} -->
# Document AreaLights Zero Visible-Intensity Quad Suppression

## Context

`Engine/Source/Frame/Collections/AreaLights/AGENTS.md:40-42` describes how
`gVisibleLightIntensity` scales visible intensity but omits that zero visible
intensity suppresses visible-quad emission (originating requirement
`VIS-U-001`; deferred as accepted Low `/coherence-review` Round 6 finding
`C001`, re-raised as `/adversarial-review` Round 6 finding `ADV001` and
regraded Low as a documentation-only note under Review and resolve correctness
context wrap-up):

- `Engine/Source/Frame/Collections/AreaLights/AGENTS.md:40-42` currently states
  that `gVisibleLightIntensity` (`../../../Ui/PbrWrappersBase.h`) scales only
  visible intensity before visible-quad emission, leaving lighting deposits
  unchanged.
- `AreaLightsInterpolate::Render`
  (`Engine/Source/Frame/Collections/AreaLights/AreaLightsRender.cpp:81, 95,
  150`) loads `gVisibleLightIntensity.mfCurrent` into `fVisibleLightIntensity`
  (line 81), multiplies the per-type visible intensity by
  `fVisibleLightIntensity` into `fVisibleIntensity` (line 95), and gates
  visible-quad emission on `fVisibleIntensity > 0.0f && fWidth > 0.0f &&
  fLength > 0.0f && ...` (line 150), so zero visible intensity (including zero
  `gVisibleLightIntensity`) suppresses visible-quad emission while leaving
  lighting deposits unchanged.
- `Engine/Source/Frame/Collections/PointLights/AGENTS.md:8-11, 26-28` already
  documents the corresponding positive-intensity emission gate and
  `gVisibleLightIntensity` scaling for point lights.

## Design

The author recommends updating the final sentence of the `Per-type render-time
overrides` bullet in
`Engine/Source/Frame/Collections/AreaLights/AGENTS.md:40-42` so it explicitly
states that zero visible intensity (including zero `gVisibleLightIntensity`)
suppresses visible-quad emission, alongside the existing statement that
`gVisibleLightIntensity` (`../../../Ui/PbrWrappersBase.h`) scales only visible
intensity before visible-quad emission and leaves lighting deposits unchanged.
Reflow only that edited bullet within 80 columns.

## Critical files

- `Engine/Source/Frame/Collections/AreaLights/AGENTS.md:36-42` — `Per-type
  render-time overrides` bullet (final sentence at lines 40-42).
- `Engine/Source/Frame/Collections/AreaLights/AreaLightsRender.cpp:80-155` —
  read-only code owner (`AreaLightsInterpolate::Render`, lines 81, 95, 150).

## In scope

- Updating the final sentence of the `Per-type render-time overrides` bullet in
  `Engine/Source/Frame/Collections/AreaLights/AGENTS.md:36-42` to state that
  zero visible intensity (including zero `gVisibleLightIntensity`) suppresses
  visible-quad emission while leaving lighting deposits unchanged, reflowing
  only that edited bullet within 80 columns.

## Out of scope

- Editing `Engine/Source/Frame/Collections/AreaLights/AreaLightsRender.cpp`,
  `Engine/Source/Frame/Collections/PointLights/AGENTS.md`, or any other C++,
  GLSL, or `AGENTS.md` file.
- Reflowing unedited bullets in
  `Engine/Source/Frame/Collections/AreaLights/AGENTS.md`.

## Acceptance criteria

1. `Engine/Source/Frame/Collections/AreaLights/AGENTS.md` explicitly states
   alongside `gVisibleLightIntensity` scaling that zero visible intensity
   (including zero `gVisibleLightIntensity`) suppresses visible-quad emission
   while leaving lighting deposits unchanged, matching
   `AreaLightsInterpolate::Render` (`AreaLightsRender.cpp:81, 95, 150`).
2. `Invoke-StaticChecks.ps1`, `/progressive-disclosure-review`, and
   `/coherence-review` pass with zero findings.

## Notes

- **Risk tier**: Tier 1 (`.agents/references/risk-tiers.md`) — mechanical
  documentation update recording existing unchanged
  `AreaLightsInterpolate::Render` behavior with no runtime, C++, GLSL, or
  agent-behavior exposure.
- **Exposure**: Documentation only; zero C++, GLSL, build, determinism/CRC,
  serialization/`.pack`/`kiVersion`, replay, wire, affinity, threading,
  allocation, or live-verification exposure.
