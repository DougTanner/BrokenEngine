<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T00:53:37.047Z","dependsOn":[],"tier":2} -->
# Republish a Type After Its Pack Replacement Was Cancelled

## Context

`DataPacker/Source/AGENTS.md` `## Design Patterns`, Atomic output, says that
cancelling a type's publish may leave the new manifest beside an unreplaced
pack "until the next run re-dirties the type and republishes it". In one case
the next run does not re-dirty the type. It then accepts the old pack beside the
new manifest on every later run, and the game loads the old bytes.

Found by reading the code during a review of `DataPacker/Source`; no run has
shown it. The defect is older than that review, which changed no code.

### Root cause

`PublishManifestAndPack` (`DataPacker/Source/Main.cpp:245-298`) renames the
manifest into place first (`:270`), and only then replaces the pack
(`:287-289`). Between the two, the only signs of an unfinished publish are the
checks the next run makes, and all of them can pass:

1. One asset has two versions, A and B, with different content but the same
   path and the same stored chunk size. `ExportRaw::Export`
   (`DataPacker/Source/ExportJobs/ExportRaw.cpp:21-49`) allows this for any raw
   file. A is exported and published, then B. The cache keeps both, because its
   entry names include the content key (`GetChunkFile` and
   `GetCacheMetadataFile`, `DataPacker/Source/ExportJobs/ExportJob.cpp:111-125`).
   The published pack is now newer than A's `.meta`.
2. The source file goes back to A. The job is clean, and only its cached chunk
   CRC differs from manifest B, so the type becomes dirty (`Main.cpp:448-460`).
   The clean job returns its cached chunk and does not rewrite A's `.meta`
   (`ExportJob.cpp:231-254`).
3. The up-front pack check passes, and manifest A is published. Then opening the
   temporary pack or renaming it over the old one fails, and the prompt is
   cancelled (`Main.cpp:256-261`). Runs with
   `BT_DATAPACKER_NONINTERACTIVE=1` and runs in a validated linked worktree
   cancel this prompt by themselves
   (`DataPacker/Source/DiagnosticReporter.cpp`, `Report`).
   `PublishPendingExports` removes the temporary files and fails the type
   (`Main.cpp:791-798`). Manifest A now lies beside pack B. The header holds
   only path CRCs here, so it is unchanged and stays in place
   (`Main.cpp:783-787`).
4. The next run finds nothing wrong in `RunExportJobs`:
   - all three outputs exist and the manifest version is current
     (`Main.cpp:670-689`);
   - the path CRCs match (`Main.cpp:396-419`);
   - pack B is newer than A's old `.meta` (`Main.cpp:426-442`);
   - A's cached chunk CRC matches manifest A (`Main.cpp:448-460`);
   - `ValidatePublishedPackLayout` (`Main.cpp:315-368`) finds the same offsets,
     sizes, magic and path CRCs, because it does not read the chunk contents.

The runtime does not notice either: the comment on `ChunkLocation::contentCrc`
in `Common/DataFile.h` says it never hashes the contents again.

A process killed between the manifest rename and the pack rename leaves the same
files, so it has the same result. The comment in `PublishPendingExports`
(`Main.cpp:778-782`) relies on the same pack-age and `contentCrc` checks for
that case.

## Design

Required result: from the moment a publish first changes one of a type's final
outputs until its pack is replaced, a cancel or a kill leaves a state that
`RunExportJobs` finds dirty on the next run, whatever the content and age of the
cached chunks.

The code shape is left to the implementing session. Two shapes that use the
existing check for a missing manifest (`Main.cpp:670`), so that no new file or
format is needed:

- Remove the old manifest before the pack is replaced, and rename the new one in
  only after. This covers both a cancel and a kill. The author recommends it,
  because one ordering rule covers every stop between the two steps. The
  session must then place the stale header delete, the retry prompts, and a
  failure of the later manifest rename so that each of them still leaves the
  type dirty.
- Remove the just-published manifest when the pack prompt is cancelled. This is
  a smaller edit, but it does not cover a kill, so alone it does not meet the
  required result.

Hashing the whole pack on every clean run is not recommended: it would slow the
runs that have nothing to do.

### Risks and invariants

Risk tier: Tier 2, scoped behavior of one tool: the change alters how DataPacker
publishes and recovers its outputs, and no file format changes.

Keep these behaviors:

- Cancelling the up-front check in `CheckPendingPacksUnlocked` replaces nothing.
- A manifest that is locked still prompts to retry or cancel, and a cancel there
  changes none of that type's final outputs.
- Every pack replacement failure still prompts and never throws.
- The pack swap stays one replace-if-exists rename, so a process holding the old
  pack open keeps reading it.
- An unchanged header is not rewritten, because a rewrite recompiles the game. A
  changed header is still renamed in only after the pack is replaced.
- The next run after a cancel reuses the cached chunks and exports no source
  again.
- No manifest, pack or chunk byte or layout changes, so no version changes.
  Determinism, the Frame CRC, the wire format, saves and replays are not
  affected.

## Critical files

- `DataPacker/Source/Main.cpp`
- `DataPacker/Source/AGENTS.md`

## In scope

- `PublishManifestAndPack`, `PublishPendingExports`, and their comments.
- `RunExportJobs` and `DiscoverExportJobsAndAggregateDirty`: only a check that
  the chosen shape needs to find an unfinished publish, and comments the change
  makes false.
- `DataPacker/Source/AGENTS.md` `## Design Patterns`: the Export processing and
  Atomic output words that describe the publish order, and what a cancel or a
  kill leaves behind.

## Out of scope

- `CheckPendingPacksUnlocked`, the prompt texts, and `DiagnosticReporter`.
- `ExportJob`, the cache entries, and when a `.meta` file is written.
- Runtime checks of pack contents.
- Splitting or reducing `Main.cpp`.
- Unit tests and new harness commands.

## Acceptance criteria

1. Reading the finished code shows that the four steps in `### Root cause`, with
   a cancel at step 3, end with the next run finding the type dirty and
   publishing manifest A and pack A from the cached chunks.
2. The same reading with a kill, instead of a cancel, after each change to a
   final output and before the pack is replaced gives the same result.
3. Reading the finished code shows that each behavior listed under
   `### Risks and invariants` still holds.
4. DataPacker Release builds. A run that republishes at least one type succeeds,
   and a second run right after it finds every type clean.
5. The edited `AGENTS.md` text and code comments match the finished code.

## Notes

- No ordinary run reaches the cancel, so criteria 1 to 3 are settled by reading
  the code. The supplied evidence records no reproduction.
- Which Windows condition makes the pack replacement fail after the up-front
  check passed is not established. `PublishManifestAndPack` already handles that
  failure as a supported case.
