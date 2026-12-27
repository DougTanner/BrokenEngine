<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T20:27:18.212Z","dependsOn":["Documents/Plans/Engine/LongRangeLightSpreadTrial.md"],"tier":2} -->
# Decide Whether the First Spread Pass Must Always Spread

## Context

`LightingSpread.frag` has two ways to filter. When a pass's spread distance is
zero it reads the previous texture with `SampleTent`; otherwise it runs the ring
loop. Only the first pass can have distance zero, and only when the
`Spread Distance` slider (`gSpreadDistance` in `LightingWrappersBase.h`) is at
its minimum of 0: `gSpreadDistanceEnd` cannot go below 1.

The user's tuned `gSpreadDistance` is 1.030111, so the shipped game never takes
the zero-distance branch. It exists only for that one slider position. The
over-engineering review of the light spread change suggested raising the
slider's minimum above 0, which would make the branch and `SampleTent`
unnecessary. This is a simplification, not a defect.

The cost is a tuning choice: a first pass that filters the deposit without
spreading it. That was the setting before the user's final tuning (start
distance 0, start directionality 0), and it held lights steady. "Sum spread" is
the largest minus the smallest deposited light of 16 identical blasters, in
percent of the mean, simulated at 1600x904 Medium:

| Settings | Sum spread, percent |
| --- | --- |
| Settings before the final tuning, start distance 0 | 0.17 |
| Shipped values, start distance 1.030111 | 1.99 |

## Design

Under decision B:

- Raise the minimum of `gSpreadDistance` to 0.5 m, the author's suggestion:
  about half the tuned value. A minimum just above 0 would be worse than
  `SampleTent`, because all taps would then read nearly the same point.
- `LightingSpread.frag` `main` always runs the ring loop. `SampleTent`,
  `bZeroSpreadDistance` and the comment on implicit-level reads go.
- The deposit sizes stay as they are. The ring loop of pass 0 reads the
  deposit's last mip too, at twice pass 0's size, so a different size would
  change the look. Only the comment in
  `RenderTargetTextures::CreateLightingTextures` and the documentation that give
  `SampleTent` as the reason are reworded.

## Unresolved decisions

Should an unspread first pass stay available as a tuning choice? The user
decides.

- A. Keep the minimum at 0 (recommended, because quality comes first). The
  branch and one short function stay, and the user can still tune back to the
  steadier first pass. The Plan completes with no realized change.
- B. Raise the minimum and remove the branch. The shader gets shorter and the
  shipped look does not change, but going back to an unspread first pass would
  need the removed code again.

If the user adopted Option 2 in
`Documents/Plans/Engine/LongRangeLightSpreadTrial.md`, there is nothing left to
decide: that look gives pass 0 a distance of zero, so it needs `SampleTent`, and
it removes `gSpreadDistance`. The Plan then completes with no realized change.

## Critical files

- `Engine/Source/Ui/LightingWrappersBase.h`
- `Engine/Data/Shaders/Lighting/LightingSpread.frag`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp`

## In scope

Only under decision B:

- The minimum of `gSpreadDistance`, with a comment that the shader needs it
  above 0.
- `LightingSpread.frag`: `SampleTent`, `bZeroSpreadDistance` and the branch in
  `main`.
- The deposit size comment in `CreateLightingTextures`.
- The sentences that name `SampleTent` in
  `Engine/Data/Shaders/Lighting/AGENTS.md` `## Pipeline Contracts` and
  `Engine/Source/Graphics/Managers/AGENTS.md`.

## Out of scope

- Every tuned default, including `gSpreadDistance` itself.
- The deposit and mip sizes, the ring loop's math, and the color deepening in
  pass 0.
- `gSpreadDistanceEnd` and the other spread sliders.

## Risk triggers and invariants

Tier 2: scoped rendering behavior in one shader and one slider's range; no
layout or binding changes.

- No pass can have a spread distance of zero before the height fade, at any
  slider value and pass count.
- The picture with the shipped values does not change.
- Client-only rendering: no simulation, CRC, wire, save or replay effect.

## Acceptance criteria

- The user's choice between A and B is recorded.
- Under B, TestGame Client and ModelViewer Debug x64 build with no errors or
  warnings, and a search of `Engine/` finds no `SampleTent` or
  `bZeroSpreadDistance`.
- Under B, by reading: `RenderLightingGlobal` (`LightingUniforms.cpp`) publishes
  a start distance above 0 at the slider's minimum for every pass count.

## Notes

This Plan depends on the trial because the trial needs both the slider and
`SampleTent` as they are now.
