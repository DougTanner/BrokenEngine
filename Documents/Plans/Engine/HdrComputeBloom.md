<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-25T20:46:12.475Z","dependsOn":[],"tier":3} -->
# Physically-Based Multi-Mip HDR Compute Bloom

## Context

The client renders the scene into an F16 HDR color target
(`SwapchainManager::mHdrTexture`, `VK_FORMAT_R16G16B16A16_SFLOAT`) and resolves
it directly through ACES filmic tone mapping in
`Engine/Data/Shaders/HdrResolve.frag:47-51` without a bloom pass. Bright linear
HDR emitters — explosions, visible lights, emissive ship meshes, and specular
ocean highlights — clip cleanly under ACES but produce no optical glow halo.

This Plan implements the deferred physically-based multi-mip HDR compute bloom
stage (separated from directional-only dynamic lighting so each stage builds,
verifies, and signs off visually on its own). It reads
`SwapchainManager::mHdrTexture` directly rather than world lighting or combine
targets, adds a player-facing `Bloom` toggle persisted in
`GraphicsSettings.bin` v31, adds `Tweaks -> PBR -> Post Processing -> Bloom`
tuning sliders, wires a `kGpuTimerBloom` GPU timer and `dump_render_target`
readback (`Bloom[0-N]`), registers the new compute shaders in game client
project files, and adds the `Bloom` toggle to `ModelViewer`.

## Design

The recommended architecture is a 3-stage compute bloom pyramid with a 9-tap
separable Gaussian blur, ping-pong scratch targets, 3x3 tent upsampling,
heavy-tailed optical point-spread-function (PSF) mip weights, and linear
pre-ACES energy-conserving blending in `HdrResolve.frag`. This choice avoids
box/cross artifacts on small specular or point emitters while controlling
firefly strobing with Karis 5-block averaging on Mip 0.

### 1. Storage layout and lifecycle (`RenderTargetTextures`, `TextureManager`)

- Add `std::vector<Texture> mBloomTextures;` and
  `std::vector<Texture> mBloomScratchTextures;` plus `CreateBloomTextures()`
  and `DestroyBloomTextures()` in
  `Engine/Source/Graphics/Managers/RenderTargetTextures.h` and
  `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp`.
- Call `CreateBloomTextures()` from `RenderTargetTextures::Create()`
  (`RenderTargetTextures.cpp:16-27`). Call `DestroyBloomTextures()` from
  `CreateBloomTextures()`, `TextureManager::DestroyScreenDependentResources()`
  (`Engine/Source/Graphics/Managers/TextureManager.cpp:294-303`), and
  `TextureManager::~TextureManager()` (`TextureManager.cpp:284-292`).
- Size Mip 0 to `(max(1, W / 2), max(1, H / 2))` from
  `gpGraphics->mFramebufferVkExtent2D` and halve
  `(max(1, w / 2), max(1, h / 2))` until `min(w, h) <= 16` or count reaches
  `shaders::kiMaxBloomMipCount` (`7`), with a minimum of `1` mip. Representative
  chains: `1280x720` produces 6 mips (`640x360..20x11`); `1920x1080` produces 6
  mips (`960x540..30x16`); `2560x1440` produces 7 mips (`1280x720..20x11`);
  `3840x2160` produces 7 mips (`1920x1080..30x16`).
- Store mip names in `static constexpr std::string_view` tables sized to
  `shaders::kiMaxBloomMipCount` (`kpBloomNames`, `kpBloomScratchNames` in
  `RenderTargetTextures.cpp`) so `TextureInfo::name` stays null-terminated and
  outlives creation without heap string vectors.
- Create `mBloomTextures` with `iMipLevels = 1`, `shaders::kVkFormatBloom`
  (`VK_FORMAT_R16G16B16A16_SFLOAT`),
  `VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |`
  `VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT`, parked
  in `TextureLayout::kShaderReadOnly`, and cleared to black on creation with
  one `OneShotCommandBuffer`.
- Create `mBloomScratchTextures` with `iMipLevels = 1`,
  `shaders::kVkFormatBloom`,
  `VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT` (no transfer bits,
  as scratch targets are never cleared or dumped), parked in
  `TextureLayout::kComputeReadOnly`.

### 2. Shared layout constants and uniform publication

- In `Engine/Data/Shaders/ShaderLayoutsBase.h`, add `kVkFormatBloom =`
  `VK_FORMAT_R16G16B16A16_SFLOAT` (under `BT_CLIENT`), `kiMaxBloomMipCount = 7`,
  Set 1 binding constants (`kiBloomBindingSource = 2`,
  `kiBloomBindingDestination = 3`, `kiBloomUpsampleBindingCoarser = 3`,
  `kiBloomUpsampleBindingDestination = 4`, `kiHdrResolveBindingBloom = 3`), and
  push-constant mode selector constants (`kiBloomDownsamplePassDownsample = 0`,
  `kiBloomDownsamplePassPrefilter = 1`, `kiBloomUpsampleDisabled = 0`,
  `kiBloomUpsampleEnabled = 1`).
