<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T16:36:26.716Z","dependsOn":[],"tier":2} -->
# Use a Float Border Color for the Border and Smoke Samplers

## Context

`TextureManager::CreateSamplers` (`Engine/Source/Graphics/Managers/TextureManager.cpp`)
creates two `VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER` samplers whose
`borderColor` is `VK_BORDER_COLOR_INT_TRANSPARENT_BLACK`:

- the Smoke sampler (`kSamplerSlotSmoke`, `vkSmokeSamplerCreateInfo`), selected
  by `DescriptorFlags::kSamplerSmoke`;
- the Border sampler (`kSamplerSlotBorder`, built from `vkSamplerCreateInfo`
  after the address modes switch to clamp-to-border), selected by
  `DescriptorFlags::kSamplerBorder`.

Every image view bound through either sampler has a non-integer format:

- Border: the lighting final textures (`mppLightingFinalTextures`, which point
  at `mpCombineTextures`) and `mAmbientCombineTexture`, all
  `shaders::kVkFormatCombine` (`VK_FORMAT_R8G8B8A8_UNORM`,
  `Engine/Data/Shaders/ShaderLayoutsBase.h`), bound in
  `WorldLightingShadowPipelines.cpp` (terrain and water pipelines) and
  `Objects/ModelPipeline.cpp`.
- Smoke: `mSmokeTextureOne` and `mSmokeTextureTwo`, `shaders::kVkFormatSmoke`
  (`VK_FORMAT_R16_SFLOAT`), bound in `PipelineManager.cpp`,
  `WorldLightingShadowPipelines.cpp`, and `Objects/ModelPipeline.cpp`.

The Vulkan 1.2 specification (texel replacement for clamp-to-border; checked
against v1.2.198) states that when the sampler's `borderColor` is an integer
type and the image view format is not an integer format, the value of the texel
returned is undefined. No VUID rejects the combination without
`VK_EXT_custom_border_color`, which the engine does not enable, so validation
layers stay silent.

Shaders do sample these textures outside `[0, 1]`: `ReadAmbientLighting`
(`Engine/Data/Shaders/ShaderFunctions.h`) is called from `Terrain.frag` and
`Water.frag` at the base-height lighting coordinate, and from
`ProjectWaterReflection` (`Engine/Data/Shaders/Water/WaterReflectionProjection.h`)
at the reflected-ray coordinate, which can land outside the lighting footprint.
`Engine/Data/Shaders/AGENTS.md` `## Lighting and Vector Invariants` relies on
the border samplers returning transparent black outside the footprint. No
artifact from these reads has been recorded, but that behavior rests on the
driver, not the specification.

Origin: a Review and resolve correctness adversarial review finding, accepted at
Medium as pre-existing (the base-height terrain and water reads already sampled
through these samplers out of range) and deferred here.

## Design

Replace `VK_BORDER_COLOR_INT_TRANSPARENT_BLACK` with
`VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK` in `TextureManager::CreateSamplers`.
Both colors are all-zero, so every defined read keeps its value and the
documented transparent-black contract stays true; only the undefined case
becomes defined.

The author recommends changing all three `INT_TRANSPARENT_BLACK` assignments in
`CreateSamplers`: the Smoke initializer, the `vkSamplerCreateInfo` initializer
(which the Border sampler inherits), and the reset after the BorderWhite sampler.
That reset only restores the base value for the Repeat and MirroredRepeat
samplers, which never read `borderColor`; changing it too keeps the reset equal
to the initializer it restores rather than leaving one stray integer color.

Update the `Objects/ModelPipeline.cpp` comment above the smoke binding, which
names `INT_TRANSPARENT_BLACK`, to the new value.

Before editing, the executing session confirms by `Grep` that no
`kSamplerBorder` or `kSamplerSmoke` binding (including in any private game
project present in the session) uses an integer-format view; if one does,
surface it for re-planning instead of changing that sampler.

## Critical files

- `Engine/Source/Graphics/Managers/TextureManager.cpp`
- `Engine/Source/Graphics/Objects/ModelPipeline.cpp`

## In scope

- `TextureManager::CreateSamplers`: the three `borderColor =
  VK_BORDER_COLOR_INT_TRANSPARENT_BLACK` assignments (Smoke initializer,
  `vkSamplerCreateInfo` initializer, and the reset after BorderWhite).
- `Objects/ModelPipeline.cpp`: the comment on the `kSamplerSmoke` binding.

## Out of scope

- Shader changes, including clamping or masking the out-of-footprint lighting
  and smoke reads.
- Sampler address modes, filtering, anisotropy, or the BorderWhite sampler.
- Enabling `VK_EXT_custom_border_color`.
- Image formats, descriptor flags, and pipeline bindings.

## Risk triggers and invariants

Tier 2: one subsystem's runtime behavior (client renderer sampler state). The
change is client-only (`BT_CLIENT`), outside the simulation CRC, with no
serialization, `.pack`, wire, replay, threading, or allocation exposure. No
shader is recompiled. Samplers rebuild at the sampler recreation tier, so no
lifecycle change is needed. Invariant: out-of-bounds lighting and smoke texels
contribute the transparent-black (all-zero) border color, while linear filtering
still blends across the texture edge.

## Acceptance criteria

- `TextureManager.cpp` creates no clamp-to-border sampler with an integer
  border color; the diff settles this.
- The BrokenEngineSandbox client builds.
- Per `.agents/references/visual-verification.md`, terrain and water lighting at
  the lighting footprint edges and smoke at the smoke footprint edges look
  unchanged; the supplied evidence records no reproducing setup because no
  artifact was observed before the change.

## Notes

- The external claim (integer border color with a non-integer view returns an
  undefined texel) was verified against the Vulkan 1.2 specification; the claim
  that a VUID forbids it was refuted.
