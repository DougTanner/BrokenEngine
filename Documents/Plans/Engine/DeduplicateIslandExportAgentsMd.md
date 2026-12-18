<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T22:19:00.357Z","dependsOn":[],"tier":1} -->
# Deduplicate Island Export AGENTS.md Contracts

## Context

`DataPacker/Source/ExportJobs/Island/AGENTS.md` duplicates three facts that
already live at their owning section or code comment, violating root
`AGENTS.md`'s Progressive disclosure directive:

1. `PD001` (`DataPacker/Source/ExportJobs/Island/AGENTS.md:40-42`,
   `## Cache Lifecycle`): the `PublishIslandRoute` ordering sentence restates
   that delivered `Elevation.r32` is post-`BeachPass` while the cache leaf's
   `Elevation.r32` stays pre-`BeachPass`. `## Island Outputs` (lines 121-124)
   and `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp:648`
   already own the cached-versus-delivered elevation semantics.
2. `PD002` (`DataPacker/Source/ExportJobs/Island/AGENTS.md:175-179`,
   `## Versioning`): after naming `ExportIsland.h` as the owner of
   `ExportIsland::kiTextureVersion`'s consumer list, the same sentence restates
   that `kiTextureVersion` joins `BakedIsland.json` publication identity and
   governs both the BC texture encode and `BeachPass`.
   `DataPacker/Source/ExportJobs/ExportIsland.h:36-37` already owns its
   consumers and publication-identity coverage.
3. `PD003` (`DataPacker/Source/ExportJobs/Island/AGENTS.md:208-212`,
   `## Versioning`): the `ExportJob::CheckDirty` sentence re-enumerates all five
   pinned chunk inputs (`BakedDimensions.json`, `Elevation.r32`,
   `MeshProcessed.bin`, `kpcIslandColor`, `kpcIslandAmbientOcclusion`). Lines
   179-181 already state the chunk input role and
   `DataPacker/Source/ExportJobs/ExportIsland.cpp:255-267`
   (`ExportIsland::GetInputFingerprint`) owns the exact pinned input list.

Originating gap: Review and resolve correctness separable deferral of Round 2
`/progressive-disclosure-review` findings `PD001`, `PD002`, and `PD003`
(Medium). All prior acceptance criteria passed; these three items are separable
documentation deduplication work in one file.

## Design

Recommended design (author's recommendation; rationale is to keep each fact
once at its owning layer while retaining the ordering, version-bump, and
decoding contracts in `DataPacker/Source/ExportJobs/Island/AGENTS.md`):

1. `## Cache Lifecycle` (`DataPacker/Source/ExportJobs/Island/AGENTS.md:35-42`,
   for `PD001`): retain the `PublishIslandRoute` staged-sibling-rename
   publication ordering for `BakedDimensions.json`, `MeshProcessed.bin`, and
   `Elevation.r32`, and reference `## Island Outputs` for the cached
   pre-`BeachPass` versus delivered post-`BeachPass` elevation semantics
   instead of restating them.
2. `## Versioning` (`DataPacker/Source/ExportJobs/Island/AGENTS.md:175-179`,
   for `PD002`): retain the version-bump contrast between
   `ExportIsland::kiTextureVersion` and the `ExportIsland` constructor's chunk
   payload version, and reference the `ExportIsland.h` comment for
   `kiTextureVersion`'s consumers and publication-identity coverage instead of
   restating them.
3. `## Versioning` (`DataPacker/Source/ExportJobs/Island/AGENTS.md:208-212`,
   for `PD003`): reference `ExportIsland::GetInputFingerprint` for the pinned
   chunk input set instead of re-enumerating the five filenames/constants,
   while retaining the `ExportJob::CheckDirty` and `DecodeIslandTextureMip2`
   (`RequirePinned` before `common::ReadEntireFile`) decoding contract.
4. Rewrap only the edited paragraphs at about 80 columns per root `AGENTS.md`.

Exposure: documentation-only edit in one `AGENTS.md` file. No C++, GLSL, data
asset, `.pack`, `kiVersion`, determinism/CRC, wire, threading, allocation,
build, or live-verification exposure.

## Critical files

- `DataPacker/Source/ExportJobs/Island/AGENTS.md` — `## Cache Lifecycle`
  (lines 35-42) and `## Versioning` (lines 175-179, 208-212)
- `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp` — line 648
  (reference only)
- `DataPacker/Source/ExportJobs/ExportIsland.h` — lines 36-37 (reference only)
- `DataPacker/Source/ExportJobs/ExportIsland.cpp` — lines 255-267
  (`ExportIsland::GetInputFingerprint`, reference only)

## In scope

- Deduplicating the three flagged passages in
  `DataPacker/Source/ExportJobs/Island/AGENTS.md`: `## Cache Lifecycle`
  (lines 35-42) and `## Versioning` (lines 175-179 and 208-212), replacing
  restated facts with references to their owning section or code symbols while
  preserving the publication ordering, version-bump guidance, and
  `DecodeIslandTextureMip2` / `RequirePinned` decoding contract.

## Out of scope

- Any C++, GLSL, or island data file change.
- Editing other sections of `DataPacker/Source/ExportJobs/Island/AGENTS.md` or
  any other `AGENTS.md` file.

## Acceptance criteria

1. Static read: `DataPacker/Source/ExportJobs/Island/AGENTS.md` removes the
   three duplicated restatements (`PD001` at `## Cache Lifecycle`, `PD002` and
   `PD003` at `## Versioning`) and references `## Island Outputs`,
   `ExportIsland.h`, and `ExportIsland::GetInputFingerprint` respectively,
   while retaining the staged-rename ordering, version-bump guidance, and
   `DecodeIslandTextureMip2` (`RequirePinned` before `common::ReadEntireFile`)
   contract.
2. Static checks: `Invoke-StaticChecks.ps1` passes with no `line-length` or
   other failures on `DataPacker/Source/ExportJobs/Island/AGENTS.md`.

## Notes

- Tier 1 (`.agents/references/risk-tiers.md`): mechanical documentation-only
  deduplication in one `AGENTS.md` with net text removed and no code,
  behavior, signature, or invariant exposure.
