<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T15:45:18.498Z","dependsOn":[],"tier":3} -->
# Serialize the linked-worktree Output\Data link step with Local game data generation

## Context

In a linked session worktree, a successful full (no `-Files`) Shared `/compile`
game build replaces the game's
`Projects\<Game>\Platforms\VisualStudio2026\Output\Data` with a symbolic link
to the primary's Shared `Output\Data`: the `if ($script:IsLinkedWorktree)`
block inside the `$build.ExitCode -eq 0 -and $writesRecord -and
$script:SelectedFiles.Count -eq 0` branch of the Shared path in
`.agents/skills/compile/scripts/Invoke-CompileBuild.ps1` runs `Remove-Item
-LiteralPath $dataOutput -Recurse -Force` on a real (non-reparse-point)
directory and then `New-Item -ItemType SymbolicLink`. That block runs after
`Invoke-WorktreeCliBuild` returns, so WorktreeCli's per-target build lock
(`AcquireBuildLock` in `Tools/WorktreeCli/BuildCommand.cpp`, held only for the
MSBuild run) is already released, and no other hold covers it.

A Local `/compile` of the same game in the same worktree writes a real
directory at that same path: `DataPacker --materialize-data` into
`$gameDataDirectory` runs outside the build lock, and the `RunDataPacker=true`
generation build that follows runs under the lock of its own target and
configuration only. `Output\Data` is per game project, shared by Client and
Server and by every configuration.

Observed by code reading of the current source, not reproduced in a live run:
a concurrent Shared invocation's link step can recursively delete a real
`Output\Data` that a Local invocation of the same game (same or different
target and configuration) is materializing, generating, or has just built
against, and replace it with the link. The Local build's Shared data record
still names the worktree's `Output\Data`, and `Compare-AgentSharedDataRecord`
in `.agents/scripts/AgentScriptCommon.psm1` returns early for a data directory
under the worktree root, so a harness claim can launch the Local executable
against Shared data that only the executable's pack-version `--verify-data`
preflight checks. The step predates the build-lock-scoped record publication
(the Engine.props `PublishSharedDataRecord` target); that change left it
outside every lock.

Root cause beyond that reading (whether and how the interleaving is reachable
given how two concurrent invocations of one worktree can resolve different
data modes in `Resolve-CompileContext.ps1`) is unconfirmed.

## Design

First confirm the race by source trace through `/external-diagnose-bug`:
establish the interleavings in which a Shared invocation's link step removes or
replaces a Local invocation's `Output\Data`, and whether any is reachable. If
none is reachable, record that and make no change. Otherwise make the smallest
fix inside the region `## In scope` bounds, following the recommendation in
`## Unresolved decisions`, so that the link step and any Local work that
writes or reads the worktree `Output\Data` cannot interleave. Surface a fix
needing changes outside that region for re-planning instead of widening scope.

## Unresolved decisions

1. Which hold covers the link step.
   - (a) A per-worktree, per-game-project hold `/compile` takes (a named mutex
     or lock file, following an existing pattern in
     `.agents/scripts/AgentScriptCommon.psm1`), spanning the Shared link step
     and, for a Local invocation, the materialize step through the generation
     build. Covers every target and configuration, since `Output\Data` is per
     game project; Local Client and Server generation of one game then wait on
     each other.
   - (b) Move the link step into an MSBuild target in
     `Engine/Platforms/VisualStudio2026/Engine.props` after `Build`, inside
     WorktreeCli's per-target lock, like `PublishSharedDataRecord`. Covers only
     the same target and configuration, and MSBuild has no symbolic-link task.
   - Recommendation: (a), because only a per-game-project hold covers the
     cross-target and cross-configuration case, and the change stays in the
     `/compile` PowerShell owner. The fix session fixes the lock order against
     WorktreeCli's build lock (outer `/compile` hold, inner build lock) so no
     deadlock is possible.

## Critical files

- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`
- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/skills/compile/references/runtime-data-mode.md`

## In scope

- Root-cause investigation of the interleaving described in `## Context`.
- `.agents/skills/compile/scripts/Invoke-CompileBuild.ps1`: the Shared path's
  linked `Output\Data` block, and the Local generation path from
  `--materialize-data` through its `Invoke-WorktreeCliBuild` call — acquiring
  and releasing the hold around them.
- `.agents/scripts/AgentScriptCommon.psm1`: one hold helper, only if no existing
  helper fits.
- `.agents/skills/compile/references/runtime-data-mode.md`: one sentence stating
  the link step's serialization, if that reference already describes the link
  step.

## Out of scope

- `Engine/Platforms/VisualStudio2026/Engine.props` (unless decision 1(b) is
  chosen), the Shared data record format, `Compare-AgentSharedDataRecord`, and
  the harness claim and launch scripts.
- Mode selection in `Resolve-CompileContext.ps1`, the Shared data stamp, and
  DataPacker.
- Selective (`-Files`) builds, which do not run the link step.
- Serializing across worktrees, and Visual Studio builds outside `/compile`.

## Risk triggers and invariants

- Tier 3: build coordination that can block other invocations' builds (a new
  exclusive hold around game data generation and the link step).
- Invariant: no `/compile` invocation deletes or replaces a worktree
  `Output\Data` while another invocation of the same game in that worktree is
  materializing, generating into, or building against it.
- Invariant: Shared builds that do not reach the link step, and every
  primary-checkout build, wait on no new hold.
- No determinism, CRC, wire, `.pack`, or `kiVersion` exposure.

## Acceptance criteria

- By code reading: the linked `Output\Data` removal and link creation, and the
  Local materialize step through its generation build, run under the same
  exclusive hold for one game in one worktree, and the hold is released on
  every exit path, including a thrown error. Or, when diagnosis shows no
  reachable interleaving, the recorded finding states why and no change is
  made.
- In a linked worktree, a Shared `/compile` and a Local `/compile` game build
  still succeed, and a following `/agent-harness` claim of the built target
  succeeds. The supplied evidence records no harness setup that reproduced the
  race.

## Notes

- Found by code reading during the change that moved Shared data record
  publication into WorktreeCli's build lock; that change excluded the link
  step.
