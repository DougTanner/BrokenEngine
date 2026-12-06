<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:32:58.281Z","dependsOn":[],"tier":1} -->
# Correct Beach Slide and Crest Sharpness Comments

## Context

Review and resolve correctness wrap-up follow-up. A `/comment-review` round at
the session head reviewed the beach-wave change built on baseline `abcddeccd`
and found the comment defects below (findings accepted at Low and deferred
when the user asked to prepare the session for landing and save remaining work
for follow-up Plans). All are `//` comment defects under
`Documents/C++StyleGuide.txt` rule 64; no code is wrong.

1. False claim, `Engine/Source/Ui/WaterWrappersBase.h`
   `gWaterBeachCrestSharpness` trailing comment: "Above 1 the crest profile gains an extra crest and trough
   per period." `EvaluateBeachDisplacement` in
   `Engine/Data/Shaders/Water/WaterDisplacement.comp` multiplies the sharpness
   by `f4HarmonicNyquistWeight` (`f4Sharpness`), which is zero where the mesh
   does not resolve the second harmonic, so the extra crest and trough appear
   only where it does.
2. Coined term, `Engine/Source/Graphics/Render/WaterUniforms.cpp`, the
   two-line comment above `fBorderSlideSlope` in the beach publication: it
   calls the border slide a "ramp" ("the ramp slope", "the border ramp").
3. Same coined term, `WaterDisplacement.comp` `EvaluateBeachDisplacement`,
   the four-line comment above `f2BorderSlide`, final clause "so the ramp can
   still fold the mesh". This text predates the session (commit `d0b45632e`),
   and "ramp" collides with the reef ramp that
   `Engine/Data/Shaders/Water/AGENTS.md` `## Geometry and Shore Contracts`
   names.
4. False claim (pre-existing), `Engine/Data/Shaders/ShaderGlobalLayout.h`
   trailing comments: `fWaterBeachSteepness` says "CPU-capped by
   gWaterBeachSteepness" and `fWaterBeachCrestSharpness` says "CPU-capped by
   gWaterBeachCrestSharpness". The populator in `WaterUniforms.cpp` assigns
   each from the wrapper's `mfCurrent` with no `std::min` or other cap (only
   the separate `fBorderSlideSlope` applies
   `kfBeachBorderSlideSteepnessCap`).

## Design

Replace the comment text only. Recommended wording (the authoring agent's
recommendation; the executing session may adjust wording that stays true and
uses established terms):

1. `gWaterBeachCrestSharpness`: "Above 1 the crest profile gains an extra
   crest and trough per period where the mesh resolves the second harmonic."
2. `WaterUniforms.cpp`: "Above kfBeachBorderSlideSteepnessCap the border slide
   slope holds at 1 - cap so it stays positive. Steepness bounds only the
   phase-gradient part of the slide's slope, so at no steepness does the
   border slide rule out a fold."
3. `WaterDisplacement.comp`: change the final clause to "so the border slide
   can still fold the mesh."
4. `ShaderGlobalLayout.h`: drop "CPU-capped by"; recommended
   `fWaterBeachSteepness` comment "gWaterBeachSteepness." and
   `fWaterBeachCrestSharpness` comment "Second-harmonic crest sharpening from
   gWaterBeachCrestSharpness; 0 keeps a sinusoid", because the value is copied
   unchanged.

Tier 1 (Change Workflow): trigger is documentation-only — comment text in C++,
a GLSL shader, and a dual-language shader header, behavior-preserving with no
public signature or invariant exposure. No determinism/CRC, serialization,
`.pack` layout, `kiVersion`, replay, wire, threading, allocation, or binding
change; `GlobalLayout` member declarations are unchanged.

## Critical files

- `Engine/Source/Ui/WaterWrappersBase.h`
- `Engine/Source/Graphics/Render/WaterUniforms.cpp`
- `Engine/Data/Shaders/Water/WaterDisplacement.comp`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`

## In scope

- The `gWaterBeachCrestSharpness` trailing comment in `WaterWrappersBase.h`.
- The comment above `fBorderSlideSlope` in `WaterUniforms.cpp`.
- The comment above `f2BorderSlide` in `EvaluateBeachDisplacement` in
  `WaterDisplacement.comp`.
- The `fWaterBeachSteepness` and `fWaterBeachCrestSharpness` trailing comments
  in `ShaderGlobalLayout.h`.

## Out of scope

- Any code, default, range, or member declaration change, including adding a
  cap to make the old "CPU-capped" claim true.
- Other comments in these files, and `Engine/Data/Shaders/Water/AGENTS.md`.

## Acceptance criteria

The diff is decisive: only the five listed comments change, each states what
the code does, and none uses "ramp" for the border slide. No `/agent-harness`
or visual check applies.

## Notes

The reviewed source revision is the session head at the `/comment-review`
round; cite comments by symbol, since line numbers shift.
