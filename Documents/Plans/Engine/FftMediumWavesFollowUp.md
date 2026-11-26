<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-30T04:02:05.628Z","dependsOn":[]} -->
# FFT Medium Waves Follow-Up

## Context

The user directed landing the FFT medium-wave change onto `main` immediately and
carrying over the remaining non-blocking items into a new executable Plan. Five
items remain from the final review rounds and deferred cleanup:

1. **Offset 16x foam zoom-out mip selection (`GLSL008`)**: During an offset
   zoom-out bucket transition, a map zoom can skip four buckets before the
   overlay becomes opaque. `PopulateWaterFoam` in
   `Engine/Source/Graphics/Render/WaterUniforms.cpp:354` selects
   `iHistoryMip = std::clamp(iTargetMip - 2, 0, iMipLevels - 1)`, which picks
   mip 1 for offset 16x zoom-outs. In `Engine/Data/Shaders/Water/WaterFoam.comp`
   line 98, `texelFetch(historyTextureSampler, ivec2(iX, iY), iMip)` then
   averages partial mip-1 blocks: for a footprint of `[3, 19)` on both axes, a
   unit texel at `(2, 2)` contributes `1/1024` where its overlap with the new
   footprint is zero.
2. **Zero effective FFT cascade amplitude (`GLSL011`)**: Setting
   `gWaterMediumAmplitudeScale` (`Water Medium Amplitude Scale`) to `0`, or
   setting all three cascade weights (`gWaterMediumCascadeZeroWeight`,
   `gWaterMediumCascadeOneWeight`, `gWaterMediumCascadeTwoWeight`) to `0`,
   multiplies every cascade's displacement and derivative output to zero in
   `Engine/Data/Shaders/Water/WaterFftMerge.comp:36-37`. However,
   `WaterMediumAmplitudeFade` (`Engine/Source/Graphics/Render/WaterUniforms.cpp`
   line 37) and `LightingUniforms.cpp:222-227` check only the camera-framing
   fade, so `LightingUniforms.cpp` can still publish
   `fWaterMediumNormalBlend == 1.0f` and `Engine/Data/Shaders/Water/Water.frag`
   line 115 then skips sampling enabled normal maps and blends in a flat FFT
   normal.
3. **Redundant shader clamp on Directional Spread (`GLSL012`)**:
   `PopulateWaterFft` in `Engine/Source/Graphics/Render/WaterUniforms.cpp:657`
   clamps `gWaterMediumDirectionalSpread` to `[0.0f, 1.0f]` before publishing
   `rMainLayout.fWaterFftDirectionalSpread` at line 671.
   `Engine/Data/Shaders/Water/WaterFftSpectrum.comp:95` repeats
   `clamp(mainLayout.fWaterFftDirectionalSpread, 0.0f, 1.0f)`.
4. **Deferred documentation and comment cleanup**: `/update-claude-docs` across
   the modified water and UI subsystem `AGENTS.md` files and `/comment-review`
   over the FFT shaders and modified water C++ files were deferred at landing.
5. **Cohesive split candidate**: Round 2 code review noted
   `Engine/Source/Graphics/Render/WaterUniforms.cpp` at `11,116/10,000`
   `bt-token-v1` (FFT spectrum caching and dispatch publication).

## Design

- **Item 1 (`GLSL008`)**: Recommended approach — in `PopulateWaterFoam`
  (`Engine/Source/Graphics/Render/WaterUniforms.cpp:351-358`), use mip 0
  (`iHistoryMip = 0`) whenever an offset zoom-out produces partial mip blocks
  (including offset 16x transitions) so `WaterFoam.comp:92-101` integrates over
  exact mip-0 texels and outside texels contribute `0` instead of `1/1024`.
- **Item 2 (`GLSL011`)**: Recommended approach — include effective cascade
  amplitude (`gWaterMediumAmplitudeScale > 0.0f` and at least one cascade weight
  `> 0.0f`) in the shared FFT activation predicate consumed by both
  `WaterUniforms.cpp` (`WaterMediumAmplitudeFade` / `PopulateWaterFft`) and
  `LightingUniforms.cpp:222-227`. When effective FFT amplitude is zero, publish
  zero FFT dispatches, `fWaterMediumAmplitudeScale = 0.0f`, and
  `fWaterMediumNormalBlend = 0.0f` so `Water.frag:115` continues sampling
  enabled normal maps.
- **Item 3 (`GLSL012`)**: Recommended approach — in
  `Engine/Data/Shaders/Water/WaterFftSpectrum.comp:95`, pass
  `mainLayout.fWaterFftDirectionalSpread` directly to `mix(fDirectional,
  fIsotropic, ...)` without the redundant `clamp`.
- **Item 4 (Docs and comments)**: Run `/update-claude-docs` over
  `Engine/Source/Graphics/Render/AGENTS.md`,
  `Engine/Source/Graphics/Managers/AGENTS.md`, `Engine/Source/Ui/AGENTS.md`, and
  `Engine/Data/Shaders/Water/AGENTS.md` to document the 3-cascade FFT pipeline,
  removed `gWaterScale`, independent Low/Medium speed sliders, Skybox Sunrise
  and Normal Soften splits, foam texture size slider, and 8 foam textures. Run
  `/comment-review` over the FFT shaders and modified water C++ files and fix
  any accepted findings.
