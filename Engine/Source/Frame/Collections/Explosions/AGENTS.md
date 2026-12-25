# Explosions - Composite Effects

Explosions coordinate puffs, smoke trails, wind radials, and flipbook and GPU
particles. The collection is client-only visual state (`../../AGENTS.md`
`## Simulation and Visual State`).

## Invariants

- `Spawn` draws only from the `common::RandomEngine` its caller passes, which
  the caller seeds from one `Uuid::GenerateVisual` mint per explosion.
- Explosion state lives in Interpolate; the paired PostRender collection holds
  only the standard lifecycle column and hosts phase operations and the public
  spawn API.
- Every Interpolate column is fixed at spawn except the `pTrails[]` child
  handles, which clear as their trails expire. The default full-member copy
  in `AllocateAndCopyMembers()` carries all of them, and `Update` writes
  none.
- Tuning values are game content: the engine reads the game's tuning wrapper
  globals directly and stores their addresses in controller scale arrays. These
  reads and controller registrations are client-only; the server never reads the
  wrappers. Flipbook tuning wrappers live in
  `Engine/Source/Ui/ExplosionWrappersBase.h` (`engine::`) instead so
  `GlobalUniforms.cpp` (compiled by every client program, including ModelViewer)
  publishes them live into `GlobalLayout` each frame and games share one
  definition.
- Primary explosions spawn one flipbook particle via
  `ParticleManager::SpawnFlipbook` for both the visible fireball and its
  lighting deposit; explosions spawn no point lights.
- Only `Spawn` applies the trail duration tuning, so a tuning change reaches
  only later explosions. Trail head speed is only roughly constant across
  duration tunings, because the duration tuning does not scale `fTrailStart`.
- `SpawnInfo::fSizeScale` multiplies every length of an explosion except spark
  width, and trail intensity with them. The row keeps it in `pfSizeScales` for
  the trail gravity `Update` reads from the type every tick.
- `Spawn` zeroes the whole Interpolate row before filling it, so an unused trail
  slot, which `OwnedHandles()` includes, never holds the handle of the row that
  used that storage before. An explosion marks its row `kDestroy` once its last
  trail ends.
- Expiry compares whole nanoseconds: the trail cleanup converts each trail end
  once with `common::FloatSecondsToNanoseconds` and the row destruction reuses
  those values, so cleanup and destruction agree on every row; the
  expired-trail sync converts its own trail end the same way.