- In `Engine/Data/Shaders/ShaderMainLayout.h`, add `fBloomStrength`,
  `fBloomThreshold`, `fBloomThresholdMinusKnee`, `fBloomKneeDouble`,
  `fBloomKneeScaleInverse`, `fBloomMaxLuminance`, `fBloomFilterRadius`, and
  `float pfBloomMipWeights[kiMaxBloomMipCount]`. Document in field comments
  that soft-knee terms are folded on the CPU and why `fBloomThreshold` stays
  raw (the shader needs raw `fBrightness - fBloomThreshold` per texel;
  `Engine/Data/Shaders/AGENTS.md` `## Shared Contract`).
- In `Engine/Source/Graphics/Render/LightingUniforms.cpp` (`RenderLightingMain`,
  shared by gameplay clients and `ModelViewer`), publish all bloom fields every
  frame:
  - Set `fBloomStrength = 0.0f` when `!gBloomEnabled.Get<bool>()` or (under
    `if constexpr (kbDebugInput)`) when `gDebugTexture.Get<bool>()`; otherwise
    publish `gBloomStrength.mfCurrent`.
  - Fold soft-knee terms on the CPU: `fThreshold = gBloomThreshold.mfCurrent`,
    `fKnee = fThreshold * gBloomSoftKnee.mfCurrent`,
    `fBloomThresholdMinusKnee = fThreshold - fKnee`,
    `fBloomKneeDouble = 2.0f * fKnee`, and
    `fBloomKneeScaleInverse = 1.0f / (4.0f * fKnee + shaders::kfEpsilon)`.
  - Assert `iMipCount >= 1 && iMipCount <= shaders::kiMaxBloomMipCount`.
  - Compute normalized heavy-tailed optical PSF weights
    `pfBloomMipWeights[0..iMipCount-1]` summing to `1.0f` from
    `fScatter = std::clamp(gBloomScatter.mfCurrent, 0.0f, 1.0f)` and
    `fRatio = 0.15f + 1.15f * fScatter` (range `[0.15, 1.30]`) via
    multiplicative recurrence (`fWeight = 1.0f`, `fWeight *= fRatio` per mip),
    normalizing by `1.0f / fWeightSum` and zeroing unused tail entries
    `[iMipCount..kiMaxBloomMipCount-1]`.

### 3. Compute shaders, math specification, project registration, and docs

- Add `Engine/Data/Shaders/Bloom/BloomDownsample.comp`,
  `Engine/Data/Shaders/Bloom/BloomBlurH.comp`, and
  `Engine/Data/Shaders/Bloom/BloomBlurVUpsample.comp`. Register all three as
  `<None>` items under filter `Engine\Data\Shaders\Bloom` across all game
  client `.vcxproj` and `.vcxproj.filters` files via `/update-vcxproj`
  (`Update-EngineVcxprojItem.ps1` and
  `Invoke-VcxprojPairCheck.ps1 -AllGameProjects`).
- Size all three compute shaders with
  `local_size_x = kiComputeTileSize, local_size_y = kiComputeTileSize` (`8x8`),
  guard out-of-bounds tail invocations against `imageSize(dstImage)`, compute
  `f2Uv = (vec2(i2Texel) + 0.5f) / vec2(i2DstSize)`, and sample with
  `kSamplerSlotLinearClamp`.
