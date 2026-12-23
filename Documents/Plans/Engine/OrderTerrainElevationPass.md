<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T04:08:34.878Z","dependsOn":[],"tier":2} -->
# Order the terrain elevation pass against its readers

## Context

`RenderTargetTextures::mTerrainElevationTexture` ("Elevation") is one image that
every frame clears, redraws, and samples. `Texture::CreateRenderTarget` builds
its render pass with one dependency, from the pass to later work
(`Engine/Source/Graphics/Objects/Texture.cpp:341-350`). Two orderings are
missing, both confirmed by reading the code at commit `5167d482d` and by Vulkan
synchronization validation:

1. **Compute shaders may read the image before it is ready.** The texture leaves
   `TextureInfo::vkRenderPassDestinationStageMask` at its default, the fragment
   stage (`Texture.h:73`, `RenderTargetTextures.cpp:478-495`). Later in the same
   Global command buffer, compute shaders sample it: `SmokeSpreadTwo.comp:67`
   (bound at `PipelineManager.cpp:264`) and `ParticlesUpdate.comp:64` (bound at
   `PipelineManager.cpp:384`). The validation layer reports
   `SYNC-HAZARD-READ-AFTER-WRITE` for `SmokeSpreadComputeB`: the dependency
   allows shader reads at the fragment stage, but the read is at the compute
   stage. It named only that pipeline; the particle case is by code reading.
2. **A frame may clear the image while the previous frame still reads it.** The
   pass has no dependency from earlier work. Frames overlap on the GPU, and the
   only wait the next Global submission has on the previous Main is
   `mParticleSyncVkSemaphore` at the compute stage
   (`CommandBufferManager.cpp:85-90`), which does not hold back the pass's
   layout transition and clear. The layer reports
   `SYNC-HAZARD-WRITE-AFTER-READ`: the pass's transition from
   `VK_IMAGE_LAYOUT_UNDEFINED` against the read by the previous frame's Water
   draw.

The lighting and lighting spread passes already solve the second problem with an
explicit incoming dependency, and their comment gives the same reason
(`RenderTargetTextures.cpp:620-632`, `:757-769`).

The run was ModelViewer Debug x64 on the unedited tree. It logged three
messages of the first kind, one per framebuffer, and 220 of the second. A
shorter run logged three and 78, so the second count grows with the run's
length. No visible effect has been reported. The unmet requirement is that every
read and write of this image is ordered on the GPU.

## Design

These are the author's recommendations.

1. In the `mTerrainElevationTexture` creation, set
   `.vkRenderPassDestinationStageMask` to the fragment and compute stages, the
   way `mShadowElevationTexture` (`RenderTargetTextures.cpp:234`) already names
   its compute reader. Main's vertex, fragment, and compute reads are ordered by
   the semaphore between Global and Main.
2. In `Texture::CreateRenderTarget`, add an incoming dependency before the
   existing one, in the form the lighting passes use:
   - source `VK_SUBPASS_EXTERNAL`, destination subpass 0;
   - source stages vertex, fragment, and compute, because `Water.vert:52`,
     `Terrain.vert:110`, `Water.frag:98`, and `WaterDisplacement.comp:86` all
     sample the image;
   - destination stage color attachment output;
   - source access 0, because ordering a write after a read needs no memory
     access;
   - destination access color attachment read and write, because this function
     also builds passes that may load their attachment.

   Reuse the reason in the lighting passes' comment, in a short comment here.

Step 2 is in the shared function because the missing edge is there: limiting it
to one texture would need a new `TextureInfo` member. It therefore also adds the
ordering to the other render targets that function builds: shadow elevation,
smoke, wind, object shadows, the log texture, and the lookup table drawn at
startup. It removes no ordering from them.

Cost to check: the elevation pass can no longer start its color work while the
previous frame's Main is still shading. The compute work in Global already waits
for that Main through the semaphore, so little overlap is lost.

## Critical files

- `Engine/Source/Graphics/Objects/Texture.cpp`
- `Engine/Source/Graphics/Managers/RenderTargetTextures.cpp`

## In scope

- `Texture::CreateRenderTarget`: the subpass dependency list, its count in
  `VkRenderPassCreateInfo`, and the comment above it.
- The `TextureInfo` passed to `mTerrainElevationTexture.Create`: its
  `vkRenderPassDestinationStageMask`.

## Out of scope

- The lighting, lighting spread, scene, present, and ImGui render passes.
- Semaphores, wait stages, submission order, and `TransitionImageLayout`.
- The outgoing masks of every other render target.
- Particle, smoke, and wind buffer barriers.
- Validation layer settings in `InstanceManager.cpp`, and suppressing messages.

## Acceptance criteria

1. The recorded messages no longer appear. Setup, as the observing run recorded
   it:
   1. Build ModelViewer Debug x64 through `/compile`.
   2. Write a `vk_layer_settings.txt` under `Temp/` with three lines:
      `khronos_validation.validate_sync = true`,
      `khronos_validation.syncval_shader_accesses_heuristic = true`, and
      `khronos_validation.duplicate_message_limit = 1000`.
   3. In one shell call, set `VK_LAYER_SETTINGS_PATH` to that file's absolute
      path and run the ModelViewer capture once with its defaults and a fresh
      app-data path
      (`.agents/skills/agent-harness/references/model-viewer.md` `## Capture`).

   Run it on the unedited tree first, then on the edited tree. Expected: both
   captures return code `ok`. The unedited log holds `SYNC-HAZARD` messages that
   name `Elevation`; the edited log holds none that name it, and no
   `SYNC-HAZARD` message the unedited log lacks.
2. By code reading, the outgoing dependency covers the stage of each Global pass
   that samples the image, and the incoming one covers each stage that samples
   it in Main.
3. The BrokenEngineSandbox client and ModelViewer build with no new warning.
4. The user confirms through `.agents/references/visual-verification.md` that
   terrain, water, shoreline, smoke, and shadows look as before.

## Notes

- Tier 2. Trigger: scoped runtime behavior in one subsystem, client rendering.
  Only GPU ordering changes; no CPU threading, data layout, shader, `.pack`,
  CRC, wire, save, or replay surface does.
- `DEBUG_BREAK at` lines that follow a validation message are expected in the
  unedited run, because `DebugUtilsCallback` breaks on each message.
