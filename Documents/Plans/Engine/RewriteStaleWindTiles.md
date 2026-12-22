<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T14:30:15.243Z","dependsOn":[],"tier":2} -->
# Rewrite wind tiles left behind by camera movement

## Context

Old wind velocity can stay in a wind texture at a place the wind has left, and
smoke then samples it as real wind. This breaks
`Engine/Source/Graphics/Render/AGENTS.md` `## Precision and History`, which
requires the smoke and wind spread paths to clear or drain stale tiles. The
effect is visual and client-only: no simulation, CRC, or wire exposure.

Wind alternates between two textures, each with its own occupancy bits:

- A spread writes only the tiles in its active list
  (`Engine/Data/Shaders/Wind/WindSpreadOne.comp:42,66`, and the same in
  `WindSpreadTwo.comp`); every other texel keeps its old value
  (`Engine/Source/Graphics/Managers/RenderTargetTextures.cpp:360-362`).
- `Engine/Data/Shaders/Wind/WindOccupancyDilate.comp:55-76` activates an output
  tile only when the other texture's occupancy has a bit within two tiles of
  that tile's remapped position. It never looks at the bits of the texture about
  to be written.
- `RecordWindSpreadPipeline`
  (`Engine/Source/Graphics/Managers/CommandBufferRecordGlobal.cpp:139-140`)
  then zeroes both occupancy buffers, every frame, so the record of which tiles
  still hold velocity in the texture not written this frame is lost.

Trace for an isolated patch: frame 0 writes texture One at tile `t`. The camera
pans, and frame 1 writes texture Two around the patch's new tile and discards
One's bits. Frame 2 writes One again, but only around the new tile. When the two
shifts together exceed about 2.5 tiles, `t` is not rewritten, and
`SmokeWindSample` (`Engine/Data/Shaders/Smoke/SmokeSpreadCommon.h:2-5`) samples
its old velocity without checking occupancy. The value lasts until later wind
activity covers that tile on a frame that writes the same texture. At a
1920-pixel width and default settings, 2.5 tiles is roughly half a percent of
the visible width, which ordinary pans, camera jumps, and zooms can exceed. The
same gap exists with a still camera when the last wind decays to zero in one
texture while the other still holds a small value.

This was proven by reading the code. The stale texel has not been observed at
runtime, and no reproducing setup is recorded.

Smoke has the same two-texture design without the gap. Its dilate passes also
bind the output texture's own occupancy, atomically clear the tile's bit, and
activate the tile when that bit was set (the `ownOccupancyBuffer` block and
`SmokeOccupancyDilate` in
`Engine/Data/Shaders/Smoke/SmokeOccupancyDilateCommon.h`), and no fill clears
the buffers.

## Design

Recommended: give wind the smoke mechanism. One difference decides the shape:
smoke needs both of its dilates in a refresh, while wind uses one per frame. If
both wind dilates kept running, the unused one would consume the bits its
texture still needs, and the used one is reading those same bits as its source.
So only the dilate for the texture being written may run.

1. In `WindOccupancyDilate.comp`, add the destination occupancy buffer at
   binding 3 and start `bActive` from an atomic read-and-clear of this tile's
   own bit, as `SmokeOccupancyDilate` in `SmokeOccupancyDilateCommon.h` does.
   Keep the neighbor scan. The own bit uses the output tile index with no remap,
   because it describes texture storage, not a world position.
2. In `PipelineManager.cpp`, bind that buffer for both wind dilate pipelines
   (A: occupancy 0, B: occupancy 1) and add `kIndirectHostVisible`.
3. In `RenderWindGlobal`, after `giWindTextureIndex` flips, write each dilate's
   dispatch with `WriteIndirectComputeBuffer`: the full group count for the
   variant being written (A for index 0, B for index 1) and zero groups for the
   other. This is how `WriteSmokeDilateDispatch` skips smoke, and it suits
   command buffers that are recorded once.
4. In `RecordWindSpreadPipeline`, record both dilates with
   `RecordComputeIndirect`, and remove the two occupancy fills, their barrier
   array, and the CPU group count. Change the two occupancy entries of the
   dilate barrier to compute read/write to compute read/write, and drop the
   transfer stage from it.

The unused variant's active list stays at its per-frame reset, so its spread
dispatches nothing, and its occupancy bits survive until its next write.
`ClearWindTextures` still zeroes textures and occupancy together.

## Critical files

- `Engine/Data/Shaders/Wind/WindOccupancyDilate.comp`
- `Engine/Source/Graphics/Managers/PipelineManager.cpp`
- `Engine/Source/Graphics/Managers/CommandBufferRecordGlobal.cpp`
- `Engine/Source/Graphics/Render/WindUniforms.cpp`
- `Engine/Data/Shaders/Wind/AGENTS.md`
- `Engine/Source/Graphics/Managers/AGENTS.md`

## In scope

- `main` and the storage bindings of `WindOccupancyDilate.comp`.
- `WindOccupancyPipelineDescription`, its two entries, and its creation loop.
- The dilate, occupancy-clear, and barrier regions of
  `RecordWindSpreadPipeline`.
- The two dilate dispatch writes in `RenderWindGlobal`.
- The sentences on wind occupancy in the two `AGENTS.md` files:
  `## Sparse Dispatch Invariants` for wind, and the `BufferManager` bullet that
  says wind resets its occupancy with a fill.

## Out of scope

- The `1e-10f` occupancy cutoff in `WindSpreadOne.comp` and
  `WindSpreadTwo.comp`. It leaves only velocities of at most `1e-5` unmarked,
  and smoke ignores wind below `1e-3` (`SmokeSpreadCommon.h`, `fHasWind`), so no
  visible effect is established.
- The spread shaders, including their texture-index guards.
- The dilate radius, tile size, wind tuning, and buffer or texture creation.
- Every smoke shader and pipeline, and sharing dilate code between smoke and
  wind.

## Acceptance criteria

- Each frame, only the dilate for the texture being written dispatches. It
  activates every tile whose own bit was set and clears that bit, and the other
  texture's bits are unchanged by dilation and spread. This holds for both
  textures.
- No per-frame fill of the wind occupancy buffers remains, and Vulkan validation
  reports no new synchronization or descriptor error.
- The shader export and the client build succeed.
- Visual before and after through `.agents/references/visual-verification.md`:
  create one isolated wind patch near smoke, such as a single explosion, then
  pan and zoom quickly while it is alive, and again after stopping. After the
  change, smoke is not pushed where the patch used to be, and wind-driven smoke
  is not cut off at tile edges. Raising `Wind To Smoke Strength` and
  `Wind Smoke Advection` in the Smoke section of Tweaks makes leftover wind
  easier to see. If the "before" run shows no leftover, report that; the
  criteria above still decide the fix.
- Pausing during a wind patch and resuming leaves the patch intact.

## Notes

- Tier 2, trigger: scoped runtime behavior in one subsystem, the client
  renderer. No shared CPU/GLSL layout, simulation, CRC, wire, save, or replay
  exposure.
- The cost is one extra visit to each tile the wind has left. No GPU time was
  measured.
