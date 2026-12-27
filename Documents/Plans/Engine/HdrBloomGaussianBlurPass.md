<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-26T17:44:08.268Z","dependsOn":[],"tier":3} -->
# Optional Per-Mip Separable Gaussian Blur Pass for HDR Compute Bloom

## Context

HDR compute bloom currently runs a 2-stage self-filtering Jimenez pyramid over
`SwapchainManager::mHdrTexture` using one single-mip `R16G16B16A16_SFLOAT`
texture per level (`RenderTargetTextures::mBloomTextures` in
`Engine/Source/Graphics/Managers/RenderTargetTextures.cpp:155-204`):

- `Engine/Data/Shaders/Bloom/BloomDownsample.comp:1-107` runs Mip 0 prefilter
  and Karis 5-block averaging, linear 13-tap overlapping downsampling on Mips
  `1..N-1`, and multiplies the coarsest mip (`iMip == iLastMip`) by
  `MainLayout.pfBloomMipWeights[iMip]`.
- `Engine/Data/Shaders/Bloom/BloomUpsample.comp:1-45` runs bottom-up in-place
  (`imageLoad` + `imageStore`) 3x3 tent upsampling on Mips `N-2..0` with
  CPU-folded `pf2BloomSizeInverse` and `pf2BloomUpsampleCoarseStep`
  (`Engine/Source/Graphics/Render/LightingUniforms.cpp:312-360`).
- `CommandBufferRecordMain::RecordBloom`
  (`Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp:705-732`)
  records the pyramid under `kGpuTimerBloom`, gated by
  `CommandBufferManagerFlags::kBloomRecorded` in `CommandBufferManager::mFlags`
  (`Engine/Source/Graphics/Managers/CommandBufferManager.cpp:41`).
- `Engine/Data/Shaders/HdrResolve.frag:48-55` adds `bloomSampler` linearly
  before `ACESFilm(hdr)` via explicit `textureLod(..., 0.0f)`.
- `Engine/Source/Ui/Screens/GraphicsMenuScreen.cpp:217-220` exposes a binary
  `Bloom` toggle (`gBloomEnabled`), persisted in `GraphicsSettings.bin` v31 via
  `GraphicsSettingsFlags::kBloom = 1 << 7`
  (`Engine/Source/Ui/GraphicsSettings.cpp:23-29`), and
  `Projects/ModelViewer/Source/ModelViewerUi.cpp:307` exposes a session-only
  `Bloom` toggle under `"Render quality"`.

When selecting the 2-stage Jimenez pyramid, the user explicitly requested a
follow-up Plan to add an optional per-mip separable 9-tap Gaussian blur stage
(horizontal and vertical compute blur shaders with ping-pong scratch targets),
noting that it could be exposed as a graphics settings quality toggle. Without
that pass, highlight energy spreads only through the 13-tap downsample and 3x3
tent upsample kernels, with no higher-quality smoother optical halo option.

## Unresolved decisions

### 1. Player control surface and persistence

How should the extra per-mip separable Gaussian blur stage be selected at
runtime?

- **Option 1 (Author recommendation): Two-level `Bloom Quality` setting
  (`Standard` / `High`) persisted in `GraphicsSettings.bin` v32.**
  - `Standard` (0) keeps the existing 2-stage self-filtering Jimenez pyramid
    (`BloomDownsample.comp` + `BloomUpsample.comp`) with zero scratch targets.
  - `High` (1) runs the 3-stage pyramid (`BloomDownsample.comp` +
    `BloomBlurH.comp` + `BloomBlurVUpsample.comp`) with ping-pong scratch
    targets (`mBloomScratchTextures`).
  - Mirrors `gObjectShadowsBlurLevel`'s two-level pattern
    (`Engine/Source/Ui/GraphicsQualityWrappersBase.h:27`,
    `Engine/Source/Ui/Screens/GraphicsMenuScreen.cpp:182-185`), nested inside
    `ImGui::BeginDisabled(!gBloomEnabled.Get<bool>())` below `Bloom` in
    `GraphicsMenuScreen.cpp:217-220`, with a matching session-only selector in
    `Projects/ModelViewer/Source/ModelViewerUi.cpp:307`.
  - Trade-offs: Players and reviewers can A/B-compare both modes live and lower
    bloom cost on weaker GPUs without losing the 2-stage path; requires bumping
    `GraphicsSettings::kiVersion` (`31 -> 32`) and maintaining both upsample
    shaders.
