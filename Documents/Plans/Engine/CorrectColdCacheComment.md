<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T16:04:57.386Z","dependsOn":[],"tier":1} -->
# Correct the cold-cache comment in DataPacker FileManager

## Context

In `DataPacker/Source/FileManager.cpp`, the comment inside the
`localAppData.empty()` branch says a relocated cache root "costs a 3+ hour Gaea
re-bake". That is no longer true of an ordinary run. `UsePublishedIslandBake`
(`DataPacker/Source/ExportJobs/Island/PublishedIslandBake.cpp`) accepts each
island route from its tracked publication file and delivered leaves without
reading the cached Gaea bakes. When that check fails, it throws unless
`BT_DATAPACKER_ALLOW_GAEA_EXPORT=1` authorizes authoring. An empty cache
therefore makes an ordinary run encode its chunks again, and only an authorized
island export can bake terrain again.

The code itself is still right: with no known folder path there is no cache root
to use, and a silent substitute would lose the cached work.

## Design

Rewrite that comment to give the reason that still holds: a relocated cache root
looks like a cold one, so every chunk would be exported again without a word,
and an authorized island export would also lose its raw Gaea bakes. State no
duration. Recommended wording is short and follows `Documents/C++StyleGuide.txt`
rule 64.

## Critical files

- `DataPacker/Source/FileManager.cpp`

## In scope

- The "No fallback" comment in the `localAppData.empty()` branch of
  `DataPacker/Source/FileManager.cpp`.

## Out of scope

- The `throw` below it and every other code line.
- The "Persistent cache directory" comment above the
  `SHGetKnownFolderPath` call, which is still true.

## Risk triggers and invariants

Tier 1: a comment only. No export version changes, because no output changes.

## Acceptance criteria

1. The comment no longer says or implies that an ordinary run bakes terrain when
   the cache is cold, and the diff changes comment lines only.
