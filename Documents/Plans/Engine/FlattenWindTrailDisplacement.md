<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T15:49:06.774Z","dependsOn":[],"tier":2} -->
# Flatten the Wind Trail Displacement Before Normalizing It

## Context

Over sloped terrain, a wind trail deposits less wind than its configured
intensity. The false condition is the contract in
`Engine/Source/Frame/Collections/WindTrails/AGENTS.md`: each trail emits a flat
XY quad that carries a normalized motion direction.

- `ProjectToBaseHeight` (`Engine/Source/Graphics/BaseHeightProjection.cpp`,
  lines 60-69) projects each position to the higher of the base height and the
  terrain under that position. The two ends of a trail can therefore differ in
  Z.
- `WindTrailsInterpolate::Render`
  (`Engine/Source/Frame/Collections/WindTrails/WindTrailsRender.cpp`) subtracts
  the two projected positions at line 109, then measures (line 112) and
  normalizes (line 118) the 3D result. It emits only X and Y of the direction
  (lines 127-128 and 141), so their length is below one whenever the Z values
  differ.
- `Engine/Data/Shaders/Wind/WindDeposit.frag` (lines 41 and 44) multiplies that
  pair by the intensity without normalizing it again, so the deposit is weaker.
- The same Z also counts toward the 0.001 motion threshold (line 113), so a
  trail with negligible XY motion can still emit a quad.

As an illustration, not a measured gameplay sample: a projected rise of 0.5 m
per horizontal metre gives an XY length of 1/√1.25, about 0.894, so the deposit
loses about 11%.

Fighters reach this: they fly over raised terrain and sync a wind trail
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/Fighters.cpp`,
lines 313-319). The fault predates the deep analysis that found it, which
changed no source. It was found by reading the code; no live run recorded it.

## Design

Set the Z of `vecDisplacement` to zero where line 109 computes it, with
`XMVectorSetZ`. The existing scale, threshold, normalization, and width axis
then all work on XY motion, with no other edit.

Risk trigger: Tier 2, because it changes the runtime behavior of one subsystem's
client rendering. Wind trail rendering is client-only, so the simulation, CRC,
serialization, replay, and wire data are not affected.

Invariants: each quad that is still emitted keeps its XY corners, length, and
width.

## Critical files

- `Engine/Source/Frame/Collections/WindTrails/WindTrailsRender.cpp`

## In scope

- The `vecDisplacement` computation in `WindTrailsInterpolate::Render`.

## Out of scope

- `ProjectToBaseHeight`, the wind shaders, and the collections that sync wind
  trails.
- The threshold value and the wind intensity, width, and length settings.

## Acceptance criteria

- Every emitted directional quad carries an XY direction of unit length, to
  rounding, and the motion threshold measures XY motion only.
- The client target builds.

## Notes

- Deposits over sloped terrain become slightly stronger, up to the configured
  intensity. Deposits over flat water do not change.
