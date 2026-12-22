<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:02:21.307Z","dependsOn":[],"tier":2} -->
# Keep the ModelViewer model sun when alignment is edited

## Context

In ModelViewer, right-drag rotates the model sun. Editing the model's size,
proportions, rotation or offset afterwards discards that rotation, in orbit and
in flight, so the lighting changes in the middle of a visual comparison of the
same model.

`Projects/ModelViewer/AGENTS.md` `## Engine integration` says model changes
reset the sun rotation. `## Application contracts` lists alignment edits
separately from model changes and gives them only a camera refit. No document
states outright that an alignment edit keeps the sun, and none describes the
reset as intended.

**Root cause.** The reset lives in the bounds-fitting function, which runs for
more than model changes:

- `Camera::Fit` (`Projects/ModelViewer/Source/Graphics/Camera.cpp:38`) sets
  `mModelSunRotation` to identity.
- An accepted alignment edit (`Projects/ModelViewer/Source/ModelViewerUi.cpp:451`)
  calls `ValidateModelAlignment`, which sets `miFittedSelection` to -1
  (`Projects/ModelViewer/Source/ModelViewerMetadata.cpp:168`) to request a
  refit.
- `ModelViewerApplication::Render`
  (`Projects/ModelViewer/Source/ModelViewerApplication.cpp:397-404`) then calls
  `Fit`, before it branches between flight and orbit.

This is pre-existing: the reset was added for model selection, and
alignment-triggered refitting was added later.

## Design

Recommended: move the identity assignment from `Camera::Fit` into
`ModelViewerApplication::SelectModel`, after its guards against an out-of-range
or unchanged selection, beside the other per-model resets, writing through
`engine::gpCamera`. `Fit` keeps only framing.

- `SelectModel` is the only transition to a different model at run time. The
  arrow keys (`Main.cpp:59`) and the model list (`ModelViewerUi.cpp:332`) both
  use it.
- Startup and a data-set switch need no reset: each constructs a new `Camera`,
  whose rotation starts at identity.
- `gpCamera` needs no null check. Both callers run from input handling after the
  camera is constructed, and `ToggleFlight` already dereferences it from the
  same key handler.

## Critical files

- `Projects/ModelViewer/Source/Graphics/Camera.cpp`
- `Projects/ModelViewer/Source/ModelViewerApplication.cpp`

## In scope

- `Camera::Fit`: removal of the `mModelSunRotation` assignment.
- `ModelViewerApplication::SelectModel`: the same assignment after its guards.

## Out of scope

- Refitting on accepted alignment edits, including the zoom reset in `Fit`,
  which stays.
- `RotateSun`, the Sun angle control, lighting presets, and world lighting.
- Alignment validation and metadata loading.

## Acceptance criteria

- After a right-drag, an accepted size, proportions, rotation or offset edit
  keeps the model sun rotation in orbit and in flight, and still refits the
  camera.
- Selecting a different model by arrow key or list resets the rotation.
  Selecting the current model, or stepping past a catalog endpoint, does not.
- ModelViewer compiles.
- The evidence behind this Plan is code reading and records no live setup. Any
  visual check follows `.agents/references/visual-verification.md`.

## Notes

- Risk tier 2: scoped runtime behavior in ModelViewer.
- Client-only render state: no determinism, CRC, serialization, `.pack`, replay,
  wire, threading or shader exposure.
