<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T16:31:39.648Z","dependsOn":[],"tier":1} -->
# Remove the Disabled Light Deposit Encodings

## Context

`Engine/Data/Shaders/Lighting/AreaLight.frag` (lines 54-77) and
`Engine/Data/Shaders/Lighting/PointLight.frag` (lines 55-77) each choose how to
split a light deposit across the four EWNS directions with literal `#if`
directives. Only the cosine-squared branch compiles. The equal-weight and
hard-clamp branches, and the outer `#else`, never do.

- `Engine/Data/Shaders/AGENTS.md` (lines 64-73) requires every depositor to use
  `cos^2` weights, because `Lighting/LightCombine.comp` relies on that encoding
  to reconstruct the arrival direction. The disabled branches break that
  contract if someone turns them on.
- `LightingDepositDirectionEwns`
  (`Engine/Data/Shaders/ShaderFunctions.h`, lines 277-284) already implements
  the encoding, and the active branch calls it.
- No setting or build definition selects another branch.
  `ENABLE_DIRECTIONAL_DEPOSIT` appears only in the two comments beside the
  outer `#if 1`.

The dead branches predate the deep analysis that found them, which changed no
source.

## Design

In `main()` of both shaders, delete the `#if`, `#elif`, `#else`, and `#endif`
lines of the deposit selection together with the branches that do not compile.
Leave the code that compiles today as it is.

Risk trigger: Tier 1, because this is local work that preserves behavior and
exposes no signature or invariant.

Invariants: these parts stay unchanged in both shaders:

- the offset, its length, and its normalization;
- the `1e-4f` distance threshold;
- the `LightingDepositDirectionEwns` call;
- the `vec4(0.25f)` fallback for offsets at or below the threshold, which is
  live code.

## Critical files

- `Engine/Data/Shaders/Lighting/AreaLight.frag`
- `Engine/Data/Shaders/Lighting/PointLight.frag`

## In scope

- The directional deposit selection in `main()` of the two shaders, at the lines
  named in `## Context`.

## Out of scope

- All other code in the two shaders.
- `ShaderFunctions.h`, `LightCombine.comp`, and the other deposit shaders.
- Sharing the remaining code between the two shaders.

## Acceptance criteria

- Neither shader contains a preprocessor conditional or the name
  `ENABLE_DIRECTIONAL_DEPOSIT`.
- Apart from comments and whitespace, the code left after preprocessing is the
  same as before in both shaders.
- Both shaders compile.

## Notes

- Rendering does not change, and no speedup is expected.
