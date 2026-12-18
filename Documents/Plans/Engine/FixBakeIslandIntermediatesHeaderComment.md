<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T00:29:30.805Z","dependsOn":[],"tier":1} -->
# Fix Stale BakeIslandIntermediates Header Comment

## Context

`DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.h:3-5` declares
`BakeIslandIntermediates()` with a leading comment stating that the prepass
"validates published source geometry or publishes a proven author cache".

Legacy pre-`BakedIsland.json` cache adoption and `PublishIslandBake` no longer
exist in `DataPacker/Source/ExportJobs/Island/BakeRoute.cpp` or
`PublishedIslandBake.{h,cpp}`. In `BakeRoute` (`BakeRoute.cpp:552-575,690`),
`UsePublishedIslandBake` validates `BakedIsland.json` (throwing when missing or
invalid without `FileManager::ExportFlags::kAllowGaeaExport`), and authorized
runs assert `kAllowGaeaExport` (`BakeRoute.cpp:564`), run dirty Gaea/split
stages or copy geometry from a clean cache (`CopyIslandBakeGeometry`), and
defer `BakedIsland.json` publication to `FinalizePublishedIslandBakes`
(`DataPacker/Source/Main.cpp:1182`) after all `ExportIsland` jobs succeed. The
clause `"or publishes a proven author cache"` therefore makes a false claim
against `Documents/C++StyleGuide.txt` rule 64.

This stale comment was surfaced as an out-of-scope residual during propagation
because `BakeIslandIntermediates.h` lay outside the implementation boundary of
the change that removed legacy adoption.

## Design

Recommended design (author's recommendation; the claiming session may revise
the wording): update lines 3-4 of
`DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.h` to remove the
obsolete `"or publishes a proven author cache"` clause so the comment matches
`BakeRoute` (`BakeRoute.cpp:552-575,690`) — for example:

- `// Prepass validates published route geometry.`
- `// Explicit authoring may run dirty Gaea/split stages and copy geometry.`
- `// Throws on failure.`

Exposure: comment-only change in one DataPacker header. No code, signature,
determinism/CRC, serialization, `.pack`, `kiVersion`, replay, wire, affinity,
threading, allocation, shader, or runtime behavior changes.

## Critical files

- `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.h` — leading
  comment on `BakeIslandIntermediates()` (`:3-4`)

## In scope

- The leading comment on `BakeIslandIntermediates()` in
  `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.h:3-4`.

## Out of scope

- Any executable code, declaration signature, struct comment, or other header
  or translation unit under `DataPacker/Source/ExportJobs/Island/`.
- Any `AGENTS.md` file or tracked asset under `Engine/Data/Islands/`.

## Acceptance criteria

1. Static read: `DataPacker/Source/ExportJobs/Island/BakeIslandIntermediates.h`
   no longer claims that the prepass publishes a proven author cache, and the
   leading comment on `BakeIslandIntermediates()` matches `BakeRoute`
   (`BakeRoute.cpp:552-575,690`).
2. `DataPacker` (`Release|x64`) builds cleanly via `/compile`.

## Notes

- Tier 1 (`.agents/references/risk-tiers.md`): mechanical comment-only edit in
  one DataPacker header with no code, public signature, or invariant exposure.
