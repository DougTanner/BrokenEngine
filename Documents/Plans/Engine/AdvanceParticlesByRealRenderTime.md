<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:46:56.068Z","dependsOn":[],"tier":3} -->
# Advance GPU particles by the real render time

## Context

Two problems in the storage and compute shaders shared by the Long and Square
particle pools, confirmed by reading the code at commit `3f613d874`. A code
analysis that changed nothing found them, so both are existing debt.

1. **Particles skip or jump frames in an old world.** The render clock is a
   `double` built from the world tick (`GameBase.cpp:792-793`), but
   `GlobalUniforms.cpp:407-408` narrows it to `float` before
   `ParticlesSpawn.comp:103-105` subtracts the previous frame's value. The
   difference is only as fine as a `float` of the world's age:

   | World age | Step between `float` values | Effect |
   |---|---|---|
   | 65,536 s (18.2 h) | 7.8125 ms | at 120 Hz, steps of 7.8 or 15.6 ms |
   | 131,072 s (36.4 h) | 15.625 ms | at 120 Hz, some frames do not advance |
   | 262,144 s (72.8 h) | 31.25 ms | at 60 Hz, some frames do not advance |

   The age is the world tick, not time since launch: loading a grid save
   (`GridSave.cpp:148-150`) and joining a server
   (`ClientSessionRuntime.cpp:548-550`) both restore it, so joining an old world
   shows the problem at once. The unmet requirement is that particles advance by
   the real elapsed render time however old the world is. The step sizes are
   arithmetic; no live run has measured the visible effect.

   Flipbook particles do not have the problem. `ParticleManager.cpp:102-103`
   subtracts in `double` and narrows only the difference.
2. **A second allocation format that nothing can select.**
   `ShaderLayoutsBase.h:418` always defines `ENABLE_32_BIT_BOOL`, and no C++
   source, shader, project, or shader export option undefines it. The `#else`
   side, one `uint16_t` per particle, is never compiled, yet nine conditionals
   keep it: `ShaderLayoutsBase.h:429`, `ParticlesSpawn.comp:45,75,83,111`,
   `ParticlesUpdate.comp:30,110`, `LongParticlesRender.vert:34`, and
   `SquareParticlesRender.vert:34`. Two comments exist only to explain the
   unused side. Root `AGENTS.md` `## Directives` (KISS, YAGNI) asks for one
   current format without speculative configuration.

They share one Plan because both change `ParticlesLayout` and the same spawn and
update shaders.

## Design

These are the author's recommendations.

1. Use the flipbook calculation for all three pools. In
   `ParticleManager::RenderGlobal`, compute the difference once, in `double`,
   clamped at zero and zero on a reset, then narrow it to `float`.
   - Publish it as `GlobalLayout::fParticlesDeltaTime`, beside
     `f2ParticlesBasisShift`, and delete `GlobalLayout::fElapsedTime`, which
     only `ParticlesSpawn.comp` reads. `RenderGlobal` runs after
     `RenderFrameGlobal` and before the submit (`Graphics.cpp:335-340`), and
     already writes `f2ParticlesBasisShift` the same way.
   - Read it directly in `ParticlesUpdate.comp`, and delete `fLastUpdateTime`
     and `fDeltaTime` from `ParticlesLayout` with the code in
     `ParticlesSpawn.comp` that fills them.
   - Rename `mLastFlipbookUpdateTime` to `mLastUpdateTime`, because it then
     serves every pool.
   - Keep the CPU local `fElapsedTime` in `RenderFrameGlobal`, which the smoke
     offsets use. Reword the three comments at `ShaderGlobalLayout.h:125-127`
     that name it so they do not point at a deleted member.
2. Delete the `ENABLE_32_BIT_BOOL` define, the nine conditionals, their unused
   sides, and the two comments at `ParticlesSpawn.comp:48` and
   `ParticlesUpdate.comp:114`. Keep `puiAllocated` and every operation on it
   exactly as it is, including the atomic clear in update and its comment.

## Critical files

- `Engine/Source/Graphics/Managers/ParticleManager.cpp`
- `Engine/Source/Graphics/Managers/ParticleManager.h`
- `Engine/Source/Graphics/Render/GlobalUniforms.cpp`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Data/Shaders/ShaderLayoutsBase.h`
- `Engine/Data/Shaders/Particles/ParticlesSpawn.comp`
- `Engine/Data/Shaders/Particles/ParticlesUpdate.comp`
- `Engine/Data/Shaders/Particles/LongParticlesRender.vert`
- `Engine/Data/Shaders/Particles/SquareParticlesRender.vert`

## In scope

- `ParticleManager::RenderGlobal`: where the time difference is computed and
  published, and the member `mLastFlipbookUpdateTime`.
- `RenderFrameGlobal`: the write of `rGlobalLayout.fElapsedTime` only.
- `GlobalLayout`: remove `fElapsedTime`, add `fParticlesDeltaTime`, and correct
  the three smoke offset comments.
- `ParticlesLayout`: remove `fLastUpdateTime`, `fDeltaTime`, and the unused
  allocation member, and remove the `ENABLE_32_BIT_BOOL` define.
- `ParticlesSpawn.comp`: the timing code and the conditionals.
- `ParticlesUpdate.comp`: the source of `fDeltaTime` and the conditionals.
- `LongParticlesRender.vert` and `SquareParticlesRender.vert`: the conditional
  around the allocation test.

## Out of scope

- The smoke time offsets, which keep using the narrowed time.
- The render clock, pausing, time scaling, and reset conditions.
- Motion, decay, collision, and free-slot rules, and all tuning values.
- The order and atomicity of reads and writes of the allocation words.
- The `globalUniform` block in `ParticlesSpawn.comp` and its entry in
  `PipelineManager.cpp:410`. Spawn no longer reads the block, but Set 0 is bound
  for every pipeline, so leaving the declaration changes nothing.
- Barriers, the zero-velocity quad, and the flipbook draw counts.

## Acceptance criteria

1. By code reading, all three pools advance by one difference, subtracted in
   `double`, never negative, and zero on a reset. No shader subtracts absolute
   times.
2. `GlobalLayout::fElapsedTime`, `ParticlesLayout::fLastUpdateTime`,
   `ParticlesLayout::fDeltaTime`, `pbAllocated`, and `ENABLE_32_BIT_BOOL` no
   longer appear in any C++ source, header, or shader.
3. The diff leaves every `puiAllocated` operation unchanged.
4. The BrokenEngineSandbox client and ModelViewer build, and every shader
   exports.
5. The user confirms through `.agents/references/visual-verification.md` that
   explosion particles in a new world move, fade, and disappear as before.

The supplied evidence records no setup for reproducing an old world live, so
criterion 1 rests on code reading and the arithmetic above.

## Notes

- Tier 3. Trigger: data layout, because the shared CPU and shader structures
  `GlobalLayout` and `ParticlesLayout` change. Both exist only in GPU memory for
  the life of the client, so no save, wire, replay, or CRC format changes.
- Both layout headers are shared through `ShaderLayouts.h`, so the next export
  rebuilds every shader that includes it.
- Sample code in `Documents/Features/Graphics/HeatDistortionAndShockwave.md:99`
  reads `globalLayout.fElapsedTime`. It is a saved idea, not current code, and
  will need its own time value if it is ever built.
