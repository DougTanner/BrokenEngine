# Graphics - Vulkan Rendering System

Client-only multi-pass Vulkan renderer. `gpGraphics` owns renderer-wide
creation, frame sequencing, recreation, world-area projection, and capture;
Managers (`Managers/AGENTS.md`) own shared Vulkan resource and synchronization
contracts, while Objects (`Objects/AGENTS.md`) own individual RAII handles.

## Frame and Resource Lifecycle

- Frames submit Global, Main, and ImGui work before present. The frame boundary
  is between Main submission and the next acquire.
- A world-hidden frame — one the game's map overlay fully covers, or an
  Observer-mode frame awaiting a renderable subscribed basis
  (`GameBase::Render`) — waits only its own fence and skips the world draw
  (Global and Main population and submission); an Observer frame lacking an
  eligible subscribed basis also returns from
  `RenderInterpolation::UpdateRenderInterpolation` before per-cell interpolation
  and camera update. Both still run the game's world-hidden step
  (`game::FrameInterpolate::UpdateWorldHidden`, no GPU write; its contents are
  in `../../../Documents/Architecture/FrameUpdatePipeline.md`), the
  active-island update, and the residency step `RenderGlobal` runs
  (`Graphics::UpdateFrameResidency`: descriptor churn, other-framebuffer
  publication, retired-resource destruction) and advance `miFrameCounter` (the
  island LRU clock and the lighting, terrain-shadow, object-shadow, and smoke
  cadence clock), so streaming proceeds behind the map instead of waiting for
  the world. On the frame the world hides, `GameBase::Render` clears the
  retained camera-relative effects so they restart clean when the world returns.
- Global and Main command buffers are recorded once and rebuilt only by the
  recreation pipeline. Per-frame variation belongs in host-visible buffers,
  descriptors, and indirect commands; resources discovered within existing
  capacity must not depend on a re-record.
- Model depth ordering and the HDR clear color are runtime host policy in
  `Graphics`, initialized from the host's `kbDrawModelsOverWorld` and
  `game::kVkHdrClearColor` defaults. Change either only on the owning
  main thread and request at least command-buffer recreation; complete that
  recreation before publishing or submitting a frame for the new policy. Never
  mutate the policy concurrently with command-buffer recording.
- Each frame waits only its own framebuffer fence, then the residency step
  (`Graphics::UpdateFrameResidency`) pre-scans descriptor churn. When island
  eviction, lazy adoption, restoration, a Set 1 texture-picker change, or a
  pending point-light blur is present, or that framebuffer has unapplied
  descriptor publications, it opens the bindless write epoch (a time window in
  which bindless descriptor writes are safe) for that framebuffer alone,
  performs those mutations, ends the acquire command buffer, and publishes into
  that framebuffer's sets; a completion that races the scan waits for the next
  frame. Descriptor writes reach only framebuffers whose fence has signaled;
  only drained contexts (the texture waits, and `Graphics::Create` over a
  surviving texture manager) write every framebuffer's sets. Every frame the
  residency step also publishes to, and marks waited, each other framebuffer
  whose fence already reads signaled, without blocking.
- Staging buffers, evicted images, and evicted mesh ranges that recorded work or
  descriptors may still use are retired, not destroyed. Every frame, outside the
  churn gate, each waited framebuffer leaves every retirement entry, and after
  that frame's publications an entry no framebuffer holds is destroyed;
  `Graphics::Destroy` destroys every entry after its device drain, at every
  tier.
- The acquire command buffer, prepended to Global or, on a world-hidden frame,
  submitted alone before ImGui, carries queue-family acquire barriers, recorded
  uploads, and lighting blurs, and its work precedes any descriptor or indirect
  record exposing the result. It is single-publication work: clear prior
  publication before the churn scan, end it at most once per frame after the
  last recording, and let only fresh recording republish it. An idle frame must
  not replay prior barriers.
- `CheckVkFailed` handles every failed `CHECK_VK` result: out-of-date and
  suboptimal swapchain results escalate to the swapchain tier, and
  `VK_ERROR_SURFACE_LOST_KHR` and `VK_ERROR_DEVICE_LOST` throw
  `std::system_error` with `VkErrorCode` carrying the raw Vulkan result.
  `SwapchainManager`'s acquire and present paths must inspect their results
  directly, so they apply the same swapchain-tier escalation themselves and
  pass every other result to `CHECK_VK`. The main loop recovers from surface or
  device loss (`../AGENTS.md` `## Startup and Main Loop`); the upload thread
  recovers only from device loss and never rebuilds `Graphics`. Each recovers
  only when both category and value exactly match; every other system error
  stays fatal. Only the fatal unexpected-result path breaks into the debugger;
  the recoverable results deliberately do not, so a routine window resize does
  not halt every debug session. New Vulkan call sites go through `CHECK_VK`
  instead of repeating or bypassing that escalation.
