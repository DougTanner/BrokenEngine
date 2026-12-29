<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T18:44:43.850Z","dependsOn":[],"tier":3} -->
# Foam in the Shape of a Model on the Sea

## Context

A game built on the engine needs foam on the sea in the outline of a model, for
example around a body that rises out of the water. The wanted look is that of
the object shadow, but made of foam. The engine cannot draw it today. Confirmed
from the code:

- **Foam comes only from waves.** `EvaluateFoamSource` in
  `Engine/Data/Shaders/Water/WaterFoam.comp` reads the pressed-together low
  waves and the beach surf. Nothing outside the shader can add foam.
- **The object shadow already draws the right shape.**
  `CommandBufferRecordMain::RecordObjectShadows` draws every model from above
  into a texture, and `ModelShadow.frag` fades the parts that are under water.
- **That texture cannot be the source of the foam.** It holds every model, not
  chosen ones. `ShadowStretchProjection` stretches it away from the sun. It is
  drawn only on some frames (`gbObjectShadowsRefreshFrame`), and it covers a
  different area than the foam.

What the foam already does well can stay. `WaterFoam.comp` keeps the foam from
frame to frame and lets it fade by `gWaterFoamHalfLife`, and
`WaterFoamPresentation.h` gives it its look and its light.

## Design

Every choice below is the author's recommendation.

1. **A foam strength for each model instance.** The game gives a value from 0 to
   1 when it fills an instance. Store it in `ModelLayout::f4Position.w`, which
   is unused, so the layout keeps its size. `FillModelLayout` (`Render.h`) gets
   it as a last parameter that defaults to 0. Today that function stores the
   position's own `W`, which is 1, so it must write the value itself.
   ModelViewer fills the layout by hand and must write 0 too.
2. **Only models that ask are drawn.** `DynamicPipelines` can create a third
   pipeline for a model, beside the visible one and the shadow one, when the
   game asks for it. It uses the same buffer and vertex shaders. The game also
   says whether any instance has a strength above 0 this frame, and otherwise
   the draw count is 0.
3. **The outline texture.** One more texture with the size and format of the
   foam textures, created with them in `CreateWaterFoamTextures`. It is cleared
   and drawn on every frame, right before the foam update, and only while
   `WaterFoamActive()` is true. A new model rendering mode places each vertex
   through `waterFoamAreaToUv`, straight down and without the sun's stretch.
4. **What is drawn.** A new fragment shader writes the instance's strength,
   times how near that point of the surface is to the sea: full at and above sea
   level, and fading to 0 at a set depth, as `ModelShadow.frag` does. Overlaps
   keep the larger value (`PipelineFlags::kMax`). An instance with strength 0
   writes nothing.
5. **How it becomes foam.** After its own update, `WaterFoam.comp` raises the
   coverage of a wet texel to the outline's value when that is higher. From then
   on it is foam like any other: it fades, breaks up, and takes light the same
   way. Raising the coverage, instead of adding to the wave source, keeps the
   strength meaningful. The emission rate is so high that even a weak source
   would soon give full foam.
6. **One setting.** The depth of step 4 becomes a wrapper beside the other foam
   settings in `WaterWrappersBase.h`, with a slider in the Water tab of the
   Tweaks screen.

To let the user judge the look, the working session temporarily gives TestGame's
sinking Battleship wrecks (`BattleshipsRender.cpp`) a strength, and removes that
before landing.

## Critical files

