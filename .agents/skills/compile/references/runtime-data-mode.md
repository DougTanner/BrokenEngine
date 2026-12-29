# Select runtime data mode

## Mode selection

Every worktree game build uses one data mode and one authoritative directory for
both client and server of its game project, `Projects\<Name>` below:

- Shared: its Data directory is the primary checkout's
  `Projects\<Name>\Platforms\VisualStudio2026\Output\Data`; this mode consumes
  primary generated headers/packs and disables every DataPacker build/export
  step.
- Local: its Data directory is the same path under the worktree's own
  repository root, and every Local game build is a generation build
  (`## Local generation`).
- In the primary checkout both modes resolve to the primary `Output\Data`. A
  Local game build there re-exports into that directory.

The build resolves the mode by one rule, from the data inputs and the context's
`thirdparty-candidate` row, with no override and no generation authorization:

- The data inputs are `DataPacker/**`, `Engine/Data/**`,
  `Projects/<Name>/Data/**`, and `Common/DataFile.h`. A path whose filename is
  `AGENTS.md` (ordinal case-insensitive) is not a data input unless one of its
  directory segments is `Raw` (ordinal case-insensitive), because DataPacker
  packs any file under a `Raw` directory whatever its extension.
- The data stamp, `SharedDataStamp.txt` beside primary `Output\Data`, read by
  `Get-AgentSharedDataStamp`, holds the last clean refresh's primary engine and
  project repository commits (`## Wrapper bootstrap Shared-data refresh`) and
  the publish identity left in `SharedDataPublish.txt`
  (`DataPacker/Source/AGENTS.md` `## Output Structure`). The project repository
  is a private project's own; for a tracked project it is the engine's.
- `Resolve-AgentSharedDataStatus` in `.agents/scripts/AgentScriptCommon.psm1`
  ([Resolve-CompileContext.ps1](../scripts/Resolve-CompileContext.ps1),
  `Engine.props`) locks the stamp read and post-scan recheck separately under
  the bootstrap mutex around an unlocked worktree
  committed/staged/unstaged/untracked data-input scan of both repositories, each
  against its stamped commit; a project commit the clone lacks is read from
  primary's. `dataBuildModeReason` reports:
  - `stamp-match` — inputs and post-scan recheck match, no
    `thirdparty-candidate`: Shared.
  - `inputs-differ` — a data input differs: Local (lists differing paths).
  - `stamp-missing` — absent under the bootstrap mutex
    (`## Wrapper bootstrap Shared-data refresh` owns
    `shared-data.refresh-timeout`): Local.
  - `stamp-unresolvable` — malformed stamp or unresolved commit: Local.
  - `stamp-stale` — `SharedDataPublish.txt` absent, unreadable, or mismatched:
    Local.
  - `thirdparty-candidate` — `Get-ContextRecommendedTargets` reports
    `thirdparty-candidate` in `recommendedTargets` despite matching inputs:
    Local, exporting with the session ThirdParty DataPacker.

Local never falls back to Shared data.

- A session worktree is created without the `Engine/Data/Islands` and
  `Engine/Data/Textures` source trees, which Git sparse checkout skips: run
  `git sparse-checkout disable` in the worktree (about 1.25 s, safe with a
  dirty worktree, keeps uncommitted edits) before editing or adding an asset
  under either tree: an edit target that is not on disk cannot be changed, and
  an addition made while the tree is skipped leaves the tracked bytes beside it
  still absent.
- An absent worktree `Data` output is not missing setup. A linked worktree
  that has never built its game has no `Output\Data` directory at all; that is
  the legitimate expected starting state. A successful Shared Client or Server
  build that is not a selective `-Files` compile creates a directory symbolic
  link to the Shared `GameDataDirectory` only where `Output\Data` is absent,
  leaving an existing directory or reparse point alone, under a per-worktree,
  per-game lock shared with Local `--materialize-data`; an executable launched
  without `--data-directory` reads Shared data through the link, or earlier
  Local data until deleted. A Local generation build has DataPacker seed it
  from the primary checkout itself — `## Local generation` states the exact
  mechanism and its conditions. Never ask the user to
  pre-stage output or hand-run an export because the directory is absent; the
  genuine blockers are validation and environment failures DataPacker reports
  itself — an unrecognized reparse point or insufficient disk — never a
  user-prepared directory.

