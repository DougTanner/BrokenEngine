<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T19:59:34.992Z","dependsOn":[],"tier":2} -->
# Replace ApplyBeachPass bEncodeTextures and Reference with Optional Pointer

## Context

`ApplyBeachPass` (`DataPacker/Source/ExportJobs/Island/BeachPass.h:146`,
`DataPacker/Source/ExportJobs/Island/BeachPass.cpp:732-884`) takes two coupled
parameters: `bool bEncodeTextures` and `const BeachColorTuning& rColorTuning`.
Inside `ApplyBeachPass`, `rColorTuning` is only read when `bEncodeTextures` is
`true` (`BeachPass.cpp:786-791` for `ComputeWaveExposure` and
`BeachPass.cpp:867-879` for back-beach dune weights). When `bEncodeTextures` is
`false`, `rColorTuning` is completely unused.

Because `rColorTuning` is a mandatory non-null reference, the height-only
caller `ExportIslandData` (`DataPacker/Source/ExportJobs/ExportIsland.cpp:196-
200`) has to resolve `GetBeachColorTuningPath()`, assert `RequirePinned(...)`,
and parse and validate `BeachColorTuning.json` via `ReadBeachColorTuning(...)`
solely to pass a dummy reference to
`ApplyBeachPass(..., false, beachColorTuning)`. That in turn forces
`ExportIsland::GetInputFingerprint()` (`ExportIsland.cpp:271`) to pin and hash
`fingerprint["beachColorTuning"]` via
`RequirePublishedBeachColorTuningFingerprint()` even though `ExportIsland` never
consumes `BeachColorTuning` (published `BakedIsland.json` already pins and
validates `beachColorTuning` during `UsePublishedIslandBake`, and
`ExportIsland::GetInputFingerprint()` already hashes the published `Color` and
`AmbientOcclusion` BC intermediates used by `BuildIslandThumbnail`).

Originating gap: user-accepted design suggestion `DS-1` from
`/over-engineering-review`, filed as a follow-up Plan by explicit user choice.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. Change `ApplyBeachPass`
   (`DataPacker/Source/ExportJobs/Island/BeachPass.h:146`,
   `BeachPass.cpp:732`) to replace `bool bEncodeTextures, const
   BeachColorTuning& rColorTuning` with
   `const BeachColorTuning* pColorTuning` (defaulting to `nullptr` or passed
   explicitly by both callers). Update `BeachPass.cpp:786,811,867` to gate
   `shoreDistance`, `exposure`, and `duneWeight` on `pColorTuning != nullptr`
   and pass `*pColorTuning` to `ComputeWaveExposure` and the dune terms. Update
   the `BeachPassMasks` and `ApplyBeachPass` doc comments in
   `BeachPass.h:116-123,145-146`. Rationale: makes the optional coupling
   unrepresentable in the type system so height-only callers cannot be forced
   to supply unused color-tuning state.
2. Update `PublishIslandRoute`
   (`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp:607`) to pass
   `&beachColorTuning` to `ApplyBeachPass`.
3. Update `ExportIslandData`
   (`DataPacker/Source/ExportJobs/ExportIsland.cpp:196-200`) to remove the
   `GetBeachColorTuningPath()`, `RequirePinned()`, and `ReadBeachColorTuning()`
   calls and pass `nullptr` to `ApplyBeachPass`.
4. Remove `fingerprint["beachColorTuning"] =
   RequirePublishedBeachColorTuningFingerprint();` from
   `ExportIsland::GetInputFingerprint()` (`ExportIsland.cpp:271`), move
   `RequirePublishedBeachColorTuningFingerprint()` to `static` linkage inside
   `PublishedIslandBake.cpp` (its only remaining caller is
   `PublishIslandRoute` at `PublishedIslandBake.cpp:576`), remove its
   declaration from
   `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.h:9`, and
   synchronize `DataPacker/Source/ExportJobs/Island/AGENTS.md` (which currently
   notes `ExportIsland::GetInputFingerprint` pinning `BeachColorTuning.json`).
   Rationale: `BakedIsland.json` remains the single owner of
   `BeachColorTuning.json` validation and invalidation, and `ExportIsland` stays
   keyed solely on the files it actually reads.

