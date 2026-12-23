<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:23:39.167Z","dependsOn":[],"tier":2} -->
# Keep the wind mapping when only smoke is cleared

## Context

Wind has no world rectangle of its own. Its dilate and spread shaders
(`WindOccupancyDilate.comp`, `WindSpreadOne.comp`, and `WindSpreadTwo.comp`
under `Engine/Data/Shaders/Wind/`) find the old wind texture through
`f4SmokeUvToPreviousUv`, which `PublishSmoke` composes from the current and
previous rectangles. The previous rectangle must therefore say where the old
wind texture lies in the world, as `Engine/Data/Shaders/Wind/AGENTS.md`
`## Sparse Dispatch Invariants` requires.

The clear exit of `RenderSmokeGlobal`
(`Engine/Source/Graphics/Render/SmokeUniforms.cpp:125-137`) breaks this. It
publishes the current rectangle as both current and previous (line 129), then
overwrites the held one. Smoke does not care, because its textures are cleared.
Wind often survives the clear, so its old contents are treated as if they
already covered the new rectangle, and the velocity moves or stretches in the
world whenever the two rectangles differ.

One reachable case is changing Camera Tilt or Field of View:

- `Engine/Source/Graphics/Graphics.cpp:720-721` rebuilds pipelines and foam
  textures only. Wind textures are recreated only with `kSmokeTextures`
  (`Graphics.cpp:807-811`).
- The pipeline rebuild calls `BufferManager::CreateSmokeHierarchicalBuffers`,
  which sets `gbSmokeClear` (`Managers/BufferManager.cpp:555`).
- The same setting changes the camera's ground footprint, and the held rectangle
  can also be several frames old under the smoke cadence.

Severity is low. Only wind still alive at that moment is affected, until it
decays, and it shows only where it later pushes smoke. This was proven by
reading the code; it has not been observed at runtime, and no reproducing setup
is recorded.

## Design

Recommended: in the clear exit, publish the held rectangle, already shifted to
the current camera cell at line 115, as the previous one. On first use there is
no held rectangle and its extents are zero, which would divide by zero in
`PublishSmoke`, so publish the current rectangle as both in that case, as today.
The held rectangle still becomes the current one afterwards. When wind was
cleared too, the mapping has no effect because the wind textures are empty, so
no wind-specific condition is needed.

## Critical files

- `Engine/Source/Graphics/Render/SmokeUniforms.cpp`

## In scope

- The previous rectangle published by the `gbSmokeClear` exit of
  `RenderSmokeGlobal`, its first-use case, and the comment on
  `sf4PreviousSmokeArea` that describes first use.

## Out of scope

- The disabled, skipped, and refresh exits, the smoke clear draw counts, the
  step count, the dilate dispatch, and the smoke cadence.
- When wind textures are cleared or recreated, and every shader.
- `RewriteStaleWindTiles.md`, which fixes which wind tiles are rewritten. It
  does not correct the rectangle, and both can land in any order.
- The finished smoke products `RenderSmokeGlobal` and `PublishSmokeStep`
  publish for the smoke spread shaders. They do not depend on the rectangle.

## Acceptance criteria

- On a smoke clear with a held rectangle, `f4PreviousSmokeArea` is that
  rectangle in the current camera cell's frame, `f4SmokeArea` is the current
  rectangle, and `f4SmokeUvToPreviousUv` maps from the current one to the held
  one.
- On first use, both rectangles are the current one and `f4SmokeUvToPreviousUv`
  is the identity.
- Clear draw counts, step count, dilate dispatch, and the frame counter reset
  are unchanged on the clear exit.
- The client builds.

## Notes

- Tier 2, trigger: scoped runtime behavior in the client renderer. No
  simulation, CRC, wire, save, or shader layout exposure.