A pre-change red run on a build of the unedited tree or a pre-change baseline
run ([execution-card.md](../../../references/execution-card.md) `## Template`)
that needs a Local build gets it by changing a data input, which overrides
nothing: the one rule above and `## Build invocation and derived properties`
still decide the mode.

- Place one untracked temporary file under a data input before the build. A
  gitignored path and a file the `AGENTS.md` exclusion drops do not count, so
  before building, the context from [worker.md](worker.md) step 1 must show
  `dataBuildMode` `Local` with that path in `dataInputChanges`.
- No-effect form, for a defect outside an export job or a baseline comparing
  outputs: a file under `DataPacker/`, which no export reads. It gets Local and
  logs no `Exported:` line on a warm DataPacker cache.
- Export form, for a defect inside an export job: a copy of an asset that job
  handles, in the same directory, under a file name no earlier run used
  (`DataPacker/Source/AGENTS.md` `## Design Patterns` Export processing owns
  the dirty rule). The first build of that name exports the copy and logs
  `Exported:`; a later build of that name is clean, so the build holding the
  evidence is the first one.
- The build still counts as a build of the unedited tree, because no tracked
  byte differs. The file stays for every build of that run and is deleted by
  exact path after the last of them and before the first slice, with every
  file the build generated beside a copy
  (`DataPacker/Source/ExportJobs/AGENTS.md` `## Scene and Model`). The run ends
  only when neither `dataInputChanges` nor `git status` shows any of those
  files.

An acceptance check whose evidence is the one-time Local DataPacker export of
edited data inputs, such as an `is dirty` line, takes that evidence from the
retained log of the first Local generation build that ran the DataPacker export
into that game's Local Data directory after the last edit to those inputs — a
Client, Server, or ModelViewer build, whichever `/compile` dispatch ran it —
cited by that dispatch's envelope file. A later edit moves the evidence to the
next Local generation build that runs the DataPacker export.

## Repository-root detection and mode derivation

The game projects detect the authoritative repository-root Git marker. A linked
worktree has a `.git` file and defaults `RunDataPacker=false`; the primary
checkout has a `.git` directory and preserves ordinary Local Visual Studio
behavior by defaulting true. An explicit Local `RunDataPacker=true` permits
deliberate worktree generation; Shared rejects true.

The resolved context's `changedPaths` is the changed-path set measured from the
session baseline. Its `dataBuildMode` and `dataBuildModeReason` are the mode
decision `## Mode selection` states, and the build uses that mode.

## Build invocation and derived properties

The build invocation derives the mode, both directories, and the four
`DataBuildMode`/`RunDataPacker`/`GameDataDirectory`/`GeneratedDataIncludeRoot`
properties itself, for every client/server solution, project, and selective
compile alike; no agent command composes them, and no invocation form overrides
the mode.

ModelViewer uses this same resolution and generation flow with
TestGame as data owner, including selective builds. Its project
generates an ignored `Build/ModelViewerDataRoot.h` from the resolved directory.
The invocation also writes
`Projects/ModelViewer/Platforms/VisualStudio2026/Build/ResolvedData.props`.
Project import and packing behavior is documented in
[ModelViewer build and data ownership](../../../../Projects/ModelViewer/AGENTS.md#build-and-data-ownership).
The viewer's identity never changes pack names or export inputs. Viewer builds
do not write TestGame harness Shared-data records.

Every Local game build sets `RunDataPacker=true`; every other build is `false`.

## Generated Data directory inventory

The Data directory holds `Data.h`, `DataTypes.h`, `TuningConstants.h`, and one
nonempty header, manifest, and pack for each data type in `kpDataTypes`
(`DataPacker/Source/Main.cpp`). The build does not validate a game Data
directory's inventory or contents (malformed, partial, or unguarded stale
materialized directories may fail at compile time or runtime, or pass if
consistent). Two guards cover Shared data provenance:

