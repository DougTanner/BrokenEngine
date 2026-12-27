# Bloom Shaders - Multi-Mip HDR Compute Pyramid

Two-stage self-filtering Jimenez compute bloom over
`SwapchainManager::mHdrTexture`: `BloomDownsample.comp` builds a chain of
single-mip `shaders::kVkFormatBloom` textures (`mBloomTextures`), and
`BloomUpsample.comp` accumulates them bottom-up in place for pre-ACES additive
blending in `HdrResolve.frag`.

## Pyramid Contracts

- [TextureManager](../../../Source/Graphics/Managers/AGENTS.md#texturemanager)
  (`RenderTargetTextures::CreateBloomTextures`) owns pyramid allocation,
  creation-time clear, initial layout, and mip sizing.
- `BloomDownsample.comp` receives `(iMip, iLastMip)` in
  `pushConstantsLayout.f4Pipeline.xy` and reads
  `MainLayout.pf2BloomSizeInverse` (indexed per `ShaderMainLayout.h`) for source
  texel step and destination UV. Mip 0 applies `PrefilterTexel` (via
  `SampleTap`) and Karis weighting; coarser mips downsample linearly without
  prefiltering. When `iMip == iLastMip`, it multiplies the stored output by
  `pfBloomMipWeights[iMip]` so the coarsest level is pre-weighted before
  upsampling.
- `BloomUpsample.comp` runs bottom-up over the
  `CommandBufferRecordMain::RecordBloom` mip range, reading each level in place
  with `imageLoad`, multiplying by `pfBloomMipWeights[iMip]`, adding the tent
  upsample of `coarserSampler` at `pf2BloomUpsampleCoarseStep[iMip]`, and
  storing back with `imageStore`. Because the tent weights and the
  CPU-normalized `pfBloomMipWeights` each sum to one and every mip is weighted
  once across the two passes, the pyramid preserves a constant prefiltered input
  within floating-point rounding.
- `HdrResolve.frag` resolve ordering, negative-alpha clear handling, and
  explicit-LOD bloom sampling belong to
  [Top-Level Shaders](../AGENTS.md#top-level-shaders) and `HdrResolve.frag`;
  non-MSAA 1-texel bilinear boundary bleed next to ungraded clears is accepted
  because Mip 0 uses hardware bilinear fetches.

Command recording, layout transitions, and the
`CommandBufferManagerFlags::kBloomRecorded` latch belong to
[CommandBufferManager](../../../Source/Graphics/Managers/AGENTS.md#commandbuffermanager),
and CPU uniform folding belongs to `RenderLightingMain`
(`../../../Source/Graphics/Render/AGENTS.md`).
