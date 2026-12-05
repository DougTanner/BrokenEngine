<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T16:50:16.407Z","dependsOn":[],"tier":2} -->
# Optimize Open-Ocean Beach Normal-Stencil Tap Reads

## Context

`WaterDisplacement.comp` computes beach wave normals using a 4-tap central
finite-difference stencil (`f4ElevPosX`, `f4ElevNegX`, `f4ElevPosY`,
`f4ElevNegY`) around each water invocation when beach waves are active
(`bBeachActive`). Inside `WaterDisplacement.comp`, unconditional 4-tap
`textureLod(elevationTextureSampler, ..., 0.0f)` reads execute on every
open-ocean invocation even where all four taps fail `HasBeachTapSupport`.

This optimization was deferred during Change Workflow Step 6 (Review and
resolve correctness) of the in-game beach wave controls change (originating
findings: `GLSL006` and `ADV008`, Medium, on `WaterDisplacement.comp`). An
attempted center-only precheck in `WaterDisplacement.comp` (testing center
raw shore SDF `-f4ElevationSdf.y`, crop weight `f4ElevationSdf.w`, and
`fTerrainElevation - globalLayout.fSeaFloorElevation`) was disproven in
follow-up review (`GLSL006` and `ADV010`, Critical) and diagnosed as
unsound:

- `TerrainElevation.frag` writes `f4OutElevation = vec4(fElevation,
  f2Sample.y, fCropEligibleShore, fCropWeight)`, clamping offshore shore SDF
  to `-globalLayout.fWaterBeachShoreSdfMax` (`common::kfShoreSdfMaxMeters`
  in `Common/DataFile.h`) and setting `fCropWeight = 0.0f` at or beyond that
  saturation boundary.
- On coarse water quads (for example, an 8 m water quad with a 4 m
  half-step), a center invocation 2 m past `kfShoreSdfMaxMeters` over
  sea-floor-height terrain reads `(fSeaFloorElevation, -kfShoreSdfMaxMeters,
  -kfShoreSdfMaxMeters, 0.0f)` — bit-for-bit identical to open ocean 500 m
  offshore — while its shoreward tap 4 m closer to land lies 2 m inside
  `kfShoreSdfMaxMeters` with positive beach support when
  `fWaterBeachOffshoreFadeEnd` is near `kfShoreSdfMaxMeters` (or when
  `fWaterBeachReefBoost > 0.0f`).
- Therefore, no center-only read of the current single-mip
  `mTerrainElevationTexture` (`iMipLevels = 1` in
  `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp`) can soundly
  rule out coastal stencil support without dropping valid shoreward taps and
  breaking normal continuity across `fWaterBeachOffshoreFadeEnd`.

Because solving this soundly requires adding a coarse coastal proximity
signal outside the single-mip elevation read (or widening packed shore SDF
in DataPacker), it fell outside the beach-wave controls change boundary and
is tracked here as a standalone optimization.

## Design

Skip the four `elevationTextureSampler` normal-stencil reads in
`WaterDisplacement.comp` for open-ocean invocations only when the entire
stencil footprint (`+/- mainLayout.f2WaterBeachNormalHalfStepUv` around the
clamped stencil center) is provably outside coastal beach support.

Author recommendation (pre-staged for the executing session to confirm):
add a coarse conservative coastal-support precheck derived from the visible
composite elevation target (`mTerrainElevationTexture`) on the GPU — for
example, a small MAX-reduced mip chain or coarse tile-occupancy/proximity
reduction of `fCropWeight` (and/or unsaturated `-f4ElevationSdf.z`) run after
the terrain elevation prepass and before `WaterDisplacement.comp` — and gate
the 4-tap stencil reads in `WaterDisplacement.comp` on a single conservative
lookup covering at least `max(f2WaterBeachNormalHalfStepUv)` in world space.
Rationale:

- Stays entirely within client Graphics and shaders, avoiding `.pack`
  format changes, `DataHeader::kiVersion` / export-job version bumps, and
  full island re-export.
- Remains sound for all valid `fWaterBeachOffshoreFadeEnd` values up to
  `fWaterBeachShoreSdfMax`, for `fWaterBeachReefBoost > 0.0f`, and across
  every water mesh LOD quad size.
- Preserves exact bit-for-bit beach displacement and normal continuity
  wherever any stencil tap has `HasBeachTapSupport(tap) == true`.

Alternative option if the executing session prefers avoiding an extra GPU
reduction pass: widen `common::kfShoreSdfMaxMeters` in `Common/DataFile.h`
(and update the owning DataPacker island export job and version) so packed
shore SDF remains unsaturated past `fWaterBeachOffshoreFadeEnd` plus the
maximum water-quad half-step. Note that this alternative touches `.pack`
asset semantics and DataPacker/Engine cross-subsystem integration, which
escalates the change to Tier 3 and still requires verifying the
`fWaterBeachReefBoost > 0.0f` case.

