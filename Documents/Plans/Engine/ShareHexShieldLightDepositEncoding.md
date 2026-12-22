<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:18:37.787Z","dependsOn":[],"tier":1} -->
# Share the Light Deposit Encoding with the Hex Shield

## Context

`main()` in `Engine/Data/Shaders/Objects/HexShieldLighting.frag` (lines 58-61)
builds its four EWNS deposit weights with its own copy of
`LightingDepositDirectionEwns` (`Engine/Data/Shaders/ShaderFunctions.h`, lines
277-284). The component squares, signs, `step` arguments, and channel order are
the same in both.

- The shader already includes `ShaderFunctions.h`, and its `f2Direction` is
  either a unit vector or zero. For zero, both versions give four zeros.
- `Lighting/AreaLight.frag`, `Lighting/PointLight.frag`, and
  `Particles/FlipbookParticlesLighting.frag` already call the helper. The hex
  shield is the only depositor with its own copy.
- `Lighting/LightCombine.comp` relies on every depositor using this encoding
  (`Engine/Data/Shaders/AGENTS.md` `## Lighting and Vector Invariants`). A
  change to the helper alone would leave the shield's deposits inconsistent
  with it.
- The helper's comment (line 277) says its input is a light-center-to-fragment
  offset. The shield passes a projected surface normal, so the comment would be
  too narrow once the shield calls the helper.

Nothing renders wrongly today. The copy predates the deep analysis of
`Engine/Data/Shaders/Objects` that found it, which changed no source.

## Design

1. In `HexShieldLighting.frag`, initialize `f4Direction` with
   `LightingDepositDirectionEwns(f2Direction)` in place of the four-channel
   constructor.
2. Reword the helper's comment so that it also covers the shield's input: a
   projected surface normal, normalized or zero. Keep the channel order it
   states.

Risk trigger: Tier 1, because this is local work that preserves behavior and
changes no signature or invariant.

Invariants:

- The shield keeps its `kfEpsilon` fallback to a zero direction, so a nearly
  up-facing normal still deposits nothing
  (`Engine/Data/Shaders/Objects/AGENTS.md` `## Invariants`).
- The edge fade, intensity, and color scaling of the three outputs do not
  change.

## Critical files

- `Engine/Data/Shaders/Objects/HexShieldLighting.frag`
- `Engine/Data/Shaders/ShaderFunctions.h`

## In scope

- The initializer of `f4Direction` in `main()` of `HexShieldLighting.frag`.
- The comment above `LightingDepositDirectionEwns` in `ShaderFunctions.h`.

## Out of scope

- The body and signature of `LightingDepositDirectionEwns`, and its other
  callers.
- All other code in `HexShieldLighting.frag`, including how `f2Direction` is
  computed.
- `HexShield.frag`, `HexShield.vert`, and `LightCombine.comp`.

## Acceptance criteria

- `HexShieldLighting.frag` contains no `step` call and gets `f4Direction` from
  the helper.
- The four weights are the same expressions of `f2Direction` as before, for unit
  and zero input.
- The helper's comment is true for all four callers.
- The shaders compile.

## Notes

- Rendering does not change, and no speedup is expected.
