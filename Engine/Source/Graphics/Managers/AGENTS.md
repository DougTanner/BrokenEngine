# Managers - Vulkan Renderer Services

Vulkan services exposed through `gp*` globals. `Graphics` constructs its
managers in dependency order and destroys or resets them in reverse;
`TextureUploadManager` is the exception, owned by `Main` so its thread can span
graphics recreation.

## Shared Contracts

- A manager owns its `gp<ClassName>` singleton; owned-by-value helpers are
  reached through their manager. Constructors publish the global and destructors
  clear it.
- Swapchain- and screen-dependent resources use paired destroy/create phases
  without replacing every manager; full destruction happens only at the surface
  tier (`../AGENTS.md` `## Frame and Resource Lifecycle`). Full device
  recreation also tears down and rebuilds transfer resources around the
  independently owned upload manager.
- Global and Main command buffers are immutable between recreation events; ImGui
  records per frame. Fence and semaphore ownership belongs to the submitting
  manager's contract below.
- Queue synchronization depends on selected queue families: uploads may transfer
  ownership to graphics, and present waits for graphics when present uses a
  distinct queue. Do not assume all queues alias or that every transition is
  cross-queue.
- The shared descriptor pool serves graphics and compute pipelines. Every
  pipeline consumes global Set 0. Pipeline-specific sets and bindless arrays
  must remain valid through partial recreation.
- The texture-descriptor registry owns island bindless-slot metadata and
  descriptor registrations. Fixed bindless-array storage addresses and slot
  indices are registry identity. Inside the bindless write epoch, eviction
  redirects all five island channels to slot-0 placeholders and removes their
  registrations before any view is retired; the slot is reusable at once because
  each framebuffer republishes it from live state. Restoration exposes elevation
  only after the four lazy channels are ready.
- Texture adoption, island restoration and eviction, Set 1 texture-picker
  rebinding (`RebindTextureSlot`, which moves bindings tagged with
  `TexturePickerSlot` to the new CRC and requests its chunk load), and a first
  lighting blur update only live registry state and queue a publication entry.
  Publishing writes each entry a framebuffer has not applied into that
  framebuffer's sets only, reading live state so a replay is idempotent, and
  every entry reaches each framebuffer before its next submission. The epoch
  records which framebuffer's sets are writable.
- A pipeline rebuild clears raw pipeline registrations but preserves live
  island-slot metadata. Registering a rebuilt bindless consumer must recreate
  its live per-slot descriptors so an in-flight lazy adoption still reaches that
  pipeline.
- Boot fails loud when the device does not advertise
  `VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT` (the device's promise that it
  can blend into a given pixel format) for every special-format render target
  the MAX/ADD-blended prepasses write (`pVkBlendedRenderTargetFormats` in
  `InstanceManager.cpp` owns the list). Blending without it is silent undefined
  behavior at pipeline creation, so this device dependency is hard, unlike the
  sampler linear-filter probe that downgrades gracefully. Adding a blended
  prepass on a new format must extend that guard.
- Pack-backed shaders, models, fonts, and textures are trust boundaries.
  Validate declared ranges, counts, dimensions, and derived byte sizes against
  the resident chunk before allocation or copy. Boot consumers throw
  `std::ios_base::failure`; the texture upload thread and per-frame adoption
  `ASSERT` (`../../File/AGENTS.md`).

## Manager Contracts

Renderer-wide frame and recreation ordering stays in Graphics; the contracts
below own manager-specific algorithms and failure modes.

### InstanceManager

Vulkan instance, physical-device selection, and the Win32 surface. Capability
validation runs against the finally selected device before logical-device
creation and covers the selected required core/Vulkan 1.2 features plus
format-specific optimal-tiling support; `DeviceManager` must enable every
feature required here.

Water foam requires optimal-tiling R16_SFLOAT storage and sampled linear
filtering support; unsupported devices fail startup.

