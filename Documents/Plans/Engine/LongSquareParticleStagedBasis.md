<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T02:46:36.097Z","dependsOn":[],"tier":2} -->
# Rebase Staged Long and Square GPU Particles After Skipped Frames

## Context

In `Engine/Source/GameBase.cpp:800`, `GameBase::Render` calls
`mRenderInterpolation.UpdateRenderInterpolation`, which can advance
`gpCamera->mBasisCoordinate` to a new hex cell. Immediately afterward,
`GameBase::Render` can skip `RenderGlobal` when `HandleDeferredSwapchain()`
returns true (`Engine/Source/GameBase.cpp:802-809`). That skip path calls
`gpParticleManager->DiscardStagedSpawns()` without advancing
`sRetainedAreaBasis` inside `ParticleManager::RenderGlobal`
(`Engine/Source/Graphics/Managers/ParticleManager.cpp:86-89`) and without
setting `mbReset`.

`HandleDeferredSwapchain()` also returns true on the iteration that
successfully recreates the swapchain (`Engine/Source/GameBase.cpp:721-729,769`),
so `GameBase::Render` discards that iteration's spawns at
`Engine/Source/GameBase.cpp:802-805` and still skips `RenderGlobal`. After that
final discard and before the first resumed `RenderGlobal` call — while
`sRetainedAreaBasis` still names the old cell — a tick runs and callers such as
`Engine/Source/Frame/Collections/Explosions/ExplosionsSpawn.cpp:170,210-225`
rebase new Long/Square particle positions into the updated
`gpCamera->mBasisCoordinate` and stage them via `ParticleManager::Spawn`
(`Engine/Source/Graphics/Managers/ParticleManager.cpp:17-43`) into
`mLongParticlesSpawnLayout` or `mSquareParticlesSpawnLayout`, which store only
`shaders::ParticleLayout` with no recorded spawn basis coordinate.

When rendering resumes, `ParticleManager::RenderGlobal`
(`Engine/Source/Graphics/Managers/ParticleManager.cpp:76-89`) copies those
staged spawns verbatim into the mapped GPU spawn buffers and then advances
`sRetainedAreaBasis` from the last rendered cell to the current cell, writing
the non-zero `f2Shift` into `rGlobalLayout.f2ParticlesBasisShift`. On the GPU,
`Engine/Data/Shaders/Particles/ParticlesSpawn.comp:88` inserts the newly staged
spawns into `particles.pParticles`, and
`Engine/Data/Shaders/Particles/ParticlesUpdate.comp:50` adds
`globalLayout.f2ParticlesBasisShift` to every allocated slot — shifting the
newly spawned particles by a full cell even though they were already expressed
in the current camera cell.

This defect predates the flipbook explosion lighting change, which fixed the
same skipped-frame basis mismatch for `StagedFlipbookParticle`
(`Engine/Source/Graphics/Managers/ParticleManager.h:32-36`,
`Engine/Source/Graphics/Managers/ParticleManager.cpp:128-140`) while keeping
the Long and Square GPU particle pools explicitly out of scope.

## Design

Record each staged Long/Square particle's spawn-time `GridCoord` on the CPU and
pre-compensate its staged position in CPU staging memory inside
`ParticleManager::RenderGlobal` before copying to the write-only mapped GPU
spawn buffer, keeping `ParticleManager::Spawn`'s signature,
`shaders::ParticlesSpawnLayout`, `ParticlesSpawn.comp`, and
`ParticlesUpdate.comp` unchanged:

1. In `Engine/Source/Graphics/Managers/ParticleManager.h`, add parallel
   fixed-size `GridCoord` arrays
   (`mpLongParticlesSpawnBasis[shaders::kiMaxParticlesSpawn]` and
   `mpSquareParticlesSpawnBasis[shaders::kiMaxParticlesSpawn]`) beside
   `mLongParticlesSpawnLayout` and `mSquareParticlesSpawnLayout` to store each
   staged particle's spawn-time `GridCoord` (matching `StagedFlipbookParticle`)
   without changing GPU buffer layouts or `ParticleManager::Spawn`'s signature.
2. In `ParticleManager::Spawn`, select the matching parallel `GridCoord` array
   for `rParticlesSpawnLayout` (`&rParticlesSpawnLayout ==
   &gpParticleManager->mLongParticlesSpawnLayout` vs.
   `mSquareParticlesSpawnLayout`, asserting one matches) and record
   `engine::gpCamera->mBasisCoordinate` at `rParticlesSpawnLayout.iCount` under
   the existing `mSpawnMutex` lock alongside the staged `ParticleLayout`.
