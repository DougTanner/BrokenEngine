<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-25T17:03:29.946Z","dependsOn":[],"tier":3} -->
# HDR Compute Bloom and Directional-Only Dynamic Lighting

## Context

Broken Engine's world dynamic lighting pipeline (`deposit -> spread -> combine
-> temporal -> history copy`) currently derives a direction-averaged ambient
target (`RenderTargetTextures::mAmbientCombineTexture`) in
`LightingHistoryCopy.comp` and adds a separate dynamic ambient term in
`Terrain.frag` and `Water.frag`. Meanwhile, the renderer already renders the
scene into an `R16G16B16A16_SFLOAT` HDR intermediate
(`SwapchainManager::mHdrTexture`) and tone-maps it in `HdrResolve.frag`, but
has no bloom pass to scatter bright linear HDR emitters (explosions, visible
lights, emissive models, additive particles, and sunlit ocean specular glints).

This Plan replaces the dynamic ambient lighting path so dynamic lighting is
directional-only, and adds a physically-based multi-mip compute HDR bloom
pipeline over `mHdrTexture` composited in linear HDR before `ACESFilm` in
`HdrResolve.frag`.

Supporting pre-research documents attached to this Plan:
- `Documents/Plans/Engine/HdrBloomAndDirectionalOnlyLighting/BloomTechniqueResearch.txt`
  — algorithm trade-offs, input-source analysis, exact Jimenez 13-tap / Karis
  5-block / separable Gaussian / tent upsample / heavy-tailed PSF math, and
  starting defaults calibrated to Broken Engine's HDR luminance range.
- `Documents/Plans/Engine/HdrBloomAndDirectionalOnlyLighting/CodebasePreResearch.txt`
  — verified file:line inventory for dynamic ambient removal, Vulkan render-pass
  dependencies and barriers, descriptor/texture/pipeline contracts, UI/settings
  persistence, GPU timer roots, ModelViewer, and DataPacker shader discovery.

## Design

### User-chosen decisions

The user's request and confirmation ("Go with recommended") chose three core
decisions for this Plan:

1. **Bloom technique**: Physically-based multi-mip compute pyramid using
   Jimenez 13-tap downsample with Karis luminance-weighted firefly suppression
   on Mip 0 -> Mip 1, per-mip separable Gaussian blur, heavy-tailed optical PSF
   mip weights, and energy-conserving `mix(scene, bloom, strength)` in linear
   HDR before `ACESFilm` in `HdrResolve.frag`.
2. **Bloom input**: Lit HDR scene (`mHdrTexture`) alone — not the lighting
   deposit texture (`mpLightingTextures[0..2]`) and not a direct blend of both.
3. **Dynamic lighting scope**: Replace the dynamic ambient part
   (`mAmbientCombineTexture` / `combineImageAmbient` /
   `AmbientLightingPrecomputed` and its uniforms, wrappers, and Tweaks controls)
   so dynamic lighting is directional-only, preserving day-cycle sky ambient,
   IBL, and AO.

All other implementation details below are author recommendations with rationale
and may be adjusted during Plan review or implementation if a simpler equivalent
proves better.

### Part A: Directional-only dynamic lighting (removing dynamic ambient)

1. **Render targets and history copy**:
   - Remove `mAmbientCombineTexture` from `RenderTargetTextures` (`.h`/`.cpp`),
     including `kAmbientCombineName`, `kVkAmbientClearColor`, creation,
     destruction, and its clear in `ClearLightingTextures()`.
   - In `Engine/Data/Shaders/Lighting/LightingHistoryCopy.comp`, remove
     `combineImageAmbient` (binding 4) and its `imageStore`, and renumber
     `historyImageR/G/B` to bindings `4, 5, 6`.
   - In `WorldLightingShadowPipelines.cpp`, remove the `mAmbientCombineTexture`
     descriptor entry from `mLightingHistoryCopyPipeline` (keeping bindings
     aligned with `LightingHistoryCopy.comp`), `kPipelineTerrain`, and
     `kPipelineWater` (in `kPipelineWater`, bindings `13..21` are explicit, so
     bindings `11..12` remain unused with no renumbering).
   - In `CommandBufferRecordMain.cpp`, remove both
     `mAmbientCombineTexture.TransitionImageLayout` calls in
     `RecordLightingSpreadPipeline`.
   - In `Screenshot.cpp`, remove `"AmbientCombine"` from `kpcValidDumpNames`
     and `ResolveRenderTarget`.
2. **Terrain, Water, and shared shader helpers**:
   - Remove `kiTerrainBindingAmbientLighting` from `ShaderLayoutsBase.h`.
   - Remove `ReadAmbientLighting`, `AmbientLightingPrecomputed`, and callerless
     `AmbientLighting` from `ShaderFunctions.h`.
   - In `Terrain.frag`, remove `ambientLightingSampler`, `f3AmbientSum`, and
     `f3Ambient`; simplify `f3Lighting = globalLayout.fLightingTerrain *
     f3Directional;`.
   - In `Water.frag`, remove `ambientLightingSampler`, `f3AmbientSum`,
     `f3WaterAmbient`, and `+ f3WaterAmbient` in `#ifdef DT_LIGHTING_ONLY`.
   - Author recommendation for `WaterReflectionProjection.h`: preserve dynamic
     water reflections (projected wave-normal ray onto base height) by sampling
     `pLightingSamplers` (already bound and in scope in `Water.frag`) via
     `ReadLighting` at the reflected UV and averaging `0.25 * (E + W + N + S)`
     per channel, and gate `rGlobalLayout.fLightingWaterReflectedAmount` on
     `gCombineDirectionalEnabled.Get<bool>()` in `GlobalUniforms.cpp`. This
     keeps water light reflections visually identical without retaining a whole
     separate render target.
