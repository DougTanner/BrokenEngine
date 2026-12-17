<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-16T20:15:08.663Z","dependsOn":[],"tier":2} -->
# Preserve IBL Outputs in Orphan Reconciliation Across Unicode Case-Only Renames

## Context

Round 4 adversarial review identified a data-loss defect in IBL cubemap orphan
reconciliation (`DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp:145`,
finding `ADV006`), deferred on Review and resolve correctness context wrap-up
because all current repository cubemap assets have ASCII names and this Unicode
case-only rename edge case is cleanly separable from the working core.

On default case-insensitive NTFS on Windows 10+, NTFS compares filenames using
its volume `$UpCase` table (`[MS-FSA]` section 2.1.5.1 Phase 6, `[MS-FSCC]`
section 5.3, `[MS-UCODEREF]` section 3.1.5.5, which maps `0x00e4` `ä` to
`0x00c4` `Ä`), so two paths differing only in Unicode case resolve to the same
directory entry. When a cubemap source with non-ASCII letters is renamed in
Unicode case only (for example, `[C]ÄSky.ktx` to `[C]äSky.ktx`) while its prior
tracked outputs and `.IblExport` proofs remain on disk with the old spelling
and the DataPacker cache is empty:

1. `DiscoverCubemapSources`
   (`DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp:176-222`) collects the
   existing tracked proof paths with their on-disk `Ä` spelling into
   `rProofPaths` (`:190-193`, push at `:192`) and discovers `[C]äSky.ktx` in
   `rSources` (`:206-209`).
2. `RunIblCubemapPass` (`:312-454`) builds `expectedOutputs` (`:323-334`) using
   `GetExpectedOutputKey` (`:49-52`), which calls
   `common::ToLower(rOutputPath.lexically_normal().generic_string())`. Because
   `common::ToLower` (`Common/StringUtils.cpp:50-58`) folds only ASCII
   `'A'..'Z'`, the expected key retains UTF-8 `ä` while the discovered proof
   path retains UTF-8 `Ä`.
3. `IsOutputCurrent` (`ExportCubemapIbl.cpp:85-115`) checks `HasExactFilename`
   on both the output and proof (`:91`), returning `false` because the on-disk
   names still carry `Ä`, which forces regeneration.
4. `PublishFileIfChanged` (`:415-425`, `DataPacker/Source/FileManager.cpp:357`)
   and `ExportJob::WriteMarkerFile` (`:433`,
   `DataPacker/Source/ExportJobs/ExportJob.cpp:67-80`) publish the regenerated
   intermediate and `.IblExport` proof with the new `ä` spelling via
   `MoveFileExW(..., MOVEFILE_REPLACE_EXISTING)`, and `ScopedInputPins`
   (`:371`) releases its handles at loop iteration end (`:439`).
5. `ReconcileIblOutputs(expectedOutputs, proofPaths)` (`:139-150`, called at
   `:445`) strips `.IblExport` from each discovered `rProofPath` (`:143-144`)
   and checks `!rExpectedOutputs.contains(GetExpectedOutputKey(outputPath))`
   (`:145`). The `Ä` key misses the `ä` key, so `RemoveOrphanedOutput`
   (`:120-133`, called at `:147`) calls `std::filesystem::remove` on both
   `outputPath` (`:129`) and `rProofPath` (`:132`).
6. On default case-insensitive NTFS, those `Ä` paths resolve to the freshly
   published `ä` output and `.IblExport` proof, deleting both. Both
   `GenerateIrradianceCubemaps()` (`DataPacker/Source/Main.cpp:1186`) and
   `GeneratePreFilteredCubemaps()` (`:1187`) still return `true`, and
   `RunAllMainExports<..., ExportTexture, ...>` (`:1189`) then omits both IBL
   texture intermediates from the packed texture output.

## Design