Presentation selects the first advertised `R8G8B8A8_UNORM` or
`B8G8R8A8_UNORM` paired with `SRGB_NONLINEAR`; startup fails if no such
pair exists. Scene display transfer belongs to the
[HDR resolve](../../../Data/Shaders/AGENTS.md#top-level-shaders).

Under RenderDoc (`renderdoc.dll` loaded), the validation layer, its
`VK_EXT_layer_settings` extension, and the `VkLayerSettingsCreateInfoEXT`
`pNext` chain must be dropped together; the retry path on a machine without the
Vulkan SDK drops the same `pNext` plus the portability flag to stay spec-valid.
`kbRenderDoc` plus a loaded DLL exposes the in-app capture API under a
`%TEMP%\RenderDoc` path template, and `--renderdoc` force-loads the DLL before
instance creation at the cost of validation layers.

### DeviceManager

Logical device, queues, and GPU memory allocation. Creates the device enabling
every core and Vulkan 1.2 feature `InstanceManager` validated. Initializes VMA
and the Global descriptor pool with both `FREE_DESCRIPTOR_SET_BIT` and
`UPDATE_AFTER_BIND_BIT`. Graphics, presentation, and transfer queue handles are
deduplicated. Queries `VK_KHR_maintenance9` for optional queue-family ownership
transfer. Profile builds enable calibrated timestamps (KHR, else EXT) when the
device and QPC time domains are both calibrateable, for
[Profile's stall timeline](../../Profile/AGENTS.md#gpu-timing).

Owns the one command pool and fence shared by every `OneShotCommandBuffer`.
Because they are shared, two such lifetimes must never overlap; an in-use flag
asserts on overlap rather than letting the two silently corrupt each other's
recording.

### SwapchainManager

Swapchain creation and recreation, framebuffers, depth and multisampling
textures, and frame synchronization. Out-of-date and suboptimal swapchains defer
recreation. Presentation is async through a `PersistentWorker` at time-critical
priority.

Acquisition warnings supply per-invocation raw wall times for the prior
acquisition fence wait and `vkAcquireNextImageKHR` separately to
[Profile's slow-operation diagnostics](../../Profile/AGENTS.md#slow-operation-diagnostics).
The outer duration includes setup and other scope work; a skipped fence wait
or unavailable result stays explicit rather than borrowing a smoothed timer.
The prior-acquisition fence wait also reports its start and end to
[Profile's stall timeline](../../Profile/AGENTS.md#gpu-timing).

Owns two render passes. The scene pass (all default pipelines, plus the F16
multisample attachment) renders into an F16 (`R16G16B16A16_SFLOAT`) HDR target;
a fullscreen resolve pipeline tone-maps it into the single-sample present pass,
whose only client is that resolve. That preserves HDR highlights
direct-to-`UNORM` rendering would clamp, and is the one hook for whole-frame
tone mapping and grading.

The HDR attachments (color, depth, MSAA) are single images reused every frame in
flight, so the incoming `EXTERNAL -> 0` subpass dependency must keep depth stage
and access (`EARLY|LATE_FRAGMENT_TESTS` + `DEPTH_STENCIL_ATTACHMENT_WRITE`) in
its src scopes against the previous frame's depth write. Its `FRAGMENT_SHADER`
and `COMPUTE_SHADER` src stages cover, by submission order, the previous frame's
HDR resolve and Mip 0 bloom downsample sampling of the color attachment; the
outgoing `0 -> EXTERNAL` dependency makes the color write available to both
`FRAGMENT_SHADER` and `COMPUTE_SHADER` reads.

### CommandBufferManager

Per-framebuffer command buffers and the submission graph. The Global and Main
record helpers own compute/world preparation and scene rendering respectively.
The per-framebuffer recorded flag is an idempotence guard, not a runtime
re-record mechanism.

- Global may prepend the texture manager's acquire command buffer, then signals
  Main. Main waits only on Global completion and never writes the swapchain
  image. The ImGui submission waits on Main and alone waits on swapchain image
  availability, so a late image release holds only the HDR resolve and
  overlay, not Main's work.
  `SwapchainManager::AcquireNextImage`'s fence wait, observing the same
  release, orders the next frame's Main after it; keep that wait.
- Main signals the particle semaphore consumed by the next frame's Global
  submission. Preserve this cross-frame edge when changing particle compute,
  retained water foam, or rendering order.
- Foam activation follows
  [Render's history policy](../Render/AGENTS.md#precision-and-history). Changes
  to Graphics Water Foam or water quality request command-buffer recreation;
  `gWaterFoamTextureMultiplier` and `gExtraArea` changes request pipeline-tier
  recreation with `DestroyFlags::kWaterFoamTextures` (`Graphics::Refresh`).
  Inactive recordings omit every foam transition, dispatch, and draw. Active
  recordings, under `kGpuTimerWaterFoam`, give `mWaterFoamTextureOne` and then
  `mWaterFoamTextureTwo` its indirect dispatch (`kPipelineWaterFoamA`,
  `kPipelineWaterFoamB`) followed by a render pass that loads that result, draws
  the opaque materials of the model foam pipelines over it, and returns the
  target to shader-read, with no history copy pass and no mip blits.
  `RenderModelPipelines` publishes a positive model foam count only to the copy
  `giWaterFoamTextureIndex` selects, and only when the fill's
  `ModelFillResult::bFoam` is set.
- Medium water FFT recording (`RecordWaterFft` in `CommandBufferRecordMain.cpp`)
  is gated by `WaterFftActiveCascadeCount()` (`WaterFftUniforms.cpp`), recording
  passes and per-mip blits only for active cascades (omitting all FFT work when
  zero) using the allocated FFT sizing in `### TextureManager`. Alongside the
  water-quality trigger above, `gWaterDisableMediumWaves` and
  `gWaterMediumCascadeTwoEnabled` changes request command-buffer recreation, and
  per-cascade FFT resolution wrapper changes request pipeline-tier recreation
  with `DestroyFlags::kWaterFftTextures` (`Graphics::Refresh`). In active Main
  recordings, `RecordWaterFft` completes per-mip blit generation and returns
  every active output mip to shader-read before water displacement runs, and
  those recorded per-mip blits still execute on the zero-fade path
  ([Render Precision and History](../Render/AGENTS.md#precision-and-history)).
- The image pass records a timed UI depth prepass before the debug-texture
  branch. With `GraphicsFlags::kDrawModelsOverWorld` clear, opaque models
  precede terrain, water and shields. With it set, those world draws precede a
  depth clear, an untimed UI depth prepass and opaque models. Transparent models
  follow in both cases. Only the first UI depth prepass writes its timer
  queries.
- `RecordCommandBuffers` latches `CommandBufferManagerFlags::kBloomRecorded` in
  `mFlags` once from `!CommandBufferRecordMain::IsDebugTextureActive()` and
  `gBloomEnabled.Get<bool>()` before recording framebuffers (sharing
  `IsDebugTextureActive()` with `RecordImageRenderPass`), gating both
  `RecordBloom` (inside `kGpuTimerImage` under `kGpuTimerBloom`, immediately
  after `RecordImageRenderPass`) and `RenderLightingMain`'s published
  `fBloomStrength`. `gBloomEnabled` and `gDebugTexture` changes request
  `DestroyType::kCommandBuffers` (`Graphics::Refresh`). `RecordBloom` runs
  `BloomDownsample` across `mBloomTextures` and bottom-up in-place
  `BloomUpsample`, leaving every mip parked in `kShaderReadOnly`
  (`../../../Data/Shaders/Bloom/AGENTS.md`).
- Global submission runs on a `PersistentWorker`; the main thread waits for it
  before submitting Main and then ImGui. Data the worker reads must be written
  before its wake.
- Per-frame uniform copies need no host-write barrier of their own:
  `Buffer::RecordCopy` supplies barriers on both sides of the copy, and
  `vkQueueSubmit` implicitly makes the CPU's earlier host-visible writes
  device-visible. That is what lets a record-once command buffer have its
  uniform contents rewritten every frame; do not add a per-frame
  `VK_ACCESS_HOST_WRITE_BIT` barrier or conclude the scheme is unsafe.
- Main resets the framebuffer fence but submits without it. The inseparable
  following ImGui submission signals that fence; every path that submits Main
  must also submit ImGui.
- A world-hidden frame submits neither Global nor Main: it resets the fence
  itself, submits the acquire command buffer alone when that frame recorded into
  it, then submits ImGui, waiting on swapchain image availability after
  discarding the present image into the ImGui pass's load layout, because no
  HDR resolve wrote it and a recreated swapchain image may never have been
  written.

### BufferManager

All GPU buffers: vertex (terrain, water, models), uniform (per-framebuffer
view/projection), and storage (dynamic game objects, particles, skinning). Model
buffers are indexed by CRC.

- Collections create storage buffers in `GraphicsResources()` through the
  CRC-keyed dynamic buffer system with two categories (main, visible lights).
  Access is templated with runtime size validation, and automatic resizing
  defers destruction to avoid validation errors from in-flight command buffers.
  Each creator passes its own file-local `kiDynamicBufferInitialCapacity` to
  `CreateDynamicBuffer`, or for a model pipeline to `CreateModelPipelines`, as
  the buffer's starting element count. The `DebugRender` buffers take theirs
  from `PipelineManager.cpp` `CreateDebugRenderPipelines`; a grow warning names
  `DebugRender`, whose own file holds no count. `CreateModelPipelines` and
  `CreateFlipbookParticlePipelines` create their pipelines' shared buffers
  (`CreateFlipbookParticlePipelines` sizes its shared buffer to
  `ParticleManager::kiMaxFlipbookParticles` to match the CPU pool); every other
  `DynamicPipelines` helper creates no buffer, so its creator creates it before
  registering the pipeline. A buffer that must grow doubles its own size until
  it fits, and each grow logs a warning naming that constant and calls
  `DEBUG_BREAK()`.
- Skinning bump-allocates mesh data and joint matrices per frame with
  per-command-buffer offset tracking, auto-grows by doubling, and propagates
  descriptor updates to model pipelines. Joint matrices use a compact 3-row
  format (48 bytes) since the fourth row is always identity. Multiple grows
  within one frame are safe: buffers are per-framebuffer, the top-of-frame
  per-framebuffer fence wait drains any prior submission before a grow runs, and
  record-once command buffers reach skinning data only through descriptor sets
  the grow repoints.
- Smoke and wind share one occupancy + active-tile-list pattern for hierarchical
  indirect dispatch. Smoke pairs one bit-packed occupancy buffer with each of
  its two ping-pong textures and shares one active-tile list across both spread
  halves: deposits mark the first texture's occupancy; each spread's dilate
  reads its input occupancy and read-and-clears its output texture's prior
  occupancy as a stale-storage union term, then the spread re-marks nonzero
  output. Smoke dilates dispatch through per-framebuffer host-visible indirect
  commands so a skipped frame dispatches nothing and leaves occupancy intact;
  wind dilates use the same commands (`../../../Data/Shaders/Wind/AGENTS.md`
  `## Sparse Dispatch Invariants`). Wind keeps a separate occupancy and
  active-tile-list pair per ping-pong texture, with both spread variants
  recorded and runtime state plus indirect dispatch selecting useful work.
  Occupancy describes persistent texture contents, so every occupancy buffer
  starts at zero. Wind hierarchy storage is created with the wind textures,
  which zero-fill its occupancy, so it survives pipeline-only rebuilds together
  with the retained texture contents; smoke hierarchy storage is pipeline-owned.
  Replacing smoke hierarchy storage also re-arms the one-frame smoke clear:
  Global first observes the zeroed occupancy, Main then clears both retained
  ping-pong images, and fresh `SmokeOne` deposits after that clear must mark
  occupancy A.
- Swapchain recreation tears down and rebuilds only per-framebuffer buffers,
  preserving static geometry.

### TextureManager

Loaded textures, global texture descriptors, cached generated textures, and
renderer targets. Lazy textures begin on a view-type-matched white placeholder
(`PlaceholderImageView` selects 2D, cube, or 2D-array) and enter the bounded
per-frame adoption path after a load request; Set 0's bindless array is
`texture2D`, so non-2D views (`VK_IMAGE_VIEW_TYPE_2D_ARRAY`,
`VK_IMAGE_VIEW_TYPE_CUBE`) publish only through Set 1 bindings. Non-indirect
pipelines request at creation; indirect pipelines defer until their first
positive instance write or, for a model pipeline, a world-hidden frame's
`RequestTextures` hook. `InitializeBootTextures` waits only for the currently
selected picker textures and fixed terrain detail normals so a new `Graphics`
holds them when its construction returns, and replays every registered
lighting-texture CRC so a device recreation does not strand them on the
placeholder; unselected Set 1, Set 0 non-point-light, and explosion flipbook
picker entries load on demand when selected in `Graphics::UpdateFrameResidency`.

- Swapchain recreation selectively rebuilds screen-dependent targets and
  descriptor sets while preserving loaded textures.
- Water normal, depth-LUT, noise, and foam texture catalogs keep picker names
  and CRCs in matching order (see the catalog declarations in `TextureManager.h`
  for counts); foam breakup shares `kpNoiseTextureCrcs` with water color noise.
  Water texture pickers follow the Set 1 rebinding contract in
  `## Shared Contracts` and register in `../Graphics.cpp`
  (`kpSet1TexturePickers`).
- Explicit repeat/clamp samplers cover authored/generated deposit lookup and
  visible-light textures. Unflagged combined samplers, the explicit offscreen
  linear variant, and dedicated smoke/wind variants all omit anisotropy, so
  unflagged render-target reads such as object shadows and terrain elevation
  stay non-anisotropic; the border samplers follow the player's anisotropy
  setting. The format-specific elevation variant remains separate.
- Light-type textures consume a fixed reservation of bindless slots for
  pre-blurred results. Grow that reservation if the registered lighting-texture
  count exceeds its capacity.
- Adoption records into the current framebuffer's acquire command buffer:
  queue-family acquire barriers, whose destination stages cover vertex,
  fragment, and compute shader reads because island elevation is sampled in the
  vertex shader; the same-queue fallback upload, whose staging it retires; and
  completed island elevation uploads, which do not count against the per-frame
  adoption limit.
- A lighting texture's pre-blurred result is found under its own CRC salted
  with `kBlurSalt`, so the blur write site and every read site agree without a
  second lookup table. Adoption and `ProcessPendingPointLightBlurs` record
  blurs through the blur pipelines' framebuffer-indexed sets, at most one blur
  per acquire command buffer, because a second would rewrite a set that command
  buffer already binds; a lighting texture ready after it waits for a later
  frame. `ReblurAllLightingTextures` runs only in a drained context, one
  executed one-shot per texture, after a change that invalidates the results.
- Three owned-by-value units carry the detail: `TextureDescriptors` (global
  descriptor Set 0, the bindless texture array, per-pipeline binding tracking,
  deferred descriptor updates), `TextureCache` (GPU-to-CPU readback, the on-disk
  cache of generated textures, PBR BRDF lookup tables), and
  `RenderTargetTextures` (creation and sizing of effect render targets).
- The on-disk cache is versioned: a cached file is reused only when its shared
  version header (`../../File/AGENTS.md`) validates and its format, extent, mip
  count, and layer count all match the request; the payload size is derived from
  that request, not read from the file. Any newly generated texture reuses this
  cache rather than regenerating every boot or adding a second caching path.

Water foam owns two single-mip 2D R16F ping-pong images
(`RenderTargetTextures::CreateWaterFoamTextures`), sized via
`TextureManager::WaterExtraAreaDetailTextureSize` from
`gWaterFoamTextureMultiplier`
([World and Camera Contracts](../AGENTS.md#world-and-camera-contracts)). Pan
and zoom leave the allocation size fixed; only screen-dependent target
recreations (which every swapchain rebuild runs even at an unchanged extent,
such as a multisampling toggle) and the `DestroyFlags::kWaterFoamTextures`
setting changes `### CommandBufferManager` lists replace the pair under the
drained Graphics lifecycle. Creation re-arms `gbWaterFoamReset` before
descriptors rebuild, so every recreation clears retained coverage without
sampling undefined history. Both images are compute storage and also render
targets for the model foam draw; their render-pass destination stages must name
the compute shader beside the fragment shader (`CreateWaterFoamTextures` owns
the reason). The images and pipelines remain resident while foam is inactive.
The foam recording belongs to [CommandBufferManager](#commandbuffermanager).

Water FFT (`RenderTargetTextures::CreateWaterFftTextures`) owns per-cascade
(`shaders::kiWaterFftCascadeCount`) complex H0/scratch images and mipmapped
displacement and derivatives output images sized independently from each
cascade's resolution wrapper; those allocated images supply each cascade's
extent and mip count to recording and uniform publication. Creation re-arms
`gbWaterFftSpectrumDirty` so H0 regenerates before first active use, and all
cascades' images and pipelines remain resident while FFT or cascade 2 is
inactive.

The lighting deposit mip chain is sized for the reads of `LightingSpread.frag`'s
`SampleTent`, and every deposit mip must be shader-readable before spread runs
(`RenderTargetTextures::CreateLightingTextures` owns the sizing and attachment
setup, and `CommandBufferRecordMain::RecordLightingDeposit` owns the mip-blit
mechanics).

HDR bloom owns a single-mip per-level `mBloomTextures` pyramid
(`RenderTargetTextures::CreateBloomTextures`), sized from
`gpGraphics->mFramebufferVkExtent2D`, cleared to black at creation, and parked
in `TextureLayout::kShaderReadOnly`.
`TextureManager::DestroyScreenDependentResources` clears `mBloomTextures` during
screen-dependent recreation, and full teardown destroys them via
`Texture::~Texture()` before device destruction.

### TextureUploadManager

A dedicated upload thread with a fixed staging budget, persisting large-texture
progress across frames. The budget caps size, not rate: the render loop signals
the thread once per iteration, including iterations `GameBase::Render` skips for
a deferred swapchain, and the thread waits for a signal before each chunk, so
uploads spread across frames instead of bursting. Block-compressed partial
copies support BC4, BC5, and BC7. Queue selection prefers transfer-only families
with `(1, 1, 1)` image transfer granularity
(`InstanceManager::SelectQueueFamilies` owns the capability test) and resolves
to foreground adoption when transfer aliases graphics or the distinct present
family, so concurrent submissions do not share that queue.

- Distinct transfer queues release image ownership for the matching graphics
  acquire; maintenance9-capable devices may use the simplified path. Device loss
  preserves CPU data for re-upload.
- `WaitIdle` pauses uploads for teardown: when it returns, no upload submit is
  in flight and none starts until the next `SignalFrame`. Frame permits remain
  binary and must be drained before release. Fatal upload failures are
  published for the main thread and survive transfer-resource recreation;
  device loss remains a separate recovery path.
- Pack texture headers and derived copy ranges are validated before the upload
  thread may hand work to foreground adoption, and again before foreground
  fallback allocation or copy: positive signed dimensions, mip counts, and
  array-layer counts, the pack ceilings and a realizable mip chain, the selected
  device's limits for that exact image format (including `maxArrayLayers` and
  device `maxImageArrayLayers`), square six-layer cubemaps, and enough resident
  bytes for every layer and mip. Upload-thread failures travel the published
  fatal path. Other upload failures leave active ownership intact for that path.
- Island elevation, requested only on a distinct transfer queue, is an upload
  job too: a dequeued chunk without the texture flag uploads its resident
  heightmap with dimensions from the island header, leaves the island chunk's
  state untouched, and hands its CRC to main-thread adoption through a
  completed-elevation list.
- The pending-adoption counter belongs to this manager because it outlives
  `TextureManager` during device recreation. It counts adoptable texture chunks
  plus completed, unadopted elevation uploads; keep file-state rearming, the
  completed-elevation list, teardown, and adoption completion synchronized with
  it.
- The registered lighting-texture CRC set belongs to this manager for the same
  reason: startup registration happens once, so a set owned by `TextureManager`
  would come back empty from every device recreation. Unlike the counter, it is
  main-thread-only and unsynchronized — written by startup registration and
  `ProcessPendingPointLightBlurs`, read by adoption and reblur — so the upload
  thread must never touch it.

### PipelineManager

Loads SPIR-V from pack chunks and owns fixed engine pipelines plus CRC-keyed
dynamic collection pipelines. Pipelines retain pointers into the manager's
stable shader map.

- Fixed pipelines implement renderer passes and utility compute work. For
  lighting (pass sequence: `../../../Data/Shaders/Lighting/AGENTS.md`,
  `../Render/AGENTS.md` `## Ordering and Publication`), the manager owns one
  deposit/spread scratch chain, single combine, temporal, and history-copy
  pipelines over the lighting outputs, and separable blur pipelines that
  pre-process registered light textures.
- Collections register dynamic pipelines by behavior and model role; these maps
  repopulate lazily after pipeline-tier recreation, so a new renderable
  collection must use the established idempotent registration path rather than
  requiring command-buffer re-recording per scene CRC.
- Pipeline construction registers texture consumers with the texture-descriptor
  registry, which owns descriptor-generation verification.

### ParticleManager

Stages CPU particle spawns for fixed-capacity GPU compute allocation and
simulation (Long and Square) and manages the Flipbook pool on the CPU. Worker
spawns for Long and Square first cull by the camera cell's visible area and
intensity, so callers pass camera-cell positions, then append under the spawn
mutex during joined frame-tick work. `RenderGlobal` runs after the worker join,
copies staged Long and Square spawns into the current framebuffer's mapped
storage, and clears CPU staging; when `GameBase::Render` skips `RenderGlobal`
for a deferred swapchain or a world-hidden frame it clears staging with
`DiscardStagedSpawns` instead, so ticks keep spawning without accumulating past
the staging limit. A skip leaves `RenderGlobal`'s `RetainedAreaBasis`
unadvanced, so Long and Square spawns staged after a skipped render during which
the camera changed rendered cell appear offset by the camera's rendered-cell
change since the last `RenderGlobal`; this rare, purely visual error is
accepted, whereas `RenderGlobal` rebases staged flipbooks from their spawn-time
cell. Bindless texture-index assignment mutates descriptor bookkeeping while
spawning; its safety relies on this tick/render phase exclusion. Keep that
exclusion if spawn or descriptor work moves between phases.
`SpawnFlipbook` expects positions in the spawn-time camera cell (as
`ExplosionsSpawn.cpp` passes) and stages into a separate flipbook array with
`mBasisCoordinate` under the same mutex without touching Set 0 bindless
bookkeeping because flipbooks sample a fixed Set 1 `sampler2DArray` catalog. The
GPU Long and Square pools and the CPU Flipbook pool all follow the camera's cell
through `RetainedAreaBasis`: Long and Square shift in the GPU update pass, while
`RenderGlobal` rebases staged flipbooks into the current camera cell, preserves
relative draw order for overlapping premultiplied-alpha quads (see
`RenderGlobal` for compaction), uploads active flipbooks to the per-framebuffer
dynamic storage buffer, and writes both flipbook indirect draw counts every
world frame — writing zero for both while the selected atlas is unloaded, and
for the lighting-deposit pipeline also whenever `bDepositLighting` in
`RenderGlobal` is false.

### ImGuiManager

Integrates Dear ImGui with a dedicated load-preserving overlay pass. It records
the UI command buffer each frame (`ImGuiManager::Submit`): on a world frame
that buffer records the HDR resolve, which writes the scene into the swapchain
image, into the present pass, and on a world-hidden frame it clears the color
attachment to black before drawing ImGui. Its submission waits as
`### CommandBufferManager` states, then signals presentation and the
per-framebuffer fence as the frame's final graphics submission.

- The manager owns ImGui setup, submission, and the Tweaks screen. It calls
  three UI functions `ImGuiManager.h` declares and each client program defines
  by project membership, `CreateUiScreens`, `RenderUiScreens`, and
  `DestroyUiScreens`, at construction, each frame, and destruction. The gameplay
  client defines them in `../../Ui/Screens/UiScreens.cpp`
  (`../../Ui/Screens/AGENTS.md`).
- For every client program, the manager creates the Tweaks screen and loads
  its settings immediately before `CreateUiScreens`, saves them and destroys
  the screen immediately after `DestroyUiScreens`, and renders it after
  `RenderUiScreens` while `gbShowImGui` is set, so a replacement saves then
  reloads them.
- A swapchain-tier recreation, deferred or not, keeps the manager: only its
  swapchain-image framebuffers and texture retirements are destroyed and
  rebuilt, while the ImGui context, backends, font atlas, UI screens, and text
  areas persist. Only the surface tier replaces it, so `gpImGuiManager` is never
  null on the main loop; window messages can still arrive while no ImGui
  context exists.
- Theme geometry resets to ImGui defaults before scaling so it can be reapplied
  safely. Font scale composes `UiScale()` and user scaling. `UiScale()` is
  framebuffer height divided by the program's `game::kfUiReferenceHeight`;
  authored pixel constants multiply `UiScale()` under the engine screens'
  authoring rules (`../../Ui/Screens/AGENTS.md`).
- Opaque-region registration is rectangular, so rounded opaque windows must
  remain visually compatible with rectangular scene occlusion.
- The Win32 backend publishes physical cursor state during frame preparation;
  gamepad handling belongs to Input (`../../Input/AGENTS.md`). Physical-input
  suppression disables backend cursor-shape changes and, when agent input
  exists, parks the cursor at ImGui's no-mouse position, as the last
  mouse-position event before `ImGui::NewFrame`; a host without agent input
  keeps its own queued pointer events.
- Engine-owned ImGui textures upload changed rectangles outside the UI render
  pass, ordering earlier graphics-queue fragment reads before transfer writes
  and subsequent reads. Staging and detached GPU resources retire only on the
  same framebuffer's next reuse after frame-start fence completion; retired
  ownership holds no CPU texture pointers. Teardown uses the existing device
  drain and removes descriptors before images and backend shutdown.
  BackendUserData stays null; vendor drawing runs with automatic texture updates
  disabled. The backend owns the descriptor pool and samplers.
- One default font, loaded from a pack chunk at boot.