- **Option 2: Unconditionally replace the 2-stage upsample with the 3-stage
  Gaussian blur pass whenever `Bloom` is enabled.**
  - Drops `BloomUpsample.comp` and keeps `GraphicsSettings.bin` at v31.
  - Trade-offs: Single shader path and no settings schema bump; removes the
    cheaper 2-stage path and doubles bloom VRAM for every player with Bloom on.
- **Option 3: Tweaks-only debug toggle (`gBloomGaussianBlur` in
  `Engine/Source/Ui/PbrWrappersBase.h`).**
  - Trade-offs: Enables Debug A/B comparison without touching
    `GraphicsSettings.bin` or `GraphicsMenuScreen.cpp`; keeps the quality choice
    inaccessible in Release builds.

### 2. Gaussian blur width / sigma configurability

Should the 9-tap separable Gaussian kernel use fixed `sigma = 2.0` weights or
an adjustable Tweaks slider?

- **Option 1 (Author recommendation): Fixed `sigma = 2.0` 5-tap bilinear
  kernel in the blur shaders.**
  - Uses constant bilinear tap offsets (`0.0`, `+/-1.407333`, `+/-3.294215`
    texels) and weights (`0.204164`, `0.304005`, `0.093913`, sum `= 1.000000`).
  - Trade-offs: Zero `MainLayout` uniform-buffer changes and zero per-frame CPU
    weight folding; changing sigma later requires editing shader constants.
- **Option 2: Live `gBloomBlurSigma` Tweaks slider folded into `MainLayout`.**
  - Adds a float wrapper in `Engine/Source/Ui/PbrWrappersBase.h`, a slider in
    `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenPbr.cpp:74-81`, and
    CPU-folded bilinear tap offsets and weights in
    `Engine/Data/Shaders/ShaderMainLayout.h:131-143` populated via local stack
    staging in `RenderLightingMain`
    (`Engine/Source/Graphics/Render/LightingUniforms.cpp:312-360`).
  - Trade-offs: Allows live halo-softness tuning at runtime; grows `MainLayout`
    and adds per-frame CPU weight-folding math.

## Design

The design below describes the author's recommended path (Decision 1 Option 1
and Decision 2 Option 1). If the user picks another option during Plan review,
adjust the settings/UI or uniform sections accordingly before implementation.

### 1. Ping-pong scratch textures (`RenderTargetTextures`, `TextureManager`)

- Add `std::vector<Texture> mBloomScratchTextures;` alongside `mBloomTextures`
  in `Engine/Source/Graphics/Managers/RenderTargetTextures.h:99`.
- In `RenderTargetTextures::CreateBloomTextures()`
  (`Engine/Source/Graphics/Managers/RenderTargetTextures.cpp:155-204`):
  - When `High` quality is active, size `mBloomScratchTextures` up front to
    `iMipCount` via `std::vector<Texture>(static_cast<size_t>(iMipCount))` using
    a `static constexpr std::string_view kpBloomScratchNames[]` table sized to
    `shaders::kiMaxBloomMipCount` (checked with `static_assert`).
  - Create each scratch mip with the matching mip extent, `iMipLevels = 1`,
    `shaders::kVkFormatBloom` (`VK_FORMAT_R16G16B16A16_SFLOAT`),
    `VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT` (no transfer bits
    required because `dump_render_target` reads `mBloomTextures` and
    `BloomBlurH` overwrites every texel before `BloomBlurVUpsample` reads it),
    parked in `TextureLayout::kComputeReadOnly`
    (`Engine/Source/Graphics/Objects/Texture.h:30`).
  - When `Standard` quality is active, clear `mBloomScratchTextures` so no
    scratch VRAM is allocated.
- In `TextureManager::DestroyScreenDependentResources()`
  (`Engine/Source/Graphics/Managers/TextureManager.cpp:307-316`), call
  `mRenderTargetTextures.mBloomScratchTextures.clear();` alongside
  `mRenderTargetTextures.mBloomTextures.clear();`.

### 2. Shared bindings and compute shaders (`Engine/Data/Shaders/`)

