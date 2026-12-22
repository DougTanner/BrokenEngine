<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:46:51.864Z","dependsOn":[],"tier":2} -->
# Fix three small particle rendering faults

## Context

Three small, independent faults in client particle rendering, confirmed by
reading the code at commit `3f613d874`. A code analysis that changed nothing
found them, so all three are existing debt.

1. **A flipbook style that is still loading is drawn as bright quads.**
   Choosing another "Explosion Flipbook Texture Index" in Tweaks
   (`TweaksScreenParticles.cpp:93`) only requests the new atlas
   (`Graphics.cpp:257-261`), while `GlobalUniforms.cpp:457` selects it at once.
   Until it arrives, its slot holds an opaque white one-layer placeholder
   (`TextureManager.cpp:119-122`). `FlipbookParticlesRender.frag:34-44` samples
   that as full-strength fire and draws a bright quad in place of each live
   explosion. `ParticleManager::RenderGlobal` already works out
   `bFlipbookTextureReady` (`ParticleManager.cpp:152`), but uses it only for the
   lighting draw (line 157), not the visible draw (line 156). The unmet
   requirement is that the visible pass does not draw an unloaded atlas
   placeholder. This is reached only by a live style change in Tweaks while
   explosions are alive: startup waits for the selected atlas.
2. **A Long particle with zero velocity is drawn edge-on.**
   `Engine/Data/Shaders/Particles/AGENTS.md` `## Pipeline Contracts` requires an
   eye-facing quad for zero velocity. `LongParticlesRender.vert:51` instead uses
   the direction to the eye as the quad's length axis. The quad's plane then
   contains the eye, so in perspective all four corners fall on one line and the
   particle disappears. The fallback at lines 64-68 repairs only the width axis.
   The proven route is tuning settings at zero: the four Fighter velocity
   sliders and the Fighter gravity slider all allow zero
   (`ParticleWrappers.h:47-50,52`), and `ExplosionsSpawn.cpp:188-191,217`
   multiplies by them. No default setting is known to reach it.
3. **The barrier before particle update does not cover the update's writes.**
   `RecordParticleUpdatePasses` (`CommandBufferRecordGlobal.cpp:218,221,225`)
   separates the spawn dispatches (lines 48-49) from the update dispatches with
   `BufferBarrier::kComputeRead`, whose destination access is
   `VK_ACCESS_SHADER_READ_BIT` only (`Buffer.cpp:115-118`). Update also writes
   what spawn wrote: the particle fields (`ParticlesUpdate.comp:95-101` after
   `ParticlesSpawn.comp:88`), the allocation words (update line 112, spawn line
   84), and `iMinFreeIndex` (update line 119, spawn line 81). In the Vulkan
   specification, chapter "Synchronization and Cache Control", a barrier's
   second access scope includes only the access types in its destination mask,
   and a write after a write needs a memory dependency. The destination access
   must therefore cover the update pass's writes as well as its reads. No
   visible failure has been observed.

## Design

These are the author's recommendations.

1. Pass zero to the visible flipbook pipeline's `WriteIndirectBuffer` while
   `bFlipbookTextureReady` is false, and `miActiveFlipbookCount` otherwise. Live
   particles keep aging, so the survivors appear once the atlas is ready. This
   reuses the existing test and needs no shader change. It cannot stop the atlas
   from loading, because `DynamicPipelines.cpp:361-363,381-382` leaves loading
   to the style picker.
2. When squared velocity is at or below the existing epsilon test, compute the
   width axis as now, then set the length axis to
   `cross(f3LeftNormal, f3ToEyeNormal)`, as `SquareParticlesRender.vert:56-63`
   does for its up axis. Moving particles keep their present axes.
3. No existing `BufferBarrier` value covers both reads and writes. The two
   particle barriers are the only uses of `kComputeRead`, and both need writes,
   so rename it to `kComputeReadWrite` (the name `TextureLayout` already uses)
   and give it `VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT`, rather
   than adding a fourth value and leaving one unused. The water FFT barrier
   (`CommandBufferRecordMain.cpp:371-377`) already uses this mask between
   compute passes.

## Critical files

- `Engine/Source/Graphics/Managers/ParticleManager.cpp`
- `Engine/Data/Shaders/Particles/LongParticlesRender.vert`
- `Engine/Source/Graphics/Objects/Buffer.h`
- `Engine/Source/Graphics/Objects/Buffer.cpp`
- `Engine/Source/Graphics/Managers/CommandBufferRecordGlobal.cpp`
- `Engine/Data/Shaders/Particles/AGENTS.md`

## In scope

- `ParticleManager::RenderGlobal`: the count passed to the visible flipbook
  pipeline.
- `LongParticlesRender.vert` `main`: the choice of quad axes at zero velocity.
- `BufferBarrier::kComputeRead`: its name, its destination access mask in
  `Buffer::RecordBarriers`, the `BarrierInfo` default, and its two uses in
  `RecordParticleUpdatePasses`.
- `Engine/Data/Shaders/Particles/AGENTS.md` `## Pipeline Contracts`: say that
  the visible flipbook pass also draws nothing while its atlas is unloaded.

## Out of scope

- The flipbook shaders, `SampleFlipbookParticle`, the lighting draw's
  conditions, atlas loading, and flipbook aging and compaction.
- Keeping the old style on screen while the new one loads.
- The look of moving Long particles, including one moving straight along the
  view direction, and any helper shared with the Square vertex shader.
- The other two `BufferBarrier` values, source access masks, pipeline stages,
  and every other barrier.
- Particle timing, storage layouts, and tuning values.

## Acceptance criteria

1. By code reading, the visible flipbook count is zero whenever
   `bFlipbookTextureReady` is false and `miActiveFlipbookCount` otherwise, and
   the lighting count is unchanged.
2. By code reading, at zero velocity both quad axes are unit length,
   perpendicular to each other, and perpendicular to the direction to the eye.
   Above the epsilon both axes are computed as before.
3. By code reading, the barrier between particle spawn and update has shader
   read and shader write destination access for both storage buffers, and
   `BufferBarrier::kComputeRead` no longer exists.
4. The BrokenEngineSandbox client and ModelViewer build, and the changed shader
   exports.
5. The user confirms the first two fixes on screen through
   `.agents/references/visual-verification.md`. In Tweaks, Particles, Flipbook,
   change the texture index to a style not yet used in the session while
   explosions are alive: no bright white quad appears. In Tweaks, Particles,
   Fighter, set Velocity Base, Velocity Spread, Vertical Velocity Base, Vertical
   Velocity Spread, and Gravity to zero in the normal perspective view: fighter
   explosion particles stay visible.

The evidence records no live run of either fault; the steps in criterion 5 come
from the code. Criterion 3 has no visible check.

## Notes

- Tier 2. Trigger: runtime behavior within one subsystem, client rendering.
  There is no simulation, CRC, wire, save, replay, or data layout exposure. The
  barrier orders GPU passes in one command buffer and touches no CPU threading.