## Critical files

- `Engine/Data/Shaders/Water/WaterDisplacement.comp` — `HasBeachTapSupport`
  and the 4-tap beach normal stencil elevation reads and precheck.
- `Engine/Data/Shaders/Terrain/TerrainElevation.frag` — composite elevation
  output (`f4OutElevation`) and `fCropWeight` / `fCropEligibleShore`
  saturation semantics.
- `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp` —
  `CreateTerrainTextures` (`mTerrainElevationTexture` format, usage flags,
  and mip count).
- `Engine/Source/Graphics/Managers/CommandBufferManager` /
  `CommandBufferRecordGlobal.cpp` (or `CommandBufferRecordMain.cpp`) and
  `Engine/Source/Graphics/Managers/PipelineManager` — only if the
  recommended GPU coarse-reduction pass or mip generation is added.
- `Common/DataFile.h` — `kfShoreSdfMaxMeters` (reference for saturation
  bound; edited only if the Tier-3 packed-SDF alternative is chosen).

## In scope

- Implementing a conservative, provably sound open-ocean precheck for the
  4-tap beach normal stencil reads in
  `Engine/Data/Shaders/Water/WaterDisplacement.comp`.
- Supporting GPU resources, descriptor bindings, and command-buffer
  recording in `Engine/Source/Graphics/` needed to produce the conservative
  coastal proximity signal from `mTerrainElevationTexture` (under the
  recommended approach).
- Updating `Engine/Data/Shaders/Water/AGENTS.md` and
  `Engine/Data/Shaders/Terrain/AGENTS.md` (and any affected
  `Engine/Source/Graphics/` `AGENTS.md`) to document the new contract.

## Out of scope

- Changing beach wave shoaling physics, `WaterBeach.h` phase/amplitude
  formulas, Tweaks UI sliders, or `Water.frag` foam/shading behavior.
- Adding a center-only heuristic that can drop supported shoreward taps on
  coarse water quads or when `fWaterBeachReefBoost > 0.0f`.
- Changing `.pack` island formats or `DataPacker` export jobs unless the
  executing session explicitly chooses the Tier-3 `kfShoreSdfMaxMeters`
  alternative and re-scopes accordingly.

## Risk triggers and invariants

- **Derived Change Workflow tier:** Tier 2 (scoped behavior in client
  Graphics and Water shaders) for the recommended GPU coarse-proximity
  approach. No simulation determinism/CRC, wire/protocol, serialization,
  save/replay, threading, or trust-boundary exposure.
- **Tier-3 escalation trigger:** choosing the alternative that modifies
  `common::kfShoreSdfMaxMeters` in `Common/DataFile.h` and DataPacker
  island exports changes `.pack` asset semantics across DataPacker and
  Engine, escalating to Tier 3.
- **Fixed invariant (preserved from originating review):** full beach normal
  continuity across `fWaterBeachOffshoreFadeEnd` must be preserved — for
  every invocation where at least one of the four stencil taps satisfies
  `HasBeachTapSupport`, the precheck must evaluate true so no supported
  shoreward tap is ever dropped (including on coarse 8 m water quads near
  `kfShoreSdfMaxMeters` and with `fWaterBeachReefBoost > 0.0f`).
- **Elevation MAX-blend contract:** keep `mTerrainElevationTexture`
  per-channel MAX-blend semantics (`Engine/Data/Shaders/Terrain/AGENTS.md`
  `## Elevation Contract`) and record-once command buffer synchronization
  intact.

## Acceptance criteria

1. In optimized SPIR-V for `WaterDisplacement.comp`, open-ocean invocations
   outside the conservative coastal proximity region bypass all four
   stencil `textureLod(elevationTextureSampler, ..., 0.0f)` reads.
2. For every water invocation where any of the four normal-stencil taps has
   `HasBeachTapSupport(tap) == true` (including coarse quads centered past
   `kfShoreSdfMaxMeters` with a shoreward tap inside `kfShoreSdfMaxMeters`,
   and with `fWaterBeachReefBoost > 0.0f`), the precheck evaluates true and
   produces the same beach normal as unconditional 4-tap reads.
3. Client builds cleanly (`BrokenEngineSandbox` client and shaders) with no
   Vulkan validation errors, and visual verification per
   `.agents/references/visual-verification.md` confirms no normal seam or
   step across the offshore fade boundary at both close and zoomed-out LODs.

## Notes

- No `dependsOn` edges are required; this Plan is independent of other
  queued Engine Plans.
- If a coarse MAX-reduced mip chain on `mTerrainElevationTexture` is used,
  verify `VK_FORMAT_FEATURE_*` support in `InstanceManager` for any new
  storage or blit usage on `kVkFormatTerrainElevationComposite`, and ensure
  existing `textureLod(elevationTextureSampler, ..., 0.0f)` consumers
  remain unaffected.