3. **Uniforms, wrappers, and Tweaks UI**:
   - Remove `fLightingWaterAmbientIntensity` from `ShaderGlobalLayout.h` and
     `GlobalUniforms.cpp`.
   - Remove `fLightingAmbientIntensity`, `fLightingAmbientPower`,
     `fLightingAmbientPowerMode`, `fLightingWaterAmbientPower`, and
     `fLightingWaterAmbientPowerMode` from `ShaderMainLayout.h` and
     `LightingUniforms.cpp`.
   - Remove `gCombineAmbientEnabled`, `gLightingAmbient*`, and
     `gLightingWaterAmbient*` from `LightingWrappersBase.h` and their controls
     from `TweaksScreenLighting.cpp`.
   - Leave all day-cycle sky ambient (`gSunMoon*`, `f4AmbientColor`,
     `f4WaterAmbientFloor`, `fShadowAffectAmbient`, `gPbrIblAmbient`,
     `gIslandAmbientOcclusion`) untouched.

### Part B: Physically-based multi-mip HDR compute bloom

1. **Author-recommended storage layout (`RenderTargetTextures`)**:
   - Add `std::vector<Texture> mBloomTextures;` and
     `std::vector<Texture> mBloomScratchTextures;` (each `iMipLevels = 1`,
     `VK_FORMAT_R16G16B16A16_SFLOAT`, `VK_IMAGE_USAGE_STORAGE_BIT |
     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
     VK_IMAGE_USAGE_TRANSFER_DST_BIT`, parked in
     `TextureLayout::kShaderReadOnly`). Per-mip `Texture` vectors fit
     `Texture` and `PipelineDescriptorWriter` without modifying either class
     (mirroring `mSpreadTextures`), and `R16G16B16A16_SFLOAT` has mandatory
     Vulkan 1.2 storage + linear-sample support on every device with no 5-bit
     blue mantissa tint.
   - Add `CreateBloomTextures()` (called from `RenderTargetTextures::Create()`)
     and `DestroyBloomTextures()` (called from `CreateBloomTextures()` and
     `TextureManager::DestroyScreenDependentResources()`).
   - Size mip 0 to `(max(1, W / 2), max(1, H / 2))` from
     `gpGraphics->mFramebufferVkExtent2D` and halve until
     `min(w, h) <= 16` or count reaches `shaders::kiMaxBloomMipCount` (`7`),
     minimum `1` mip. Clear `mBloomTextures` to black on creation with one
     `OneShotCommandBuffer` so disabled/initial reads never see undefined data.