Recommended approach: determine orphan-exclusion membership in
`ReconcileIblOutputs` by exact normalized path first and, on misses, by
directory-entry identity (same normalized parent directory,
`std::filesystem::equivalent`, and matching on-disk filename via
`FindFirstFileW`), instead of relying on ASCII-only string folding or
`std::filesystem::equivalent` alone. This matches actual OS directory-entry
aliasing (including Unicode case-only filename or ancestor-directory renames on
case-insensitive NTFS) while keeping distinct hard-linked filenames and
distinct files in per-directory case-sensitive NTFS directories separate.

1. **`DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`**
   - Update `ReconcileIblOutputs` (`:139-150`) and its call site in
     `RunIblCubemapPass` (`:445`) to receive the planned expected outputs
     (`plannedSources`, `:320-340`, or a `std::span<const PlannedCubemapSource>`
     / expected output path list) rather than relying solely on ASCII-lowered
     `ExpectedIblOutputs` keys.
   - Keep `GetExpectedOutputKey` (`:49-52`) and `outputKeyCounts` (`:322-349`)
     unchanged for duplicate-source collision detection, matching DataPacker's
     existing ASCII-folded asset-uniqueness rule.
   - For fast O(1) resolution of unchanged files without extra filesystem calls,
     build an exact normalized expected-path set (recommended:
     `std::unordered_set<std::filesystem::path>` or exact
     `lexically_normal().native()` wide-string set over each planned
     `outputPath`). If `outputPath.lexically_normal()` matches an expected
     output path exactly, skip deletion immediately.
   - When an orphan candidate misses exact path lookup (a genuine orphan, or a
     case-only filename rename), check whether it resolves to the same
     directory entry as any planned expected output path or its expected proof
     path (`GetIblProofPath(rPlanned.outputPath)`, `:38-43`) via local helpers:
     - First require the candidate and expected paths to share the exact same
       normalized parent directory
       (`rCandidate.parent_path().lexically_normal() ==
       rExpected.parent_path().lexically_normal()`). Because
       `DiscoverCubemapSources` collects both sources and proofs during one
       walk, a source and its co-located proof always share the same parent
       path, while hard links across distinct directories are immediately
       rejected without extra filesystem calls.
     - Next call `std::filesystem::equivalent(rCandidate, rExpected,
       errorCode)`:
       - When `errorCode == std::errc::no_such_file_or_directory`, treat the
         pair as not equivalent (covers an absent candidate output or an
         expected output that failed before being created).
       - For any other unexpected `errorCode` (for example, access denied or an
         I/O error), fail closed by throwing `std::filesystem::filesystem_error`
         (or `std::runtime_error`) so `RunIblCubemapPass`'s `catch` (`:447-450`)
         records the failure instead of deleting an ambiguous file.
     - When `equivalent` returns `true`, confirm directory-entry identity before
       excluding the candidate by resolving each path's actual on-disk filename
       with a local `FindFirstFileW` helper (the same Win32 lookup
       `HasExactFilename` uses in `DataPacker/Source/FileManager.cpp:318-332`,
       kept local so `ERROR_FILE_NOT_FOUND` and `ERROR_PATH_NOT_FOUND` report
       absent while any other `GetLastError()` fails closed by throwing instead
       of returning `false`) and requiring both resolved `cFileName` values to
       match identically (`candidateOnDiskName == expectedOnDiskName`):
       - On a regenerated case-only rename (`ä` on disk), both `Ä` and `ä`
         resolve to `ä` and match.
       - On a failed or blocked case-only rename (`Ä` still on disk), both `Ä`
         and `ä` resolve to `Ä` and match, preserving the `:328-329`
         failure-safety invariant (unlike checking `!HasExactFilename` on the
         candidate alone, which returns `false` when `Ä` is still on disk).
       - On two distinct hard-linked filenames in the same directory (for
         example, `[C]LinkA_...` and `[C]LinkB_...` sharing an NTFS
         `FILE_ID_INFO`), `FindFirstFileW` returns their distinct directory
         entry names, so the orphaned link does not match and is unlinked
         cleanly while the surviving link stays intact.
       - In a per-directory case-sensitive NTFS directory, distinct `Ä` and `ä`
         entries resolve to different `cFileName` values even if hard-linked,
         so the stale-case orphan is still removed.
     - Exclude the candidate from `RemoveOrphanedOutput` if either the
       candidate `outputPath` matches a planned `outputPath` or `rProofPath`
       matches a planned `GetIblProofPath(rPlanned.outputPath)`. Checking both
       paths also preserves an existing old-cased proof when its output is
       absent and the renamed source's export failed before publication.
   - Leave `RemoveOrphanedOutput` (`:120-133`) and its non-regular file guard
     (`:122-128`) intact so non-regular outputs still fail without deletion.
   - Keep `Common/StringUtils.cpp` (`common::ToLower`, `:50-58`) unchanged:
     string-level Unicode case folding would not model NTFS's volume `$UpCase`
     table or per-directory case sensitivity.