- In `Engine/Data/Shaders/ShaderLayoutsBase.h:190-193`, add Set 1 binding
  constants `kiBloomUpsampleBindingCoarser = 3` and
  `kiBloomUpsampleBindingDestination = 4` next to `kiBloomBindingSource = 2`
  and `kiBloomBindingDestination = 3`.
- Add `Engine/Data/Shaders/Bloom/BloomBlurH.comp` and
  `Engine/Data/Shaders/Bloom/BloomBlurVUpsample.comp`:
  - Both declare `local_size_x = kiComputeTileSize` and
    `local_size_y = kiComputeTileSize` (`8x8`), early-return when
    `any(greaterThanEqual(i2Texel, imageSize(dstImage)))`, use unflagged
    combined samplers (`kSamplerSlotLinearClamp`), and read CPU-folded
    `mainLayout.pf2BloomSizeInverse[iMip + 1]`
    (`Engine/Data/Shaders/ShaderMainLayout.h:142`) rather than computing
    `1.0f / vec2(textureSize(...))` per invocation.
  - `BloomBlurH.comp`: Set 0 `mainUniform` (`kiGlobalBindingMainUniform`), Set 1
    `srcSampler` (`kiBloomBindingSource`), and `dstImage`
    (`kiBloomBindingDestination`, `rgba16f` `writeonly image2D`). Decodes
    `iMip = int(pushConstantsLayout.f4Pipeline.x + 0.5f)`, computes
    `f2Uv = (vec2(i2Texel) + 0.5f) * mainLayout.pf2BloomSizeInverse[iMip + 1]`
    and `fStepX = mainLayout.pf2BloomSizeInverse[iMip + 1].x`, evaluates the
    5-tap bilinear horizontal 9-tap Gaussian (`sigma = 2.0`: `0.0 -> 0.204164f`,
    `+/-1.407333f -> 0.304005f`, `+/-3.294215f -> 0.093913f`, sum `= 1.000000f`)
    via `textureLod(srcSampler, ..., 0.0f)`, and stores `vec4(f3Out, 1.0f)`.
  - `BloomBlurVUpsample.comp`: Set 0 `mainUniform`
    (`kiGlobalBindingMainUniform`), Set 1 `srcSampler` (`kiBloomBindingSource`),
    `coarserSampler` (`kiBloomUpsampleBindingCoarser`), and `dstImage`
    (`kiBloomUpsampleBindingDestination`, `rgba16f` `writeonly image2D`).
    Decodes `iMip = int(pushConstantsLayout.f4Pipeline.x + 0.5f)` and
    `iLastMip = int(pushConstantsLayout.f4Pipeline.y + 0.5f)`, evaluates the
    same 5 bilinear taps vertically using
    `fStepY = mainLayout.pf2BloomSizeInverse[iMip + 1].y`, scales the vertical
    blur by `mainLayout.pfBloomMipWeights[iMip]`, and when `iMip < iLastMip`,
    adds the 9-tap 3x3 tent upsample of `coarserSampler` at
    `mainLayout.pf2BloomUpsampleCoarseStep[iMip]` (corners `1/16`, edges `2/16`,
    center `4/16`).
- `Engine/Data/Shaders/Bloom/BloomDownsample.comp:97-103` already skips
  coarsest-mip PSF weighting whenever `iMip != iLastMip`. On the 3-stage path,
  passing `static_cast<float>(iMipCount)` as an out-of-range sentinel for
  `pushConstantsLayout.f4Pipeline.y` (which `BloomDownsample.comp:58` decodes
  via `int(f4Pipeline.y + 0.5f)`) lets `BloomDownsample.comp` leave every mip
  unweighted so `BloomBlurVUpsample.comp` applies `pfBloomMipWeights[iMip]`
  once across all mips `N-1..0` (including single-mip pyramids where
  `iMipCount == 1`), with no shader change required in `BloomDownsample.comp`.
- Register `BloomBlurH.comp` and `BloomBlurVUpsample.comp` as `<None>` items
  under filter `Engine\Data\Shaders\Bloom` across all game client `.vcxproj`
  and `.vcxproj.filters` files via `/update-vcxproj`.

### 3. Pipelines, command recording, and recreation

- In `Engine/Source/Graphics/Managers/PipelineManager.h:106-107`, add
  `std::vector<Pipeline> mBloomBlurHPipelines;` and
  `std::vector<Pipeline> mBloomBlurVUpsamplePipelines;`.