- `Engine/Data/Shaders/Water/WaterFoam.comp`
- `Engine/Data/Shaders/Model/ModelCommon.h`
- `Engine/Data/Shaders/Model/ModelFoam.frag` (new)
- `Engine/Data/Shaders/ShaderLayoutsBase.h`
- `Engine/Data/Shaders/ShaderWaterLayout.h`
- `Engine/Source/Graphics/Render/Render.h`
- `Engine/Source/Graphics/Render/WaterFoamUniforms.cpp`
- `Engine/Source/Graphics/Managers/DynamicPipelines.h`
- `Engine/Source/Graphics/Managers/DynamicPipelines.cpp`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.h`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp`
- `Engine/Source/Graphics/Managers/CommandBufferRecordMain.h`
- `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp`
- `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp`
- `Engine/Source/Graphics/Managers/InstanceManager.cpp`
- `Engine/Source/Ui/WaterWrappersBase.h`
- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenWater.cpp`
- `Projects/ModelViewer/Source/ModelViewerApplication.cpp`
- `Engine/Data/Shaders/Water/AGENTS.md`
- `Engine/Data/Shaders/Model/AGENTS.md`
- `Engine/Source/Graphics/Managers/AGENTS.md`

## In scope

- The meaning of `ModelLayout::f4Position.w`, the new parameter of
  `FillModelLayout`, and the same value in ModelViewer's hand-filled layout.
- In `DynamicPipelines`: the optional third pipeline of a model, its descriptor
  updates and texture requests, and its draw count.
- The new rendering mode in `ModelVertexOutput`, the strength as one more vertex
  output, and `ModelFoam.frag`, with its project membership through
  `/update-vcxproj`.
- The outline texture in `CreateWaterFoamTextures`, its draw before
  `RecordWaterFoam`, and `kVkFormatWaterFoam` in the list of blended formats
  that `InstanceManager` checks.
- The outline sampler and the raised coverage in `WaterFoam.comp`, with the
  descriptor in both foam pipelines.
- The depth setting, its value in the water layout, and its slider.
- The sentences of the listed `AGENTS.md` files that say where foam comes from
  and which passes draw models.

## Out of scope

- Any effect that lands in a game, the temporary one in TestGame included.
- The object shadow, its texture, and its cadence.
- How wave foam and beach foam form, fade, and look.
- Foam from the past for a texel that just came into view: outline foam starts
  there with the next frame, and the wave backfill stays as it is.
- Rings, wakes, and splashes.
  `Documents/Features/Graphics/OceanImpactSplashes.md` and
  `Documents/Plans/Engine/LitCoveringParticles.md` own those ideas.
- Foam at Low water quality, which has none today.

## Risk triggers and invariants

Tier 3, invariant/integration (`.agents/references/risk-tiers.md`): the CPU and
the shaders change the meaning of one shared layout field, add another to the
water layout, and get a new binding.

- Client-only rendering: no simulation, CRC, wire, save, or replay effect.
- With every strength at 0, the picture does not change.
- `f4Position.w` is written by every producer of a `ModelLayout`, and nothing
  reads it as part of a position.
- The outline is drawn with the foam area of the same frame, and before the foam
  update reads it.
- Dry land still gets zero foam, whatever stands above it.
- Pausing the game holds the foam, and turning Water Foam off or choosing Low
  water quality records no outline draw.

## Acceptance criteria

1. DataPacker exports the shaders, and the client and server of every game
   project in the worktree and ModelViewer build in `Debug|x64` with no errors
   or warnings. The TestGame client runs without Vulkan validation messages,
   also after changing Water Foam, water quality, the foam texture multiplier,
   and the window size.
2. By reading: every place that fills a `ModelLayout` writes the strength, and
   on a frame in which no instance foams the outline draw count is 0.
3. The user judges the look with the temporary effect, under
   `.agents/references/visual-verification.md`, at the default zoom and zoomed
   in:
   - white foam lies on the sea in the outline of the wreck and follows it as it
     sinks, right under it at every time of day, not shifted like its shadow;
   - when the wreck is gone, the foam breaks up and fades like the foam of a
     wave, with no pop;
   - panning and zooming do not smear or shift it.
4. Without the temporary effect, TestGame's sea looks as it did before.
5. Report the GPU time of `kGpuTimerWaterFoam` at the user's resolution before
   the change, after it with nothing foaming, and with one wreck foaming.
6. The landed change holds no test effect.