2. **`DataPacker/Source/ExportJobs/AGENTS.md`**
   - In `## Cubemap Pre-pass`, note that `ReconcileIblOutputs` excludes only a
     candidate whose output or proof resolves to the same directory entry (same
     parent directory, filesystem equivalence, and matching on-disk filename) as
     a currently expected output or proof, protecting case-only renames on
     case-insensitive volumes while keeping distinct hard links and distinct
     files in case-sensitive directories separate.

## Critical files

- `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`
- `DataPacker/Source/ExportJobs/AGENTS.md`

## In scope

- `DataPacker/Source/ExportJobs/ExportCubemapIbl.cpp`: `ExpectedIblOutputs`
  (`:45`), `ReconcileIblOutputs` (`:139-150`), and the expected-output plumbing
  into `ReconcileIblOutputs` inside `RunIblCubemapPass` (`:314-340, 441-451`),
  plus local directory-entry identity helpers.
- `DataPacker/Source/ExportJobs/AGENTS.md`: `## Cubemap Pre-pass`
  reconciliation note.

## Out of scope

- `Common/StringUtils.cpp` (`common::ToLower`), which remains ASCII-only.
- `.IblExport` proof JSON schema, `kiCubemapIblFingerprintVersion`,
  `IsOutputCurrent`, `PublishFileIfChanged`, and `HasExactFilename`.
- `outputKeyCounts` duplicate-source collision policy (`ExportCubemapIbl.cpp:
  322-349`) and `Main.cpp`'s asset path-uniqueness folding.
- `ExportScene.cpp`, `BlenderExport.cpp`, `.pack`/`.manifest` formats,
  `Common/DataFile.h`, runtime engine code, and private project repositories.

## Risk triggers and invariants

- Tier 2 (`.agents/references/risk-tiers.md`): scoped behavior change inside
  one DataPacker subsystem (`ExportCubemapIbl.cpp`), tightening orphan
  exclusion at an existing boundary without altering serialization formats,
  version constants, or trust boundaries.
- Determinism, CRC, `.pack`/`.manifest` layout, `.IblExport` proof format
  (`kiCubemapIblFingerprintVersion`), replay, wire protocol, client/server
  affinity, threading, allocation, and shaders are unaffected.
- Reconciliation safety invariant: `ReconcileIblOutputs` never deletes a
  currently expected output or proof across Unicode or ASCII case-only filename
  or ancestor-directory renames, whether the source regenerated or failed
  before publication.
- Hard-link orphan invariant: distinct filenames that are NTFS hard links to
  the same regular file (in the same directory or across directories) are
  distinct directory entries and are never excluded as aliases, so deleting one
  source unlinks its orphaned intermediate and proof while leaving the
  surviving source's link intact.
- Case-sensitive directory invariant: distinct files differing only in case
  inside a case-sensitive directory are not conflated by string folding or hard
  links, so stale-case orphans are removed while distinct expected outputs stay
  intact.
- Fail-closed invariant: unexpected filesystem or `FindFirstFileW` errors
  during identity checks abort reconciliation for the pass through
  `RunIblCubemapPass:447-450` instead of deleting ambiguous files.
- Build and verification exposure: `DataPacker` `Release|x64` via `/compile`,
  plus live DataPacker runs against temporary non-ASCII and hard-linked
  cubemap sources (cleaned up before completion).

## Acceptance criteria

