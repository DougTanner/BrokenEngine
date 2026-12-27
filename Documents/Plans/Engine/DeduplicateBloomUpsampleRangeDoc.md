<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-26T19:38:21.854Z","dependsOn":[],"tier":1} -->
# Reference Code Owners for Bloom Pyramid Details in Bloom Docs

## Context

Two bullets in `Engine/Data/Shaders/Bloom/AGENTS.md` duplicate implementation
details already owned by code, violating root `AGENTS.md` progressive
disclosure:

1. **Downsample reciprocal-extent indexing (`PD007`)** — deferred as accepted
   Medium `/progressive-disclosure-review` Round 6 finding `PD007` under Review
   and resolve correctness context wrap-up:
   - `Engine/Data/Shaders/Bloom/AGENTS.md:14-17` currently states that
     `BloomDownsample.comp` reads adjacent entries of
     `MainLayout.pf2BloomSizeInverse` (`iMip` for source texel step, `iMip + 1`
     for destination UV).
   - `Engine/Data/Shaders/ShaderMainLayout.h:133-134` (above
     `vec2 pf2BloomSizeInverse[kiMaxBloomMipCount + 1] INIT;` at line 143)
     already owns the per-level reciprocal-extent indexing convention
     (`index 0 = HDR, index i + 1 = bloom mip i`).
2. **Upsample pass iteration range (`PD005`)** — deferred as accepted Medium
   `/progressive-disclosure-review` Round 4 finding `PD005` from HDR compute
   bloom review:
   - `Engine/Data/Shaders/Bloom/AGENTS.md:22-28` currently states that
     `BloomUpsample.comp` runs bottom-up from `iMipCount - 2` down to `0`,
     reading each level in place with `imageLoad`, multiplying by
     `pfBloomMipWeights[iMip]`, adding the tent upsample of `coarserSampler` at
     `pf2BloomUpsampleCoarseStep[iMip]`, and storing back with `imageStore`,
     and records the cross-pass constant-input weighting invariant.
   - `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp:722` already
     owns the exact upsample iteration bounds
     (`for (int64_t i = iMipCount - 2; i >= 0; --i)`).

## Design

The author recommends editing only those two bullets in
`Engine/Data/Shaders/Bloom/AGENTS.md:14-28` so each points to its code owner
instead of copying indexing or loop-range details:

- In the `BloomDownsample.comp` bullet
  (`Engine/Data/Shaders/Bloom/AGENTS.md:14-21`), reference `ShaderMainLayout.h`
  (`MainLayout.pf2BloomSizeInverse`) for the per-level reciprocal-extent
  indexing convention rather than repeating `iMip` and `iMip + 1` slot indices,
  while retaining the shader's `(iMip, iLastMip)` push-constant contract,
  source-texel-step and destination-UV usage, Mip 0 `PrefilterTexel` / Karis
  weighting, and `iMip == iLastMip` coarsest-mip pre-weighting contract.
- In the `BloomUpsample.comp` bullet
  (`Engine/Data/Shaders/Bloom/AGENTS.md:22-28`), reference
  `CommandBufferRecordMain::RecordBloom` for the pass iteration range instead
  of repeating `iMipCount - 2` down to `0`, while retaining the in-place shader
  accumulation description and the cross-pass constant-input weighting
  invariant (tent weights and CPU-normalized `pfBloomMipWeights` each sum to
  one, and every mip is weighted once across downsample and upsample).

Reflow only those two edited bullets within 80 columns.

## Critical files

- `Engine/Data/Shaders/Bloom/AGENTS.md:14-28` — `BloomDownsample.comp` and
  `BloomUpsample.comp` pyramid contract bullets.
- `Engine/Data/Shaders/ShaderMainLayout.h:132-143` — read-only code owner for
  `MainLayout.pf2BloomSizeInverse` per-level reciprocal-extent indexing
  (lines 133-134, 143).
- `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp:704-732` —
  read-only code owner (`CommandBufferRecordMain::RecordBloom`, line 722).

## In scope

- Updating the `BloomDownsample.comp` bullet in
  `Engine/Data/Shaders/Bloom/AGENTS.md:14-21` to reference `ShaderMainLayout.h`
  for `MainLayout.pf2BloomSizeInverse` indexing while retaining the shader's
  source-step, destination-UV, prefilter/Karis, and coarsest-mip pre-weighting
  contracts.
- Updating the `BloomUpsample.comp` bullet in
  `Engine/Data/Shaders/Bloom/AGENTS.md:22-28` to reference
  `CommandBufferRecordMain::RecordBloom` instead of repeating `iMipCount - 2`
  down to `0`, keeping the cross-pass weighting invariant intact.
- Wrapping only those two edited bullets within 80 columns.

## Out of scope

- Editing `Engine/Data/Shaders/ShaderMainLayout.h`,
  `Engine/Source/Graphics/Managers/CommandBufferRecordMain.cpp`, any bloom
  shader source, or any other `AGENTS.md` file.
- Reflowing unedited paragraphs in `Engine/Data/Shaders/Bloom/AGENTS.md`.

## Acceptance criteria

1. `Engine/Data/Shaders/Bloom/AGENTS.md` references `ShaderMainLayout.h` for
   `MainLayout.pf2BloomSizeInverse` indexing without repeating `iMip` /
   `iMip + 1` slot indices, while retaining `BloomDownsample.comp`'s
   source-step, destination-UV, prefilter/Karis, and coarsest-mip pre-weighting
   contracts.
2. `Engine/Data/Shaders/Bloom/AGENTS.md` no longer copies `iMipCount - 2` down
   to `0`, references `CommandBufferRecordMain::RecordBloom` for the upsample
   pass range, and retains the cross-pass weighting invariant.
3. `Invoke-StaticChecks.ps1`, `/progressive-disclosure-review`, and
   `/coherence-review` pass with zero findings.

## Notes

- **Risk tier**: Tier 1 (`.agents/references/risk-tiers.md`) — mechanical
  documentation deduplication reducing net text with unchanged runtime and
  agent behavior.
- **Exposure**: Documentation only; zero C++, GLSL, build, determinism/CRC,
  serialization/`.pack`/`kiVersion`, replay, wire, affinity, threading,
  allocation, or live-verification exposure.
