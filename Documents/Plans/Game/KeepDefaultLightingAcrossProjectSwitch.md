<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T23:44:57.138Z","dependsOn":[],"tier":2} -->
# Keep default lighting on screen when ModelViewer switches project with Q held

## Context

`Projects/ModelViewer/AGENTS.md` `## Application contracts` says holding Q
applies engine defaults to the lighting sliders and that held Q survives a
data-set switch. The first frames after a switch break it.

**Root cause.** On a switch, `RunModelViewer`
(`Projects/ModelViewer/Source/Main.cpp:170`) builds a new
`ModelViewerApplication`, whose constructor loads preset W through
`SelectLightingPreset` (`ModelViewerApplication.cpp:133`) and starts without
`kComparingDefaults`. The function then renders once per framebuffer
(`Main.cpp:202-205`) before the main loop first calls `UpdateDefaultComparison`
(`Main.cpp:266`). `sbComparisonHeld` is still true and the window is already
visible, so those renders show W's lighting and enabled sliders, then the
picture jumps to defaults.

This is existing behavior found by source reading; it was not reproduced in a
running viewer.

## Design

Recommended: call `UpdateDefaultComparison(*pApplication, sbComparisonHeld);`
once after `pCamera` is constructed and before the per-framebuffer render loop.
It saves the newly loaded W values, so releasing Q restores them. At first
launch Q is not held and the call does nothing. Keep the main loop's call, which
handles later presses and releases.

## Critical files

- `Projects/ModelViewer/Source/Main.cpp`

## In scope

- `RunModelViewer`: the one added call before the per-framebuffer render loop.

## Out of scope

- The render loop itself, the main loop's call, the shutdown restore at
  `Main.cpp:369`, and preset loading or saving.
- The key guards in `WindowProcedure`.
- New tests or harness commands.

## Acceptance criteria

- With preset W visibly different from defaults and Q held through a `Project`
  switch, every frame of the new set shows default lighting and disabled
  lighting sliders.
- Releasing Q afterwards restores the W values, and no preset file is written.
- Startup and a switch without Q look as before.

The switch needs two listed data sets. The evidence records no reproducing run,
so there is no recorded setup to repeat; judge the picture through
`.agents/references/visual-verification.md`.

## Notes

- Tier 2: runtime behavior of one subsystem. No determinism, serialization,
  wire, threading or shader exposure.
- Build: ModelViewer.
