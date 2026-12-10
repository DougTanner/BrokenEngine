<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T22:51:53.549Z","dependsOn":[],"tier":1} -->
# Beach slide bound comment cites its owner instead of copying it

## Context

A round-3 `/comment-review` of the beach-wave framing-fade change accepted
finding R3-F1 (Medium, class `copied`) and deferred it as a separable finding.

The horizontal-amplitude comment at the top of the `if (fEnvelope > 0.0f)`
block in `EvaluateBeachDisplacement`
(`Engine/Data/Shaders/Water/WaterDisplacement.comp`) reads:

```glsl
// Horizontal amplitude H_i = s * w_i * fEnvelope * fSteepness * g_i / k_eff,i with amplitude scale s <= 1, so
// sum(k_eff,i * H_i) <= fSteepness; converging coves damp fSteepness by the uncurved summed amplitude.
```

The clause `so sum(k_eff,i * H_i) <= fSteepness` restates a derived bound. The
comment on `kf4BeachWavenumberRatios` and `kf4BeachAmplitudeWeights` in
`Engine/Data/Shaders/Water/WaterBeach.h` owns that bound: the weights are
nonnegative and sum to 1, which bounds the summed slide slope
`sum(k_eff,i * H_i)` by `fWaterBeachSteepness`. `Documents/C++StyleGuide.txt`
rule 64 wants a fact stated once, at its owner. The copy goes stale if the
weights or the bound change. The bound text predates the framing-fade change,
which edited the block without moving the bound to its owner.

## Design

Rewrite only the two-line comment. Keep the `H_i` formula and the
converging-cove clause, and replace the copied inequality with a reference to
the bound `kf4BeachAmplitudeWeights` owns. The author recommends the reviewer's
replacement text:

```glsl
// Horizontal amplitude H_i = s * w_i * fEnvelope * fSteepness * g_i / k_eff,i with amplitude scale s <= 1, which keeps
// the summed slide within the bound kf4BeachAmplitudeWeights owns; converging coves damp fSteepness by the uncurved
// summed amplitude.
```

Wrap it as `Documents/C++StyleGuide.txt` requires for GLSL. Leave the owner
comment in `WaterBeach.h` unchanged: it already states the bound and points
back to `EvaluateBeachDisplacement`.

Risk tier 1: the trigger is a comment-only, behavior-preserving shader edit
with no layout, binding, determinism/CRC, `.pack` version, or runtime exposure.
GLSL comments do not change SPIR-V. No live verification is needed.

## Critical files

- `Engine/Data/Shaders/Water/WaterDisplacement.comp`
- `Engine/Data/Shaders/Water/WaterBeach.h` (owner; read only)

## In scope

- The horizontal-amplitude `//` comment at the start of the
  `if (fEnvelope > 0.0f)` block in `EvaluateBeachDisplacement`
  (`WaterDisplacement.comp`), directly above `f4SlidePerSteepness`.

## Out of scope

- Any code change in `EvaluateBeachDisplacement` or elsewhere.
- The `kf4BeachAmplitudeWeights` owner comment in `WaterBeach.h`, and every
  other comment in either file, including the border-slide comment that
  mentions "the phase-gradient bound above".
- `Engine/Data/Shaders/Water/AGENTS.md`.

## Acceptance criteria

- The comment no longer states `sum(k_eff,i * H_i) <= fSteepness` or any other
  inequality copied from the `WaterBeach.h` owner. It refers to the bound
  `kf4BeachAmplitudeWeights` owns, and keeps the `H_i` formula and the
  converging-cove clause.
- The diff changes only comment lines in `WaterDisplacement.comp`.

## Notes

- Origin: accepted finding R3-F1 from the round-3 comment review. Its proven
  root cause: the copied bound predates the framing-fade change, which edited
  the block without moving the bound to its owner.
