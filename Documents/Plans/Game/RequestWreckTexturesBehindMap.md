<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T15:51:40.030Z","dependsOn":[],"tier":2} -->
# Request ship textures for Battleship wrecks behind the map

## Context

`BattleshipsInterpolate::RequestTextures`
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/BattleshipsRender.cpp:33-47`)
runs while the world is hidden, so that a model's textures start loading before
the world is drawn again. `Engine/Source/Frame/Collections/AGENTS.md`
`## Runtime Rules` requires the hook to request the textures of each pipeline a
row in `renderInterpolates` would draw.

The hook marks a pipeline as present only from the `pBattleships` rows
(lines 40-43). The same pipelines also draw wrecks: `RenderPipeline` selects
each wreck by its own controller (lines 102-115), and `BeginRender` handles a
cell that holds wrecks but no Battleship (lines 177-187). A controller that only
wrecks use therefore gets no texture request while the world is hidden.

A dying Battleship row is still counted, so a death behind the map normally
requests the textures. Two cases are not covered:

- The Battleship row is gone and its wreck remains.
  `BattleshipsPostRender::Destroy` removes the row when its destroy time runs
  out, while `WrecksPostRender::Destroy` (`Wrecks/Wrecks.cpp:76-98`) keeps a
  grounded wreck for as long as its cell stays loaded. If the map is opaque
  when device or surface loss makes `Engine/Source/Main.cpp` rebuild `Graphics`,
  the pipelines and texture chunk states are reset, so textures requested
  before are needed again, and only the wreck is left to ask for them.
- The ship was never inside the visible area, so no draw requested its
  textures, and its row expired before the map opened.

The effect is small. `ModelPipeline::WriteIndirectBuffer` requests the textures
on the first world frame that draws the pipeline, so the wreck may briefly show
the white placeholder texture and then corrects itself. This was found by
reading the code at commit `61b981255`. The placeholder was not observed on
screen, and how long it would last was not measured. The omission predates the
analysis session that found it.

## Design

Recommended: in the existing loop over `renderInterpolates`, take the render
frame's `postRender` once, keep the Battleship loop, and add a loop over
`rFrameInterpolate.pWrecks->iCount` that sets `bPresent` from the
`pController` of the same render frame's `postRender.pWrecks`. `BeginRender`
already pairs the two this way (lines 183-187).

Marking every wreck row, visible or not, matches how the hook treats Battleship
rows. `DynamicPipelines::RequestModelPipelineTextures` and
`ModelPipeline::RequestTextures` stay unchanged and already skip a repeated
request.

Fighters and Omnis draw only their own rows, so their hooks need no change.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/BattleshipsRender.cpp`

## In scope

- `BattleshipsInterpolate::RequestTextures`: marking the pipelines that the
  wreck rows use, and the wording of its row-alignment comment if it needs to
  cover both collections.

## Out of scope

- `RenderPipeline`, `BeginRender`, and every other wreck draw or lifetime rule.
- The Fighter and Omni `RequestTextures` hooks.
- The engine's texture request, loading, and device-loss recovery code.
- Any new texture preload, wait, or fade.

## Acceptance criteria

1. `RequestTextures` marks a controller's pipeline as present when any
   interpolated Battleship row or any interpolated wreck row uses it.
2. The hook still writes nothing to the GPU.
3. The BrokenEngineSandbox client compiles and links.

## Notes

- Tier 2: a scoped client rendering behavior change in one collection.
- Client-only code. No simulation state, CRC, serialization, wire, replay, or
  threading exposure.
- No recorded run shows the placeholder, so no reproduction setup exists, and
  code inspection settles criteria 1 and 2.
