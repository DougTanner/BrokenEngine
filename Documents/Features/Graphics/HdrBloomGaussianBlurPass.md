# Optional Gaussian Blur Pass for HDR Bloom

Revisit When: a wider or smoother halo than the current tuned bloom is wanted
for high-end GPUs.

## Context

The user tuned the current bloom by eye and is happy with it. Any version of
this feature keeps today's look as the default level and adds the wider halo as
an opt-in.

`Engine/Data/Shaders/Bloom/AGENTS.md` describes the current two-stage pyramid.
Its halo spreads only through the 13-tap filter in `BloomDownsample.comp` and
the bilinear read in `BloomUpsample.comp`: the default of `gBloomFilterRadius`
(`Engine/Source/Ui/PbrWrappersBase.h`) puts all nine tent taps on one point.
That default is the user's deliberate look choice, not a defect to fix.

The idea is a high quality level that also blurs every bloom mip with a
separable 9-tap Gaussian, horizontally and then vertically.

## Cheaper options to weigh first

Both widen the halo with no new pass or texture. The widths are hand estimates
and have not been measured.

- **Wider tent.** The high level raises the existing filter radius to 1: about
  1.3x wider per level. The radius already reaches the shader through a
  per-frame uniform.
- **Wider downsample.** A 5x5 binomial filter in `BloomDownsample.comp` at mips
  1 and coarser, plus filter radius 1: about 1.7x to 1.9x wider at the coarser
  mips. A per-frame uniform selects the level.

## Recommended design

These are recommendations; the user has not decided any of them.

- **Setting.** A saved two-level `Bloom Quality`, Standard or High, starting at
  Standard. It sits under `Bloom` in the Graphics menu, disabled while Bloom is
  off, and follows the two-level `gObjectShadowsBlurLevel` in
  `GraphicsQualityWrappersBase.h`. The renderer reads the level directly, so it
  needs no Apply function. ModelViewer gets the same choice for the session
  only.
- **Blur width.** Fixed at a standard deviation of 2 texels per mip, held as
  shader constants. Five bilinear taps cover the nine texels: weight 0.204164 at
  0, 0.304005 at +/-1.407333, and 0.093913 at +/-3.294215. `gBloomScatter`
  already tunes halo width live.
- **Shader.** One new `BloomBlur.comp` in `Engine/Data/Shaders/Bloom/`, with a
  push constant choosing the direction. For every mip it runs horizontally into
  a scratch texture, then vertically back into the bloom mip, between the
  existing downsample and upsample passes. Those two shaders and their loops in
  `CommandBufferRecordMain::RecordBloom` stay unchanged. The coarsest mip is
  already weighted when it is blurred, which is correct because the blur is
  linear.
- **Scratch textures.** One per bloom mip, matching its extent and format, and
  always allocated. Switching levels then only re-records command buffers, as
  `gBloomEnabled` does in `Graphics::Refresh`. The cost at Standard is the
  unused memory, computed as 5.3 MiB at 1080p, 9.4 MiB at 1440p, and 21.1 MiB
  at 4K.

## Invariants

- Standard records the same dispatches, push constants, and layout transitions
  as the current bloom.
- The blur weights sum to one, and each mip is weighted by `pfBloomMipWeights`
  exactly once at both levels, including in a one-mip pyramid.
- After recording, every bloom mip is in `TextureLayout::kShaderReadOnly` and
  every scratch texture is back in the layout it was created in.
- Texture and pipeline vectors are sized before `Create()`, so descriptor
  addresses stay stable, and nothing allocates per frame.
- `Graphics::Refresh` is the only consumer polling the new level for changes.
- Saving the level bumps `GraphicsSettings::kiVersion` with no migration, so
  each player's saved graphics settings return to defaults once.
- Client-only: no simulation, CRC, network, save, or replay exposure.

## Out of scope

- The resolve math in `HdrResolve.frag`, the mip 0 prefilter, and its Karis
  average.
- Retuning the current bloom defaults or emitter intensities.
- Lens dirt, streaks, chromatic aberration, FFT convolution, and auto-exposure.
- ModelViewer lighting presets, localization entries, and a render-target dump
  name for the scratch textures.

## Acceptance criteria

- The user compares both levels in the game on explosions, ship lights, emissive
  hulls, and sunlit water, and in ModelViewer on emissive models and sunlit
  water, accepts the High halo, and sees Standard unchanged from the current
  look.
- Client, server, and ModelViewer build with no errors or warnings, and the new
  shader is listed in every game client project.
- Vulkan validation stays clean while toggling Bloom, switching levels, and
  resizing the window.
- The chosen level survives a relaunch, Defaults restores Standard, and a
  settings file with an invalid level or an older version is rejected.
- `kGpuTimerBloom` is measured at both levels, so the cost of High is known and
  Standard costs the same as the current bloom.