- Harness records: successful `/compile` Client/Server builds (selective
  included) write `SharedDataRecord.<Target>.<Configuration>.txt` beside
  executables via `Engine.props` `PublishSharedDataRecord` under WorktreeCli's
  per-target lock (format marker, `GameDataDirectory`, and Shared
  `Get-AgentDataListing` listing). `/agent-harness` reads it and checks Shared
  listings on claim/launch (worker steps 7, 21 own refusals).
- Linked-worktree Visual Studio default Local game builds
  (`RunDataPacker=false`, excluding `ModelViewer`): `Engine.props`
  `CheckLinkedWorktreeSharedData` (pre-`ClCompile`: rejects an absent
  `GameDataDirectory`, and on a reparse point checks outside the mutex that
  `Output\Data` symlinks to primary's, then `Resolve-AgentSharedDataStatus`,
  `## Mode selection`) and `VerifyLinkedWorktreeSharedDataUnchanged`
  (post-`ClCompile`/pre-`Link` after a verified link: re-checks the symlink
  outside and `SharedDataStamp.txt`/`SharedDataPublish.txt` under the bootstrap
  mutex; no sidecar).

In linked worktrees importing saved Shared properties, ModelViewer's
precompile target requires `SharedDataPublishIdentity` (`/compile` global
property or saved Visual Studio property) to match `SharedDataPublish.txt`
(`## Mode selection`), failing with both identities or any bootstrap-mutex
read/timeout failure (`## Wrapper bootstrap Shared-data refresh`). Pack
contents still use ordinary engine runtime validation.

## Wrapper bootstrap Shared-data refresh

At worktree creation or `/reset-worktree`, bootstrap refreshes Shared data
best-effort: per game with a client `.vcxproj` at its primary project
repository's `HEAD`, it runs primary DataPacker into primary `Output\Data` when
the prebuild is stamped and the pre-export gate below passes. Missing primary
`Output\Data` auto-generates via a full `Engine/Data` export into an empty
cache, possibly holding the bootstrap mutex for hours and risking peer timeouts.
A mid-session peer creation or `/reset-worktree` can move primary Data here and
force header recompiles.

The same refresh also runs on demand, from the session worktree root, as
`pwsh -NoProfile -NonInteractive -File .agents/scripts/Bootstrap-AgentTools.ps1 -RepositoryRoot '<primary checkout>' -SharedDataOnly`.
It skips the AgentTools and ThirdParty builds, keeps the DataPacker prebuild,
the bootstrap mutex, and the DataPacker prebuild stamp and data stamp rules,
and skips the DataPacker prebuild and the refresh, with a warning naming
worktree creation, `/reset-worktree`, or explicit primary maintenance (a full
run without `-SharedDataOnly`), when primary ThirdParty, its force-included
`Common/DebugDefines.h`, or the `Common/ErrorUtils.h` its wrapper sources
include changed since the last prebuild or the DataPacker prebuild stamp is
missing or unreadable. A skip or failed private export does not fail the run. A
game's `Refreshed primary data at` line, printed only if the run completes,
means its export succeeded; a warning says when its stamp was not written. It
runs this worktree's copies of the bootstrap scripts against the primary
checkout, so a session runs it without asking the user unless this worktree's
own committed or uncommitted changes, measured from its merge base with primary
main, touch `.agents/scripts/`; then it asks the user first. One run can outlast
a tool-call timeout, up to `-WaitSeconds` for the bootstrap mutex, then the
DataPacker prebuild and the export, so it runs where a tool-call timeout cannot
kill it, for example with the host's background-execution parameter such as
`run_in_background`; a killed shell stops the export midway and leaves the
primary data unstamped.