- Destroy tiers are monotonic within a frame. Selective texture, sampler,
  command-buffer, pipeline, and swapchain rebuilds preserve lower-tier
  resources; full teardown drains the pack loaders, then waits for uploads and
  device work, before destroying dependencies and resetting texture chunk state;
  that order is required (`../File/AGENTS.md`). `Graphics::Destroy` only tears
  down, at every tier. Destroying `Graphics` tears down at the surface tier.
  For a surviving tier, `Graphics::Create` rebuilds flagged texture and buffer
  resources and, at the sampler tier and above, the texture manager's samplers;
  destroy flags stay set across both swapchain deferrals.
- `Graphics::Create` constructs the texture manager before the pipeline manager,
  which that constructor requires, but runs the boot-texture initialization only
  after the pipeline manager exists, so no texture adoption its waits drive can
  reach the lighting blur without the blur pipelines. A lighting-blur tunable
  change requests pipeline-tier recreation, whose `Create` reblurs every ready
  lighting texture once the pipeline manager exists.
- A zero-area swapchain extent defers swapchain-tier recreation. The render loop
  skips submission, retries creation at sim-tick cadence, and acquires again
  only after recreation succeeds. The simulation keeps ticking while rendering
  is skipped, so client state the render path normally drains or paces is
  drained or paced on every skipped iteration in `GameBase::Render`'s skip path
  (staged particle spawns, the texture-upload frame signal), and
  render-frame-paced accumulators reset once in
  `GameBase::HandleDeferredSwapchain`'s resume branch (profiler frame samples,
  `mRenderFrameTimer`, and its delta validity marker).
