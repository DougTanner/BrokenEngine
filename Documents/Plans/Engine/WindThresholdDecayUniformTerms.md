<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T02:43:41.512Z","dependsOn":[],"tier":3} -->
# Publish finished wind threshold and decay terms from the CPU

## Context

`Engine/Data/Shaders/AGENTS.md` `## Shared Contract` requires uniform-only
terms, reciprocals included, to be computed by the Render populators and read as
finished layout fields. The wind shaders compute two per invocation, and no
comment records either as a deliberate exception:

- `WindMagnitudeFactor` (`Engine/Data/Shaders/ShaderFunctions.h:265`) divides by
  `max(fWindThresholdHigh - fWindThresholdLow, 0.001f)` on every call. Its
  callers are `WindSpread` (`Engine/Data/Shaders/Wind/WindSpreadCommon.h:30`)
  and the smoke curl (`Engine/Data/Shaders/Smoke/SmokeSpreadCommon.h:69`).
  Nothing else reads `fWindThresholdHigh`.
- `WindSpread` multiplies `fWindTimeScale` by a literal to get
  `fConstantDecay` (`WindSpreadCommon.h:88`).

`RenderWindGlobal` (`Engine/Source/Graphics/Render/WindUniforms.cpp:33-34`,
`:38`) writes the three fields. The entry for `WindSpreadCommon.h:88` in
`Documents/Investigations/Engine/RefactorCandidates.md` records the same two
terms.

The finding is the unmet contract; no GPU cost was measured and none is claimed.

## Design

Recommended, because it adds only one field:

1. In `ShaderGlobalLayout.h`, replace `fWindThresholdHigh` with the reciprocal
   of the clamped threshold range, and add one field for the constant decay.
   Comment each with its formula and reader.
2. In `RenderWindGlobal`, compute the reciprocal from the two threshold wrappers
   with the same 0.001 floor, and the constant decay from the local time scale
   and the literal now in the shader.
3. In `WindMagnitudeFactor`, multiply by the reciprocal and keep the clamp to 0
   and 1. In `WindSpread`, read the finished decay and keep its comment.
4. Delete the `WindSpreadCommon.h:88` entry from `RefactorCandidates.md`.

## Critical files

- `Engine/Data/Shaders/ShaderFunctions.h`
- `Engine/Data/Shaders/Wind/WindSpreadCommon.h`
- `Engine/Data/Shaders/ShaderGlobalLayout.h`
- `Engine/Source/Graphics/Render/WindUniforms.cpp`
- `Documents/Investigations/Engine/RefactorCandidates.md`

## In scope

- The `GlobalLayout` field `fWindThresholdHigh`, its replacement, and one new
  constant decay field.
- Their writes in `RenderWindGlobal`.
- The body of `WindMagnitudeFactor`, and the `fConstantDecay` initializer in
  `WindSpread`.
- The one matching entry in
  `Documents/Investigations/Engine/RefactorCandidates.md`.

## Out of scope

- `fWindThresholdLow` and `fWindTimeScale`, which stay published: other shader
  expressions read them with per-invocation values.
- Every Low/High pair and the terms they blend.
- Wind occupancy, dispatch, and area mapping.
- Settings wrappers, their ranges, and the Tweaks sliders.

## Acceptance criteria

- `WindMagnitudeFactor` holds no division, `WindSpread` holds no product of
  `fWindTimeScale` and a literal, and `fWindThresholdHigh` no longer appears
  under `Engine/`.
- The CPU reciprocal keeps the 0.001 floor, so equal thresholds stay finite.
- The shader export and the client, server, and ModelViewer builds succeed.
- Wind-driven smoke looks unchanged in weak and strong wind, still fades out
  completely, and holds still while paused, checked through
  `.agents/references/visual-verification.md`.

## Notes

- Tier 3, trigger: data layout. The change alters the shared CPU/GLSL
  `GlobalLayout`.
- Multiplying by a reciprocal rounds differently from dividing, and wind feeds
  its result back every frame, so the field is not bit-identical. Wind must
  still decay to exact zero (`Engine/Data/Shaders/Wind/AGENTS.md`
  `## Sparse Dispatch Invariants`); the constant decay keeps its value and its
  comparison.
- The hash of the shared layout headers is part of the expected shader pack
  version (`ExpectedShaderManifestVersion`, `Common/DataFile.h`), so shader
  packs must be re-exported; no version constant needs a manual bump.
- Mapped layouts are write-only (`Engine/Source/Graphics/Render/AGENTS.md`
  `## Ordering and Publication`).
- Client rendering only; no simulation, CRC, wire, save, or replay exposure.