The bootstrap mutex serializes each game's refresh with context resolution and
Shared stamp checks (`shared-data.refresh-timeout` on timeout). Before export,
`Bootstrap-AgentTools.ps1` arms a watcher, records both repositories' `HEAD`,
and checks DataPacker prebuild trees against the engine `HEAD`, both
repositories' data inputs (`## Mode selection` plus gitignored untracked Data
files except non-`Raw` `AGENTS.md` and `*.terrain.lock`), and pre-deletion
watcher hits or errors; any dirty input, mismatch, or failure warns and skips,
keeping any valid stamp. When clean, it deletes any old stamp (aborting on
failure) and runs DataPacker with a fresh publish-identity token (later edits
still delete it and fail closed). A non-zero `DataPacker.exe` exit aborts
bootstrap for a tracked project; for a private one it warns and leaves it
unstamped. After success, it writes the stamp only if the identity matches the
token or prior one, inputs match the recorded commits (doc-only landings still
stamp), and the drained watcher has no error or hit. On any post-export failure
or error, it warns, leaves the stamp unwritten (builds use Local until a clean
refresh), and best-effort clears `InputFingerprints.cache` and all non-`Gaea`
`.chunk`/`.meta` entries under `BrokenEngineDataPacker` (timeout or delete
errors warn); clean tracked proofs let the next refresh converge with zero
watched `Data/` writes and no manual warm-up. The watcher catches completed
mutations (handle-close writes, creates, deletes, renames), not deferred
`WriteFile`/`DeleteFileW` notifies on handles held open across refresh;
un-reverted open-handle edits stay caught by post-export Git diff.

Ordinary Shared work otherwise remains unchanged: primary Data, no
`RunDataPacker`, and no materialization or export.

## Local generation

Local mode may build the worktree Release DataPacker as a standalone compile
check (`-Target DataPacker`). Every Local game build is a generation build:
each invocation internally invokes the worktree DataPacker exactly once with
`--materialize-data` over `Engine\Data` and `Projects\<Name>\Data` into the
Local Data directory, requires exit `0`, then runs the `RunDataPacker=true`
build of each game target it builds. Because that invocation reads the whole of
`Engine\Data`, it first restores any sparse-skipped tree itself — when the
worktree's `core.sparseCheckout` is still `true` it runs
`git sparse-checkout disable` in the worktree and blocks under
`data.sparse-restore-failed` if that exits non-zero — so a generation build
needs no manual restore. In a linked worktree it then builds that DataPacker
Release through WorktreeCli before invoking it (the `-LocalDataPacker` call in
`.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`). Materialization
performs no exports and never creates, inspects, or materializes Attribution.
In a validated linked worktree, dirty output uses copy-on-write
materialization, staging primary files, then removing only the affected
recognized link and renaming the staging directory into its place, recreating
the link if that fails.

The data mode and the Local generation build are per game: a request that
builds several games resolves each game's mode separately and runs a
generation build for each Local game, each materializing that game's `Data`
into its own Local Data directory.

Local generation forbids Gaea unless `-AllowGaeaExport` is passed: the
invocation scopes `BT_DATAPACKER_FORBID_GAEA_EXPORT=1` around the whole
generation build and restores the caller's prior environment exactly.
`-AllowGaeaExport` sets `BT_DATAPACKER_ALLOW_GAEA_EXPORT=1` for that build and
restores its prior value in `finally`; it omits the default negative guard while
preserving any caller-provided forbid guard. Only an explicit user-approved plan
or acceptance criterion requiring an island re-bake authorizes it; the automatic
rule never omits the guard, and changed island inputs, DataPacker code,
fingerprints, or cache state alone never authorize a Gaea run. A generation
build that fails reporting
`Gaea.Swarm export blocked by BT_DATAPACKER_FORBID_GAEA_EXPORT=1` means this
worktree's island inputs differ from the shared Gaea bake. When the worktree is
behind primary main, rebase onto it; a change to this worktree's own island
inputs exports only through `-AllowGaeaExport` under that authorization.
Otherwise report the failure, and never pass `-AllowGaeaExport` or retry without
that authorization. `-ForbidExpensiveExport` additionally scopes
`BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT=1` around the same generation build and
restores the caller's prior environment exactly; `DataPacker/Source/AGENTS.md`
owns when that guard is wanted, in its `BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT`
paragraph. `BT_DATAPACKER_FORBID_EXPENSIVE_EXPORT` retains its broader
independent meaning; never clear either caller-provided guard.
`-AllowGaeaExport` and `-ForbidExpensiveExport` take effect on a Local game
build and have no effect on a Shared one, where no export runs.

Never copy worktree DataPacker/data source changes into the primary checkout to
test them.
