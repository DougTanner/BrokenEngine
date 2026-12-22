<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T14:11:24.471Z","dependsOn":[],"tier":1} -->
# Skip beach wave shoaling where the beach envelope is zero

## Context

`EvaluateBeachCrest` (`Engine/Data/Shaders/Water/WaterBeach.h:146`) calls
`EvaluateBeachShoaling` at `:160`, before it computes the beach envelope and
returns a zero crest at `:170-173`. Each call costs one `exp`, one `sin` and two
`BeachWrappedNoise` samples (eight lattice hashes). None of that work can change
a zero envelope: only the two shore-distance fades at `:64-70` feed it.

The envelope is zero when both of its terms are:

- The ordinary term is zero from `fWaterBeachOffshoreFadeEnd` outward
  (`BeachOffshoreFade`).
- The reef term is zero where the reef boost is zero, or at composite depth
  `kfBeachReefDepthMeters` and deeper.

`HasBeachTapSupport` (`:119`) still admits such samples. Past the offshore fade
end it accepts any depth while the reef boost is positive, which is the default
(`gWaterBeachReefBoost`, `Engine/Source/Ui/WaterWrappersBase.h`). Its other
tests bound the affected water to positive elevation crop weight and a shore
distance below `fWaterBeachShoreSdfMax`, so this is deep water inside an island
footprint, not open ocean.

Two shaders reach the wasted work:

- `WaterDisplacement.comp:183,195-198` — the vertex itself and up to four normal
  stencil taps, only while the camera is close enough for a positive
  `fWaterBeachAmplitudeScale`.
- `WaterFoam.comp:40` — each supported foam texel while surf foam emits, which
  that displacement scale does not gate.

This is existing debt found by code reading. No GPU time was measured, and no
speedup is claimed.

## Design

Recommended: compute the envelope first and run the shoaling only after the
existing zero return. This keeps one zero test and the existing envelope
expressions, where a second depth test ahead of the shoaling would duplicate the
reef ramp's cutoff.

1. Move the shore-range fade and waterline fade calculations, unchanged, from
   `EvaluateBeachShoaling` to the start of `EvaluateBeachCrest`'s envelope
   calculation. Remove `fEnvelope` and `fWaterlineFade` from
   `BeachShoalingState`; only `EvaluateBeachCrest` reads them.
2. Compute `fWaveEnvelope`, `fReefEnvelope` and `fEnvelope` from those local
   values, and keep the `fEnvelope <= 0.0f` return.
3. Assign `crest.shoal` directly after that return, before the gradient reads.
4. State on `BeachCrest`'s `shoal` member that it is not set when the envelope
   is zero.

Leaving `shoal` unset there is safe in current code.
`EvaluateBeachDisplacement` returns on all-zero `f4ComponentWeight`
(`WaterDisplacement.comp:39-42`) before it reads `crest.shoal`, and
`WaterFoam.comp:40` reads only `fSurfCrest`.

## Critical files

- `Engine/Data/Shaders/Water/WaterBeach.h`

## In scope

- `BeachShoalingState`: the `fEnvelope` and `fWaterlineFade` members.
- `EvaluateBeachShoaling`: the fade calculations that fill those members.
- `EvaluateBeachCrest`: the order of the envelope, its zero return and the
  shoaling call.
- Comments on those three and on `BeachCrest`'s `shoal` member, where the change
  makes them wrong or incomplete.

## Out of scope

- `HasBeachTapSupport`, and the center and stencil gating in
  `WaterDisplacement.comp` and `WaterFoam.comp`. A deep center with a shallow
  stencil tap must keep its beach normal.
- The gradient-weight return and the elevation texture reads.
- Fade formulas, `kfBeachReefDepthMeters`, settings and uniform layouts.
- New harness commands, unit tests and GPU timing work.

## Acceptance criteria

- By code reading: every sample with a zero envelope returns zero
  `f4ComponentWeight` and `fSurfCrest` without calling `EvaluateBeachShoaling`,
  and no caller reads `crest.shoal` from that result.
- By code reading: for every other sample, the expressions that produce the
  envelope, shoaling, displacement, normal and surf crest are the current ones
  with the same inputs.
- The DataPacker shader compile succeeds for every shader that includes
  `WaterBeach.h`: `WaterDisplacement.comp`, `WaterFoam.comp` and `Water.frag`.
- `/glsl-review` reports no unresolved finding on the change.

## Notes

- Tier 1, trigger: local behavior-preserving work. The change stays inside one
  shader header and alters no function signature, shader output, uniform layout
  or binding.
- Client rendering only; no simulation, CRC, wire, save or replay exposure.
