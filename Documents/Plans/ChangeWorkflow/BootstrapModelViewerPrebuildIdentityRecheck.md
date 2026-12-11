<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-10T23:53:27.790Z","dependsOn":[],"tier":3} -->
# Recheck the Shared data publish identity around the bootstrap ModelViewer prebuild

## Context

The primary AgentTools bootstrap (`.agents/scripts/Bootstrap-AgentTools.ps1`)
refreshes the primary BrokenEngineSandbox data, writes `SharedDataStamp.txt`
(the stamped commit and the publish identity `SharedDataPublish.txt` held after
the export), and then, when BrokenEngineSandbox was stamped and
`-SharedDataOnly` is off, prebuilds ModelViewer Release against that Shared
data: the `if (-not $SharedDataOnly -and 'BrokenEngineSandbox' -cin
$stampedDataProjects)` block that passes `/p:DataBuildMode=Shared`,
`/p:RunDataPacker=false`, `GameDataDirectory`, and `GeneratedDataIncludeRoot` to
`Invoke-StampedPrebuild 'ModelViewer' ...`.

`Invoke-StampedPrebuild` checks only that the prebuild's input trees
(`$modelViewerTrees`) were unchanged and clean across the build, then writes
`ModelViewerPrebuildStamp.txt` with those tree hashes and the executable's
SHA-256 and length. Nothing reads the publish identity between the data stamp
write and the end of the ModelViewer compile. The bootstrap mutex
(`Invoke-AgentBootstrapLock`) excludes peer bootstraps only; any other
DataPacker run in the primary (a Visual Studio Local build's DataPacker
custom build step from `Engine/Platforms/VisualStudio2026/Engine.props`, or a direct
DataPacker run) can publish into the primary `Output\Data` while the prebuild
compiles, so the prebuilt executable can compile generated headers from that
publish, or a mix of two publishes.

`.agents/scripts/Build-WorktreeTarget.ps1` seeds a new worktree's ModelViewer
from that prebuild when the stamp's trees and executable hash match and
`Resolve-CompileContext.ps1` resolves `Shared`. A Shared resolution only shows
that the current data stamp's identity equals the current
`SharedDataPublish.txt`; it says nothing about which publish the prebuilt
executable compiled. After the intruding publish, a later `-SharedDataOnly`
refresh (which runs no ModelViewer prebuild) can stamp again while the torn
prebuilt executable and its prebuild stamp stay in place, and the seed then
copies it.

Root cause, from code reading of the current source: the ModelViewer prebuild
compiles Shared headers with no publish-identity check around the compile,
unlike `/compile`'s Shared path (`Test-SharedDataUnchanged` before and after
each target's MSBuild in
`.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`) and the linked-worktree
`PrepareModelViewerData` identity check in
`Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj`, which the
primary never reaches because it imports no `Build\ResolvedData.props`.

## Design

Author's recommendation: in the ModelViewer prebuild block, take the identity
the bootstrap just wrote into the BrokenEngineSandbox data stamp; after
`Invoke-StampedPrebuild`'s build and before it writes
`ModelViewerPrebuildStamp.txt`, read the current identity with
`Get-AgentSharedDataStamp` (`CurrentPublishIdentity`) and write the prebuild
stamp only when it still equals the stamped identity; otherwise warn, as the
routine's other skip paths do, that new worktrees will build ModelViewer
locally. Every DataPacker run that changes an output records a fresh identity
before its first changing write, so any publish after the stamp write changes
the identity and is caught. When the stamp is skipped after the executable was
rebuilt, the old prebuild stamp's executable hash no longer matches, so the
seed already rejects the copy; delete the old stamp too only if the fix
session finds a path where the hash still matches.

Recording the identity in `ModelViewerPrebuildStamp.txt` and comparing it in
`Build-WorktreeTarget.ps1` was considered and is not recommended: the
post-build recheck alone keeps a torn executable from ever being stamped, and
the stamp format stays unchanged.

## Critical files

- `.agents/scripts/Bootstrap-AgentTools.ps1`

## In scope

- `.agents/scripts/Bootstrap-AgentTools.ps1`: the ModelViewer prebuild block
  after the per-project data refresh loop, its comment, and
  `Invoke-StampedPrebuild` only as far as needed to run the identity recheck
  between the build and the stamp write for the ModelViewer call.

## Out of scope

- `.agents/scripts/Build-WorktreeTarget.ps1` and the
  `ModelViewerPrebuildStamp.txt` format.
- The DataPacker prebuild, the data refresh loop, and the data stamp format.
- `ModelViewer.vcxproj` and every other MSBuild file.
- Serializing primary Visual Studio or direct DataPacker runs against the
  bootstrap.

## Risk triggers and invariants

- Tier 3: build/bootstrap coordination that can block other sessions (the
  change runs inside the bootstrap mutex at worktree creation and
  `/reset-worktree`).
- Invariant: `ModelViewerPrebuildStamp.txt` is written only for an executable
  whose whole compile ran while the primary publish identity equalled the
  identity in the BrokenEngineSandbox data stamp.
- No determinism, CRC, wire, `.pack`, or `kiVersion` exposure.

## Acceptance criteria

- Code-reading trace: with a DataPacker publish into the primary
  BrokenEngineSandbox `Output\Data` beginning after the data stamp write and
  before the ModelViewer prebuild's build returns, the bootstrap writes no new
  `ModelViewerPrebuildStamp.txt` and prints a warning naming the identity
  mismatch; with no such publish it writes the stamp as before.
- A normal bootstrap run with no concurrent DataPacker run still writes the
  ModelViewer prebuild stamp, and a new worktree still seeds ModelViewer from
  it. The supplied evidence records no harness setup for this; the check runs
  through the wrapper's session setup.

## Notes

- Found while adding the publish identity to the Shared data stamp; that change
  kept the bootstrap's ModelViewer prebuild out of scope.