- `BloomDownsample.comp`: Set 0 `mainUniform` (binding 1), Set 1 `srcSampler`
  (`kiBloomBindingSource`), and `dstImage` (`kiBloomBindingDestination`,
  `rgba16f`). Select Mip 0 prefilter + Karis 5-block average versus Mip
  `1..N-1` linear Jimenez 13-tap via
  `int(pushConstantsLayout.f4Pipeline.x + 0.5f) ==`
  `kiBloomDownsamplePassPrefilter`.
  - **Mip 0 hardware-bilinear sampling with post-fetch prefilter guard**:
    use 13 hardware bilinear `textureLod(srcSampler, ..., 0.0f)` calls and pass
    each fetched `vec4` through `PrefilterTexel(vec4 f4Texel)` rather than
    manual 2x2 `texelFetch` bilinear reconstruction. Rationale: gameplay clears
    `mHdrTexture` with alpha `0.0f`
    (`Projects/BrokenEngineSandbox/Source/Game.h:26`), and negative alpha occurs
    only in `ModelViewer` when World background is off; `HdrResolve.frag:40-44`
    still early-outs on `texel.a < 0.0f` before bloom `mix`, and MSAA resolve
    (`SwapchainManager.cpp:94-101`) already blends silhouette coverage when MSAA
    is enabled. Keeping 13 hardware bilinear fetches avoids 52 `texelFetch`
    instructions at the accepted cost of a 1-px non-MSAA `ModelViewer`
    silhouette bleed limitation.
  - **`PrefilterTexel(vec4 f4Texel)`**:
    1. If `f4Texel.a < 0.0f || any(isnan(f4Texel))`, return `vec3(0.0f)`.
    2. `vec3 f3Color = clamp(f4Texel.rgb, vec3(0.0f), vec3(65000.0f)) *`
       `mainLayout.fPbrExposure;`
    3. `float fBrightness = max(f3Color.r, max(f3Color.g, f3Color.b));`
    4. Hue-preserving luminance clamp: if
       `fBrightness > mainLayout.fBloomMaxLuminance`, scale
       `f3Color *= mainLayout.fBloomMaxLuminance / fBrightness;` and set
       `fBrightness = mainLayout.fBloomMaxLuminance;`.
    5. CPU-folded C1 quadratic soft knee:
       `float fSoft = clamp(fBrightness - mainLayout.fBloomThresholdMinusKnee,`
       `0.0f, mainLayout.fBloomKneeDouble);`
       `fSoft = (fSoft * fSoft) * mainLayout.fBloomKneeScaleInverse;`
       `float fContribution = max(fSoft, fBrightness -`
       `mainLayout.fBloomThreshold);`
       `return f3Color * (fContribution / max(fBrightness, kfEpsilon));`
  - **Jimenez 13-tap pattern** with
    `(dx, dy) = 1.0f / vec2(textureSize(srcSampler, 0))`: outer 3x3 at
    `(+/-2dx, +/-2dy)` (`a, b, c, f, g, h, k, l, m`) and inner 2x2 diamond at
    `(+/-dx, +/-dy)` (`d, e, i, j`); 5 overlapping 2x2 boxes
    `g0 = 0.25 * (d + e + i + j)`, `g1 = 0.25 * (a + b + f + g)`,
    `g2 = 0.25 * (b + c + g + h)`, `g3 = 0.25 * (f + g + k + l)`,
    `g4 = 0.25 * (g + h + l + m)`.
  - **Mip 0 Karis 5-block average**: `kw0 = 0.500 / (1.0 + dot(g0, kRec709))`,
    `kw1..4 = 0.125 / (1.0 + dot(g1..4, kRec709))`,
    `f3Out = (g0 * kw0 + g1 * kw1 + g2 * kw2 + g3 * kw3 + g4 * kw4) /`
    `(kw0 + kw1 + kw2 + kw3 + kw4)` with `kRec709 = vec3(0.2126f, 0.7152f,`
    `0.0722f)`.
  - **Mips `1..N-1` linear Jimenez**: hardware bilinear
    `textureLod(srcSampler, ..., 0.0f)` with
    `f3Out = 0.500 * g0 + 0.125 * (g1 + g2 + g3 + g4)`.
- `BloomBlurH.comp`: Set 1 `srcSampler` (`kiBloomBindingSource`), `dstImage`
  (`kiBloomBindingDestination`, `rgba16f`). 9-tap horizontal Gaussian
  (`sigma = 2.0`) via 5 hardware bilinear taps: offset `0.0` weight
  `0.204164f`, offset `+/- 1.407333f` texels weight `0.304005f` each, offset
  `+/- 3.294215f` texels weight `0.093913f` each (sum `= 1.000000f`).
- `BloomBlurVUpsample.comp`: Set 0 `mainUniform` (binding 1), Set 1
  `srcSampler` (`kiBloomBindingSource`), `coarserSampler`
  (`kiBloomUpsampleBindingCoarser`), and `dstImage`
  (`kiBloomUpsampleBindingDestination`, `rgba16f`). Apply the same 5 bilinear
  taps vertically for `f3Blurred`, multiply by
  `mainLayout.pfBloomMipWeights[iMip]` where
  `iMip = int(pushConstantsLayout.f4Pipeline.x + 0.5f)`, and when
  `int(pushConstantsLayout.f4Pipeline.y + 0.5f) == kiBloomUpsampleEnabled`, add
  a 9-tap 3x3 tent upsample of `coarserSampler` with step
  `f2CoarseStep = mainLayout.fBloomFilterRadius /`
  `vec2(textureSize(coarserSampler, 0))` (corners `1/16`, edges `2/16`, center
  `4/16`).
- Add `Engine/Data/Shaders/Bloom/AGENTS.md` documenting the pyramid sizing,
  pre-ACES blend, and negative-alpha contract, and link it from
  `Engine/Data/Shaders/AGENTS.md`.

### 4. Pipelines, Vulkan synchronization, command recording, and HDR resolve

