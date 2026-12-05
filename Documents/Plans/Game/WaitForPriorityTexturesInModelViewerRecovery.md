<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T14:41:05.522Z","dependsOn":[],"tier":2} -->
# Wait for Priority Textures in ModelViewer Graphics Recovery

## Context

`Projects/ModelViewer/Source/Main.cpp` calls
`engine::gpTextureManager->WaitForTextures(engine::TextureManager::kPriorityTextures)`
after constructing `engine::Graphics` during startup (lines 246-248), ensuring
priority textures are resident before the first render.

In the `VK_ERROR_DEVICE_LOST` and `VK_ERROR_SURFACE_LOST_KHR` recovery handler
(`Projects/ModelViewer/Source/Main.cpp:329-343`), `pGraphics` is reset and
reconstructed (lines 339-340), but `WaitForTextures` is not called for
`engine::TextureManager::kPriorityTextures` before the main loop resumes
`pApplication->Render()`. Because `TextureManager` queues priority texture
loads asynchronously during `Graphics` construction, frames rendered
immediately after recovery can sample white placeholder textures instead of
resident priority textures. The gameplay client's recovery path
(`Engine/Source/Main.cpp:480-482`) already waits on
`TextureManager::kPriorityTextures` after reconstructing `Graphics`.

This gap was identified as a pre-existing sibling of the gameplay client
recovery path and deferred out of that change's scope.

## Design

Recommended change: call
`engine::gpTextureManager->WaitForTextures(engine::TextureManager::kPriorityTextures);`
immediately after `pGraphics = std::make_unique<engine::Graphics>(hinstance, hwnd);`
in the device/surface-loss catch block at
`Projects/ModelViewer/Source/Main.cpp:340`, matching both ModelViewer startup
(`Projects/ModelViewer/Source/Main.cpp:248`) and gameplay client recovery
(`Engine/Source/Main.cpp:482`).

Rationale: reusing the existing priority-texture barrier keeps startup and
recovery consistent with a one-line change and no new synchronization
primitives.

## Critical files

- `Projects/ModelViewer/Source/Main.cpp` — device/surface-loss recovery block
  (lines 329-343) and startup reference (lines 246-248).

## In scope

- Calling `WaitForTextures(engine::TextureManager::kPriorityTextures)` on
  `engine::gpTextureManager` after `Graphics` reconstruction in the
  `VK_ERROR_DEVICE_LOST` / `VK_ERROR_SURFACE_LOST_KHR` catch block in
  `Projects/ModelViewer/Source/Main.cpp`.

## Out of scope

- Any other ModelViewer startup, render loop, or screenshot-recovery behavior.
- Any changes to `Engine/Source/Main.cpp`, `TextureManager`, or gameplay
  projects.

## Acceptance criteria

- Code inspection confirms `Projects/ModelViewer/Source/Main.cpp` calls
  `engine::gpTextureManager->WaitForTextures(engine::TextureManager::kPriorityTextures)`
  after `pGraphics = std::make_unique<engine::Graphics>(hinstance, hwnd);` in
  the device/surface-loss recovery handler before returning to the render loop
  (device-loss recovery is not triggered by an ordinary harness command, so
  code reading plus build settles it).
- ModelViewer compiles cleanly through `/compile`.

## Notes

- Change Workflow tier: Tier 2 (scoped behavior — changes ModelViewer
  device/surface-loss recovery runtime behavior in
  `Projects/ModelViewer/Source/Main.cpp`).
- Exposure: client-only (`ModelViewer` has no server target); no
  determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire, shader, or
  allocation-contract changes. The wait runs on the main thread right after
  `Graphics` construction and before rendering resumes (the same wait order as
  startup at `Main.cpp:248`, which precedes `gbAllocationTrackingReady` at
  `:272`), inside the existing `ScopedSuppressAllocationTracking` recovery
  scope at `:337`.