2. **Shared layout constants and uniforms**:
   - In `ShaderLayoutsBase.h`, add `kVkFormatBloom =
     VK_FORMAT_R16G16B16A16_SFLOAT`, `kiMaxBloomMipCount = 7`, explicit Set 1
     binding constants (`kiBloomBindingSource = 2`,
     `kiBloomBindingDestination = 3`, `kiBloomUpsampleBindingCoarser = 3`,
     `kiBloomUpsampleBindingDestination = 4`, `kiHdrResolveBindingBloom = 3`).
   - In `ShaderMainLayout.h`, add `fBloomStrength`, `fBloomThreshold`,
     `fBloomKnee`, `fBloomMaxLuminance`, `fBloomFilterRadius`, and
     `float pfBloomMipWeights[kiMaxBloomMipCount]`.
   - In `LightingUniforms.cpp` (`RenderLightingMain`, shared by gameplay clients
     and ModelViewer), publish all bloom fields every frame: set
     `fBloomStrength` to `0.0f` when `!gBloomEnabled.Get<bool>()` or
     `gDebugTexture.Get<bool>()`, fold `fBloomKnee = gBloomThreshold.mfCurrent
     * gBloomSoftKnee.mfCurrent`, and compute normalized heavy-tailed PSF
     weights `pfBloomMipWeights[0..iMipCount-1]` summing to `1.0f` from
     `gBloomScatter` (formula in `BloomTechniqueResearch.txt` Section 3.6).
3. **Compute shaders under `Engine/Data/Shaders/Bloom/`** (auto-discovered by
   DataPacker; no `.vcxproj` changes):
   - `BloomDownsample.comp` (`local_size = 8x8`): reads `srcSampler` (Set 1
     binding `kiBloomBindingSource`, unflagged `kSamplerSlotLinearClamp`) and
     writes `dstImage` (`rgba16f`). Uses `pushConstantsLayout.f4Pipeline.x` to
     select Mip 0 prefilter + Karis 5-block partial luminance average (`> 0.5`)
     vs Mip 1..N-1 pure Jimenez 13-tap (`<= 0.5`). Mip 0 prefilter rejects
     `texel.a < 0.0f` and `isnan(texel.rgb)` to `vec3(0.0f)`, clamps finite RGB
     to `[0, 65000]`, multiplies by `mainLayout.fPbrExposure`, applies
     hue-preserving luminance clamp (`fBloomMaxLuminance`), and applies the
     C1-continuous quadratic soft knee (`fBloomThreshold`, `fBloomKnee`). Uses
     exact `(vec2(i2Texel) + 0.5) / vec2(imageSize(dstImage))` and
     `1.0 / vec2(textureSize(srcSampler, 0))` for odd-dimension stability.
   - `BloomBlurH.comp` (`local_size = 8x8`): 9-tap horizontal Gaussian
     (`sigma = 2.0`) via 5 hardware bilinear taps (`BloomTechniqueResearch.txt`
     Section 3.5), reading `mBloomTextures[i]` and writing
     `mBloomScratchTextures[i]`.
   - `BloomBlurVUpsample.comp` (`local_size = 8x8`): 9-tap vertical Gaussian
     via 5 bilinear taps on `mBloomScratchTextures[i]`, multiplied by
     `mainLayout.pfBloomMipWeights[iMip]` (`iMip = int(f4Pipeline.x + 0.5)`).
     When `f4Pipeline.y > 0.5` (`iMip < iMipCount - 1`), adds a 9-tap 3x3 tent
     upsample of `coarserSampler` (`mBloomTextures[iMip + 1]`) scaled by
     `mainLayout.fBloomFilterRadius / vec2(textureSize(coarserSampler, 0))`.
     Writes result to `mBloomTextures[iMip]`.
   - Add `Engine/Data/Shaders/Bloom/AGENTS.md` and link it from
     `Engine/Data/Shaders/AGENTS.md`.
