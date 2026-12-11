<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T01:00:04.861Z","dependsOn":[],"tier":1} -->
# State the water shore contract once in Water AGENTS.md

## Context

A progressive-disclosure review in the Review and resolve correctness step of
the beach no-swash change accepted four Medium `duplication` findings (PD001 to
PD004) in `Engine/Data/Shaders/Water/AGENTS.md`. Main deferred them as
separable findings under the step's context wrap-up. Line numbers below are
from the tree as that change left it; locate each site by the quoted text or
symbol.

- PD001, `AGENTS.md` `## Geometry and Shore Contracts` medium-band bullet
  (about line 49): the sentence "The two shore weights are independent and
  neither reads beach amplitude: the low band's is `fLowWeight` alone and the medium band's
  (`fMediumWeight`) only that shore envelope; visual displacement multiplies
  each by its band's camera amplitude scale (`fWaterLowAmplitudeScale`,
  `fWaterMediumAmplitudeScale`), and beach displacement is added separately"
  repeats facts stated nearby. The preceding low-band bullet (about line 37)
  already names `fLowWeight`, the bullet's own first sentence (about lines
  45-48) defines the medium shore envelope, and `## Retained Foam` (about lines
  117-119, "Visual displacement and normals additionally apply the
  camera-framing fade") owns the visual camera fade.
- PD002, `AGENTS.md` same bullet (about lines 57-62, "After those band weights,
  `WaterDisplacement.comp` tapers toward the shore ... applies only to the
  summed Z") states the shore-taper geometry contract. Three
  `Engine/Data/Shaders/Water/WaterDisplacement.comp` comments repeat it:
  - above `ShoreTaper` (about line 44): "Shore taper over Water Terrain Height:
    0 at or above the waterline, 1 at that depth and deeper." (taper width);
  - inside the `if (bBeachStencilActive)` block (about lines 316-317): "...,
    with each tap's Z shore-tapered at its own elevation to match the tapered
    summed Z written below." (per-tap elevation);
  - above the `f3Displacement.z = max(...)` line (about line 359): "Taper the
    summed Z of every band toward the shore and keep troughs above 85% of the
    (negative) terrain elevation." (summed-Z taper and trough clamp, also
    copying the code-owned `0.85f`).
- PD003, `AGENTS.md` same bullet (about lines 63-66): "the alpha also feathers
  foam opacity by that depth across the thin waterline edge". The comment
  above `fWaterAlpha` in `Engine/Data/Shaders/Water/Water.frag` (about line
  235), "Water depth transparency combined with foam opacity feathered over the
  thin waterline edge.", states the same depth-driven foam feather.
- PD004, `AGENTS.md` `## Retained Foam` first bullet (about lines 111-114):
  "dry land writes a neutral Jacobian that yields zero source (the dry-land
  write in `WaterDisplacement.comp` and the `gWaterFoamJStart` bound in
  `WaterWrappersBase.h` own the mechanism)". The comment above the
  `fTerrainElevation >= 0.0f` early return in `WaterDisplacement.comp` (about
  line 173), "Dry land writes neutral Jacobian (w = 1) so WaterFoam.comp emits
  no foam over dry land.", repeats the producer-consumer consequence. The
  beach no-swash change's approved design prescribed both descriptions, so the
  duplication was introduced deliberately and is resolved here by giving the
  contract one owner.

Root `AGENTS.md` `Progressive disclosure` places each fact once at its owning
layer, and `Documents/C++StyleGuide.txt` rule 64 limits code comments to local
non-obvious rationale and forbids copied values. The fix direction for every
finding is the reviewer's: keep the shared contract in `AGENTS.md` and leave
shader comments with local rationale only.

## Design

The author recommends these edits; the executing session may adjust wording
within the same ownership split.

1. PD001: in the medium-band bullet, name `fMediumWeight` in the first
   sentence that defines the shore envelope. Reduce the duplicated sentence to
   the independence fact: the two shore weights are independent, neither reads
   beach amplitude, and beach displacement is added separately. Replace the
   camera-amplitude-scale clause with a reference to `## Retained Foam` for the
   visual camera fade. Rewrap only that paragraph at about 80 columns.
2. PD002: keep the `AGENTS.md` taper text unchanged as the owner. In
   `WaterDisplacement.comp`, delete the `ShoreTaper` comment (the one-line
   `clamp` body is self-describing); shorten the stencil comment to "Central
   finite differences of the complete beach displacement across one water quad
   (dx, dy)." by dropping the per-tap taper clause; delete the summed-Z taper
   comment above the `max(...)` line.
3. PD003: delete the `Water.frag` comment above `fWaterAlpha`; the `AGENTS.md`
   waterline sentence stays as the owner.
4. PD004: keep the `## Retained Foam` sentence as the producer-consumer owner.
   Trim the dry-land comment to its local fact, dropping the `WaterFoam.comp`
   consequence, for example "// Dry land: w = 1 is the neutral Jacobian."

Risk tier 1. Trigger: documentation and comment-only, behavior-preserving
edits. GLSL comments do not change SPIR-V, so there is no layout, binding,
determinism/CRC, `.pack` version, or runtime exposure, and no live
verification is needed.

## Critical files

- `Engine/Data/Shaders/Water/AGENTS.md`
- `Engine/Data/Shaders/Water/WaterDisplacement.comp`
- `Engine/Data/Shaders/Water/Water.frag`

## In scope

- `AGENTS.md` `## Geometry and Shore Contracts`, the medium-frequency FFT band
  bullet: the sentence naming the two shore weights and the camera amplitude
  scales, and the bullet's first sentence (to name `fMediumWeight`).
- `WaterDisplacement.comp` comments: above `ShoreTaper`; inside
  `if (bBeachStencilActive)` above `f2WorldPosX`; above the summed-Z
  `f3Displacement.z = max(...)` line; above the dry-land
  `fTerrainElevation >= 0.0f` early return.
- `Water.frag`: the comment above `fWaterAlpha`.

## Out of scope

- Any code change in either shader.
- Every other `AGENTS.md` paragraph, including the taper text (PD002), the
  waterline sentence (PD003), and the `## Retained Foam` sentence (PD004),
  which stay as owners; edit them only if the PD001 rewrap touches them.
- The horizontal-amplitude comment above `f4SlidePerSteepness` in
  `EvaluateBeachDisplacement` (another Plan's scope) and every other comment.
- `WaterFoam.comp`, `WaterWrappersBase.h`, and `WaterBeach.h`.

## Acceptance criteria

- The medium-band bullet names `fWaterLowAmplitudeScale` and
  `fWaterMediumAmplitudeScale` nowhere and refers to `## Retained Foam` for the
  camera fade; it still states that the two shore weights are independent and
  read no beach amplitude, and names `fMediumWeight` with its envelope.
- No `WaterDisplacement.comp` comment restates the taper width, per-tap
  elevation taper, summed-Z taper, trough clamp, or `85%`.
- No `Water.frag` comment restates the waterline foam feather.
- The dry-land comment no longer names `WaterFoam.comp` or the zero-foam
  consequence.
- The shader diffs change only comment lines.

## Notes

- Origin: progressive-disclosure review findings PD001 to PD004 (Medium,
  class `duplication`, accepted and deferred at the beach no-swash change's
  Review and resolve correctness wrap-up). Affected tracked paths are the three
  critical files.
