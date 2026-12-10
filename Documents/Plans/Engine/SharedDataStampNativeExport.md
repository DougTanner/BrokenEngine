<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T18:17:39.914Z","dependsOn":[],"tier":3} -->
# Keep Shared Builds From Using Data Published After Their Data Mode Selection

## Context

A linked worktree's game build selects Shared data when the primary's
`Projects/<Project>/Platforms/VisualStudio2026/Output/SharedDataStamp.txt`
(path owned by `Get-AgentSharedDataStampPath` in
`.agents/scripts/AgentScriptCommon.psm1`) names a commit whose data inputs equal
the worktree's (`.agents/skills/compile/scripts/Resolve-CompileContext.ps1`,
the `$needsDataMode` block: `stamp-match` resolves `Shared`, and the worktree
then compiles against the primary's `Output/Data` packs and generated headers
through `generatedDataIncludeRoot`).

Two writers of the primary's Shared data maintain the stamp:

- `.agents/scripts/Bootstrap-AgentTools.ps1` reads and deletes the stamp before
  its export and, under the AgentTools bootstrap mutex, rewrites it afterwards
  only when the primary data inputs match the `HEAD` it captured, restoring the
  prior stamp's SHA instead when inputs also match that (`$priorStampCommit`).
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`
  (`$runLocalGeneration`, `$isPrimaryLocal`) deletes the stamp before a
  primary-checkout Local generation build writes data.

The native route does neither. In the primary checkout `Engine.props` defaults
`RunDataPacker` to `true` for a non-linked Local build
(`Engine/Platforms/VisualStudio2026/Engine.props`), and the game
`CustomBuildStep` runs DataPacker into `$(GameDataDirectory)`, the same
`Output/Data` directory Shared mode reads; ModelViewer's custom build step does
the same into Sandbox's data directory
(`Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj`).
`.agents/skills/compile/references/runtime-data-mode.md`
`## Wrapper bootstrap Shared-data refresh` documents the gap.

Observed defect (accepted adversarial-review finding on the tuning-constants
change): after a data-input edit in the primary checkout (an island scale
change was the reviewed case), an ordinary primary Visual Studio build rewrote
the Shared generated header and packs while the old stamp stayed in place. A
linked worktree whose data inputs still match the stamp commit resolved
`stamp-match`, compiled the primary's uncommitted generated headers, and ran on
its uncommitted packs. The header and pack agree with each other, so runtime
version checks accept them and nothing reports the mismatch. Every generated
Data header is exposed, including simulation tuning that reaches the
CRC-checked state. The gap predates that change.

Review of earlier drafts of this Plan found that each prescribed mechanism
left an interleaving open; they are the acceptance cases below. Evidence:

- The `/compile` Shared recheck (`Invoke-CompileBuild.ps1`, the
  `-not $runGeneration` block) reads the stamp before it enumerates the Shared
  data listing, and ModelViewer and selective-file builds skip the recheck and
  the listing record.
- The selector's locked read (`Resolve-CompileContext.ps1`, the
  `Invoke-AgentBootstrapLock` call in the `$needsDataMode` block) returns only
  the stamp's SHA, so a same-SHA replacement before any later recheck is
  invisible to it.
- The bootstrap's stamp write (`Bootstrap-AgentTools.ps1`, the
  `[IO.File]::WriteAllText($dataStampPath, ...)` after
  `Get-AgentDataInputChanges`) checks inputs, not whether another DataPacker
  wrote the output after the bootstrap's own export, so a native run that
  starts between the bootstrap's export and its stamp write can publish data
  under a stamp the bootstrap writes afterwards.
- A Visual Studio ModelViewer build in a linked worktree does not pass through
  `/compile` at all. `/compile` saves the resolved Shared properties to
  `Projects/ModelViewer/Platforms/VisualStudio2026/Build/ResolvedData.props`
  (`Write-AgentModelViewerResolvedData` in `AgentScriptCommon.psm1`);
  `ModelViewer.vcxproj` imports that file in a linked worktree, and its
  `PrepareModelViewerData` target checks only that the required headers and
  packs exist before `ClCompile`. A primary native export after that save
  replaces the files, and a later Visual Studio rebuild compiles the
  replacement header with no stamp check.
- Two facts bound the coordination choices: DataPacker's `ProcessMain`
  (`DataPacker/Source/Main.cpp`) already holds the PC-global
  `BrokenEngineDataPacker` mutex for its whole run, so DataPacker runs never
  overlap one another; and the bootstrap holds the AgentTools bootstrap mutex
  (`Invoke-AgentBootstrapLock`) while its own DataPacker child exports.

## Invariant

No Shared build may compile or record data published after its data mode
selection, and no stamp may vouch for data that a DataPacker run published
from inputs other than the stamp commit's. This includes a stamp the bootstrap
rewrites or restores with the same SHA the build first read, and a stamp
created while a native DataPacker run is between its change detection and its
writes.