- In `Engine/Source/Graphics/Managers/PipelineManager.h` and
  `PipelineManager.cpp`, add `std::vector<Pipeline> mBloomDownsamplePipelines;`,
  `mBloomBlurHPipelines;`, `mBloomBlurVUpsamplePipelines;`, and
  `CreateBloomPipelines()`. Use `static constexpr std::string_view` tables
  sized to `shaders::kiMaxBloomMipCount` (`kpBloomDownsampleNames`,
  `kpBloomBlurHNames`, `kpBloomBlurVUpsampleNames` in `PipelineManager.cpp`),
  omitting heap `std::vector<std::string>` name vectors from
  `PipelineManager.h`. Create direct compute pipelines
  (`PipelineFlags::kCompute | PipelineFlags::kPushConstants` for Downsample and
  BlurVUpsample; `PipelineFlags::kCompute` for BlurH), binding Set 1
  descriptors only with `.iExplicitBinding` (omitting redundant Set 0 entries
  because `mGlobalDescriptorSets` already binds `mainUniform` at Set 0
  binding 1). Bind `&gpTextureManager->mWhiteTexture` as `coarserSampler` for
  the coarsest mip (`iMip == iMipCount - 1`).
- In `Engine/Source/Graphics/Managers/PipelineManager.cpp:148-163`, bind
  `mBloomTextures.at(0)` on `kPipelineHdrResolve` at
  `shaders::kiHdrResolveBindingBloom`.
- In `Engine/Source/Graphics/Managers/SwapchainManager.cpp:112-135`, add
  `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT` to `mHdrVkRenderPass` incoming
  `EXTERNAL -> 0` `srcStageMask` and outgoing `0 -> EXTERNAL` `dstStageMask` so
  Vulkan sync validation tracks compute reads of `mHdrTexture` after the image
  render pass and before the next frame's clear.
- In `Engine/Source/Graphics/Managers/CommandBufferRecordMain.h` and
  `CommandBufferRecordMain.cpp:78-80`, add
  `RecordBloom(vkCommandBuffer, iCommandBuffer)` inside `kGpuTimerImage`
  immediately after `RecordImageRenderPass`, gated on
  `gBloomEnabled.Get<bool>()` and (under `if constexpr (kbDebugInput)`)
  `!gDebugTexture.Get<bool>()`. Barrier sequence:
  - Downsample `i = 0..N-1`: transition `mBloomTextures[i]`
    `kShaderReadOnly -> kComputeReadWrite`, dispatch `BloomDownsample`,
    transition `mBloomTextures[i]` `kComputeReadWrite -> kComputeReadOnly`.
  - Bottom-up `i = N-1..0`: transition `mBloomScratchTextures[i]`
    `kComputeReadOnly -> kComputeReadWrite`, dispatch `BloomBlurH`, transition
    `mBloomScratchTextures[i]` `kComputeReadWrite -> kComputeReadOnly`;
    transition `mBloomTextures[i]` `kComputeReadOnly -> kComputeReadWrite`,
    dispatch `BloomBlurVUpsample`, transition `mBloomTextures[i]`
    `kComputeReadWrite -> kShaderReadOnly`. Leave `mBloomScratchTextures[i]`
    parked in `TextureLayout::kComputeReadOnly` with no post-BlurVUpsample
    barrier.
- In `Engine/Data/Shaders/HdrResolve.frag:17, 40-52`, bind `bloomSampler` at
  `kiHdrResolveBindingBloom`, and after the `texel.a < 0.0f` early-out and
  `fPbrExposure` multiply, apply
  `if (mainLayout.fBloomStrength > 0.0f) { hdr = mix(hdr,`
  `texture(bloomSampler, f2InTexcoord).rgb, mainLayout.fBloomStrength); }`
  before `ACESFilm(hdr)`.

### 5. Settings persistence, UI, profiling, capture, and ModelViewer

- **Player toggle and settings persistence**:
  - Add `inline Wrapper gBloomEnabled(true);` in
    `Engine/Source/Ui/GraphicsSettingsWrappersBase.h` and poll it in
    `Engine/Source/Graphics/Graphics.cpp:701-712` at
    `DestroyType::kCommandBuffers`.
  - In `Engine/Source/Ui/GraphicsSettings.cpp:15-57, 88-141, 265-346`, add
    `GraphicsSettingsFlags::kBloom = 1 << 7` (preserving
    `sizeof(GraphicsSettings) == 68` and all `BT_OFFSETOF` asserts), bump
    `GraphicsSettings::kiVersion` from `30` to `31`, add `kBloom` to
    `kuiValidFlags`, and wire save, load, and reset. Because all 8 bits of
    `uint8_t` `GraphicsSettingsFlags` are now assigned
    (`kuiValidFlags == std::numeric_limits<uint8_t>::max()`), replace the
    vacuous `(std::to_underlying(rGraphicsSettings.flags.meFlags) &`
    `~kuiValidFlags) != 0` runtime check in `FindInvalidGraphicsSetting` with
    `static_assert(kuiValidFlags == std::numeric_limits<uint8_t>::max(), ...)`
    so a future freed bit forces restoring a runtime mask check. Keep all
    remaining range, enum, and boolean-byte checks intact.
  - In `Engine/Source/Ui/Screens/GraphicsMenuScreen.cpp:211-215`, place
    `ImGui::Separator(); WrapperToggle("Bloom", &gBloomEnabled);` at top level
    in the right column after `WrapperToggle("Wind", &gWindEnabled);`, outside
    Lighting's `ImGui::BeginDisabled(!gLightingEnabled.Get<bool>())` block
    (`:190-198`), because bloom reads `mHdrTexture` independently of dynamic
    world lighting.
