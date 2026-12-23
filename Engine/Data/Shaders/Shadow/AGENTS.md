# Engine/Data/Shaders/Shadow - Top-Down Shadow Compute Pipelines

## Overview

Two independent compute chains post-process top-down (orthographic,
world-XY-mapped) shadow data for the RTS camera. The terrain chain ray-marches
sun occlusion, runs horizontal and vertical Gaussian blur, temporally resolves
the final result, then refreshes distinct history storage. The object chain
separately blurs its dual-channel `kVkFormatObjectShadows` top-down
object-coverage raster (`../ShaderLayoutsBase.h` owns the channel assignments),
whose channels combine independently by MAX blending during rasterization.
Terrain and water read object-shadow R for their own shading; smoke blending
(`../Smoke/AGENTS.md`) and model shading (`../Model/AGENTS.md`) own their
channel usage.

When the object chain refreshes is owned by Render
(`../../../Source/Graphics/Render/AGENTS.md` `## Ordering and Publication`).
The raster and every consumer map world positions through the held
`objectShadowsAreaToUv`, never the live `visibleAreaToUv`; a consumer sample
outside the held area reads the clamped edge texels until the next refresh.

## Terrain Shadow Contract

- Inverse coverage is load-bearing: terrain shadow stores `1 - shadow` times
  `fShadowMoonMultiplier`, so an unoccluded texel is 1.0 only while that
  multiplier is 1.0, and clamp-to-border-white sampling outside texture
  coverage degrades to no shadow rather than an artifact.
- Full-texture work: every terrain pass that runs processes its whole texture.
  Group counts are written to per-framebuffer indirect buffers every frame from
  the texture extent, and each invocation rejects the tile-rounding tail against
  `imageSize` of the image it writes.
- Record-once dispatching: the elevation prepass and the five terrain
  passes—source, horizontal blur, vertical blur, temporal resolve, and history
  copy—remain in the recorded Global command buffer as indirect draws and
  dispatches. Between refreshes the final texture and history keep their last
  refresh; when the chain refreshes is owned by Render
  (`../../../Source/Graphics/Render/AGENTS.md` `## Ordering and Publication`).
- Consumer validity: terrain-shadow consumers read the final texture directly
  through the border-white sampler, which degrades to no shadow outside
  coverage.
- Temporal validity: temporal reprojection samples history only when the
  reprojected coordinate stays inside `[0, 1]`; disocclusions and reset history
  use current output. A separate history-copy pass transfers the result between
  distinct storage images after temporal resolve, avoiding same-image read/write
  aliasing.
- Sun direction is loop parameters, not branches: morning versus evening flips
  the march increment, start offset, and width-scale sign. The ray-march is 1-D
  along texture rows because the sun azimuth is east/west; the wider,
  sunward-extended elevation raster admits off-screen occluders.
- Shadow shaping: per-occluder shadow is feathered by sun-versus-terrain angle
  and distance falloff, then max-accumulated. An elevation height-fade band
  limits low-beach noise at dawn and dusk, while `fShadowMoonMultiplier`
  follows the shadow night-gate envelope, which is owned by Render
  (`../../../Source/Graphics/Render/AGENTS.md` `## Ordering and Publication`).
- Terrain and object blur differ: terrain radius is a compile-time constant,
  while object blur receives its runtime radius and `pfObjectShadowsBlurWeights`
  built from `gObjectShadowsBlurSigma`. Both object inputs remain linear,
  clamp-to-edge; both passes use discrete output-grid taps, the horizontal pass
  on raw coverage, and vertical blur converts it to multiply-with-lighting form.
  Each object pass runs one 1-D workgroup per strip of
  `kiObjectShadowsBlurStripLength` texels along its blur axis: the workgroup
  fetches the strip plus the radius on each side once into a shared tap cache,
  then every texel blurs from that cache. The cache must fit the Vulkan minimum
  shared-memory size, which the `static_assert` beside that constant in
  `ShaderLayoutsBase.h` enforces.