Exposure: DataPacker island pipeline only (`BeachPass`, `PublishedIslandBake`,
`ExportIsland`, and `Island/AGENTS.md`). Removing `beachColorTuning` from
`ExportIsland::GetInputFingerprint()` changes the local `kIsland` chunk cache
key (triggering a sub-second local re-pack of `kIsland` chunks from already
published inputs without Gaea, without BC texture re-encoding, and without
altering `BakedIsland.json`, tracked `Engine/Data/Islands/**` files, or packed
chunk bytes). No determinism/CRC, wire, serialization, save/replay, threading,
or runtime trust-boundary exposure.

## Critical files

- `DataPacker/Source/ExportJobs/Island/BeachPass.h` — `BeachPassMasks` comment
  (lines 116-123) and `ApplyBeachPass` declaration (line 146)
- `DataPacker/Source/ExportJobs/Island/BeachPass.cpp` — `ApplyBeachPass`
  definition (lines 732-884)
- `DataPacker/Source/ExportJobs/ExportIsland.cpp` — `ExportIslandData`
  (lines 196-200) and `ExportIsland::GetInputFingerprint` (line 271)
- `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.h` —
  `RequirePublishedBeachColorTuningFingerprint` declaration (line 9)
- `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp` —
  `ApplyBeachPass` call (line 607) and
  `RequirePublishedBeachColorTuningFingerprint` (lines 576, 657-665)
- `DataPacker/Source/ExportJobs/Island/AGENTS.md` — `## Cache Lifecycle` and
  `## Versioning` notes on `BeachColorTuning.json` pinning

## In scope

- Replacing `bool bEncodeTextures, const BeachColorTuning& rColorTuning` on
  `ApplyBeachPass` with `const BeachColorTuning* pColorTuning`.
- Removing the unused `BeachColorTuning.json` pin/load/fingerprint from
  `ExportIsland.cpp` and making `RequirePublishedBeachColorTuningFingerprint`
  internal to `PublishedIslandBake.cpp`.
- Updating `BeachPass.h` comments and
  `DataPacker/Source/ExportJobs/Island/AGENTS.md`.

## Out of scope

- Changing `BeachPass` math, `BeachColorTuning` schema or validation rules,
  `SyncBeachColor`, or `BakedIsland.json` publication schema.
- Re-encoding tracked BC textures or bumping `ExportIsland::kiTextureVersion`
  or `ExportIsland`'s `Version(...)`.

## Acceptance criteria

1. Static read: `ApplyBeachPass` accepts `const BeachColorTuning* pColorTuning`
   without `bEncodeTextures`; `PublishedIslandBake.cpp` passes
   `&beachColorTuning`; `ExportIsland.cpp` passes `nullptr` and does not pin,
   read, or fingerprint `BeachColorTuning.json`; and
   `DataPacker/Source/ExportJobs/Island/AGENTS.md` matches the updated
   ownership.
2. Build and parity verification: `DataPacker|Release|x64` builds cleanly, a
   `/compile` Local generation build of BrokenEngineSandbox without
   `-AllowGaeaExport` succeeds with zero tracked `Engine/Data/Islands/**`
   changes, and a clean warm rerun exports zero jobs.
3. Invalid-tuning guard intact: temporarily corrupting
   `Engine/Data/Islands/BeachColorTuning.json` still fails closed during
   `BakeIslandIntermediates` (`UsePublishedIslandBake`) without removing any
   `BakedIsland.json`; restore `BeachColorTuning.json` afterward.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): scoped behavior and public
  header signature change within one tool subsystem (`DataPacker` island
  export); no determinism, CRC, wire, serialization, save/replay, threading,
  build/bootstrap coordination, or trust-boundary change.