- **Tweaks controls and starting defaults**:
  - Append to `Engine/Source/Ui/PbrWrappersBase.h` and render in matching order
    and exact identifier words under a `"Bloom"` separator in
    `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenPbr.cpp`'s
    `"Post Processing"` subtab (`:65-75`):
    - `gBloomStrength`: default `0.06f`, range `[0.0f, 0.5f]`
    - `gBloomThreshold`: default `0.8f`, range `[0.0f, 5.0f]` (`0.0` = pure
      thresholdless)
    - `gBloomSoftKnee`: default `0.5f`, range `[0.0f, 1.0f]`
    - `gBloomMaxLuminance`: default `16.0f`, range `[1.0f, 64.0f]`
    - `gBloomScatter`: default `0.65f`, range `[0.0f, 1.0f]`
    - `gBloomFilterRadius`: default `1.0f`, range `[0.5f, 2.0f]`
- **GPU profiling and render-target readback**:
  - Add `kGpuTimerBloom` and `"    Bloom"` immediately after
    `kGpuTimerSceneResolve` in `Engine/Source/Profile/ProfileManager.h:224-279`,
    timed inside `CommandBufferRecordMain::RecordBloom`.
  - Add `"Bloom[0-N]"` to `kpcValidDumpNames` (`Screenshot.cpp:212-217`), add a
    `"Bloom"` branch to `ResolveRenderTarget` (`Screenshot.cpp:221-319`), and
    add an early-return guard in `ValidateDumpRenderTargetRequest`
    (`Screenshot.cpp:521-536`) when
    `rRequest.name == "Bloom" && rRenderTargetTextures.mBloomTextures.empty()`
    (mirroring `"Spread"` while minimized; `R16G16B16A16_SFLOAT` readback
    requires `"raw": true`). Omit any edit to
    `.agents/skills/agent-harness/references/command-reference.md`.
- **ModelViewer and docs**:
  - Add `engine::WrapperToggle("Bloom", &engine::gBloomEnabled);` to the
    `"Render quality"` panel in
    `Projects/ModelViewer/Source/ModelViewerUi.cpp:276-306`.
  - Sync `Engine/Source/Graphics/Managers/AGENTS.md` and
    `Engine/Source/Ui/AGENTS.md:102-111` (noting `Bloom` defaults on, Defaults
    restores it, and all 8 `GraphicsSettingsFlags` bits are assigned).

## Critical files

- `Engine/Data/Shaders/ShaderLayoutsBase.h`
- `Engine/Data/Shaders/ShaderMainLayout.h`
- `Engine/Data/Shaders/HdrResolve.frag`
- `Engine/Data/Shaders/Bloom/BloomDownsample.comp`
- `Engine/Data/Shaders/Bloom/BloomBlurH.comp`
- `Engine/Data/Shaders/Bloom/BloomBlurVUpsample.comp`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.h`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp`
- `Engine/Source/Graphics/Managers/TextureManager.cpp`
- `Engine/Source/Graphics/Managers/PipelineManager.h`
- `Engine/Source/Graphics/Managers/PipelineManager.cpp`
- `Engine/Source/Graphics/Managers/SwapchainManager.cpp`
- `Engine/Source/Graphics/Managers/CommandBufferRecordMain.h`
- `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp`
- `Engine/Source/Graphics/Graphics.cpp`
- `Engine/Source/Graphics/Render/LightingUniforms.cpp`
- `Engine/Source/Graphics/Screenshot.cpp`
- `Engine/Source/Profile/ProfileManager.h`
- `Engine/Source/Ui/GraphicsSettingsWrappersBase.h`
- `Engine/Source/Ui/GraphicsSettings.cpp`
- `Engine/Source/Ui/PbrWrappersBase.h`
- `Engine/Source/Ui/Screens/GraphicsMenuScreen.cpp`
- `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenPbr.cpp`
- `Projects/ModelViewer/Source/ModelViewerUi.cpp`

## In scope

