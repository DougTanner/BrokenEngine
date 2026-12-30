<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-30T02:33:00.903Z","dependsOn":[],"tier":2} -->
# Clear UI-only frames with the render pass load operation

## Context

When the world is hidden, a frame submits only the UI. The ImGui render pass
then loads the present image and clears it with its first command. The Vulkan
Best Practices layer reports two performance warnings for this:

- `BestPractices-DrawState-ClearCmdBeforeDraw`: `vkCmdClearAttachments()` was
  issued "prior to any Draw Cmds in current render pass".
- `BestPractices-vkCmdClearAttachments-clear-after-load-color`:
  `vkCmdClearAttachments()` was issued "for color attachment 0 in this subpass,
  but LOAD_OP_LOAD was used".

`DebugUtilsCallback` in `Engine/Source/Graphics/Managers/InstanceManager.cpp`
logs each one as an error and then calls `DEBUG_BREAK()`, so every report also
puts a `DEBUG_BREAK at` line in the Debug client log. Those lines make a check
that expects none of them fail.

**Observed.** In one Debug client run on this engine, the first world-hidden
frames, from opening the map overlay, produced 10 reports of each identifier and
20 `DEBUG_BREAK at` lines. These were the only `DEBUG_BREAK at` lines in the
log, and it held no `VUID-` error. The reports named the command buffers
`ImGui_0`, `ImGui_1` and `ImGui_2`, so every framebuffer is affected. The layer
stops at 10 reports for each identifier (`duplicate_message_limit`); the cause
is present on every world-hidden frame.

**Root cause.** All in `Engine/Source/Graphics/Managers/ImGuiManager.cpp`:

- `ImGuiManager::CreateRenderPass` (line 315) creates the only ImGui render pass
  with `VK_ATTACHMENT_LOAD_OP_LOAD`, which a world frame needs to keep the HDR
  resolve's output.
- `ImGuiManager::Submit` with `bAfterMain == false` begins that same pass, then
  calls `vkCmdClearAttachments` over the full extent (line 719) before any draw.
  A barrier just before the pass first discards the present image from
  `VK_IMAGE_LAYOUT_UNDEFINED` into the layout the pass loads from, so the load
  never reads anything useful.

The path is the `bWorldHidden` branch of `GameBase.cpp` ->
`Graphics::RenderUiPresentAcquire` ->
`CommandBufferManager::SubmitUiOnlyCommandBuffer` ->
`ImGuiManager::Submit(iFramebufferIndex, false)`. Commit `81c17f92c` added the
clear. TestGame reaches the same path when its map overlay is opaque; this is
proven from code only, not from a run.

**Origin.** The `DEBUG_BREAK at` line failed a no-new-warnings check on a change
to the map screen that did not touch this code. The recorded decision there was
to accept the two warnings in that change and fix the engine code separately.

## Design

Recommended: give world-hidden frames their own ImGui render pass that clears on
load.

1. `CreateRenderPass` creates two passes that differ only in the attachment's
   `loadOp` and `initialLayout`:
   - the existing `mImGuiVkRenderPass`: `VK_ATTACHMENT_LOAD_OP_LOAD` from
     `VK_IMAGE_LAYOUT_PRESENT_SRC_KHR`, unchanged;
   - a new clearing pass: `VK_ATTACHMENT_LOAD_OP_CLEAR` from
     `VK_IMAGE_LAYOUT_UNDEFINED`.

   Vulkan render pass compatibility ignores load operations and initial layouts,
   so the ImGui pipeline and `mImGuiFramebuffers`, both created with
   `mImGuiVkRenderPass`, work with either pass. Keep the format, sample count,
   subpass and subpass dependency identical, because compatibility does depend
   on those.
2. `Submit` with `bAfterMain == false` begins the clearing pass with one clear
   value, the present opaque black `{0, 0, 0, 1}`. Remove the
   `vkCmdClearAttachments` block.
3. Remove the `else` branch's image barrier too. The clearing pass's
   `VK_IMAGE_LAYOUT_UNDEFINED` initial layout does the same discard. The pass's
   external dependency has `VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT` as
   its source stage, the stage the image-available semaphore wait uses, so the
   layout transition still waits for the acquired image.
4. The destructor destroys the new pass beside the existing one.

Not recommended:

- Filtering the two identifiers in `DebugUtilsCallback`: it hides the warnings
  and keeps the wasted load.
- Reusing `gpSwapchainManager->mVkRenderPass`: its load operation is
  `VK_ATTACHMENT_LOAD_OP_DONT_CARE`, so it does not clear, and its subpass
  dependency differs from the ImGui pass.
- Dropping the clear: a frame hidden because no renderable world basis exists
  has no opaque overlay to cover the image.

## Critical files

- `Engine/Source/Graphics/Managers/ImGuiManager.cpp`
- `Engine/Source/Graphics/Managers/ImGuiManager.h`
- `Engine/Source/Graphics/Managers/AGENTS.md`

## In scope

- `ImGuiManager::CreateRenderPass`, `ImGuiManager::~ImGuiManager`, and one new
  `VkRenderPass` member beside `mImGuiVkRenderPass`.
- In `ImGuiManager::Submit`, the render pass begin info and the two
  `bAfterMain == false` regions: the barrier and the attachment clear.
- `Engine/Source/Graphics/Managers/AGENTS.md`: the world-hidden bullet of
  `### CommandBufferManager`, which describes the discard into the load layout,
  and the opening paragraph of `### ImGuiManager`, which describes one
  load-preserving pass.

## Out of scope

- The world-frame path (`bAfterMain == true`): the HDR resolve and the loading
  ImGui pass stay as they are.
- `DebugUtilsCallback` and the validation layer settings.
- Which frames count as world-hidden, and the map overlay.
- Semaphores, fences and submission order in `ImGuiManager::Submit` and
  `CommandBufferManager`.

## Acceptance criteria

1. In a Debug TestGame client, world-hidden frames log neither
   `BestPractices-DrawState-ClearCmdBeforeDraw` nor
   `BestPractices-vkCmdClearAttachments-clear-after-load-color`, and log no new
   `DebugUtilsCallback` message, including synchronization validation.

   Setup, from the run that observed the warnings (which was not TestGame):
   through `/agent-harness`, launch the server and client, restore the client
   window, and wait until the client is in the game world. Send the map key
   (TAB), wait until the overlay is fully opaque, and read `describe_scene`.
   Send TAB again to close the map and read `describe_scene`. Then open the map
   with TAB, close it with ESC, and read the client log. Confirm the run reached
   a world-hidden frame before trusting an empty log: before the fix, the same
   steps must show the warnings.
2. World-hidden frames still show the UI on opaque black, and world frames still
   show the scene under the UI. This is a visual check, routed through
   `.agents/references/visual-verification.md`.

## Notes

- Tier 2. Trigger: scoped runtime behavior of one subsystem, the client's ImGui
  render pass and its image layout transition.
- Client only (`BT_CLIENT`). It does not touch simulation, CRC, replay,
  serialization, `.pack` data, the wire protocol, shaders, threading, or project
  membership.
- Severity is a performance hint. The rendered result is already correct.
- Line numbers may move; the symbols are the anchors.