- **Item 5 (Optional cohesive split)**: Evaluate extracting FFT spectrum caching
  and dispatch publication from
  `Engine/Source/Graphics/Render/WaterUniforms.cpp` into a sibling translation
  unit if it cleanly brings the file under the `10,000` `bt-token-v1` ceiling
  without adding indirection or churn; skip or defer if not worthwhile.

## Critical files

- `Engine/Source/Graphics/Render/WaterUniforms.cpp`
- `Engine/Source/Graphics/Render/LightingUniforms.cpp`
- `Engine/Source/Graphics/Render/Render.h`
- `Engine/Data/Shaders/Water/WaterFoam.comp`
- `Engine/Data/Shaders/Water/WaterFftSpectrum.comp`
- `Engine/Data/Shaders/Water/Water.frag`
- `Engine/Source/Graphics/Render/AGENTS.md`
- `Engine/Source/Graphics/Managers/AGENTS.md`
- `Engine/Source/Ui/AGENTS.md`
- `Engine/Data/Shaders/Water/AGENTS.md`

## In scope

- `PopulateWaterFoam` (`Engine/Source/Graphics/Render/WaterUniforms.cpp:351-358`)
  and `Engine/Data/Shaders/Water/WaterFoam.comp:80-103` for offset 16x zoom-out
  mip selection (`GLSL008`).
- Shared FFT activation predicate across
  `Engine/Source/Graphics/Render/WaterUniforms.cpp`,
  `Engine/Source/Graphics/Render/LightingUniforms.cpp:222-227`,
  `Engine/Source/Graphics/Render/Render.h`, and
  `Engine/Data/Shaders/Water/Water.frag:115` (`GLSL011`).
- `Engine/Data/Shaders/Water/WaterFftSpectrum.comp:95` redundant Directional
  Spread clamp removal (`GLSL012`).
- Subsystem documentation synchronization (`/update-claude-docs`) in
  `Engine/Source/Graphics/Render/AGENTS.md`,
  `Engine/Source/Graphics/Managers/AGENTS.md`, `Engine/Source/Ui/AGENTS.md`, and
  `Engine/Data/Shaders/Water/AGENTS.md`.
- Comment cleanup (`/comment-review`) across the FFT shaders
  (`Engine/Data/Shaders/Water/WaterFft*.comp`) and modified water C++ files.
- Optional cohesive split of FFT spectrum caching and dispatch publication out
  of `Engine/Source/Graphics/Render/WaterUniforms.cpp` (with corresponding
  Visual Studio project membership updates if a new file is added).

## Out of scope

- Changing the FFT spectrum physics, cascade split formula, Stockham kernel, or
  uniform buffer layouts (`ShaderLayoutsBase.h`, `ShaderMainLayout.h`,
  `ShaderGlobalLayout.h`).
- Adding new water UI controls, sliders, or foam textures.
- Server-side simulation, determinism/CRC, network protocol, or save/replay
  formats.

## Acceptance criteria

1. Offset 16x foam zoom-out transitions select mip 0 for partial mip blocks so
   texels outside the new footprint contribute `0` weight in `WaterFoam.comp`.
2. Setting `Water Medium Amplitude Scale` to `0` or all cascade weights to `0`
   treats FFT medium waves as inactive across both `WaterUniforms.cpp` and
   `LightingUniforms.cpp`, publishing zero FFT dispatches and
   `fWaterMediumNormalBlend = 0.0f` so enabled normal maps remain sampled in
   `Water.frag`.
3. `WaterFftSpectrum.comp:95` uses `mainLayout.fWaterFftDirectionalSpread`
   directly without a redundant `clamp`.
4. `Engine/Source/Graphics/Render/AGENTS.md`,
   `Engine/Source/Graphics/Managers/AGENTS.md`, `Engine/Source/Ui/AGENTS.md`,
   and `Engine/Data/Shaders/Water/AGENTS.md` accurately reflect the current
   3-cascade FFT water, lighting, UI, and foam contracts; `/comment-review`
   passes with no unresolved findings on the FFT shaders and water C++ files.
5. Client Release build and DataPacker shader export succeed cleanly; visual
   checks if exercised follow `.agents/references/visual-verification.md`.

## Notes

- **Change Workflow tier**: Tier 2 (scoped behavior). Trigger: client-only
  rendering uniform publication and GLSL shader behavior changes in
  `Engine/Source/Graphics/Render/` and `Engine/Data/Shaders/Water/`, with no
  determinism/CRC, wire/protocol, serialization/`.pack`/`kiVersion`,
  save/replay, threading, or trust-boundary surface changes.
- **Invariants**: Client-only (`BT_CLIENT`); render state stays outside the
  simulation CRC; keep CPU/GLSL shader contracts aligned.
- **Dependencies and Coordination**: `dependsOn: []`; no coordination
  constraints with other live Plans.
