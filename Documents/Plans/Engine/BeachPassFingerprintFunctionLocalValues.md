<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T23:51:42.579Z","dependsOn":[],"tier":3} -->
# BeachPass fingerprint covers the function-local tuning values

## Context

`GetBeachPassFingerprint()` (`DataPacker/Source/ExportJobs/Island/BeachPass.cpp`)
hashes the bytes of `kBeachTuning`, the `inline constexpr BeachTuning` instance
in `DataPacker/Source/ExportJobs/Island/BeachPass.h`, and nothing else. Its
value joins three identities: the chunk fingerprint
(`ExportIsland::GetInputFingerprint`, `fingerprint["beachPass"]`), the BC
texture marker fingerprint (`ExportIsland::GetTextureFingerprint`), and the
route publication identity (`PublicationIdentity` in
`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp`,
`identity["beachPass"]`).

Several values that shape BeachPass heights and mask weights live outside
`kBeachTuning`, so editing one changes no fingerprint and no version.
DataPacker then keeps the stale island chunks, the stale tracked BC textures,
and the stale `BakedIsland.json` publications, which is the defect
`kBeachTuning` was created to remove for the namespace-scope height and mask
tuning constants:

- `PatchField` declares `static constexpr Wave kpWaves[]`, six waves of
  direction, wavelength, phase, and weight. It drives the patch noise that
  varies beach advance, offshore fade, slope, berm height, sandbar placement,
  and sandbar patch weight.
- Shape literals inside BeachPass functions, each read where it is used:
  - `ComputeEmbayment`: the `0.5f` cove/bay blend weight.
  - `EvaluateBeachProfile`: the `0.4f` backshore-to-foreshore slope ratio and
    the `0.35f` berm rounding fraction. `ApplyBeachPass` repeats the same `0.4f`
    ratio when it sizes `fMinBackshoreSlope`.
  - `EvaluateSandbarLift`: the `0.15f` bar-center noise scale and the `-0.3f` and
    `0.5f` patch-weight `Smoothstep` edges.
  - `ApplyBeachPass`: the `0.02f` and `0.25f` deposit-factor edges, the `4.0f`,
    `0.5f`, `-0.8f`, and `-0.05f` near-shore sand edges, and the `0.85f`
    geometry-weight shore-blend scale.

The gap predates the change that introduced `kBeachTuning`, which moved the 33
namespace-scope height and mask tuning constants into the struct and left these
values out of its scope by decision.

## Design

The author recommends extending the existing `kBeachTuning` mechanism rather
than adding a second hashed input, so the fingerprint stays one hash over one
struct:

1. Move the `Wave` struct from `PatchField` into `BeachPass.h` before
   `BeachTuning`, and make the wave table a `BeachTuning` member array holding
   the current six entries in their current order. `PatchField` iterates
   `kBeachTuning`'s array.
2. Add one named `BeachTuning` member per shape literal listed in
   `## Context`, holding its current value, and read it at each use site. The
   two `0.4f` sites read one shared member.
3. Update the `sizeof(BeachTuning)` `static_assert` to the new float count.
   Every member stays `float`, so the struct keeps no padding and
   `GetBeachPassFingerprint()` keeps hashing its raw bytes unchanged.

No value or evaluation order changes, so every delivered leaf file and the
Islands `.pack` stay byte-identical. The struct bytes do change, so the new
fingerprint mismatches all 13 tracked publications (`publication != identity`
in `PublishedIslandBake.cpp`), and every ordinary DataPacker run then throws
`Invalid published island route` until they carry the new value. The author
recommends the hand-written route the `kBeachTuning` change used: compute the
new `GetBeachPassFingerprint()` value and write it into the `beachPass` field
of each tracked `BakedIsland.json` in the same change, with no
`BT_DATAPACKER_ALLOW_GAEA_EXPORT` authoring build. The tracked publications
are:

- `Engine/Data/Islands/01/{1x1,2x1,2x2,3x1,3x2,3x3,3x4,4x2,4x4,8x4}/BakedIsland.json`
- `Engine/Data/Islands/02/{1x1,2x1}/BakedIsland.json`
- `Engine/Data/Islands/03/1x1/BakedIsland.json`