4. **Pipelines, synchronization, and command recording**:
   - In `PipelineManager.h`/`.cpp`, add `CreateBloomPipelines()` building
     `mBloomDownsamplePipelines`, `mBloomBlurHPipelines`,
     `mBloomBlurVUpsamplePipelines` (right-sized up front with owning
     `mBloomPipelineNames`), using direct `RecordCompute` (not indirect). For
     the coarsest mip's `coarserSampler`, bind
     `&gpTextureManager->mWhiteTexture` so no storage output (`GENERAL`) ever
     aliases a sampled binding (`SHADER_READ_ONLY_OPTIMAL`).
   - In `PipelineManager.cpp`, add `mBloomTextures.at(0)` to
     `kPipelineHdrResolve` at `kiHdrResolveBindingBloom`.
   - In `SwapchainManager.cpp` (`mHdrVkRenderPass`), add
     `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT` to incoming `EXTERNAL -> 0`
     `srcStageMask` (WAR against prior frame's bloom read of `mHdrTexture`) and
     to outgoing `0 -> EXTERNAL` `dstStageMask` (RAW from scene render pass to
     bloom compute read, requiring no extra transition on `mHdrTexture`).
   - In `CommandBufferRecordMain.cpp`, add `RecordBloom(vkCommandBuffer,
     iCommandBuffer)` inside the `kGpuTimerImage` bracket immediately after
     `RecordImageRenderPass`, gated on `gBloomEnabled.Get<bool>()` and
     `!bDebugTextureMode`. Transition each mip cleanly
     (`kShaderReadOnly -> kComputeReadWrite -> kComputeReadOnly` down, then
     BlurH + BlurVUpsample bottom-up, returning all `mBloomTextures` and
     `mBloomScratchTextures` to `kShaderReadOnly` so `HdrResolve` in `ImGui`
     sees RAW synchronization via `mMainFinishedVkSemaphore` and next frame's
     `RecordBloom` sees WAR synchronization via `kShaderReadOnly ->
     kComputeReadWrite`).
   - In `HdrResolve.frag`, bind `bloomSampler` at `kiHdrResolveBindingBloom`
     and after the `texel.a < 0.0f` early-out and `fPbrExposure` multiply,
     apply `hdr = mix(hdr, texture(bloomSampler, f2InTexcoord).rgb,
     mainLayout.fBloomStrength);` gated on `mainLayout.fBloomStrength > 0.0f`
     before `ACESFilm(hdr)`.

### Part C: Settings, Tweaks UI, Profiling, Capture, and ModelViewer

1. **Player-facing toggle and persistence** (author recommendation):
   - Add `inline Wrapper gBloomEnabled(true);` to
     `GraphicsSettingsWrappersBase.h` and poll it in `Graphics::Refresh()` at
     `DestroyType::kCommandBuffers`.
   - In `GraphicsSettings.cpp`, add `GraphicsSettingsFlags::kBloom = 1 << 7`
     (uses the remaining free bit in `flags`, preserving `sizeof == 68` and all
     offsets), bump `GraphicsSettings::kiVersion` from `30` to `31`, and update
     `FindInvalidGraphicsSetting`, `SaveGraphicsSettings`,
     `LoadGraphicsSettings`, and `ResetGraphicsSettings`.
   - Add `WrapperToggle("Bloom", &gBloomEnabled);` to `GraphicsMenuScreen.cpp`
     (plain English label matching `"Lighting"`, `"Smoke"`, `"Wind"` — no
     `LocalizationBase` edit needed).
2. **Tweaks controls**:
   - Append `gBloomStrength`, `gBloomThreshold`, `gBloomSoftKnee`,
     `gBloomMaxLuminance`, `gBloomScatter`, and `gBloomFilterRadius` to
     `PbrWrappersBase.h` (defaults in `BloomTechniqueResearch.txt` Section 4)
     and render them in matching order under a `"Bloom"` separator in
     `TweaksScreenPbr.cpp`'s `"Post Processing"` subtab.
3. **GPU profiling and capture**:
   - Add `kGpuTimerBloom` (`"    Bloom"`) immediately after
     `kGpuTimerSceneResolve` in `ProfileManager.h`, timed inside
     `CommandBufferRecordMain::RecordBloom` (keeping the four non-overlapping
     roots `Global`, `Main`, `Image`, `UiRender` unchanged).
   - Add `"Bloom[0-N]"` readback support in `Screenshot.cpp`
     (`kpcValidDumpNames` and `ResolveRenderTarget`).
4. **ModelViewer** (author recommendation):
   - Add `engine::WrapperToggle("Bloom", &engine::gBloomEnabled);` to the left
     `"Render quality"` panel in `Projects/ModelViewer/Source/ModelViewerUi.cpp`
     (stays outside `LightingPreset` v5 and `Q` comparison; all bloom sliders
     remain live in `F3` Tweaks).

## Critical files

- `Engine/Data/Shaders/ShaderLayoutsBase.h`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Data/Shaders/ShaderMainLayout.h`
- `Engine/Data/Shaders/ShaderFunctions.h`
- `Engine/Data/Shaders/HdrResolve.frag`
- `Engine/Data/Shaders/Bloom/BloomDownsample.comp` (new)
- `Engine/Data/Shaders/Bloom/BloomBlurH.comp` (new)
- `Engine/Data/Shaders/Bloom/BloomBlurVUpsample.comp` (new)
- `Engine/Data/Shaders/Bloom/AGENTS.md` (new)
- `Engine/Data/Shaders/Lighting/LightingHistoryCopy.comp`
- `Engine/Data/Shaders/Terrain/Terrain.frag`
- `Engine/Data/Shaders/Water/Water.frag`
- `Engine/Data/Shaders/Water/WaterReflectionProjection.h`
- `Engine/Source/Graphics/Graphics.cpp`
- `Engine/Source/Graphics/Screenshot.cpp`
- `Engine/Source/Graphics/Managers/SwapchainManager.cpp`
- `Engine/Source/Graphics/Managers/TextureManager.cpp`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.h`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp`
- `Engine/Source/Graphics/Managers/PipelineManager.h`
- `Engine/Source/Graphics/Managers/PipelineManager.cpp`
- `Engine/Source/Graphics/Managers/WorldLightingShadowPipelines.cpp`
- `Engine/Source/Graphics/Managers/CommandBufferRecordMain.h`
- `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp`
- `Engine/Source/Graphics/Render/GlobalUniforms.cpp`
- `Engine/Source/Graphics/Render/LightingUniforms.cpp`
- `Engine/Source/Profile/ProfileManager.h`
- `Engine/Source/Ui/GraphicsSettingsWrappersBase.h`
- `Engine/Source/Ui/GraphicsSettings.cpp`
- `Engine/Source/Ui/LightingWrappersBase.h`
- `Engine/Source/Ui/PbrWrappersBase.h`
- `Engine/Source/Ui/Screens/GraphicsMenuScreen.cpp`
- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenLighting.cpp`
- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenPbr.cpp`
- `Projects/ModelViewer/Source/ModelViewerUi.cpp`

## In scope

- **Dynamic ambient removal**:
  - `RenderTargetTextures.h`/`.cpp`: remove `mAmbientCombineTexture`,
    `kAmbientCombineName`, `kVkAmbientClearColor`, creation, destruction, and
    clear calls.
  - `LightingHistoryCopy.comp`, `WorldLightingShadowPipelines.cpp`
    (`CreateLightingPipelines`, `CreateLightingShadowDependentPipelines`),
    `PipelineManager.h`, `CommandBufferRecordMain.cpp`
    (`RecordLightingSpreadPipeline`), `Screenshot.cpp` (`kpcValidDumpNames`,
    `ResolveRenderTarget`): remove `mAmbientCombineTexture` /
    `combineImageAmbient` bindings, transitions, and dump entry; renumber
    `historyImageR/G/B` to bindings `4..6`.
  - `ShaderLayoutsBase.h`, `ShaderFunctions.h`, `Terrain.frag`, `Water.frag`,
    `WaterReflectionProjection.h`: remove `kiTerrainBindingAmbientLighting`,
    `ReadAmbientLighting`, `AmbientLightingPrecomputed`, `AmbientLighting`, and
    dynamic ambient shading; replace `WaterReflectionProjection.h` sampling
    with on-the-fly `ReadLighting` EWNS averaging over `pLightingSamplers`.
  - `ShaderGlobalLayout.h`, `ShaderMainLayout.h`, `GlobalUniforms.cpp`
    (`PopulateSunAndLighting`), `LightingUniforms.cpp` (`RenderLightingMain`),
    `LightingWrappersBase.h`, `TweaksScreenLighting.cpp`: remove dynamic
    ambient uniforms, wrappers, and controls; gate
    `fLightingWaterReflectedAmount` on `gCombineDirectionalEnabled`.
- **HDR compute bloom**:
  - `ShaderLayoutsBase.h`, `ShaderMainLayout.h`: add bloom format/mip-count/
    binding constants and `MainLayout` bloom fields (`fBloomStrength`,
    `fBloomThreshold`, `fBloomKnee`, `fBloomMaxLuminance`,
    `fBloomFilterRadius`, `pfBloomMipWeights`).
  - `Engine/Data/Shaders/Bloom/BloomDownsample.comp`, `BloomBlurH.comp`,
    `BloomBlurVUpsample.comp`, `Engine/Data/Shaders/HdrResolve.frag`: implement
    prefilter + Karis + Jimenez 13-tap downsample, 9-tap separable Gaussian
    blur, 3x3 tent upsample with PSF mip weights, and pre-ACES `mix` resolve.
  - `SwapchainManager.cpp` (`CreateRenderPass`): add
    `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT` to `mHdrVkRenderPass` incoming and
    outgoing external subpass dependencies.
  - `RenderTargetTextures.h`/`.cpp`, `TextureManager.cpp`
    (`DestroyScreenDependentResources`): add `mBloomTextures`,
    `mBloomScratchTextures`, `CreateBloomTextures`, `DestroyBloomTextures`.
  - `PipelineManager.h`/`.cpp`: add bloom compute pipeline vectors,
    `CreateBloomPipelines`, and `bloomSampler` binding on `kPipelineHdrResolve`.
  - `CommandBufferRecordMain.h`/`.cpp`: add `RecordBloom` inside
    `kGpuTimerImage` after `RecordImageRenderPass`, gated on `gBloomEnabled`
    and `!bDebugTextureMode`.
  - `LightingUniforms.cpp` (`RenderLightingMain`): populate `MainLayout` bloom
    uniforms and normalized heavy-tailed PSF mip weights.
  - `ProfileManager.h`: add `kGpuTimerBloom` and `"    Bloom"` after
    `kGpuTimerSceneResolve`.
  - `Screenshot.cpp`: add `"Bloom[0-N]"` to `kpcValidDumpNames` and
    `ResolveRenderTarget`.
- **UI, settings, ModelViewer, and docs**:
  - `GraphicsSettingsWrappersBase.h`, `GraphicsSettings.cpp`,
    `GraphicsMenuScreen.cpp`, `Graphics.cpp` (`Refresh`): add `gBloomEnabled`,
    `GraphicsSettingsFlags::kBloom`, bump `kiVersion` 30 -> 31, validate,
    persist, reset, display, and poll at `DestroyType::kCommandBuffers`.
  - `PbrWrappersBase.h`, `TweaksScreenPbr.cpp`: add bloom float wrappers and
    `"Post Processing"` subtab controls.
  - `Projects/ModelViewer/Source/ModelViewerUi.cpp`: add `Bloom` toggle to the
    left `"Render quality"` panel.
  - Sync affected `AGENTS.md` files (`Engine/Data/Shaders/AGENTS.md`, new
    `Engine/Data/Shaders/Bloom/AGENTS.md`, `Lighting/AGENTS.md`,
    `Terrain/AGENTS.md`, `Water/AGENTS.md`, `Engine/Source/Ui/AGENTS.md`,
    `Engine/Source/Graphics/Managers/AGENTS.md`).

## Out of scope

- Any change to day-cycle sky ambient (`gSunMoon*`, `f4AmbientColor`,
  `f4WaterAmbientFloor`, `fShadowAffectAmbient`), PBR IBL ambient
  (`gPbrIblAmbient`), or island AO (`gIslandAmbientOcclusion`).
- Adding bloom to `mpLightingTextures` or `mpCombineTextures` (bloom reads
  `mHdrTexture` only).
- Lens dirt masks, anamorphic streak bloom, chromatic aberration, 2D FFT
  aperture convolution, or auto-exposure / eye adaptation.
- Re-tuning existing emitter intensities (explosions, visible lights, water
  specular, emissive models) beyond setting sensible bloom defaults.
- Modifying `ModelViewer`'s `LightingPreset` v5 schema or adding bloom sliders
  to `kLightingDescriptors`.
- Adding localization rows to `LocalizationBase.h`/`.cpp` or changing
  simulation/deterministic `Frame`/`PostRender` state.
- Any `.vcxproj` / `.vcxproj.filters` edits (no new C++ translation units or
  headers are introduced).

## Risk tier and invariants

- **Risk tier**: Tier 3 (`.agents/references/risk-tiers.md`).
- **Triggers**:
  1. **Serialization / data layout**: bumps `GraphicsSettings::kiVersion`
     (`30 -> 31`), adds `GraphicsSettingsFlags::kBloom` and updates
     `FindInvalidGraphicsSetting`, and modifies `GlobalLayout` and `MainLayout`
     CPU/GPU uniform layouts.
  2. **Spans independently owned subsystems**: Graphics (Vulkan render passes,
     barriers, pipelines, targets, uniform populators, capture), Shaders
     (Lighting, Terrain, Water, Bloom, HdrResolve), UI/Settings persistence,
     Profile (`GpuTimers`), and ModelViewer.
- **Invariants**:
  - Determinism/CRC: client-only rendering/UI; zero reads or writes to
    deterministic `Frame` or `PostRender` state.
  - Vulkan validation & sync validation: zero validation errors or sync-hazard
    warnings across world frames, world-hidden frames, `gBloomEnabled` toggles,
    `gDebugTexture` (`F2`) toggles, window resizes (`DestroyType::kSwapchain`),
    and MSAA toggles.
  - Negative-alpha contract (`Engine/Data/Shaders/AGENTS.md` `## Top-Level
    Shaders`): `ModelViewer` orbit with World background off renders exact
    ungraded `Background gray` with zero bloom bleed on background pixels and
    zero NaN propagation.
  - Energy conservation & NaN safety: uniform HDR input with threshold `0`
    preserves luminance (`sum pfBloomMipWeights == 1.0`), and a NaN/Inf or
    negative-alpha pixel in `mHdrTexture` produces finite bloom output.
  - Settings trust boundary: `GraphicsSettings.bin` v30 files are rejected
    cleanly on load (falling back to defaults with `gBloomEnabled == true`);
    v31 files round-trip `kBloom`, and undefined flag bits are rejected by
    `FindInvalidGraphicsSetting`.
  - Wrapper / Tweaks alignment: `PbrWrappersBase.h` declaration order and
    `TweaksScreenPbr.cpp` slider order and labels match exact identifier words.
  - GPU timer roots: `kGpuTimerBloom` stays a child of `kGpuTimerImage`,
    preserving the four non-overlapping timeline roots and the `static_assert`
    on `kpGpuTimerNames`.

## Acceptance criteria

1. **Builds and DataPacker export**: `DataPacker` exports the three new Bloom
   shaders and rebuilt modified shaders cleanly; `BrokenEngineSandbox` (Client
   and Server, Debug and Release) and `ModelViewer` (Debug and Release) build
   with zero errors or warnings.
2. **Dynamic ambient removed cleanly**: no remaining code or shader references
   to `mAmbientCombineTexture`, `combineImageAmbient`,
   `kiTerrainBindingAmbientLighting`, `gCombineAmbientEnabled`,
   `gLightingAmbient*`, `gLightingWaterAmbient*`, `ReadAmbientLighting`, or
   `AmbientLightingPrecomputed`; day-cycle sky ambient, IBL, AO, and projected
   water dynamic-light reflections remain functional.
3. **Runtime validation & non-visual checks** (`/agent-harness` where
   appropriate, non-visual):
   - Launch `BrokenEngineSandbox` with Vulkan validation + sync validation
     enabled; verify zero validation/sync errors across normal rendering,
     toggling `Bloom` off and on in the Graphics menu, toggling `F2` debug
     texture view, resizing the window, and toggling MSAA.
   - Verify `dump_render_target` succeeds for `Bloom` (indices `0..N-1`) and
     rejects `"AmbientCombine"`.
   - Verify `GraphicsSettings.bin` saves and reloads `kBloom` at v31 and
     rejects older/corrupt versions cleanly.
   - Launch `ModelViewer` (orbit with World background off and on, plus flight)
     and verify zero validation errors, intact ungraded Background gray when
     World background is off, and working `Render quality -> Bloom` toggle plus
     `F3` Tweaks bloom sliders.
4. **Human visual sign-off** (`.agents/references/visual-verification.md`):
   pause before landing, present the absolute worktree `.sln` paths for
   `BrokenEngineSandbox` and `ModelViewer`, and have the user visually judge:
   - Directional-only dynamic lighting on terrain and water (no washed-out
     ambient halo from dynamic emitters, water reflections intact);
   - HDR bloom halo quality on explosions, visible lights, emissive models, and
     ocean sun specular (smooth circular falloff, no firefly strobing, no
     box/cross artifacts, balanced defaults via `Tweaks -> Pbr -> Post
     Processing -> Bloom`).
