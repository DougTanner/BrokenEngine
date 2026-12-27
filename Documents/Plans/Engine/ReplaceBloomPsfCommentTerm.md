<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-26T19:38:08.573Z","dependsOn":[],"tier":1} -->
# Replace Plan-Only PSF Term in Bloom Shader Comments

## Context

Two comments in the HDR compute bloom shader files use the plan-only
abbreviation `PSF` instead of the established `MainLayout` identifier
`pfBloomMipWeights`, violating `Documents/C++StyleGuide.txt` rule 64 and the
root `AGENTS.md` one-term-per-concept rule (deferred as accepted Medium
`/comment-review` Round 4 findings `F1` and `F2` from HDR compute bloom review):

- `Engine/Data/Shaders/Bloom/BloomDownsample.comp:100` immediately above
  `f3Out *= mainLayout.pfBloomMipWeights[iMip];` (`BloomDownsample.comp:103`):

```glsl
// No later downsample reads the coarsest mip, so applying its PSF weight here skips a coarsest-mip upsample pass.
```

- `Engine/Data/Shaders/ShaderMainLayout.h:132-135` (line 133) above
  `float pfBloomMipWeights[kiMaxBloomMipCount] INIT;`
  (`ShaderMainLayout.h:142`):

```cpp
// CPU folds soft-knee terms, normalized PSF mip weights, unified per-level reciprocal extents (index 0 = HDR,
```

No code identifier or non-plan document uses `PSF`;
`Engine/Data/Shaders/Bloom/AGENTS.md` refers to `pfBloomMipWeights` directly.

## Design

The author recommends replacing both `PSF` occurrences in place with the owning
identifier so both comments match the shader field name without altering any
executable code or layout:

- In `Engine/Data/Shaders/Bloom/BloomDownsample.comp:100`, replace the comment
  with:

```glsl
// No later downsample reads the coarsest mip, so applying pfBloomMipWeights[iMip] here skips a coarsest-mip upsample pass.
```

- In `Engine/Data/Shaders/ShaderMainLayout.h:133`, replace
  `normalized PSF mip weights` with `normalized pfBloomMipWeights`, keeping the
  rest of the lines 132-135 comment block and wrapping unchanged.

## Critical files

- `Engine/Data/Shaders/Bloom/BloomDownsample.comp:100` — coarsest-mip
  weighting comment.
- `Engine/Data/Shaders/ShaderMainLayout.h:132-135` — HDR bloom `MainLayout`
  field-folding comment.

## In scope

- Updating the comment at `Engine/Data/Shaders/Bloom/BloomDownsample.comp:100`
  to name `pfBloomMipWeights[iMip]` instead of `PSF`.
- Updating `normalized PSF mip weights` at
  `Engine/Data/Shaders/ShaderMainLayout.h:133` to
  `normalized pfBloomMipWeights`.

## Out of scope

- Changing any GLSL shader math, push constants, bindings, or `MainLayout`
  fields or alignment.
- Editing `Engine/Data/Shaders/Bloom/AGENTS.md` or any other Markdown or C++
  file.

## Acceptance criteria

1. Neither `Engine/Data/Shaders/Bloom/BloomDownsample.comp` nor
   `Engine/Data/Shaders/ShaderMainLayout.h` matches `\bPSF\b`, and both
   comments name `pfBloomMipWeights`.
2. `/compile` passes with zero errors and zero warnings for affected targets
   (`BrokenEngineSandbox` Client and Server, `ModelViewer`, and shader export),
   and `/comment-review` reports zero findings on the changed lines.

## Notes

- **Risk tier**: Tier 1 (`.agents/references/risk-tiers.md`) — mechanical
  comment-only terminology cleanup with zero executable code, uniform layout,
  public signature, or invariant exposure.
- **Exposure**: No determinism/CRC, serialization/`.pack`/`kiVersion`, replay,
  wire, client/server affinity, threading, allocation, shader math, or
  live-verification exposure; `ShaderMainLayout.h` is shared by C++ and GLSL
  and `BloomDownsample.comp` is packed by DataPacker, so comment edits trigger
  routine build verification only.