- In `PipelineManager::CreateBloomPipelines()`
  (`Engine/Source/Graphics/Managers/PipelineManager.cpp:404-466`):
  - Keep `mBloomDownsamplePipelines` for both modes.
  - When `mBloomScratchTextures` is empty (`Standard`), build
    `mBloomUpsamplePipelines` (`iMipCount - 1`) and leave both blur vectors
    empty.
  - When `mBloomScratchTextures` is populated (`High`), leave
    `mBloomUpsamplePipelines` empty and size `mBloomBlurHPipelines` and
    `mBloomBlurVUpsamplePipelines` up front to `iMipCount` with
    `static constexpr std::string_view` name tables (`kpBloomBlurHNames`,
    `kpBloomBlurVUpsampleNames`), creating direct compute pipelines
    (`PipelineFlags::kCompute | PipelineFlags::kPushConstants`) with Set 1
    `.iExplicitBinding` descriptors only (`mbPerCommandBuffer == false`):
    - `mBloomBlurHPipelines[i]`: `kiBloomBindingSource` ->
      `&rTextures.mBloomTextures.at(i)`, `kiBloomBindingDestination` ->
      `&rTextures.mBloomScratchTextures.at(i)`.
    - `mBloomBlurVUpsamplePipelines[i]`: `kiBloomBindingSource` ->
      `&rTextures.mBloomScratchTextures.at(i)`,
      `kiBloomUpsampleBindingCoarser` ->
      `i < iMipCount - 1 ? &rTextures.mBloomTextures.at(i + 1) :`
      `&gpTextureManager->mWhiteTexture`, `kiBloomUpsampleBindingDestination` ->
      `&rTextures.mBloomTextures.at(i)`.
- In `Engine/Source/Graphics/Graphics.h:38-51` and `Graphics.cpp:704-715`:
  - Add `DestroyFlags::kBloomTextures` and handle it in `Graphics::Create()` by
    rebuilding bloom textures (`CreateBloomTextures()`) ahead of
    `PipelineManager` recreation when textures survive a pipeline-tier rebuild.
  - Poll the Bloom quality wrapper in `Graphics::Refresh()` at
    `DestroyType::kPipelines` with `DestroyFlags::kBloomTextures`.
- In `CommandBufferRecordMain::RecordBloom()`
  (`Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp:705-732`):
  - Select the 3-stage path when `mBloomBlurHPipelines` is non-empty (still
    gated overall by `CommandBufferManagerFlags::kBloomRecorded` in
    `gpCommandBufferManager->mFlags`):
    - Downsample `i = 0..iMipCount-1`: transition `mBloomTextures[i]`
      `kShaderReadOnly -> kComputeReadWrite`, dispatch
      `mBloomDownsamplePipelines[i]` with push constants
      `{static_cast<float>(i), static_cast<float>(iMipCount), 0.0f, 0.0f}`,
      transition `mBloomTextures[i]` `kComputeReadWrite -> kComputeReadOnly`.
    - Bottom-up `i = iMipCount - 1` down to `0`:
      1. Transition `mBloomScratchTextures[i]`
         `kComputeReadOnly -> kComputeReadWrite`, dispatch
         `mBloomBlurHPipelines[i]` with
         `{static_cast<float>(i), 0.0f, 0.0f, 0.0f}`, transition
         `mBloomScratchTextures[i]` `kComputeReadWrite -> kComputeReadOnly`.
      2. Transition `mBloomTextures[i]` `kComputeReadOnly -> kComputeReadWrite`,
         dispatch `mBloomBlurVUpsamplePipelines[i]` with
         `{float(i), float(iMipCount - 1), 0.0f, 0.0f}` (`static_cast<float>`),
         transition `mBloomTextures[i]` `kComputeReadWrite -> kShaderReadOnly`.
  - Keep the existing 2-stage path unchanged when `mBloomBlurHPipelines` is
    empty. Both paths leave every `mBloomTextures[0..N-1]` parked in
    `TextureLayout::kShaderReadOnly` and every allocated
    `mBloomScratchTextures[0..N-1]` parked in `TextureLayout::kComputeReadOnly`.

### 4. Settings, UI, ModelViewer, and documentation

