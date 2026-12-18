<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T17:12:34.119Z","dependsOn":[],"tier":2} -->
# Stop CopyIslandBakeGeometry from Rewriting Unchanged BakedDimensions.json

## Context

`WriteBakedDimensions`
(`DataPacker/Source/ExportJobs/Island/ProcessBakedRegion.cpp:279-294`) writes
each Gaea cache leaf's `BakedDimensions.json` via
`bakedStream << bakedJson.dump(4);` with no trailing newline. Across the 72
tracked `Engine/Data/Islands/**/BakedDimensions.json` files (committed in
`0d605de2e`), 70 end with `}` (matching `WriteBakedDimensions`), while two
files carry a stray trailing LF (`}\n`):

- `Engine/Data/Islands/01/4x2/6/BakedDimensions.json` (202 bytes, trailing
  `0x0A`)
- `Engine/Data/Islands/01/8x4/8/BakedDimensions.json` (200 bytes, trailing
  `0x0A`)

During any authorized `BT_DATAPACKER_ALLOW_GAEA_EXPORT=1` republish of routes
`01/4x2` and `01/8x4` — including clean-cache republishes where raw Gaea and
split stages are both clean
(`DataPacker/Source/ExportJobs/Island/BakeRoute.cpp:571-575`) —
`CopyIslandBakeGeometry`
(`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp:153-174`)
unconditionally copies all three `kpcGeometryFiles` (`BakedDimensions.json`,
`Elevation.r32`, `MeshProcessed.bin`) from `cacheRoute` into `rRouteDirectory`
via a `.tmp` sibling and `MoveFileExW(..., MOVEFILE_REPLACE_EXISTING)`. That
strips the 1-byte trailing LF on those two `BakedDimensions.json` files and
rewrites unchanged geometry files on disk, producing unrelated tracked diffs on
texture-only or tuning-only island authoring runs.

Because `DeliveredHashes` (`PublishedIslandBake.cpp:90`) hashes
`BakedDimensions.json` through `GetBakedDimensionsFingerprint` (canonical
parsed JSON), removing the stray trailing LF changes neither `BakedIsland.json`
nor any packed island chunk or BC texture.

Originating gap: proven pre-existing out-of-scope quirk observed during an
authorized `-AllowGaeaExport` republish where those two `BakedDimensions.json`
files showed unexpected 1-byte diffs alongside republished `BakedIsland.json`
files.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. Remove the stray trailing LF from
   `Engine/Data/Islands/01/4x2/6/BakedDimensions.json` and
   `Engine/Data/Islands/01/8x4/8/BakedDimensions.json` (after running
   `git sparse-checkout disable` in the worktree) so all 72 tracked
   `BakedDimensions.json` files match `WriteBakedDimensions`
   (`bakedJson.dump(4)` with no trailing newline) and all 13 `BakedIsland.json`
   files (`identity.dump(2)` with no trailing newline).
2. In `CopyIslandBakeGeometry`
   (`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp:162-172`),
   compare `source = cacheRoute / std::to_string(iIndex) / pcFile` against
   `destination` using `common::ContentsEqual(source, destination)`
   (`Common/FileUtils.h:43`) and `HasExactFilename(destination)`
   (`DataPacker/Source/FileManager.h:82`), skipping the `.tmp` copy and
   `MoveFileExW` replacement when `destination` already exists with identical
   bytes and exact filename spelling. Rationale: avoids unnecessary disk writes
   and timestamp churn on unchanged geometry files during authorized
   republishes while still replacing missing or changed files atomically (do
   not call `PublishFileIfChanged` directly on `source`, because it deletes its
   staged source file).

Exposure: offline DataPacker island publication (`PublishedIslandBake.cpp`) and
two 1-byte trailing-LF edits under `Engine/Data/Islands/`. No
`BakedIsland.json` hash change, no `ExportIsland::kiTextureVersion` or
`ExportIsland` version bump, no Gaea run required, and no simulation
determinism, CRC, wire, replay, threading, or runtime exposure.

## Critical files

- `DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp` —
  `CopyIslandBakeGeometry` (lines 153-174)
- `Engine/Data/Islands/01/4x2/6/BakedDimensions.json` — stray trailing LF
- `Engine/Data/Islands/01/8x4/8/BakedDimensions.json` — stray trailing LF
- `DataPacker/Source/ExportJobs/Island/ProcessBakedRegion.cpp` —
  `WriteBakedDimensions` (lines 279-294, reference only)

## In scope

- Skipping no-op geometry file replacement in `CopyIslandBakeGeometry`
  (`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp:162-172`) when
  `destination` already has identical bytes and exact filename spelling.
- Removing the stray trailing LF from
  `Engine/Data/Islands/01/4x2/6/BakedDimensions.json` and
  `Engine/Data/Islands/01/8x4/8/BakedDimensions.json`.

## Out of scope

- Changing `WriteBakedDimensions` (`ProcessBakedRegion.cpp:279-294`) or
  `WritePublication` (`PublishedIslandBake.cpp:204`) formatting or adding
  trailing newlines across the other 70 `BakedDimensions.json` and 13
  `BakedIsland.json` files.
- Re-baking or modifying BC textures, `Elevation.r32`, `MeshProcessed.bin`, or
  `BakedIsland.json` files.

## Acceptance criteria

1. Static read: `CopyIslandBakeGeometry` skips copying and replacing a geometry
   file when `destination` already exists with matching bytes
   (`common::ContentsEqual`) and exact filename spelling (`HasExactFilename`),
   and still atomically replaces it via `.tmp` and `MoveFileExW` when missing
   or changed without deleting `cacheRoute` files.
2. Trailing-newline consistency: all 72
   `Engine/Data/Islands/**/BakedDimensions.json` files end with `}` (no
   trailing LF), matching `WriteBakedDimensions`.
3. Clean pack verification: after `git sparse-checkout disable` and building
   `DataPacker|Release|x64`, a `/compile` Local generation build of the
   BrokenEngineSandbox client without `-AllowGaeaExport` succeeds with all 13
   published routes accepted and zero `BakedIsland.json` changes.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): scoped behavior within one
  subsystem (DataPacker island publication copy behavior and two tracked JSON
  data files); no determinism, CRC, wire, serialization, save/replay,
  threading, build/bootstrap coordination, or trust-boundary change.
