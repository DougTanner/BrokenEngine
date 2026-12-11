<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T23:53:29.452Z","dependsOn":[],"tier":3} -->
# Check the Shared data publish identity in linked-worktree Visual Studio game builds

## Context

In a linked session worktree, a successful Shared `/compile` game build creates
a symbolic link from the game's `Output\Data` to the primary's `Output\Data`
when `Output\Data` is absent, and leaves an existing directory or link in place
(the `if ($script:IsLinkedWorktree)` block after `Write-AgentSharedDataRecord`
in `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`), so Visual Studio
launches, which pass no `--data-directory`, read the primary data through that
link.

A later Visual Studio Client or Server build in that worktree passes none of
`/compile`'s data properties. `Engine/Platforms/VisualStudio2026/Engine.props`
then defaults `DataBuildMode` to `Local`, `RunDataPacker` to `false` (the
repository root holds a `.git` file), `GameDataDirectory` to
`$(ProjectDir)Output\Data`, and `GeneratedDataIncludeRoot` to that path's
parent, so the build compiles the primary's generated headers through the link.
No step of that build reads `SharedDataStamp.txt` or `SharedDataPublish.txt`:
`Engine.props`'s data checks (`DataBuildMode` must be `Local` or `Shared`,
Shared requires `RunDataPacker=false` and an absolute `GameDataDirectory`) do
not apply to the Local default. After a primary DataPacker run publishes new
data, the Visual Studio build compiles headers that `/compile` never selected,
and the executable reads data the session's inputs may not match.

ModelViewer already closes the same gap for its own Visual Studio builds:
`/compile` saves the selected publish identity in
`Projects/ModelViewer/Platforms/VisualStudio2026/Build/ResolvedData.props`
(`Write-AgentModelViewerResolvedData` in `.agents/scripts/AgentScriptCommon.psm1`),
and the `PrepareModelViewerData` target in
`Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj` fails
before `ClCompile` unless that saved identity equals the current
`SharedDataPublish.txt` beside `$(GameDataDirectory)`. The game projects have no
counterpart.

Root cause, from code reading of the current source: the linked `Output\Data`
lets a Visual Studio game build consume Shared data, but nothing records which
publish `/compile` selected for it or compares that against the current
identity before compiling.

## Design

Mirror the ModelViewer mechanism for the game projects, following the
recommendation in `## Unresolved decisions`: when `/compile` creates or keeps
the linked `Output\Data`, save the publish identity it selected for that game;
in `Engine.props`, when the build is in a linked worktree and that saved
identity is present, `Error` before `ClCompile` unless it equals the current
`SharedDataPublish.txt` beside the link, naming both values and stating that a
`/compile` build of the target refreshes the saved identity. A Shared `/compile`
build passes its own data properties and already checks the identity itself;
the new check must not fail it. The primary checkout's Local Visual Studio
behavior stays unchanged.

DataPacker publishes `SharedDataPublish.txt` by rename (`RecordPublishIdentity`
in `DataPacker/Source/Main.cpp`), so the `Engine.props` read of the current
identity goes through `Get-AgentSharedDataStamp`
(`.agents/scripts/AgentScriptCommon.psm1`) inside `Invoke-AgentBootstrapLock`
for the primary checkout, in a `pwsh` `Exec` given its paths as environment
values, as `PrepareModelViewerData`'s `Exec` does. That function opens the file
sharing read, write, and delete; a `ReadAllText` property function shares read
only and would fail the rename while it holds the file.

## Unresolved decisions

1. What the Visual Studio build compares the current identity against.
   - (a) A publish identity `/compile` saves per game project when it writes
     the link (mirrors ModelViewer's saved `ResolvedData.props`). Proves the
     build compiles exactly the publish `/compile` selected after checking the
     worktree's data inputs against the stamp. Adds one saved file and one
     writer.
   - (b) The identity line of the primary's `SharedDataStamp.txt` beside the
     link target. No new saved state, but it shows only that the primary data
     is the stamped export, not that the worktree's data inputs still equal the
     stamped commit.
   - Recommendation: (a), because mirrored patterns stay parallel and only (a)
     ties the build to `/compile`'s selection.
2. Where the saved identity lives under (a): a per-project
   `Build\ResolvedData.props` imported by `Engine.props` under the same
   linked-worktree condition ModelViewer uses, or a plain-text file beside the
   game's `Output\Data` read with `ReadAllText`. Recommendation: whichever the
   fix session finds keeps `Engine.props` smallest; both are equivalent in
   outcome.

## Critical files

- `Engine/Platforms/VisualStudio2026/Engine.props`
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`
- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/skills/compile/references/runtime-data-mode.md`

## In scope

- `Engine/Platforms/VisualStudio2026/Engine.props`: one identity check before
  `ClCompile` for linked-worktree builds with a saved identity, plus the saved
  identity's read and the current identity's `Exec` (`## Design`) it needs.
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`: the linked
  `Output\Data` block after `Write-AgentSharedDataRecord`, saving the selected
  `sharedDataPublishIdentity` (decision 1(a)); and removing the saved identity
  where a Local build replaces the link, if the fix session finds a stale saved
  identity would otherwise fail a later Local Visual Studio build.
- `.agents/scripts/AgentScriptCommon.psm1`: one writer or path helper for the
  saved identity, only under decision 1(a).
- `.agents/skills/compile/references/runtime-data-mode.md`
  `## Generated Data directory inventory`: extend the sentence on ModelViewer's
  saved identity to cover the game projects.

## Out of scope

- The game `.vcxproj` files, `ModelViewer.vcxproj`, and the primary checkout's
  Local Visual Studio builds.
- The data stamp format, `Resolve-CompileContext.ps1` mode selection, and
  DataPacker.
- Checking a Visual Studio build's data inputs against the stamped commit.

## Risk triggers and invariants

- Tier 3: changes span independently owned subsystems (the engine's MSBuild
  property sheet imported by every game project's Client and Server, and the
  `/compile` skill's linked-data contract).
- Invariant: a linked-worktree Visual Studio game build compiles Shared
  generated headers only when the current publish identity equals the one
  `/compile` selected for that worktree.
- Invariant: `/compile` Shared and Local builds, and every primary-checkout
  build, behave as before.
- No determinism, CRC, wire, `.pack`, or `kiVersion` exposure.

## Acceptance criteria

- In a linked worktree after a Shared `/compile` game build, an MSBuild build of
  the game's Client project run without `/compile`'s data properties succeeds
  while `SharedDataPublish.txt` is unchanged, and fails before `ClCompile` with
  a message naming both identities once the current identity differs. When
  changing the primary's identity is not allowed in the verifying session,
  settle the failing case by code reading and say so.
- A Shared `/compile` game build and a Local `/compile` game build in a linked
  worktree still succeed.

## Notes

- Found while adding the publish identity to the Shared data stamp; that change
  excluded every MSBuild change other than ModelViewer's precompile check.
