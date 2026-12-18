<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T17:11:59.256Z","dependsOn":[],"tier":2} -->
# Center SyncBeachColor Soft-Damp Smoothstep on fEdge

## Context

`SyncBeachColor` (`DataPacker/Source/ExportJobs/ExportIsland.cpp:329-330`)
evaluates the soft-damp ramp as
`Smoothstep(fEdge - rColorTuning.fDampEdgeSoftnessMeters, fEdge +
rColorTuning.fDampEdgeSoftnessMeters, fDistance)`. When `|fEdge|` is large
relative to `fDampEdgeSoftnessMeters`, single-precision floating-point
absorption rounds `fEdge - softness` and `fEdge + softness` to the same float,
collapsing `fEdgeOne - fEdgeZero` inside `Smoothstep`
(`DataPacker/Source/ExportJobs/Island/BeachPass.cpp:195-199`) to zero and
producing NaN.

To guard against that collapse, `ReadBeachColorTuning`
(`DataPacker/Source/ExportJobs/Island/BeachPass.cpp:166-173`) carries a coupled
ULP-spacing check (`fMaximumRunUp`, `fMaximumEdge`, `fHalfMaximumEdgeSpacing`)
rejecting `dampEdgeSoftnessMeters <= fHalfMaximumEdgeSpacing`.

Originating gap: user-accepted design suggestion from an over-engineering
review, deferred outside the active change to preserve default island output
parity and keep the active change strictly within scope.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. In `SyncBeachColor` (`DataPacker/Source/ExportJobs/ExportIsland.cpp:330`),
   rewrite the first `Smoothstep` call to
   `Smoothstep(-rColorTuning.fDampEdgeSoftnessMeters,
   rColorTuning.fDampEdgeSoftnessMeters, fDistance - fEdge)`. Rationale: the
   ramp denominator is always `2.0f * rColorTuning.fDampEdgeSoftnessMeters`,
   which stays strictly positive across the entire `[1.0e-3f, 10'000.0f]` range
   enforced by `kpBeachColorTuningFields` (`BeachPass.cpp:43`), eliminating
   float-absorption collapse by construction regardless of `|fEdge|`.
2. Remove the coupled ULP-spacing guard (`fMaximumRunUp`, `fMaximumEdge`,
   `fHalfMaximumEdgeSpacing`, and the `fDampEdgeSoftnessMeters <=
   fHalfMaximumEdgeSpacing` throw) at
   `DataPacker/Source/ExportJobs/Island/BeachPass.cpp:166-173`, keeping the
   `[1.0e-3f, 10'000.0f]` bound in `kpBeachColorTuningFields`.
3. Check default island output parity: because `fDistance - fEdge` reorders
   float subtraction relative to `fEdge +- softness`, compare freshly encoded
   default island `Color.BC7_UNORM_SRGB_BLOCK` outputs and packed
   `Islands.pack` / `Islands.manifest` against baseline. If every default
   island output is byte-identical, leave `ExportIsland::kiTextureVersion` and
   `Engine/Data/Islands/**` untouched. If any default `Color` texel differs,
   run `git sparse-checkout disable`, bump `ExportIsland::kiTextureVersion`
   (`DataPacker/Source/ExportJobs/ExportIsland.h`) to an unused value, and
   republish tracked island outputs with an authorized `-AllowGaeaExport`
   Local build per `DataPacker/Source/ExportJobs/Island/AGENTS.md`
   `## Versioning`.

Exposure: offline DataPacker island colour shading and `BeachColorTuning.json`
validation only. `Color` BC7 is client-only rendering data, so there is no
simulation determinism, CRC, replay, wire, `Frame::kiVersion`, threading, or
runtime trust-boundary exposure. `BeachColorTuning.json` schema, key set, and
per-field bounds remain unchanged.

## Critical files

- `DataPacker/Source/ExportJobs/ExportIsland.cpp` — `SyncBeachColor` soft-damp
  `Smoothstep` (line 330)
- `DataPacker/Source/ExportJobs/Island/BeachPass.cpp` — `ReadBeachColorTuning`
  ULP-spacing guard (lines 166-173) and `kpBeachColorTuningFields` (line 43)
- `DataPacker/Source/ExportJobs/ExportIsland.h` — `kiTextureVersion` (only if
  default `Color` BC7 output changes)
- `Engine/Data/Islands/**` — `Color.BC7_UNORM_SRGB_BLOCK` and
  `BakedIsland.json` (only if default `Color` BC7 output changes)

## In scope

- Centering the soft-damp `Smoothstep` on `fEdge` in `SyncBeachColor`
  (`DataPacker/Source/ExportJobs/ExportIsland.cpp:330`).
- Removing the coupled `fHalfMaximumEdgeSpacing` check in
  `ReadBeachColorTuning`
  (`DataPacker/Source/ExportJobs/Island/BeachPass.cpp:166-173`).
- Verifying default island output parity, and only if default `Color` output
  changes, bumping `ExportIsland::kiTextureVersion` and republishing the
  affected tracked island outputs.

## Out of scope

- Other `SyncBeachColor` layers (strandline, damp noise wavelength/darken,
  dunes, streams), `Smoothstep` itself, and `kpBeachColorTuningFields` bounds.
- Changes to `Engine/Data/Islands/BeachColorTuning.json` keys, defaults, or
  `BakedIsland.json` schema version.
- `SyncBeachNormals` or other island BC texture encodes.

## Acceptance criteria

1. Static read: `SyncBeachColor` calls
   `Smoothstep(-rColorTuning.fDampEdgeSoftnessMeters,
   rColorTuning.fDampEdgeSoftnessMeters, fDistance - fEdge)`, and
   `ReadBeachColorTuning` no longer computes `fMaximumRunUp`, `fMaximumEdge`,
   or `fHalfMaximumEdgeSpacing` while retaining the `[1.0e-3f, 10'000.0f]`
   range check on `dampEdgeSoftnessMeters`.
2. Default island output parity: build `DataPacker|Release|x64` and check
   whether default `Color.BC7_UNORM_SRGB_BLOCK` outputs change on a fresh
   encode. If byte-identical, no `Engine/Data/Islands/**` files or
   `ExportIsland::kiTextureVersion` change; if any texel differs, bump
   `ExportIsland::kiTextureVersion` to an unused value and republish via an
   authorized `-AllowGaeaExport` Local build so `git diff` over
   `Engine/Data/Islands` changes only `Color.BC7_UNORM_SRGB_BLOCK` and each
   `BakedIsland.json` (`textureVersion` and Color hashes).
3. Validation boundary: temporarily setting `runUpHeightMeters` to `1000.0`
   with `dampEdgeSoftnessMeters` at `0.001` passes `ReadBeachColorTuning`
   without throwing (failing only at published-route mismatch under normal
   packing), while `dampEdgeSoftnessMeters` below `0.001` (such as `0.0`) still
   fails closed naming `dampEdgeSoftnessMeters`; restore
   `BeachColorTuning.json` afterward.
4. A final `/compile` Local generation build of the BrokenEngineSandbox client
   and server without `-AllowGaeaExport` succeeds.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): scoped behavior within one
  subsystem (DataPacker island beach shading and tuning validation); no
  determinism, CRC, wire, serialization, save/replay, threading,
  build/bootstrap coordination, or trust-boundary change.
