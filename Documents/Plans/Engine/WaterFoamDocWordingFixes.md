<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T18:55:15.648Z","dependsOn":[],"tier":1} -->
# Correct three water foam documentation and comment wordings

## Context

- Origin: Review and resolve correctness round 6 (a check round) of the change
  that made retained foam use one material set at every camera height, removed
  the foam generation fade and foam spawn noise, and built the low-wave foam
  source from mesh-quad Nyquist-filtered amplitudes. Main accepted the three
  Medium findings below as written and deferred them as separable wording
  fixes. This Plan assumes that change has landed; line numbers are from its
  reviewed text and may drift, so locate each site by the quoted text.
- Finding 1 (coherence review), `Engine/Data/Shaders/Water/AGENTS.md`
  `## Retained Foam`, about line 116: the parenthetical after "Visual
  displacement and normals additionally apply the camera-framing fade" says
  `MainLayout`, `PopulateWaves`, and `PopulateGerstnerBand` own "the filtered
  fields, amplitude-scale publication, and vertex fetch gate". The vertex
  displacement fetch gate is defined in `Water.vert` (`bDisplace`, about line
  47) and applied there (`if (bDisplace)`, about line 66), and the same file's
  `## Geometry and Shore Contracts` already says "`Water.vert` owns the
  multi-band displacement fetch gate". This ownership wording was already
  present before the originating change.
- Finding 2 (progressive-disclosure review, class duplication),
  `Engine/Data/Shaders/Water/AGENTS.md` `## Retained Foam`, about lines
  106-110: the paragraph restates how dry land yields zero foam source
  ("dry land outside the active swash band writes neutral
  `normalImage.w = 1.0f`, which the compression threshold turns into zero
  source under the `gWaterFoamJStart` upper bound"). The owners already carry
  that mechanism: the dry-land early-out in `main` of
  `Engine/Data/Shaders/Water/WaterDisplacement.comp` (comment and neutral
  `normalImage` write, about lines 201-207) and the `gWaterFoamJStart`
  declaration comment in `Engine/Source/Ui/WaterWrappersBase.h` (about line
  192, "Upper bound below 1 keeps neutral dry-land J at zero foam source").
  The active swash band exception (land inside it writes the computed
  Jacobian) is not stated by those owners and stays in the doc.
- Finding 3 (comment review, class term),
  `Engine/Source/Graphics/Render/WaterMainUniforms.cpp` line 13, in the
  comment above `struct GerstnerWaveBandStaging`: "CPU-only angular rate" uses
  a term found in no identifier or repository document. The repository term
  is "angular frequency" (`Engine/Data/Shaders/ShaderMainLayout.h`
  `fWaterFftPeakOmega` comment, "JONSWAP peak angular frequency"); the local
  read is `fRate` in `PopulateGerstnerBand` (about line 102).

## Design

Recommended wording edits, text only:

1. In the `## Retained Foam` parenthetical, drop the vertex fetch gate so it
   reads: (`MainLayout`, `PopulateWaves`, and `PopulateGerstnerBand` own the
   filtered fields and amplitude-scale publication).
2. Replace the dry-land mechanism clause with a reference to its owners while
   keeping the swash exception, for example: "while dry land outside the
   active swash band writes a neutral Jacobian that yields zero source (the
   dry-land write in `WaterDisplacement.comp` and the `gWaterFoamJStart` bound
   in `WaterWrappersBase.h` own the mechanism); land inside it writes the
   computed Jacobian." Rewrap only the edited paragraph at about 80 columns.
3. In the `WaterMainUniforms.cpp` comment, replace "CPU-only angular rate"
   with "CPU-only angular frequency"; no other comment text changes.

Risk tier: Tier 1, trigger "mechanical: documentation" — a subdirectory
`AGENTS.md` wording correction and one C++ comment word change, with no code,
shader, determinism/CRC, serialization, wire, or build exposure. No harness or
visual verification applies.

## Critical files

- `Engine/Data/Shaders/Water/AGENTS.md`
- `Engine/Source/Graphics/Render/WaterMainUniforms.cpp`

## In scope

- `Engine/Data/Shaders/Water/AGENTS.md` `## Retained Foam`: the
  low-wave/beach source paragraph's dry-land clause (Design item 2) and its
  camera-framing-fade ownership parenthetical (Design item 1).
- `Engine/Source/Graphics/Render/WaterMainUniforms.cpp`: the comment block
  above `struct GerstnerWaveBandStaging`, the single term on line 13 (Design
  item 3).

## Out of scope

- Any code, shader, or tunable change, including `Water.vert`,
  `WaterDisplacement.comp`, `WaterFoam.comp`, and `WaterWrappersBase.h`.
- Any other wording in `Engine/Data/Shaders/Water/AGENTS.md` or other
  comments in `WaterMainUniforms.cpp`; no reflow of unedited paragraphs.

## Acceptance criteria

- `## Retained Foam` no longer attributes the vertex fetch gate to
  `MainLayout`, `PopulateWaves`, or `PopulateGerstnerBand`.
- `## Retained Foam` no longer restates the neutral `normalImage.w` value or
  the `gWaterFoamJStart` threshold mechanism, names its owners instead, and
  still states that land inside the active swash band writes the computed
  Jacobian.
- The `WaterMainUniforms.cpp` comment says "angular frequency", and the phrase
  "angular rate" no longer appears in it.

## Notes

- `Documents/Plans/Engine/WaterFoamWorldTileGrid.md` and
  `Documents/Plans/Engine/WaterBeachFramingFades.md` also edit
  `## Retained Foam`; they solve different problems, and the overlap is minor,
  so no dependency is declared. If either lands first and rewrites these
  sentences, apply the same three corrections to whatever text remains, or
  complete this Plan with an empty change when the wording is already gone.