- **Shaders and project membership**:
  - `Engine/Data/Shaders/ShaderLayoutsBase.h`: `kVkFormatBloom`,
    `kiMaxBloomMipCount`, Set 1 bloom/HDR-resolve binding constants, and bloom
    push-constant mode selector constants.
  - `Engine/Data/Shaders/ShaderMainLayout.h`: `MainLayout` bloom scalar fields
    (including CPU-folded soft-knee terms and raw `fBloomThreshold`) and
    `pfBloomMipWeights[kiMaxBloomMipCount]`.
  - `Engine/Data/Shaders/Bloom/BloomDownsample.comp`, `BloomBlurH.comp`,
    `BloomBlurVUpsample.comp`: new 3-stage compute bloom pyramid shaders.
  - `Engine/Data/Shaders/HdrResolve.frag` (`:17, 40-52`): bind `bloomSampler`
    and apply pre-ACES linear `mix` after the negative-alpha early-out and
    exposure multiply.
  - Game client `.vcxproj` and `.vcxproj.filters` files (via `/update-vcxproj`):
    register the three `Engine/Data/Shaders/Bloom/*.comp` files as `<None>`
    items under filter `Engine\Data\Shaders\Bloom`.
- **Renderer managers, recording, uniforms, profiling, and capture**:
  - `Engine/Source/Graphics/Managers/RenderTargetTextures.h` and
    `RenderTargetTextures.cpp` (`Create`, `CreateBloomTextures`,
    `DestroyBloomTextures`, `kpBloomNames`, `kpBloomScratchNames`): bloom mip
    pyramid and `kComputeReadOnly` scratch textures.
  - `Engine/Source/Graphics/Managers/TextureManager.cpp` (`~TextureManager`
    `:284-292`, `DestroyScreenDependentResources` `:294-303`): call
    `DestroyBloomTextures()`.
  - `Engine/Source/Graphics/Managers/PipelineManager.h` and
    `PipelineManager.cpp` (`CreateBloomPipelines`, `kpBloom*Names`,
    `kPipelineHdrResolve` `:148-163`): bloom compute pipelines and
    `bloomSampler` binding.
  - `Engine/Source/Graphics/Managers/SwapchainManager.cpp`
    (`pVkHdrSubpassDependencies` `:112-135`): add
    `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT` to incoming/outgoing external
    dependencies.
  - `Engine/Source/Graphics/Managers/CommandBufferRecordMain.h` and
    `CommandBufferRecordMain.cpp` (`Record` `:78-80`, `RecordBloom`): record
    bloom passes and layout transitions inside `kGpuTimerImage`.
  - `Engine/Source/Graphics/Graphics.cpp` (`Refresh` `:701-712`): poll
    `gBloomEnabled` at `DestroyType::kCommandBuffers`.
  - `Engine/Source/Graphics/Render/LightingUniforms.cpp`
    (`RenderLightingMain` `:287-291`): publish bloom uniforms, CPU-folded
    soft-knee terms, and normalized heavy-tailed PSF weights.
  - `Engine/Source/Profile/ProfileManager.h` (`GpuTimers` `:224`,
    `kpGpuTimerNames` `:232-279`): add `kGpuTimerBloom` and `"    Bloom"`.
  - `Engine/Source/Graphics/Screenshot.cpp` (`kpcValidDumpNames` `:212-217`,
    `ResolveRenderTarget` `:221-319`, `ValidateDumpRenderTargetRequest`
    `:521-536`): add `"Bloom[0-N]"` readback and minimized empty-vector guard.
- **UI, settings persistence, ModelViewer, and docs**:
  - `Engine/Source/Ui/GraphicsSettingsWrappersBase.h`: add `gBloomEnabled`.
  - `Engine/Source/Ui/GraphicsSettings.cpp` (`GraphicsSettingsFlags`,
    `GraphicsSettings::kiVersion`, `SaveGraphicsSettings`,
    `FindInvalidGraphicsSetting`, `LoadGraphicsSettings`,
    `ResetGraphicsSettings`): add `kBloom = 1 << 7`, bump version `30 -> 31`,
    replace vacuous undefined-flag mask branch with `static_assert`, and wire
    save/load/reset.
  - `Engine/Source/Ui/Screens/GraphicsMenuScreen.cpp` (`:211-215`): add
    top-level `Bloom` toggle after `Wind`, outside Lighting's `BeginDisabled`.
  - `Engine/Source/Ui/PbrWrappersBase.h` and
    `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenPbr.cpp` (`:65-75`):
    add bloom float wrappers and matching `"Bloom"` sliders.
  - `Projects/ModelViewer/Source/ModelViewerUi.cpp` (`:276-306`): add `Bloom`
    toggle under `"Render quality"`.
  - `Engine/Data/Shaders/Bloom/AGENTS.md`, `Engine/Data/Shaders/AGENTS.md`,
    `Engine/Source/Graphics/Managers/AGENTS.md`, and
    `Engine/Source/Ui/AGENTS.md` (`:102-111`).

## Out of scope

- Any change to dynamic lighting, terrain/water lighting, day-cycle sky
  ambient, PBR IBL ambient, or island AO.
- Reading `mpLightingTextures` or `mpCombineTextures` for bloom (bloom reads
  `SwapchainManager::mHdrTexture` alone).