3. In `ParticleManager::RenderGlobal`, advance `sRetainedAreaBasis` to compute
   `f2Shift` before uploading staged Long and Square spawns. For each staged
   Long and Square spawn, compute `f2StagedShift` from `MakeRenderBasis` between
   its recorded `GridCoord` and `gpCamera->mBasisCoordinate` (`f2Offset`), and
   add `f2StagedShift - f2Shift` to `f4Position.x` and `f4Position.y` in the CPU
   staging array (`mLongParticlesSpawnLayout.pParticles` /
   `mSquareParticlesSpawnLayout.pParticles`) before copying the populated range
   once into the write-only mapped GPU spawn buffer (never reading mapped GPU
   memory, per `Engine/Source/Graphics/Render/AGENTS.md`).
   - When the spawn was staged in the previous rendered cell (normal frame),
     `f2StagedShift == f2Shift`, so the CPU adjustment is `0.0f` and
     `ParticlesUpdate.comp:50` moves the particle into the current cell as
     before.
   - When the spawn was staged in the current cell after a skipped frame (or in
     any other cell), `ParticlesUpdate.comp:50` adds `f2Shift` to
     `f4Position + (f2StagedShift - f2Shift)`, landing the particle in the
     current camera cell without disturbing live GPU particles that still
     require `f2Shift`.
4. Keep `ParticleManager::DiscardStagedSpawns` clearing the Long and Square
   staged counts, and update the stale comment in
   `ParticleManager::RenderGlobal` (`ParticleManager.cpp:84-85`) and
   `Engine/Source/Graphics/Managers/AGENTS.md` `### ParticleManager` to reflect
   that staged Long/Square spawns record their spawn-time basis.

## Critical files

- `Engine/Source/Graphics/Managers/ParticleManager.h`
- `Engine/Source/Graphics/Managers/ParticleManager.cpp`
- `Engine/Source/Graphics/Managers/AGENTS.md`

## In scope

- Recording `gpCamera->mBasisCoordinate` in parallel `GridCoord` arrays for
  staged Long and Square particles in `ParticleManager::Spawn`
  (`Engine/Source/Graphics/Managers/ParticleManager.h`,
  `Engine/Source/Graphics/Managers/ParticleManager.cpp`).
- Reordering `sRetainedAreaBasis.Advance` and rebasing staged Long and Square
  spawns in CPU staging memory against `f2Shift` before uploading to the
  write-only mapped GPU spawn buffers in `ParticleManager::RenderGlobal`.
- Keeping `ParticleManager::DiscardStagedSpawns` consistent with the staged
  counts and updating `Engine/Source/Graphics/Managers/AGENTS.md`
  `### ParticleManager` and local comments in `ParticleManager.cpp` to match the
  new staging contract.

## Out of scope

- Flipbook particle staging, update, lighting, or shaders (already rebased per
  staged basis).
- `ParticleManager::Spawn` call sites (such as `ExplosionsSpawn.cpp`) and
  signature changes.
- `ParticlesSpawn.comp`, `ParticlesUpdate.comp`, `ParticlesRender.*`, and
  `shaders::ParticlesSpawnLayout` / `shaders::ParticleLayout` GPU layouts.
- `GameBase::Render` skipped-frame flow, `RetainedAreaBasis` itself, or other
  retained visual effects (smoke, water foam, object shadows, wind trails).
- Simulation, PostRender/CRC state, wire/protocol, or save/replay formats.

## Acceptance criteria

- Code inspection confirms every staged Long and Square particle records
  `gpCamera->mBasisCoordinate` under `mSpawnMutex` in `ParticleManager::Spawn`,
  and `ParticleManager::RenderGlobal` rebases each staged particle in CPU
  staging memory before copying once to the write-only mapped GPU spawn buffer
  (never reading mapped GPU memory) so that after `ParticlesUpdate.comp:50`
  applies `globalLayout.f2ParticlesBasisShift`, its position is in the current
  `gpCamera->mBasisCoordinate` cell both on normal camera-cell transitions and
  after a skipped `RenderGlobal` frame (deferred swapchain) while existing live
  GPU particles still receive `f2Shift`.
- Client builds (`BrokenEngineSandbox` Release|x64 and `ModelViewer`
  Release|x64, plus `BrokenEngineSandboxServer` Release|x64 if shared headers
  are touched) compile cleanly with zero warnings/errors.
- No automated visual harness check is required. Because
  `ParticlesSpawn.comp:104` and `ParticlesUpdate.comp:81,108` apply elapsed time
  across the render gap to newly staged particles, a long gap can expire a
  correctly rebased particle before it draws, so verification must not rely
  solely on visual absence; any visual check follows
  `.agents/references/visual-verification.md`.

## Notes

- Risk tier: Tier 2 (scoped behavior — client-only `ParticleManager` visual
  rendering behavior within one subsystem; no determinism/CRC, wire/protocol,
  serialization or data layout, save/replay, threading model, or trust-boundary
  change).
- Affinity: all touched `ParticleManager` files are whole-file `BT_CLIENT`.
- Threading: `ParticleManager::Spawn` already synchronizes under `mSpawnMutex`
  during joined frame-tick work, and `RenderGlobal` runs after the worker join.
- Allocation: fixed-size inline arrays inside `ParticleManager` (zero main-loop
  heap allocations).
- Shaders / `.pack` / `kiVersion`: unchanged; no DataPacker export required.
