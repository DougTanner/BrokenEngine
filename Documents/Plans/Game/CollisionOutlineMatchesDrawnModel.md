<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T23:45:04.716Z","dependsOn":[],"tier":2} -->
# Draw ModelViewer's collision outline only over its own model

## Context

`Projects/ModelViewer/AGENTS.md` `## Source metadata authoring` says the
Collision tab's magenta line is the selected model's packed hit shape. On the
frame a model is clicked in the left window, the new model's outline is drawn
over the old model. It lasts one frame and corrects itself.

**Root cause.** `ModelViewerApplication::Render` fits the camera, and
`Graphics::RenderMainPresentAcquire` publishes the model draw, before the UI
runs (`ModelViewerApplication.cpp:398-405`,
`Engine/Source/Graphics/Graphics.cpp:346-349`). `RenderModelViewerUi` then calls
`SelectModel` in the middle of its pass
(`Projects/ModelViewer/Source/ModelViewerUi.cpp:332`), so everything after it,
including the hit-shape lookup (`:524`), hardpoint markers (`:547-565`) and
outline (`:566-619`), uses the new model with the old camera and picture.
Left/Right does not have the problem because its key message is handled before
rendering.

One path from the checked-in Sandbox settings: orbit, Rest pose,
SpaceBattleshipAquamarine selected, Collision tab open, click SpaceGliderGltf.

This is existing behavior found by source reading; it was not reproduced in a
running viewer.

## Design

Recommended: have the catalog click store the clicked index in a function-local
variable, and call the unchanged `SelectModel` with that index minus
`miSelected` once at the end of `RenderModelViewerUi`. The old model, its camera
and its overlays then share the click frame, and the new ones share the next.
Clicking the already selected model stays a no-op inside `SelectModel`.

## Critical files

- `Projects/ModelViewer/Source/ModelViewerUi.cpp`

## In scope

- `RenderModelViewerUi`: the local index, the catalog `Selectable` click, and the
  one deferred `SelectModel` call.

## Out of scope

- `SelectModel`, Left/Right handling, camera fitting, and the outline and marker
  drawing code.
- New tests or harness commands.

## Acceptance criteria

- On the click frame the outline and hardpoint markers belong to the model
  drawn; from the next frame the model, camera fit and overlays are the clicked
  model's.
- Clicking and Left/Right still reset clip, playback and model sun, and reload
  source metadata, as before.

The evidence records no reproducing run, so there is no recorded setup beyond
the path above. The diff and draw order settle the one-frame criterion; judge
any picture through `.agents/references/visual-verification.md`.

## Notes

- Tier 2: runtime UI behavior of one subsystem. No determinism, serialization,
  wire, threading or shader exposure.
- Build: ModelViewer.
