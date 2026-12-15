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
- The data stamp, `SharedDataStamp.txt` beside the game's primary
  `Output\Data`, holds two lines: a primary commit matching the last clean
  Shared-data refresh (`## Wrapper bootstrap Shared-data refresh`) and the
  publish identity that refresh left in `SharedDataPublish.txt` beside it
  (written by DataPacker, `DataPacker/Source/AGENTS.md`
  `## Output Structure`). A stamp that passes the checks below vouches only for
  outputs exported from inputs the refresh's diff check found equal to its
  commit.
- The build compares the worktree — committed, staged, unstaged, and untracked
  — with that commit over the data inputs and reports the outcome as
  `dataBuildModeReason`:
  - `stamp-match` — no data input differs and no `thirdparty-candidate` row
    fires: Shared.
  - `inputs-differ` — a data input differs: Local, with the differing paths
    reported.
  - `stamp-missing` — the stamp does not exist after any active refresh releases
    the bootstrap mutex (`## Wrapper bootstrap Shared-data refresh`, which also
    owns `shared-data.refresh-timeout`): Local.
  - `stamp-unresolvable` — the stamp is not two well-formed lines or its
    commit does not resolve: Local.
  - `stamp-stale` — the current `SharedDataPublish.txt` is unavailable (absent
    or unreadable) or holds an identity other than the stamp's: Local.
  - `thirdparty-candidate` — no data input differs but the context's
    `thirdparty-candidate` row in `recommendedTargets` fires (the rule is
    `Get-ContextRecommendedTargets` in
    [Resolve-CompileContext.ps1](../scripts/Resolve-CompileContext.ps1)):
    Local, so the export runs with the DataPacker that links the session
    ThirdParty candidate.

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
BrokenEngineSandbox as data owner, including selective builds. Its project
generates an ignored `Build/ModelViewerDataRoot.h` from the resolved directory.
The invocation also writes
`Projects/ModelViewer/Platforms/VisualStudio2026/Build/ResolvedData.props`.
Project import and packing behavior is documented in
[ModelViewer build and data ownership](../../../../Projects/ModelViewer/AGENTS.md#build-and-data-ownership).
The viewer's identity never changes pack names or export inputs. Viewer builds
do not write sandbox harness Shared-data records.

Every Local game build sets `RunDataPacker=true`; every other build is `false`.

## Generated Data directory inventory

A correctly generated Data directory holds `Data.h`, `DataTypes.h`,
`TuningConstants.h`, and one nonempty header, manifest, and pack for each of
`Audio`, `Scene`, `Islands`, `Model`, `Shader`, `Texture`, and `Raw`. The
build does not validate the selected sandbox Data directory's inventory or
contents, so a malformed, partial, or stale directory is not detected as such —
it surfaces only as an ordinary compile or runtime failure. One exception covers
Shared data provenance: the `/agent-harness` claim and launch scripts compare a
Shared directory with the listing in its build's record. Every successful
`/compile` Client or Server build, selective included, writes it from
`Engine.props` target `PublishSharedDataRecord` inside WorktreeCli's per-target
build lock as `SharedDataRecord.<Target>.<Configuration>.txt` beside its
executables: a format marker, its MSBuild `GameDataDirectory`, and, for a
Shared build only, that directory's listing, whose fields
`Get-AgentDataListing` owns. The `/agent-harness` claim reads its data
directory from that record; `/agent-harness` worker steps 7 and 21 own the
refusal codes and their routing.

ModelViewer's precompile target requires this inventory to exist and reports the
exact missing path before compiling. In a linked worktree that imports saved
Shared properties it also requires `SharedDataPublishIdentity` to equal the
current `SharedDataPublish.txt` (`## Mode selection`), and otherwise fails with
an error naming both, or with the build step's own failure when its read, taken
under the bootstrap mutex, cannot complete, such as a mutex timeout during a
Shared-data refresh (`## Wrapper bootstrap Shared-data refresh`); a `/compile`
build passes the identity it selected as a global property, and a Visual Studio
build reads the saved one. Pack contents still pass through the engine's
ordinary runtime validation.

## Wrapper bootstrap Shared-data refresh

The wrapper bootstrap refreshes Shared data on a best-effort basis: in session
setup at each worktree creation or `/reset-worktree` it runs the primary's
DataPacker over the primary checkout's current asset inputs, which are not
checked against HEAD, once per game project whose client `.vcxproj` is
committed at the primary `HEAD`, into that game's primary `Output\Data`, and it
skips the runs when the DataPacker prebuild was not stamped. When a game's
primary `Output\Data` is missing, DataPacker generates it automatically. That
first export is a full Engine/Data re-export into an empty per-game DataPacker
cache and can take hours while the bootstrap mutex is held, so peer bootstrap
runs can time out. A peer worktree creation or `/reset-worktree` mid-session
can move primary Data under this session, and a regenerated header can force a
recompile here.

The same refresh also runs on demand, from the session worktree root, as
`pwsh -NoProfile -NonInteractive -File .agents/scripts/Bootstrap-AgentTools.ps1 -RepositoryRoot '<primary checkout>' -SharedDataOnly`.
It skips the AgentTools and ThirdParty builds and the ModelViewer prebuild,
keeps the DataPacker prebuild, the bootstrap mutex, and the DataPacker prebuild
stamp and data stamp rules, and skips the DataPacker prebuild and the refresh,
with a warning naming worktree creation, `/reset-worktree`, or explicit primary
maintenance (a full run without `-SharedDataOnly`), when primary ThirdParty,
its force-included `Common/DebugDefines.h`, or the `Common/ErrorUtils.h` its
wrapper sources include changed since the last prebuild or the DataPacker
prebuild stamp is missing or unreadable. Every skip exits 0, so its
`Refreshed primary data at` line is the only sign the refresh ran. It runs this
worktree's copies of the bootstrap scripts against the primary checkout, so a
session runs it without asking the user unless this worktree's own committed or
uncommitted changes, measured from its merge base with primary main, touch
`.agents/scripts/`; then it asks the user first. One run can outlast a tool-call
timeout, up to `-WaitSeconds` for the bootstrap mutex, then the DataPacker
prebuild and the export, so it runs where a tool-call timeout cannot kill it,
for example with the host's background-execution parameter such as
`run_in_background`; a killed shell stops the export midway and leaves the
primary data unstamped.

Each game's refresh also writes the data stamp (`## Mode selection`). The
repository AgentTools bootstrap mutex serializes `Bootstrap-AgentTools.ps1`
from stamp deletion through export and stamp publish, and game-target context
resolution and the Shared stamp checks, which block with
`shared-data.refresh-timeout` on timeout. Before its export a refresh deletes
any existing stamp, aborting if the delete fails, and records `HEAD`. The
refresh passes its DataPacker a fresh token to record as the publish identity.
After a successful export it writes the stamp only when a current identity is
available and is that token or the identity before the export, so it can verify
the export as its own, and data inputs (`## Mode selection`) have no committed
or uncommitted difference from that recorded `HEAD` (a mid-export landing
leaves it unwritten). The stamp's commit is the recorded `HEAD`; its identity
is always the current one. Otherwise, or when recording `HEAD` or either check
fails, the stamp stays unwritten, worktree game builds resolve Local until a
clean refresh, and `Bootstrap-AgentTools.ps1` selects the warning. An export
can itself rewrite tracked data inputs, such as island BC textures and scene
`.PreExport` markers; the stamp then stays unwritten until those files are
committed in the primary, which restores Shared at the next refresh. A skipped
refresh leaves the stamp alone.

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
