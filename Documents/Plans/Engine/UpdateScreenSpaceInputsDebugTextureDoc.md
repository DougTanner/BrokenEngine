<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T20:49:56.740Z","dependsOn":[],"tier":1} -->
# Update SSRT3 stage-1 feature doc for removed debug-texture formats

## Context

`Documents/Features/Graphics/ScreenSpaceIndirectLightingInputs.md` is a manual
feature document for the deferred SSRT3 Stage 1 opaque-inputs pass. Two
passages in that document no longer match the debug-texture shader contract:

- `Documents/Features/Graphics/ScreenSpaceIndirectLightingInputs.md:160-165`
  (`### Inspection`) states that depth uses the existing
  `kiDebugTextureFormatGrayscaleR` and emission uses the existing
  `kiDebugTextureFormatRgb`, contrasting them with one new
  `kiDebugTextureFormatSignedRgb` constant in `ShaderLayoutsBase.h`.
- `Documents/Features/Graphics/ScreenSpaceIndirectLightingInputs.md:224`
  (`## Stage 1b: Inputs and graphics`) lists `ShaderLayoutsBase.h` and
  `DebugTexture.frag` in Stage 1b `In scope` without `DebugTexture.vert`.

**Root cause.** Current shader source removed the unused debug-texture formats
and the fullscreen vertex fallback:

- `Engine/Data/Shaders/ShaderLayoutsBase.h:218-221` declares only the four
  active format constants (`kiDebugTextureFormatUnormLightingDirectional`,
  `kiDebugTextureFormatFloat16LinearVisibleArea`,
  `kiDebugTextureFormatFloat16DirectionCombined`, and
  `kiDebugTextureFormatTerrainElevation`); `kiDebugTextureFormatRgb` and
  `kiDebugTextureFormatGrayscaleR` no longer exist.
- `Engine/Data/Shaders/DebugTexture.frag:28-73` branches only on those four
  active constants; the `Rgb` and `GrayscaleR` branches no longer exist.
- `Engine/Data/Shaders/DebugTexture.vert:26-41` projects every format onto a
  world-area rectangle (`globalLayout.f4VisibleArea` for terrain elevation,
  `globalLayout.f4LightingArea` for all other formats); no clip-space
  fullscreen-quad path remains for screen-space framebuffer targets.

Leaving this manual feature document stale would mislead a future Stage 1b
implementation into assuming nonexistent format constants/branches and omitting
`DebugTexture.vert` from Stage 1b scope, which would project screen-space
targets onto the world lighting area instead of fullscreen.

## Design

Recommended: update the two stale passages in
`Documents/Features/Graphics/ScreenSpaceIndirectLightingInputs.md` so Stage 1b
accurately records every debug-texture constant, fragment branch, and
vertex-shader projection change it needs when executed:

1. In `### Inspection` (`:160-165`), replace the claims that
   `kiDebugTextureFormatGrayscaleR` and `kiDebugTextureFormatRgb` already
   exist. Document that Stage 1b adds all three display-format constants
   (`kiDebugTextureFormatGrayscaleR`, `kiDebugTextureFormatRgb`, and
   `kiDebugTextureFormatSignedRgb`) to
   `Engine/Data/Shaders/ShaderLayoutsBase.h`, adds their three decode branches
   to `Engine/Data/Shaders/DebugTexture.frag` (grayscale red channel, linear
   RGB, and signed RGB remapped to `[0, 1]`), and adds a fullscreen clip-space
   quad path in `Engine/Data/Shaders/DebugTexture.vert` for those screen-space
   formats while the four world-area formats retain world-space projection.
2. In `## Stage 1b: Inputs and graphics` (`:224`), add `DebugTexture.vert`
   alongside `ShaderLayoutsBase.h` and `DebugTexture.frag` in the Stage 1b
   `In scope` file list.
3. Retain `A1 inputs` (`:239-240`), which names the three debug-texture views
   without claiming their formats already exist.

Rewrap only the edited paragraphs at about 80 columns per root `AGENTS.md`.

## Critical files

- `Documents/Features/Graphics/ScreenSpaceIndirectLightingInputs.md`

## In scope

- `Documents/Features/Graphics/ScreenSpaceIndirectLightingInputs.md`:
  - `### Inspection` debug-slot display formats paragraph (`:160-165`).
  - `## Stage 1b: Inputs and graphics` `In scope` shader list (`:224`).

## Out of scope

- Any edit to `Engine/Data/Shaders/ShaderLayoutsBase.h`,
  `Engine/Data/Shaders/DebugTexture.frag`,
  `Engine/Data/Shaders/DebugTexture.vert`, or any other C++ or GLSL file.
- Implementing any part of SSRT3 Stage 1a or Stage 1b.
- `Documents/Features/Graphics/ScreenSpaceIndirectLighting.md`,
  `Documents/Features/Graphics/PlanarHolographicRadianceCascades.md`,
  `Engine/Data/Shaders/AGENTS.md`, or unrelated paragraphs of
  `Documents/Features/Graphics/ScreenSpaceIndirectLightingInputs.md`.

## Risks and invariants

Tier 1 — mechanical documentation update: edits one manual design-time feature
document (`Documents/Features/Graphics/ScreenSpaceIndirectLightingInputs.md`)
with no code, shader, build, determinism/CRC, serialization/`.pack`/
`kiVersion`, replay, wire, affinity, threading, allocation, or live-verification
exposure.

- Preserve the document's `Revisit When` header, `## Recorded decisions`, and
  every unrelated section unchanged.
- Recheck `Engine/Data/Shaders/ShaderLayoutsBase.h`,
  `Engine/Data/Shaders/DebugTexture.frag`, and
  `Engine/Data/Shaders/DebugTexture.vert` at execution time in case later
  changes re-added or renamed any debug-texture format constant or fullscreen
  projection path.

## Acceptance criteria

- `Documents/Features/Graphics/ScreenSpaceIndirectLightingInputs.md` no longer
  describes `kiDebugTextureFormatGrayscaleR` or `kiDebugTextureFormatRgb` as
  existing, and states that Stage 1b adds all three format constants, their
  `DebugTexture.frag` branches, and the screen-space fullscreen-quad path in
  `DebugTexture.vert`.
- `## Stage 1b: Inputs and graphics` `In scope` lists `DebugTexture.vert`
  beside `ShaderLayoutsBase.h` and `DebugTexture.frag`.
- Only `Documents/Features/Graphics/ScreenSpaceIndirectLightingInputs.md` is
  changed; no build or `/agent-harness` run is required.
- `Invoke-StaticChecks.ps1` passes on the edited document, including prose
  line-length checks.

## Notes

- Originating gap: out-of-scope residual from removing the unused debug-texture
  formats and `DebugTexture.vert`'s fullscreen fallback, where
  `Documents/Features/Graphics/ScreenSpaceIndirectLightingInputs.md` was kept
  outside the active change's approved implementation boundary.
- Line numbers in `ScreenSpaceIndirectLightingInputs.md` and
  `Engine/Data/Shaders/` may shift before execution; the section headings
  (`### Inspection`, `## Stage 1b: Inputs and graphics`) and shader symbol names
  are the anchors.
