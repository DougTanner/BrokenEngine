<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T14:51:38.378Z","dependsOn":[],"tier":1} -->
# Correct the Water.vert displacement sampler comment

## Context

The comment above the displacement samplers in
`Engine/Data/Shaders/Water/Water.vert` (lines 19-24) makes two false claims.

First, lines 19-21 say the compute pass writes a "Jacobian-derived
flat-blended normal". That is false. The same file, line 75, passes the fetched
normal through unchanged, and its own trailing comment calls it the "unblended
combined beach + low-wave unit normal".
`Engine/Data/Shaders/Water/Water.frag` lines 58-59 apply the flat-normal blend
(`fWaterWaveNormalBlend`) once, in the fragment stage.
`Engine/Data/Shaders/Water/AGENTS.md` `## Geometry and Shore Contracts` states
the same contract: `WaterDisplacement.comp` writes the unblended normal and only
`Water.frag` damps it. The normal also comes from the cross product of the
accumulated tangent and bitangent derivatives, not from a Jacobian, which is
the foam compression term.

Second, lines 22-23 say `iWaterActiveQuadX/Y` is populated in
`WaterUniforms.cpp` next to the LOD draw setup. That file has no reference to
either field. The writes are in `RenderWaterMain` in
`Engine/Source/Graphics/Render/WaterMainUniforms.cpp` (lines 248-249), right
after the water LOD indirect draw setup (line 242); `ClearWaterMain` in the
same file zeroes them (lines 217-218). The rest of the sentence, the LOD draw
setup and the `RenderTargetTextures.h` texture creation comment, is accurate.

Both wordings were already at revision `20c83d7fa` (line 23 since `e5bd14e68`).
Shader and comment reviews of unrelated changes reported each as a pre-existing
leftover outside that change's scope.

## Design

This is a comment-only edit. Rewrite the sentence in lines 19-21 so that it
describes the normal as the unblended combined beach and low-wave Gerstner unit
normal, with `Water.frag` applying `fWaterWaveNormalBlend`, following the
wording of the line-75 trailing comment and the Water `AGENTS.md` contract. The
recommendation is to drop "Jacobian-derived" and "flat-blended". In line 23,
replace `WaterUniforms.cpp` with `WaterMainUniforms.cpp`. Leave the rest of the
block unchanged. Follow `Documents/C++StyleGuide.txt` rule 64 for comment
content.

Risk trigger: Tier 1. The edit is documentation only inside one shader comment.
It changes no code, layout, binding, determinism/CRC, `.pack` output, or
runtime behavior.

## Critical files

- `Engine/Data/Shaders/Water/Water.vert`

## In scope

- The comment block above `displacementTextureSampler` in
  `Engine/Data/Shaders/Water/Water.vert` (currently lines 19-24), only the
  sentence that describes the normal and the file name in line 23.

## Out of scope

- Any GLSL statement, including the line-75 assignment and its trailing comment.
- `Water.frag`, `WaterDisplacement.comp`, `Engine/Data/Shaders/Water/AGENTS.md`,
  `WaterMainUniforms.cpp`, and every other file.
- Where the flat-normal blend is applied, and any other behavior change.

## Acceptance criteria

- The diff settles this: the `Water.vert` comment no longer calls the sampled
  normal flat-blended or Jacobian-derived. It describes the normal as unblended,
  with the blend applied in `Water.frag`. It names `WaterMainUniforms.cpp`, not
  `WaterUniforms.cpp`, as where `iWaterActiveQuadX/Y` is populated. The change
  touches only comment text.

## Notes

- Shader comment wording needs no live or visual verification.
