<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:23:43.815Z","dependsOn":[],"tier":2} -->
# Clean up five small spots in the render uniform code

## Context

Five small, independent problems in `Engine/Source/Graphics/Render/`, all
confirmed by reading the code. None has a visible effect today, and this Plan
claims no visual or speed improvement.

1. FFT wave origins use a different reciprocal than the shaders.
   `PopulateWaterFft` (`WaterFftUniforms.cpp:172-175`) reduces the camera
   origins with a `double` reciprocal of the patch size but publishes its
   `float` rounding, which `WaterDisplacement.comp:224` and `Water.frag:77`
   multiply by. `Engine/Source/Graphics/Render/AGENTS.md`
   `## Precision and History` requires each reduction to use the exact published
   float. The error is tiny: at the default patch sizes the computed origin
   offset is under half a millimeter at 10 km.
2. `PopulateWaves` at Low water quality (`WaterMainUniforms.cpp:135-145`) and
   `ClearWaterMain` (`WaterMainUniforms.cpp:214-227`) each list the same ten
   zeroed wave fields and the same `WriteZeroWaterFftDispatches` call, so a new
   wave field must be added twice.
3. `PopulateWaterReducedUv` (`WaterUniforms.cpp:103-148`) writes the same
   normal-map scroll integration three times, once per band, with six separate
   accumulators and six pin resets.
4. `PopulateWaterFoam` (`WaterFoamUniforms.cpp:21,42,171`) keeps
   `sbPreviousBeachEnabled`, which adds nothing.
   `sbHistoryMayContainBeachFoam` is set only on an initialized frame with beach
   waves enabled. The first disabled frame after that resets and clears it, and
   inactive foam clears it too. So whenever it is true, the previous
   publication was initialized and had beach waves enabled.
5. `WorldSizedTexelArea` (`Render.h:71-78`) returns `fWorldTexelY` and
   `fFullHeight`, which nothing reads. Its two callers, in
   `LightingUniforms.cpp` and `ShadowUniforms.cpp`, use only the other fields.

## Design

Recommended corrections:

1. Round the reciprocal to `float` once, publish it, and use that value promoted
   to `double` in both origin reductions. Keep the `double` reciprocal for the
   spectrum cutoffs and `pfWaterFftCascadeDeltaK`.
2. Move the ten assignments and the FFT reset into one file-local helper called
   from both places. Quad dimensions, water draw, displacement, and foam
   dispatches stay in the callers, because Low keeps drawing the mesh.
3. Write the per-band integration once inside `PopulateWaterReducedUv` and use
   it for the three bands, each with its own pair of `double` accumulators.
4. Remove `sbPreviousBeachEnabled`, and make the beach reset depend only on
   beach waves being disabled while `sbHistoryMayContainBeachFoam` is set.
   `sbInitialized` stays for the other resets.
5. Remove the two members and their initializers. The local variables stay,
   because they build `f4Area`.

## Critical files

- `Engine/Source/Graphics/Render/WaterFftUniforms.cpp`
- `Engine/Source/Graphics/Render/WaterMainUniforms.cpp`
- `Engine/Source/Graphics/Render/WaterUniforms.cpp`
- `Engine/Source/Graphics/Render/WaterFoamUniforms.cpp`
- `Engine/Source/Graphics/Render/Render.h`

## In scope

- The origin and inverse length publication in `PopulateWaterFft`.
- The Low branch of `PopulateWaves`, `ClearWaterMain`, and one new file-local
  helper beside them.
- The normal-map scroll accumulators, integration, and pin reset in
  `PopulateWaterReducedUv`, and the reads of those values below them.
- `sbPreviousBeachEnabled` and `bBeachDisabledEdge` in `PopulateWaterFoam`.
- `WorldSizedTexelArea` and the return value of `ComputeWorldSizedTexelArea`.

## Out of scope

- Shaders, shared layouts, wave and foam tuning, and any other cleanup in these
  files.
- The conditions that set `sbHistoryMayContainBeachFoam`.
- The normal-map origin reductions and the published rotation matrices.

## Acceptance criteria

- Both FFT origin reductions use the exact published float reciprocal, and the
  spectrum cutoffs and delta-K values are computed as before.
- Low water quality and `ClearWaterMain` publish the same values and dispatches
  as before, with the shared fields listed once.
- The scroll integration appears once. It still takes one clock step per call,
  keeps `float` rotation and `double` scroll trigonometry, wraps modulo 10, and
  resets every accumulator while graphics are pinned.
- Retained foam resets on the same frames as before.
- No reader of the removed members or flag remains, and the client and
  ModelViewer build.

## Notes

- Tier 2, trigger: item 1 changes published rendering values within one client
  subsystem; the other items keep behavior. No simulation, CRC, wire, save, or
  shader layout exposure.