## Design

The mechanism is not prescribed: `## Unresolved decisions` records the open
choices, which the executing session's Tier-3 Plan review settles within
`## In scope` so that every case in `## Acceptance criteria` holds. Any choice
must satisfy:

- Every route that runs DataPacker into a Shared data directory (the game and
  ModelViewer custom build steps, a direct Visual Studio DataPacker run, the
  bootstrap, and `/compile`) is covered with no per-caller rule.
- Every Shared build entry point is checked: `/compile` game, selective-file,
  and ModelViewer builds, and a linked-worktree Visual Studio ModelViewer build
  that imports the saved Shared properties.
- A DataPacker run that changes no output leaves a valid stamp valid, so a
  no-change primary build does not force linked worktrees to Local generation.
- A linked worktree's DataPacker run never affects the primary's stamp: any
  stamp path DataPacker derives comes from its output directory as passed,
  never a canonicalized or link-resolved one.
- A failure to invalidate or coordinate fails the DataPacker run before it
  replaces any output file.

Known insufficient mechanisms, each defeated by a case below: comparing only
the stamp's SHA (cases 7 and 8); a stamp file-identity recheck alone, or
DataPacker deleting the stamp before its first changing write with no
coordination with the bootstrap's stamp creation (case 5); MSBuild-step stamp
deletion (invalidates on no-change builds and misses direct DataPacker runs).