- Add a two-level `gBloomQualityLevel` wrapper (`0` = `Standard`, `1` = `High`,
  defaulting to `0` or `1` per user preference) in
  `Engine/Source/Ui/GraphicsQualityWrappersBase.h` (or
  `GraphicsSettingsWrappersBase.h`, since it directly drives recreation rather
  than an `Apply*` helper; keep consistent with `gWaterLevel`).
- In `Engine/Source/Ui/GraphicsSettings.cpp:27-90, 134-240, 250-350`:
  - Bump `GraphicsSettings::kiVersion` from `31` to `32` (no backward
    compatibility; v31 files reject cleanly and fall back to defaults).
  - Store `uint8_t uiBloomQuality` (reusing one byte of
    `puiBreakRepetitionPadding` or adding a field with updated `BT_OFFSETOF` /
    `sizeof` `static_assert`s), validate via `IsAllowed` in
    `FindInvalidGraphicsSetting`, and wire save, load, and reset.
- In `Engine/Source/Ui/Screens/GraphicsMenuScreen.cpp:217-220`:
  - Add a two-option `RadioRow("Bloom Quality", &gBloomQualityLevel, ...)`
    (`Standard` = `0.0f`, `High` = `1.0f`) inside
    `ImGui::BeginDisabled(!gBloomEnabled.Get<bool>())` directly beneath
    `WrapperToggle("Bloom", &gBloomEnabled);`.
- In `Projects/ModelViewer/Source/ModelViewerUi.cpp:307`:
  - Add a session-only `Bloom quality` selector inside
    `ImGui::BeginDisabled(!engine::gBloomEnabled.Get<bool>())` under
    `"Render quality"` (not persisted to disk, per
    `Projects/ModelViewer/AGENTS.md`).
- Sync `Engine/Data/Shaders/Bloom/AGENTS.md`,
  `Engine/Source/Graphics/Managers/AGENTS.md` (`### CommandBufferManager` and
  `### TextureManager`), and `Engine/Source/Ui/AGENTS.md`
  (`## Settings Persistence`).

## Critical files

- `Engine/Data/Shaders/ShaderLayoutsBase.h:190-193` — bloom Set 1 bindings
- `Engine/Data/Shaders/ShaderMainLayout.h:131-143` — bloom uniform fields
  (touched only if Decision 2 selects configurable sigma)
- `Engine/Data/Shaders/Bloom/BloomDownsample.comp:56-107` — verify `iLastMip`
  handling for 3-stage mode
- `Engine/Data/Shaders/Bloom/BloomBlurH.comp` — new horizontal 9-tap Gaussian
  compute shader
- `Engine/Data/Shaders/Bloom/BloomBlurVUpsample.comp` — new vertical 9-tap
  Gaussian + 3x3 tent upsample compute shader
- `Engine/Data/Shaders/Bloom/AGENTS.md` — bloom pyramid contract documentation
- `Engine/Source/Graphics/Graphics.h:38-51` and
  `Engine/Source/Graphics/Graphics.cpp:704-715` —
  `DestroyFlags::kBloomTextures`, pipeline-tier recreation, and
  `Graphics::Refresh` polling
- `Engine/Source/Graphics/Managers/RenderTargetTextures.h:99` and
  `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp:155-204` —
  `mBloomScratchTextures` creation and clearing
- `Engine/Source/Graphics/Managers/TextureManager.cpp:307-316` — screen-resize
  cleanup of `mBloomScratchTextures`
- `Engine/Source/Graphics/Managers/PipelineManager.h:106-107` and
  `Engine/Source/Graphics/Managers/PipelineManager.cpp:404-466` —
  `mBloomBlurHPipelines` and `mBloomBlurVUpsamplePipelines`
- `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp:705-732` —
  3-stage `RecordBloom` dispatch sequence and layout transitions
- `Engine/Source/Graphics/Render/LightingUniforms.cpp:312-360` — uniform
  population (touched only if Decision 2 selects configurable sigma)
- `Engine/Source/Ui/GraphicsSettingsWrappersBase.h` /
  `Engine/Source/Ui/GraphicsQualityWrappersBase.h` — bloom quality wrapper
- `Engine/Source/Ui/GraphicsSettings.cpp:27-90, 134-240, 250-350` — v32
  persistence and validation (under Decision 1 Option 1)
