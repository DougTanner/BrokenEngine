<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T17:24:25.898Z","dependsOn":[],"tier":1} -->
# Correct Water Reflected-Light Comment and Lighting Contract Wording

## Context

Adversarial review of the water reflected-light change found two documentation
statements that do not match the shader code. Both were accepted at Medium
severity and deferred to this Plan.

- `Engine/Data/Shaders/Water/Water.frag:390`, the comment above the
  `ProjectWaterReflection` call, describes the read as "the ambient lighting at
  the reflected ray's base-height projection, with a grazing-ray clamp". It
  omits the optional falloff remap: when
  `mainLayout.fLightingWaterReflectedFalloffPower` is not `1`,
  `ProjectWaterReflection`
  (`Engine/Data/Shaders/Water/WaterReflectionProjection.h:41-53`) remaps the
  XY offset beyond `fLightingWaterReflectedFalloffStart` before the fetch at
  line 61, so the sample is not at the ray's base-height projection. Observed
  example from the review: at 45 degrees of tilt over flat water, a 10 m
  base-height projection with Falloff Start 0 and Falloff Power 0.5 samples
  about 3.16 m from the surface point while the grazing clamp is inactive. The
  helper's own header comment (`WaterReflectionProjection.h:13-17`) already
  names the remap.
- `Engine/Data/Shaders/Water/AGENTS.md:188`, the `## Lighting Contracts` bullet
  beginning "Lighting samples at `BaseHeightPosition`", states unqualified that
  lighting samples at `BaseHeightPosition`, derived from the undisplaced world
  position, so ambient lighting stays stable under wave animation. Only the
  directional and base-height ambient reads (`Water.frag:345-352`,
  `f2PositionAtBaseHeight` and `ReadAmbientLighting` on
  `f2LightingTexcoordBaseHeight`) use that position. The reflected ambient read
  (`WaterReflectionProjection.h:61`) samples at the displaced surface XY
  (`f3SurfacePosition.xy`, passed `f3InPosition` at `Water.frag:391`) plus the
  reflected offset, so it neither uses `BaseHeightPosition` nor is stable under
  wave animation.

Both sites were reworded several times during the originating change; the
review recommendation is the minimal true wording rather than more detail that
the code already owns.

## Design

Author's recommendation, chosen so each statement defers to the code owner
instead of restating its mechanics:

- `Water.frag:390`: shorten the comment to name the helper rather than describe
  the sample position, e.g. `// Reflected light (ProjectWaterReflection)`, or
  delete it if the call reads clearly without it. The helper's header comment
  remains the single owner of the clamp and falloff details.
- `Water/AGENTS.md:188`: limit the bullet's position and wave-stability claims
  to the base-height reads, e.g. "Directional and base-height ambient lighting
  sample at `BaseHeightPosition` ...", leaving the reflected ambient read to the
  existing eye-line bullet, which already defers its details to
  `ProjectWaterReflection`. Rewrap only that paragraph at about 80 columns.

## Critical files

- `Engine/Data/Shaders/Water/Water.frag`
- `Engine/Data/Shaders/Water/AGENTS.md`

## In scope

- The `// Reflected light: ...` comment line above the `ProjectWaterReflection`
  call in `Water.frag` `main`.
- The `## Lighting Contracts` bullet in `Engine/Data/Shaders/Water/AGENTS.md`
  beginning "Lighting samples at `BaseHeightPosition`".

## Out of scope

- Any GLSL code change, including `ProjectWaterReflection`, its falloff remap,
  its sample position, and the base-height reads.
- `WaterReflectionProjection.h`, whose header comment is already accurate.
- Other comments in `Water.frag` and other bullets in `Water/AGENTS.md`.

## Risk triggers and invariants

Tier 1 trigger: documentation and comment wording only
(`.agents/references/risk-tiers.md` Tier 1 "documentation"). No determinism,
CRC, layout, `.pack`, wire, replay, threading, or shader-behavior exposure; the
comment edit changes no compiled SPIR-V semantics.

## Acceptance criteria

The diff is decisive: no statement in the two edited sites claims the reflected
ambient read samples at the base-height projection without the falloff remap,
or at `BaseHeightPosition`, or is stable under wave animation.

## Notes

Live verification: none; no runtime behavior changes.