- Lens dirt masks, anamorphic streak bloom, chromatic aberration, 2D FFT
  aperture convolution, or auto-exposure / eye adaptation.
- Re-tuning existing emitter intensities (explosions, visible lights, water
  specular, emissive models) beyond the bloom defaults listed above.
- Modifying `ModelViewer`'s `LightingPreset` v5 schema or adding bloom sliders
  to `kLightingDescriptors`.
- Adding localization rows to `LocalizationBase.h`/`.cpp` or changing
  simulation/deterministic `Frame`/`PostRender` state.
- Editing `.agents/skills/agent-harness/references/command-reference.md`.

## Acceptance criteria

1. **Builds, DataPacker export, and `.vcxproj` membership**:
   - Run `/compile` Local generation builds for `BrokenEngineSandbox` (Server
     and Client, Debug and Release) and `ModelViewer` (Debug and Release),
     including `DataPacker` export of `Engine/Data/Shaders/Bloom/*.comp` and
     `Engine/Data/Shaders/HdrResolve.frag`. Expect zero errors, zero warnings,
     and clean shader export.
   - Run `/update-vcxproj` `Invoke-VcxprojPairCheck.ps1 -AllGameProjects` and
     confirm all three `Engine/Data/Shaders/Bloom/*.comp` files are registered
     as `<None>` items under filter `Engine\Data\Shaders\Bloom` across all game
     client projects with zero drift.
2. **Runtime Vulkan validation and bloom render-target readback**
   (`/agent-harness`, `BrokenEngineSandbox` Server + Client `Debug|x64`):
   - Launch a fresh Debug `BrokenEngineSandboxServer` + `BrokenEngineSandbox`
     pair with Vulkan validation and sync validation enabled
     (`kbVulkanDebugLayers`) and capture the client log.
   - Run `window_state {"minimized":false}`, verify normal world rendering,
     toggle `F2` debug texture view on then off (`key {"key":"F2"}`), resize
     (`resize {"width":1024,"height":576}`), open `GraphicsMenu` via
     `key {"key":"Escape"}` then `click {"label":"GRAPHICS"}`, toggle `Bloom`
     off then on and `Multisampling` off then on via `click`, run
     `dump_render_target {"name":"Bloom","index":i,"raw":true}` for every mip
     `i = 0..N-1`, and run `flush_logs`.
   - Expect zero `DebugUtilsCallback` and zero `DEBUG_BREAK at` lines in the
     client log, and every `Bloom[i]` dump returns `ok: true` with format
     `R16G16B16A16_SFLOAT` and halving extents matching the sizing rule.
3. **Settings persistence and trust boundary** (`/agent-harness` + code read,
   `BrokenEngineSandbox` Server + Client `Debug|x64`):
   - Launch a Debug pair with a dedicated app-data directory. Open
     `GraphicsMenu` via `Escape -> GRAPHICS`, click `Bloom` off, click `Back`
     (persisting v31 `GraphicsSettings.bin`), quit, and relaunch with
     `-ReuseAppData` and a fresh `-LogFile`. Open `GraphicsMenu`, run
     `describe_ui` (expect `Bloom` `checked: false`), click `Defaults`, and run
     `describe_ui` (expect `Bloom` `checked: true`).
   - By code read of `Engine/Source/Ui/GraphicsSettings.cpp` and
     `Engine/Source/File/FileManager.h:266-304` (no hand-edited file), verify
     `GraphicsSettings::kiVersion == 31` rejects v30 files cleanly on load,
     `sizeof(GraphicsSettings) == 68` and all `BT_OFFSETOF` asserts pass,
     `static_assert(kuiValidFlags == std::numeric_limits<uint8_t>::max())`
     replaces the vacuous undefined-flag mask branch, and all remaining
     `FindInvalidGraphicsSetting` range, enum, and boolean-byte checks remain
     intact.
4. **Determinism/CRC, world-hidden safety, and bloom contract checks** (code
   read):
   - Inspect `git diff --name-only` against session baseline: expect zero edits
     under `Engine/Source/Frame/` or `Projects/*/Source/Frame/` (independent
     signal: `BrokenEngineSandboxServer` Debug and Release build cleanly).
   - Inspect `CommandBufferManager::SubmitUiOnlyCommandBuffer` and
     `ImGuiManager::Submit` (`bAfterMain == false`): world-hidden frames skip
     Global/Main submissions and HDR resolve, touching no bloom targets.
   - Inspect `BloomDownsample.comp`, `BloomBlurH.comp`,
     `BloomBlurVUpsample.comp`, `HdrResolve.frag`, `LightingUniforms.cpp`,
     `GraphicsMenuScreen.cpp`, `PbrWrappersBase.h`, `TweaksScreenPbr.cpp`,
     `ProfileManager.h`, `RenderTargetTextures.cpp`, and `PipelineManager.cpp`:
     confirm 13 hardware bilinear `textureLod` calls with post-fetch
     `PrefilterTexel` (`f4Texel.a < 0.0f || any(isnan(f4Texel))`), CPU-folded
     soft-knee uniforms, `sum(pfBloomMipWeights) == 1.0`, `HdrResolve.frag`
     negative-alpha early-out before bloom `mix` and `ACESFilm`, `Bloom` toggle
     outside Lighting's `BeginDisabled`, exact identifier word/order alignment
     between `PbrWrappersBase.h` and `TweaksScreenPbr.cpp`, `kGpuTimerBloom`
     under `kGpuTimerImage` with `kpGpuTimerNames` `static_assert`,
     `constexpr std::string_view` name tables, and `kComputeReadOnly` parking
     for `mBloomScratchTextures`.