A session worktree omits `Engine/Data/Islands`; run
`git sparse-checkout disable` before editing them (root `AGENTS.md`).

Literals that are structural parts of a formula stay literal, because editing
one is an algorithm change rather than tuning: the `Smoothstep` polynomial, the
`0.25f` in `SmoothMin`/`SmoothMax`, the Dean exponent `2.0f / 3.0f` and the
tangency-derived factors in `EvaluateBeachProfile`, the `0.5f` texel-center
offsets in `PatchField`, and the `0.5f` envelope iso-level and land cap in
`ApplyBeachPass`.

## Critical files

- `DataPacker/Source/ExportJobs/Island/BeachPass.h`
- `DataPacker/Source/ExportJobs/Island/BeachPass.cpp`
- `Engine/Data/Islands/*/*/BakedIsland.json` (the 13 listed above)

## In scope

- `BeachTuning`, its `sizeof` `static_assert`, and `kBeachTuning` in
  `BeachPass.h`: the new wave-table and shape-literal members.
- The `Wave` struct in `PatchField`, moved to `BeachPass.h`, and the `kpWaves`
  table in `PatchField`, moved into `BeachTuning`.
- The use sites of each listed literal in `ComputeEmbayment`,
  `EvaluateBeachProfile`, `EvaluateSandbarLift`, and `ApplyBeachPass`.
- The `beachPass` field of the 13 tracked `BakedIsland.json` files.

## Out of scope

- Any BeachPass value or algorithm change, and the structural literals named in
  `## Design`.
- `GetBeachPassFingerprint()`'s signature, hash, and callers.
- `common::` constants BeachPass reads (`common::kfSeaBottomMeters` and the
  shore-distance constants), and the `kfBeachSubdivision*` constants in
  `BakeRoute.cpp`.
- Version bumps: the Island job `Version(...)`, `ExportIsland::kiTextureVersion`,
  the bake and split versions, the publication schema `version`, and
  `Frame::kiVersion` (output stays byte-identical).
- Any other delivered leaf file, and any `BT_DATAPACKER_ALLOW_GAEA_EXPORT` or
  Gaea run.
- The colour-only constants and literals (the colour-only namespace constants
  in `BeachPass.cpp`, `ComputeWaveExposure`, `BeachNoise`, `Noise`,
  `WarpedNoise`, the `bEncodeTextures` dune block of `ApplyBeachPass`, and the
  `SyncBeachColor` local constants), which feed only the BC texture encode and
  stay outside `kBeachTuning` under the texture-version rule in
  `DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Island Outputs`.

## Risk triggers and invariants

- Tier 3 trigger: build coordination that can block other sessions. The changed
  fingerprint invalidates all 13 tracked publications, so every ordinary
  DataPacker run fails unless the edited `BakedIsland.json` files land together
  with the code.
- Serialization: `BakedIsland.json` publication identity changes in its
  `beachPass` value only; the chunk payload layout and the BC textures do not
  change.
- Determinism: island chunk heights come from BeachPass, so every use site
  must read the same value in the same arithmetic order as before.

## Acceptance criteria

1. Every value listed in `## Context` is a `BeachTuning` member with its
   current value, each use site reads it from `kBeachTuning`, and no listed
   literal remains at its former site.
2. The diff of `Engine/Data/Islands` changes only the `beachPass` value of the
   13 `BakedIsland.json` files, and `git status --porcelain -- Engine/Data/Islands`
   lists exactly those 13 modified files.
3. An ordinary DataPacker run for BrokenEngineSandbox through `/compile`,
   without `BT_DATAPACKER_ALLOW_GAEA_EXPORT`, finishes with no
   `Invalid published island route` diagnostic and no Gaea launch, and the
   Islands `.pack`, `.manifest`, and `Islands.h` are byte-identical to a
   pre-change build.
4. The BrokenEngineSandbox client and server build.

## Notes

- Editing a `kBeachTuning` member after this change takes the invalidate and
  republish route `DataPacker/Source/ExportJobs/Island/AGENTS.md`
  `## Versioning` describes, with no manual version bump.
- A structural-literal edit remains an algorithm change the fingerprint misses;
  the version route for such changes is
  `DataPacker/Source/ExportJobs/Island/AGENTS.md` `## Versioning`.
