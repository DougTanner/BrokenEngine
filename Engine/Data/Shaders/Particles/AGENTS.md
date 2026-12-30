# Particle Shaders - GPU-Driven Visual Effects

Long and Square particles are GPU-driven with no CPU readback after spawn
upload, sharing spawn and update compute shaders with separate storage, spawn
buffers, and render vertex paths. Flipbook particles are a third client-only
pool whose visible and lighting-deposit passes consume the same instance buffer.
See `ParticleManager`
(`../../../Source/Graphics/Managers/AGENTS.md#particlemanager`) for CPU state
and `BufferManager`
(`../../../Source/Graphics/Managers/AGENTS.md#buffermanager`) for GPU buffer
ownership.

## Pipeline Contracts

- The Long and Square spawn pass runs serially so it can claim free slots
  without atomic allocation. It writes the indirect update and render counts,
  drops excess spawns when the pool is full, and owns reset initialization.
- Long and Square update and render tolerate holes inside the indirect live
  range. Update skips free slots; render emits degenerate geometry for them.
  Keep group-size assumptions paired between spawn's indirect dispatch
  calculation and update's workgroup size.
- Long and Square physics updates XYZ only, preserving Position W=1 and
  Velocity W=0. Terrain collision tests pre-snap height so water deaths are not
  hidden by the terrain bounce.
- All three pools advance by the one time step that
  `ParticleManager::RenderGlobal` computes; `fParticlesDeltaTime`
  (`../ShaderGlobalLayout.h`) documents it.
- Long particles fall back to an eye-facing quad for zero velocity and guard the
  view-parallel width-axis cross product. Square and Flipbook particles switch
  the reference up axis near a vertical view. These are normal top-down-camera
  cases, not optional edge handling.
- Render's color fade copies update's free threshold (`fIntensityEpsilon`) and
  reads the `fSpawnIntensity` that `ParticleManager::Spawn` records; change the
  threshold in both shaders together.
- Long and Square share `ParticlesRender.frag`, whose premultiplied output
  requires `PipelineFlags::kPremultipliedAlpha`. `ParticleLayout::fCover`
  (`../ShaderLayoutsBase.h`) selects whether a particle glows or covers the
  scene; the shader owns the blend, lighting, and smoke scaling of each.
- Square particles must draw before Long particles
  (`CommandBufferRecordMain.cpp`). Particles inside a pool are unsorted.
- Flipbook particles store per-instance state in `FlipbookParticleLayout`
  (`../ShaderLayoutsBase.h`) and read shared style and rendering controls live
  from `GlobalLayout` (`../ShaderGlobalLayout.h`) so Tweaks changes update
  active flipbooks immediately (with lighting controls taking effect on a
  lighting refresh).
- `FlipbookParticlesRender.vert` drives both the main-pass billboard
  (`kiAreaSelectorVisible`) and the lighting-deposit horizontal world-XY quad
  (`kiAreaSelectorLighting`; see the vertex shader for projection). Both
  fragment shaders must share the flipbook `sampler2DArray` catalog
  (`../ShaderLayoutsBase.h`, indexed with `nonuniformEXT()`) and
  `SampleFlipbookParticle` (`../ShaderFunctions.h`).
- Flipbook main rendering omits `PipelineFlags::kDepthTest` (always in front of
  scene geometry, using fragment terrain soft-fade for ground intersection),
  applies `SmokeShadow`, and outputs premultiplied linear HDR RGB paired with
  effective alpha for `PipelineFlags::kPremultipliedAlpha`. Flipbook lighting
  deposit (`FlipbookParticlesLighting.frag`) emits fire-weighted, edge-faded
  EWNS light divided by the picture's `fSizePercent` (see `../AGENTS.md`
  `## Lighting and Vector Invariants` for directional encoding).
  `ParticleManager`
  (`../../../Source/Graphics/Managers/AGENTS.md#particlemanager`) owns when
  either pass draws nothing.

The Billboards shaders in this directory are a separate screen-space,
alpha-blended system without spawn, update, or allocation storage. Do not
interchange them with the Long and Square particle path.