1. `DataPacker` `Release|x64` builds cleanly through `/compile`.
2. On default case-insensitive NTFS with a temporary non-ASCII cubemap source
   (for example, `[C]ÄSky.ktx` copied from an existing cubemap input, cleaned
   up before completion):
   - Initial DataPacker run generates `[C]ÄSky_Irradiance.R16G16B16A16_SFLOAT`,
     `[C]ÄSky_Prefiltered.R16G16B16A16_SFLOAT`, and both `.IblExport` proofs.
   - Renaming `[C]ÄSky.ktx` to `[C]äSky.ktx`, clearing the DataPacker cache,
     and running DataPacker succeeds in both IBL passes; both freshly
     published `ä` intermediates and their `.IblExport` proofs remain on disk
     after `ReconcileIblOutputs`, and `ExportTexture` packs both intermediates.
   - A subsequent cold-cache DataPacker run converges cleanly with zero writes
     to `Data/`.
3. Failure-path preservation: with the old-cased `[C]ÄSky` outputs and proofs
   on disk and the source renamed to `[C]äSky.ktx`, running DataPacker with
   `BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1` fails the dirty cubemap pass as
   expected while `ReconcileIblOutputs` leaves the existing outputs and proofs
   intact on disk.
4. Genuine orphan cleanup: removing or renaming the temporary cubemap to a
   distinct name (for example, `[C]OtherSky.ktx`) and running DataPacker causes
   `ReconcileIblOutputs` to delete the orphaned old intermediates and
   `.IblExport` proofs while preserving unrelated cubemaps.
5. Hard-link orphan cleanup: with two temporary cubemap sources of distinct
   names in the same directory (for example, `[C]LinkA.ktx` and `[C]LinkB.ktx`
   copied from the same input, cleaned up before completion):
   - Initial DataPacker run generates intermediates and `.IblExport` proofs for
     both sources.
   - Replace `[C]LinkA`'s irradiance intermediate with an NTFS hard link to
     `[C]LinkB`'s irradiance intermediate while retaining both `.IblExport`
     proofs, delete `[C]LinkA.ktx`, and run DataPacker.
   - `ReconcileIblOutputs` removes `[C]LinkA`'s orphaned intermediates and
     `.IblExport` proofs (unlinking only the obsolete link), `[C]LinkB`'s
     intermediates and proofs stay intact on disk, and `ExportTexture` packs
     `[C]LinkB` without packing `[C]LinkA`.
6. Code inspection confirms `ReconcileIblOutputs` uses exact normalized path
   matching plus same-parent-directory `std::filesystem::equivalent` and
   matching on-disk `FindFirstFileW` filename checks against both expected
   outputs and expected proofs (never string Unicode case-folding, never
   `equivalent` alone, and never `!HasExactFilename` on the candidate alone),
   preserves distinct files in case-sensitive directories, cleans up distinct
   hard-linked orphans, retains `RemoveOrphanedOutput`'s non-regular file
   guard, and fails closed on non-missing filesystem or `FindFirstFileW` errors.
7. `DataPacker/Source/ExportJobs/AGENTS.md` `## Cubemap Pre-pass` accurately
   documents the directory-entry identity orphan-exclusion behavior across
   case-only renames, distinct hard links, and case-sensitive directories.

## Notes

- No `dependsOn` edge is required.
- Verified external NTFS case-folding references (`ADV006-A`): Microsoft Learn
  "Adjust case sensitivity"
  (`https://learn.microsoft.com/en-us/windows/wsl/case-sensitivity`),
  `[MS-FSA]` section 2.1.5.1 Phase 6, `[MS-FSCC]` section 5.3 (`$UpCase`), and
  `[MS-UCODEREF]` section 3.1.5.5 (`0x00e4` -> `0x00c4`).
- Verified external NTFS hard-link equivalence reference (`ADV007-A`): MSVC
  C++23 STL `std::filesystem::equivalent` compares NTFS `FILE_ID_INFO` and
  returns `true` for distinct hard links to the same regular file (Microsoft
  Learn "Hard Links and Junctions").