5. **ModelViewer runtime validation** (`/agent-harness` + code read,
   `ModelViewer` `Debug|x64`):
   - Run `Invoke-ModelViewerCapture.ps1` in default orbit mode (World
     background on) and with `-Flight`, and inspect `ModelViewer.log`. Expect
     `code == "ok"`, `exitCode == 0`, `windowVisible == false`, empty
     `crashReports`, and zero `DebugUtilsCallback` or `DEBUG_BREAK at` lines.
   - Verify by code read of `ModelViewerUi.cpp`, `TweaksScreenPbr.cpp`,
     `BloomDownsample.comp`, and `HdrResolve.frag` that World background off
     shows exact ungraded `Background gray` on background pixels and that
     `Render quality -> Bloom` and `F3` Tweaks bloom sliders drive the shared
     engine wrappers.
6. **Human visual sign-off** (`.agents/references/visual-verification.md`):
   - Pause before landing and present the absolute worktree `.sln` paths for
     `BrokenEngineSandbox.sln`, `BrokenEngineSandboxServer.sln`, and
     `ModelViewer.sln` so the user verifies HDR bloom halo quality on
     explosions, visible lights, emissive models, and ocean specular without
     firefly strobing or box/cross artifacts, plus `ModelViewer` with World
     background off, `Render quality -> Bloom`, and `F3` Tweaks bloom sliders.

## Notes

- **Risk tier trigger**: Tier 3 — changes CPU/GPU data layout
  (`Engine/Data/Shaders/ShaderMainLayout.h` `MainLayout`), changes persisted
  settings serialization and trust-boundary validation
  (`Engine/Source/Ui/GraphicsSettings.cpp` `GraphicsSettings::kiVersion`
  `30 -> 31` and `GraphicsSettingsFlags::kBloom`), and spans independently
  owned subsystems (Graphics, Shaders, Profile, UI/Settings, and ModelViewer).
- **Determinism / CRC / Replay / Wire**: client-only rendering, profiling, and
  settings UI; no edits to `Frame/`, `PostRender`, CRC, replay streams, or
  network wire records.
- **Affinity / Threading / Allocation**: all changed C++ sources are
  client-only (`BT_CLIENT`) and run on the owning render/main thread during
  ordinary frame recording, uniform publication, and swapchain/screen-dependent
  recreation; `mBloomTextures`, `mBloomScratchTextures`, and bloom pipelines
  rebuild only on screen-dependent/pipeline recreation (never per frame), and
  mip/pipeline name tables use `static constexpr std::string_view` with zero
  heap string allocations.
- **Negative-alpha invariant**: `HdrResolve.frag:40-44` early-outs on
  `texel.a < 0.0f` before bloom `mix` and `ACESFilm`, and
  `BloomDownsample.comp` Mip 0 prefilter applies `PrefilterTexel`
  (`f4Texel.a < 0.0f || any(isnan(f4Texel))`) after each of its 13 hardware
  bilinear `textureLod` calls. Because gameplay clears `mHdrTexture` with alpha
  `0.0f` (`Projects/BrokenEngineSandbox/Source/Game.h:26`) and MSAA resolve
  (`Engine/Source/Graphics/Managers/SwapchainManager.cpp:94-101`) already
  blends silhouette coverage when MSAA is on, the sole limitation is an
  accepted 1-px non-MSAA `ModelViewer` silhouette boundary between an opaque
  model and the negative-alpha background; interior background pixels still
  show exact ungraded `Background gray` with zero bloom bleed and zero NaN
  propagation.
- **Energy conservation and NaN safety**: `sum(pfBloomMipWeights) == 1.0`,
  `HdrResolve.frag` blends bloom linearly before ACES via
  `mix(hdr, bloom, fBloomStrength)`, and NaN/Inf/negative-alpha inputs in
  `mHdrTexture` clamp or zero in `PrefilterTexel` to produce finite output.
- **Settings compatibility**: no backward compatibility for `GraphicsSettings`
  v30 — bumping `GraphicsSettings::kiVersion` to `31` cleanly rejects v30 files
  and restores defaults (`gBloomEnabled == true`).