- `Engine/Source/Ui/Screens/GraphicsMenuScreen.cpp:217-220` — `Bloom Quality`
  radio row under `Bloom` (under Decision 1 Option 1)
- `Engine/Source/Ui/PbrWrappersBase.h:38-43` and
  `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenPbr.cpp:74-81` — Tweaks
  controls (touched only if Decision 1 Option 3 or Decision 2 Option 2 is
  chosen)
- `Projects/ModelViewer/Source/ModelViewerUi.cpp:307` — session-only `Bloom`
  quality selector in `"Render quality"` (under Decision 1 Option 1)
- `Engine/Source/Graphics/Managers/AGENTS.md` and `Engine/Source/Ui/AGENTS.md`
  — subsystem contract sync
- Game client `.vcxproj` and `.vcxproj.filters` files (via `/update-vcxproj`) —
  `<None>` shader registration under `Engine\Data\Shaders\Bloom`

## In scope

- Adding `Engine/Data/Shaders/Bloom/BloomBlurH.comp` and
  `Engine/Data/Shaders/Bloom/BloomBlurVUpsample.comp`, registering both in all
  game client `.vcxproj`/`.vcxproj.filters` files under
  `Engine\Data\Shaders\Bloom`, and adding `kiBloomUpsampleBindingCoarser` and
  `kiBloomUpsampleBindingDestination` in
  `Engine/Data/Shaders/ShaderLayoutsBase.h`.
- Adding `RenderTargetTextures::mBloomScratchTextures` (`kComputeReadOnly`) in
  `RenderTargetTextures.{h,cpp}` and clearing it in
  `TextureManager::DestroyScreenDependentResources()`.
- Adding `PipelineManager::mBloomBlurHPipelines` and
  `PipelineManager::mBloomBlurVUpsamplePipelines` in `PipelineManager.{h,cpp}`,
  recording the 3-stage Gaussian blur + upsample sequence in
  `CommandBufferRecordMain::RecordBloom()`, and wiring `DestroyFlags` /
  `Graphics::Refresh()` / `Graphics::Create()` rebuild handling.
- Implementing the user-selected option from `## Unresolved decisions` (1) for
  control surface and persistence (`GraphicsSettings.cpp` v31 -> v32,
  `GraphicsMenuScreen.cpp`, `ModelViewerUi.cpp`, or Tweaks/unconditional path)
  and (2) for fixed `sigma = 2.0` vs. configurable `gBloomBlurSigma` in
  `ShaderMainLayout.h`, `LightingUniforms.cpp`, `PbrWrappersBase.h`, and
  `TweaksScreenPbr.cpp`.
- Syncing `Engine/Data/Shaders/Bloom/AGENTS.md`,
  `Engine/Source/Graphics/Managers/AGENTS.md`, and `Engine/Source/Ui/AGENTS.md`.

## Out of scope

- Changing `HdrResolve.frag` additive pre-ACES resolve math, `PrefilterTexel` /
  Karis 5-block average, or negative-alpha ungraded clear behavior.
- Changing `SwapchainManager.cpp` HDR render-pass external dependencies,
  `kGpuTimerBloom`, or `Screenshot.cpp` `dump_render_target` `"Bloom[0-N]"`
  (do not add a scratch-texture dump name).
- Adding lens dirt masks, anamorphic streaks, chromatic aberration, 2D FFT
  aperture convolution, auto-exposure, or emitter intensity re-tuning.
- Changing `ModelViewer`'s `LightingPreset` schema or `kLightingDescriptors`.
- Adding localization entries or changing deterministic `Frame`/`PostRender`
  simulation state.

## Acceptance criteria

1. **Clean builds and shader project membership**: `/compile` Local generation
   builds pass with zero errors and zero warnings for `BrokenEngineSandbox`
   (Client and Server, Debug and Release) and `ModelViewer` (Debug and Release),
   DataPacker exports `BloomBlurH.comp` and `BloomBlurVUpsample.comp` cleanly,
   and `/update-vcxproj` (`Invoke-VcxprojPairCheck.ps1 -AllGameProjects`)
   confirms `<None>` membership under `Engine\Data\Shaders\Bloom` across all
   game client projects with zero drift.