- `WaitFramebuffer` supplies actual rendered-frame wall intervals to
  [Profile's slow-operation diagnostics](../Profile/AGENTS.md#slow-operation-diagnostics).
  Skip the first partial interval after renderer creation or a render-timer
  reset; skipped render iterations supply no samples. Reset the delta validity
  marker together with the timer so a resumed interval cannot span the gap.
- Every source in this subtree is whole-file `BT_CLIENT`-guarded and
  client-project-only. Shared simulation code that touches client graphics state
  needs its own `BT_CLIENT` guard.

## World and Camera Contracts

- `engine::CameraBase` (`CameraBase.h`) owns the whole generic camera: matrices,
  world/screen projection, visible-area LOD, grid-snapped render extents, and
  the display-rate update — target resolution, jump, Hermite zoom,
  texel-framing references, shake, and sun angle. `CameraBase` also holds the
  world-space model sun rotation, identity unless the host writes it. It affects
  only the model direction after Normal Tilt; world lighting and shadow products
  retain the ordinary direction. It registers and clears the single
  `engine::gpCamera` global.
  Game code derives one final `game::Camera` from it, the only camera ever
  constructed, and supplies only policy — `PullTarget`,
  `PullSubscriptionCenter`, and `SunAngle` — as non-virtual members the engine
  calls by name through a `static_cast` to `game::Camera`. `CameraBase::Update`
  names no game type: the gameplay host's `RenderInterpolation::UpdateCamera`
  reads the main menu from `GameBase::mGameFlags`, pulls the target and
  optional subscription center (empty on the main menu), and passes them with
  the interpolate frame, the sim-scaled render delta, and the render clock's
  advance for the sun. The camera also owns the reconciliation visual-error
  offset, client render state outside the CRC: `AddVisualErrorOffset`
  accumulates it, and the update decays it after `PullTarget` has read it. A
  tracked target's raw position updates the tracking velocity and last-known
  position (`CameraBase::ResolveTarget` and `CameraBase::Update` own when the
  velocity restarts); the offset is added only to the resolved target. The
  engine places the initial position and Direct targets at the base height
  (`game::kfBaseHeightMeters`). Tracked and extrapolated targets retain their
  full height, raising the look-at and eye together without changing tilt or
  framing.
- Camera position, easing, shake, and visual timers advance from the sim-scaled
  render delta the caller passes to `CameraBase::Update` (wall delta multiplied
  by the active time ratio; equal to wall time at ratio 1.0). Sun angle advances
  from the render clock's per-frame advance the caller passes separately, so it
  stops whenever on-screen game time stops, and pauses in the main menu. While
  `gbGraphicsPinned` (`Render/Render.h`) is set,
  `RenderInterpolation::UpdateRenderInterpolation` overwrites `mfSunAngle` with
  `CameraBase::kfDefaultSunAngle` and passes a sun advance of 0. Debug
  free-camera motion is main-menu-only and drives the pose directly, ignoring
  the pulled target. Gameplay Observer mode (`CameraBase::ObserverState`) also
  drives the pose directly in `StepObserverPan` before per-cell interpolation,
  clamping movement to confirmed active subscribed cells and shifting
  `mBasisCoordinate` across allowed neighbors; `CameraBase::Update` owns
  rebasing and return-to-tracking transitions.
- Outside a jump the look-at sits exactly on the resolved target; a flagged
  `CameraTarget::Tracked` target and a return from Observer mode each start a
  jump, whose offset decays onto the moving target
  (`CameraBase::UpdatePosition`). The cell loaded area (`mf4CellLoadedArea`)
  evaluates the world framing's ground footprint around the subscription center
  passed to `CameraBase::Update`, at that center's height, and stays empty when
  no subscription center is supplied. After a session reset or a server load
  (`DiscardTrackingCaches`) the position holds until a target ends the hold;
  `CameraBase::Update` owns which targets end it and when a jump follows.
  Mouse-wheel input updates a persisted, clamped framing target, with framing
  and velocity re-anchored while scrolling so repeated input stays smooth; the
  gameplay zoom ceiling is not a texel-grid boundary. A host may override the
  rendered framing with its own eased target and release it back to the world
  framing; the wheel is ignored while an override is active. Damage-driven
  shake decays here; after the update, `RenderInterpolation::UpdateCamera` sets
  controller vibration from the decayed shake.
- The camera works entirely in the local frame of the cell it is rendering,
  building its presentation basis with `MakeRenderBasis` (`CameraBase.h`). The
  rebasing rule every client conversion point follows is in Frame
  (`../Frame/AGENTS.md`). A rendered-cell change of any distance shifts every
  cached camera position by the cell-centre offset (`CellCenterOffset`). A new
  cached position must join that shift or it will describe a place in the
  previous cell.
- Visible-area edges snap to the water quad grid. Zoom and LOD use hysteretic
  buckets so quad size remains stable across adjacent frames; terrain, water,
  shadow, and lighting areas must preserve this shared grid contract.
- The zoom value is the framing (`mfCameraFraming`): the eye distance from the
  look-at along the view axis that would show the current view at
  `kfFramingFieldOfView`, so every field of view and projection shows the same
  extent across the view-perpendicular plane through the look-at.
  `CalculateMatricesAndVisibleArea` derives the eye distance from framing and
  the true vertical field of view; orthographic projection
  (`mbOrthographicProjection`, latched there once per update) uses a virtual
  eye at the default field of view. Readers that measure zoom read framing,
  never the eye distance: the render readers — view, projection, visible areas,
  LOD, zoom buckets, texel references, height-lerped render tunables — read
  `RenderFraming()`, the override while one is active and otherwise the world
  framing `mfCameraFraming`; audio blends, the saved zoom, and the cell loaded
  area (`mf4CellLoadedArea`) read the world framing. The cell loaded area, not
  the visible areas, decides which cells load. Camera tilt orbits the eye about
  the look-at around world X, tilt 0 straight down and positive tilt moving the
  eye south so the view looks north. Perspective uses the stored Camera Tilt;
  orthographic uses zero tilt and disables its control without changing the
  stored value. The water eye stays at framing straight above the look-at at
  any tilt, which water shading relies on. Every side of the snapped visible
  area keeps its padding across the held zoom bucket and level of detail
  (`CalculateMatricesAndVisibleArea`).
- Shadow and lighting texel sizes track independent framing references that
  expand immediately with outward zoom and contract at their existing rates
  inward. The references never fall below rendered framing times
  `mfTexelCoverageRatio`, the maximum raw-footprint width or height divided by
  the corresponding reference-angle framing dimension. This preserves settled
  on-screen density along the limiting axis. The Tweaks-only, unsaved
  `gExtraArea` scales the shadow, object-shadow, lighting, and water-foam areas
  and their textures together, so texel size does not depend on it. At 1.0 a
  settled shadow or lighting area spans the raw footprint along the limiting
  axis; a value above 1.0 adds margin that helps keep the raw frustum inside
  through zoom or pan transitions, and a value below 1.0 leaves the view's
  edges outside the area. For water foam, `gExtraArea` scales the latched
  ladder framing (`Render/AGENTS.md` `## Area Roles`). With the rendered
  framing above the gameplay ceiling both references track it without
  contracting, so a return from a host-set far zoom does not leave the texel
  grids coarse. Lighting temporal history rejects newly exposed texels when
  their reprojected UV falls outside the previous footprint, so outward zoom
  follows the configured lighting refresh cadence unless a teleport forces an
  earlier refresh (`Render/AGENTS.md` `## Ordering and Publication`);
  recreation still re-seeds history from current data only. Shadow uses the
  same per-texel rejection and follows the terrain shadow update cadence unless
  a teleport forces an earlier refresh.
- Terrain rendering uses boot-fixed island templates, a stable mesh arena of
  `game::kiIslandMeshArenaBytes`, and a per-framebuffer placement arena derived
  from the active-cell subscription slots plus one local unconfirmed cell and
  the `kiMaximumIslandsPerCell` cell contract. The record-once terrain command
  buffer binds the mesh arena once; each acquired framebuffer's indirect
  records, rewritten every frame from residency state, provide each template's
  mesh subrange (zero unless resident) plus the current per-template run offset
  and mesh-visible count, with each run contiguous and mesh-visible instances
  first, while the elevation and shadow prepasses consume the full fixed arena.
  Clear the stale placement tail before publishing a shorter run. A restored
  mesh is copied through the acquire command buffer, and an evicted template's
  subranges are retired, so a pending frame's stale indirect record never draws
  from a reused range. Residency never replaces the mesh-buffer handle or
  re-records. Arena teardown invalidates every suballocation.
- The renderer draws every listed copy of an island that crosses cells, with no
  deduplication: copies share a template, texture slot, and rotation, the
  elevation prepasses' MAX blend leaves the height unchanged, and the depth test
  rejects a later copy at equal depth. Each cell's render offset can part copies
  by millimetres, so a fragment may shade twice, writing the same color to
  rounding.
- The island least-recently-used grace period counts rendered frames, not sim
  ticks or wall time. Both the frame counter and each template's last-used stamp
  advance only inside the render path, on world and world-hidden frames alike,
  so a deferred-swapchain skip ages nothing and cannot evict an island early.
- The general detail size (`FullDetail`) follows the live framebuffer extent;
  the fixed reference width `kiReferenceWidth` governs only the smoke
  simulation scale and the water grid and foam targets. Smoke simulation
  resolution scales the live width against that reference, and the water vertex
  grid and foam targets anchor to the fixed reference size `WaterFullDetail`
  owns: Gerstner wave frequencies are fixed, so letting the water grid follow
  the live extent (the obvious cleanup, since the general detail size does)
  would change wave Nyquist cutoffs per monitor, and anchoring foam targets to
  the same reference keeps foam texel spacing monitor-independent.
  `DetailTextureSize` and `ExtraAreaDetailTextureSize` derive height from the
  swapchain aspect ratio based on `FullDetail`'s base width, and
  `WaterExtraAreaDetailTextureSize` shares the extra-area/aspect sizing math
  anchored to `WaterFullDetail`'s base width, subject to rounding and device
  limits (those functions own the snapping, scaling, and height calculation).
  Terrain-shadow targets and any wider derived variants must remain within the
  device's `maxImageDimension2D` (`RenderTargetTextures::CreateShadowTextures`
  owns the sizing details and rationale).
- Terrain collision belongs to shared Frame island terrain
  (`../Frame/AGENTS.md`), not this client renderer.

## Assets and Capture

- Animation data aliases eagerly loaded pack memory and therefore cannot outlive
  `FileManager`. Validate all pack-derived ranges and indices before
  constructing aliases; temporary transforms use the workbuffer.
- DirectXMath matrices are uploaded without an extra transpose. Animation nodes
  remain parent-before-child, enabling a single forward world-transform pass.
- Screenshot and render-target capture run after the ImGui submission is
  enqueued and before present. The fence signal must already be pending before
  readback waits, or capture deadlocks. Requests enter through `Graphics`
  mailboxes; asynchronous encoders own separate thread-local state.

## See Also

- Managers (`Managers/AGENTS.md`) - Cross-manager lifecycle, synchronization,
  and resources
- Objects (`Objects/AGENTS.md`) - Vulkan object ownership
- Render (`Render/AGENTS.md`) - Per-frame buffer publication and pass ordering
- Debug (`Debug/AGENTS.md`) - Debug rendering
