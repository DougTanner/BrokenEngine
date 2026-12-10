# Particle Shaders - GPU-Driven Visual Effects

Long and Square particles share spawn and update compute shaders but use
separate storage, spawn buffers, and render vertex paths; Flipbook particles
form a third GPU-driven pool with dedicated spawn, update, and render shaders.
All three are client-only visual effects with no CPU readback; ParticleManager
(`../../../Source/Graphics/Managers/AGENTS.md#particlemanager`) stages spawns
and owns GPU resources.

## Pipeline Contracts

- Spawn runs serially so it can claim free slots without atomic allocation. It
  writes the indirect update and render counts, drops excess spawns when the
  pool is full, and owns reset initialization.
- Update and render tolerate holes inside the indirect live range. Update skips
  free slots; render emits degenerate geometry for them. Keep group-size
  assumptions paired between spawn's indirect dispatch calculation and update's
  workgroup size.
- Physics updates XYZ only, preserving Position W=1 and Velocity W=0. Terrain
  collision tests pre-snap height so water deaths are not hidden by the terrain
  bounce.
- Long particles fall back to an eye-facing quad for zero velocity and guard the
  view-parallel width-axis cross product. Square and Flipbook particles switch
  the reference up axis near a vertical view. These are normal top-down-camera
  cases, not optional edge handling.
- Render's color fade copies update's free threshold (`fIntensityEpsilon`) and
  reads the `fSpawnIntensity` that `ParticleManager::Spawn` records; change the
  threshold in both shaders together.
- Long and Square fragment output is premultiplied into RGB with zero alpha and
  requires the `kAdd` pipeline.
- Flipbook particles advance age only (no velocity or terrain bounce), shift
  with `f2ParticlesBasisShift`, and keep only per-instance position, size and
  duration scales, age, and rotation in `FlipbookParticleLayout`; style index,
  size, duration, brightness, opacity, and soft-fade read live from
  `GlobalLayout` so Tweaks changes update active flipbooks immediately.
- Flipbook rendering omits `PipelineFlags::kDepthTest` (always in front of
  scene geometry, using fragment terrain soft-fade for ground intersection) and
  samples a fixed Set 1 `sampler2DArray` catalog with `nonuniformEXT()`,
  cross-fading adjacent layers by normalized age. Its layers store
  premultiplied sRGB BC7, so the fragment shader un-premultiplies and piecewise
  sRGB-decodes them, weights brightness by linear fire intensity so dark
  late-stage smoke stays dark, applies terrain soft-fade and `SmokeShadow`, and
  outputs premultiplied linear HDR RGB paired with effective alpha for
  `PipelineFlags::kPremultipliedAlpha`.

The Billboards shaders in this directory are a separate screen-space,
alpha-blended system without spawn, update, or allocation storage. Do not
interchange them with the additive particle path.