Exposure: build and bootstrap coordination across sessions (the stamp decides
every linked worktree's data mode). No runtime, determinism, wire, save, or
`.pack` format change; no `kiVersion` change.

## Unresolved decisions

Each recommendation below is the Plan author's, not a decision: the claiming
session's Tier-3 Plan review settles all three choices together, since a choice
for one changes what the others must cover.

1. How a native DataPacker run invalidates the stamp and coordinates with the
   bootstrap's stamp creation (cases 1 to 3 and 5).
   - DataPacker holds the AgentTools bootstrap mutex
     (`Invoke-AgentBootstrapLock`) from its change detection through its last
     write and deletes the sibling stamp before its first changing write; the
     bootstrap creates or restores its stamp only under that mutex. Trade-off:
     the mutex name gains a C++ owner beside `AgentScriptCommon.psm1`, and
     native runs and bootstrap exports serialize.
   - DataPacker records a publish identity beside its output before its first
     changing write, the bootstrap writes the identity it exported into the
     stamp, and a stamp whose identity differs from the current one vouches for
     nothing. Trade-off: no cross-process lock in DataPacker, but the stamp
     gains a field every stamp reader must compare.

   Recommendation: the publish identity. Rationale: the bootstrap already holds
   the bootstrap mutex while its own DataPacker child runs, so the mutex option
   would block that child unless the bootstrap's run were exempted, which is
   the per-caller rule `## Design` excludes. DataPacker's existing
   `BrokenEngineDataPacker` mutex already keeps publish-identity writes from
   racing one another.
2. What stamp identity a Shared build captures with the SHA at its data mode
   selection and compares at its recheck (cases 4 and 6 to 8).
   - The stamp file's identity (file ID, or last-write time and size).
     Trade-off: no stamp content change, but it relies on file-system metadata
     changing on every rewrite.
   - A unique token written into the stamp at each creation or restore.
     Trade-off: a stamp content change, independent of file-system metadata.

   Recommendation: the token. Rationale: a same-SHA rewrite can leave the size
   unchanged and fall within the last-write-time resolution, which the token
   cannot. If choice 1 takes the publish identity, the stamp's content already
   changes, so the token adds no second format change.
3. How a linked-worktree Visual Studio ModelViewer build that imports the saved
   Shared properties detects a stamp change before `ClCompile` (case 9).
   - `/compile` saves the stamp identity it selected into `ResolvedData.props`
     beside the Shared properties, and `PrepareModelViewerData` fails the build
     before `ClCompile` when the current stamp's identity differs. Trade-off:
     a `ModelViewer.vcxproj` check target and a new saved property.
   - `/compile` never saves Shared properties into `ResolvedData.props`, so a
     Visual Studio rebuild in a linked worktree builds Local data. Trade-off:
     no MSBuild stamp check, but every such rebuild runs DataPacker and Local
     generation.

   Recommendation: the saved identity check. Rationale: it keeps Visual Studio
   rebuilds on Shared data without a DataPacker run, and it reuses the identity
   choice 2 already defines.

## Critical files

- `DataPacker/Source/Main.cpp` — output writes (`WriteIfChanged`,
  `PublishManifestAndPack`, and any other direct output write)
- `.agents/scripts/Bootstrap-AgentTools.ps1` — the Shared data stamp read,
  delete, and write around the primary DataPacker run
- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1` — the
  `$needsDataMode` stamp read and the fields it returns
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1` — the Shared stamp
  recheck and listing record in the `-not $runGeneration` block, and the
  primary Local generation stamp delete
- `.agents/scripts/AgentScriptCommon.psm1` — stamp helpers and
  `Write-AgentModelViewerResolvedData`
- `Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj` — the
  `ResolvedData.props` import and the `PrepareModelViewerData` target
- `.agents/skills/compile/references/runtime-data-mode.md`

## In scope

- DataPacker's output-write paths in `DataPacker/Source/Main.cpp` and any stamp
  invalidation or coordination they need, including taking the AgentTools
  bootstrap mutex if the chosen mechanism requires it.
- The stamp read, delete, creation, and prior-stamp restore in
  `Bootstrap-AgentTools.ps1`.
- The `$needsDataMode` stamp read in `Resolve-CompileContext.ps1`, including
  capturing and returning stamp identity beside the SHA.
- The Shared stamp recheck and listing record in `Invoke-CompileBuild.ps1`,
  extended to every Shared build (full game, selective-file, and ModelViewer),
  and its primary Local generation stamp delete.
- Stamp helpers in `AgentScriptCommon.psm1` and the stamp's content, if the
  chosen mechanism needs a field beyond the commit SHA.
- Covering the linked-worktree Visual Studio ModelViewer build that imports
  saved Shared properties: `Write-AgentModelViewerResolvedData` and the
  `ResolvedData.props` properties it saves, and in `ModelViewer.vcxproj` only
  the `PrepareModelViewerData` target, as far as the chosen mechanism needs.
- `runtime-data-mode.md` sentences describing the stamp, the native-run gap,
  and the recheck.
- A `DataPacker/Source/AGENTS.md` line only where omission would leave it
  incorrect.

## Out of scope

- `Engine.props`, the game project files, and every other MSBuild change,
  including `ModelViewer.vcxproj` outside `PrepareModelViewerData`.
- The stamp's location (`Get-AgentSharedDataStampPath`).
- `Bootstrap-AgentTools.ps1`, `Resolve-CompileContext.ps1`, and
  `Invoke-CompileBuild.ps1` behavior unrelated to the Shared data stamp.
- `--materialize-data` (`MaterializeData`), which `Invoke-CompileBuild.ps1`
  already covers in the primary checkout.

## Acceptance criteria

Cases 1 to 3 run a worktree Release DataPacker with explicit
`<engine-data> <project-data> <output-data>` arguments into a scratch `Temp/`
output directory with a stamp placed beside it. Cases 4 to 9 are interleavings;
the Plan review fixes, per case, whether a reproduction that pauses at the named
point or an inspection of the locked sections proves it.

1. A run after a data input changed leaves no stamp that vouches for the new
   output, and the output updated.
2. A second identical run with no data input change leaves the stamp valid (no
   output file changed).
3. When stamp invalidation or coordination fails and a data input changed, the
   run fails before replacing any output file.
4. CR-F-008, stamp before listing: a native export that invalidates the stamp
   and rewrites a header between a Shared build's stamp read and its listing
   enumeration stops `/compile` with a stamp failure instead of a success.
5. ADV004, stamp created during a native run: after a bootstrap export passes
   its inputs check, a native DataPacker run that has detected a change but not
   yet written pauses; the bootstrap writes its stamp; a Shared build selects
   it; the native run then writes. No Shared build compiles or records that
   data: either the stamp is never written over the pending native write, or
   the build stops with a stamp failure.
6. CR-F-008, unchecked builds: a native export after data mode selection
   during a Shared ModelViewer build or a selective-file build stops `/compile`
   with a stamp failure.
7. ADV003, same-SHA refresh after the build: after a Shared ModelViewer
   build's data mode selection, a native export invalidates the stamp and
   rewrites a header, the primary edit is reverted, and a bootstrap refresh
   exports again and writes the same SHA the build first read. The replacement
   header never reaches the build's compilation or any record the build
   writes, whether the mechanism prevents the interleaving or detects it; a
   stamp failure reported only after the header was compiled does not satisfy
   this case.
8. ADV005, same-SHA replacement before the recheck: the stamp is replaced with
   the same SHA between the selector's locked read and the build's later
   recheck; `/compile` stops with a stamp failure.
9. Visual Studio rebuild with saved Shared properties: in a linked worktree,
   `/compile` of ModelViewer resolves Shared and saves `ResolvedData.props`; a
   primary native export then replaces a header; a Visual Studio rebuild of
   ModelViewer importing the saved properties fails before `ClCompile`, or
   builds without reading the primary's Shared data.
10. `/compile` of DataPacker, ModelViewer, and the game client and server
    succeeds, and the static-checks runner passes for the edited Markdown.

## Notes

- The primary checkout is never used for verification; the scratch output
  directory reproduces the sibling-stamp layout.
