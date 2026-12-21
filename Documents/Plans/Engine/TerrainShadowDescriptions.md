<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:17:06.457Z","dependsOn":[],"tier":1} -->
# Correct the terrain shadow storage, night-gate, and temporal descriptions

## Context

An architecture review of `Engine/Data/Shaders/Shadow` found two descriptions
that do not match the code. Both predate that review, which changed no files.
The code and `Engine/Source/Graphics/Render/AGENTS.md` agree with each other
and are trusted; only the text below is wrong.

1. `Engine/Data/Shaders/Shadow/AGENTS.md` `## Terrain Shadow Contract` omits the
   night scale from what the texture stores and names the wrong envelope for it.
   - The "Inverse coverage" bullet (lines 24-26) says terrain shadow stores
     `1 - shadow`, with 1.0 meaning fully lit. `Shadow.comp:72` stores
     `(1.0f - fShadow) * globalLayout.fShadowMoonMultiplier`, so at night an
     unoccluded texel stores the night multiplier, not 1.0.
   - The "Shadow shaping" bullet (lines 49-52) says the moon multiplier fades
     terrain shadow "with the lighting envelope". `ShadowUniforms.cpp:289-291`
     computes `fShadowMoonMultiplier` from its own `gSunMoonShadow*` sunset and
     sunrise timing, while the moon-light envelope is `MoonAmount`
     (`GlobalUniforms.cpp:43-46`), which uses the moonrise and moonset timing.
     The two share only the `ComputeNightEnvelope` function.
     `Engine/Source/Graphics/Render/AGENTS.md` `## Ordering and Publication`
     (day-cycle bullet, line 115) already calls the shadow night gate a separate
     envelope.
2. The header comment of `Engine/Data/Shaders/Shadow/ShadowTemporal.comp`
   (lines 17-20) ends "at a settled grid history == current so it is a no-op".
   A settled grid makes only the reprojection an identity. The source shadow
   still changes with the sun and the night multiplier, and
   `TemporalAreaLatch::Update` (`Render.h`) keeps the requested blend when the
   area is unchanged, so `ShadowTemporal.comp:39-43` still mixes in history. A
   reader who trusts the comment could skip the pass on a still camera and
   change the result.

## Design

Rewrite the existing sentences in place; add no new bullet.

- "Inverse coverage" bullet: state that the texture stores inverse coverage
  scaled by the night multiplier, so an unoccluded texel is 1.0 only while that
  multiplier is 1.0. Keep the statement that border-white sampling outside
  coverage degrades to no shadow.
- "Shadow shaping" bullet: state that the multiplier follows the shadow
  night-gate envelope, and reference
  `../../../Source/Graphics/Render/AGENTS.md` as its owner instead of
  describing its timing.
- `ShadowTemporal.comp` comment: drop the no-op claim. If a replacement clause
  is wanted, say that at a settled grid the pass still smooths source changes.

## Critical files

- `Engine/Data/Shaders/Shadow/AGENTS.md`
- `Engine/Data/Shaders/Shadow/ShadowTemporal.comp`

## In scope

- `Engine/Data/Shaders/Shadow/AGENTS.md` `## Terrain Shadow Contract`: the
  "Inverse coverage" and "Shadow shaping" bullets.
- `Engine/Data/Shaders/Shadow/ShadowTemporal.comp`: the comment above `main`.

## Out of scope

- Any shader statement, layout field, uniform, or C++ change.
- Every other bullet and file, including the Render `AGENTS.md`.

## Acceptance criteria

- The two bullets describe the stored value and the envelope that scales it as
  `Shadow.comp` and `ShadowUniforms.cpp` compute them.
- The `ShadowTemporal.comp` comment does not claim that a settled grid alone
  makes accumulation a no-op.
- The `ShadowTemporal.comp` diff touches comment lines only.

## Notes

- Tier 1: documentation and comment text only, with no signature, layout,
  determinism, serialization, or runtime exposure. No visual check is needed.