2. **Vulkan validation and sync-validation cleanliness (`/agent-harness`)**:
   On a fresh Debug `BrokenEngineSandboxServer` + `BrokenEngineSandbox` launch
   with Khronos validation active (no RenderDoc bypass and no minimal-validation
   fallback), exercise `window_state {"minimized":false}`, wait for in-game UI
   (`uiState == "kNone"`), open `GraphicsMenu` (`ESCAPE` -> `GRAPHICS`), toggle
   `Bloom` and switch `Bloom Quality` (`Standard` <-> `High`, if Decision 1
   Option 1 is chosen), resize (`resize {"width":1024,"height":576}`), toggle
   `F2` debug texture on and off, run
   `dump_render_target {"name":"Bloom","index":i,"raw":true}` for every mip
   `i = 0..N-1`, and `flush_logs`. Confirm zero `DebugUtilsCallback` and zero
   `DEBUG_BREAK at` lines and `ok: true` on every `Bloom[i]` dump. Also run
   `Invoke-ModelViewerCapture.ps1` in default orbit mode and with `-Flight` and
   confirm clean `ModelViewer.log` with zero validation errors.
3. **Settings persistence and validation (when Decision 1 Option 1 is chosen)**:
   Launch Debug client with a dedicated app-data directory, switch
   `Bloom Quality` to the non-default level in `GraphicsMenu`, click `Back`,
   relaunch with `-ReuseAppData`, verify `describe_ui` reports the persisted
   selection, click `Defaults` and verify reset to default; confirm by code
   inspection of `Engine/Source/Ui/GraphicsSettings.cpp` that `kiVersion == 32`
   rejects v31 files cleanly with no backward compatibility, all
   `BT_OFFSETOF`/`sizeof` `static_assert`s hold, and
   `FindInvalidGraphicsSetting` validates the new field.
4. **Shader math, synchronization, and affinity invariants (code inspection)**:
   Confirm 5-tap bilinear Gaussian weights sum to `1.000000`, coarsest mip is
   weighted by `pfBloomMipWeights[iLastMip]` exactly once on both 2-stage and
   3-stage paths (including `iMipCount == 1`), `mBloomScratchTextures` park in
   `TextureLayout::kComputeReadOnly` and `mBloomTextures` park in
   `TextureLayout::kShaderReadOnly`, no per-invocation `1.0f / textureSize(...)`
   divisions appear in the blur shaders, and zero files under
   `Engine/Source/Frame/` or `Projects/*/Source/Frame/` changed.
5. **Visual sign-off (`.agents/references/visual-verification.md`)**: Before
   landing, pause and present the absolute worktree `.sln` paths for
   `BrokenEngineSandbox.sln`, `BrokenEngineSandboxServer.sln`, and
   `ModelViewer.sln` so the user can visually compare `Standard` (2-stage) vs.
   `High` (3-stage separable 9-tap Gaussian) bloom halos on explosions, ship
   lights, emissive hulls, sunlit water specular, and `ModelViewer` (including
   World background off).

## Notes

- **Risk tier**: Tier 3 — spans independently owned subsystems
  (`Engine/Data/Shaders`, `Engine/Source/Graphics`, `Engine/Source/Ui`,
  `Projects/ModelViewer`), changes persisted settings serialization and
  trust-boundary validation (`Engine/Source/Ui/GraphicsSettings.cpp` v31 -> v32)
  under Decision 1 Option 1, and changes CPU/GPU `MainLayout` uniform data
  layout (`Engine/Data/Shaders/ShaderMainLayout.h`) if Decision 2 Option 2 is
  chosen.
- **Invariants and exposure**:
  - Client-only (`BT_CLIENT`): zero simulation, determinism/CRC, network wire,
    or save/replay exposure.
  - `GraphicsSettings.bin`: v31 -> v32 under Decision 1 Option 1 with zero
    backward compatibility (v31 files reject to defaults).
  - Vulkan lifetimes: non-movable `Pipeline` and `Texture` vectors sized up
    front before `Create()`; static `constexpr std::string_view` name tables
    outlive creation; `TextureManager::DestroyScreenDependentResources()` clears
    `mBloomScratchTextures`; zero per-frame heap allocations.
  - Single-mip pyramid edge case (`iMipCount == 1`, very small window extent):
    `BloomBlurH[0]` and `BloomBlurVUpsample[0]` must still run cleanly with
    `coarserSampler` bound to `mWhiteTexture` and bypassed by `iMip < iLastMip`.
