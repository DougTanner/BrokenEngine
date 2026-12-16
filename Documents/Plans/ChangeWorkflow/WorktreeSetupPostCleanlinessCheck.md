<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-16T20:24:41.094Z","dependsOn":[],"tier":2} -->
# Verify Worktree Cleanliness After Session Setup and Reset

## Context

`Reset-AgentWorktree.ps1`
(`.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1:47-67,74-80`)
verifies that the session worktree (excluding untracked private-project clone
prefixes) and every private project clone are clean via
`git status --porcelain=v1 -z --untracked-files=all` only before invoking
`Initialize-AgentWorktreeSession.ps1`. After setup returns,
`Reset-AgentWorktree.ps1:115-127` checks only `$setupExitCode -ne 0` and exits
`0` (`Reset worktree ...`), letting `/reset-worktree` report
`WORKTREE RESET DONE` even when setup dirtied tracked files in the worktree.

`Initialize-AgentWorktreeSession.ps1:124-131` runs
`Bootstrap-AgentTools.ps1`, `Provision-WorktreeThirdParty.ps1`,
`Assert-AgentWorktreeSkillsLink`, and `Build-WorktreeTarget.ps1` for
`DataPacker` and `ModelViewer`, and performs no post-setup cleanliness check.
When primary bootstrap leaves `SharedDataStamp.txt` unwritten,
`Build-WorktreeTarget.ps1:80,108-117` falls back to a Local `ModelViewer`
build (`.agents/skills/compile/scripts/Invoke-CompileBuild.ps1:508-520`),
which runs `git sparse-checkout disable` and runs the worktree's Local
`DataPacker.exe`. During an observed `/reset-worktree` run, that Local
`DataPacker.exe` re-baked
`Engine/Data/Textures/[C]ClearNoon_Prefiltered.R16G16B16A16_SFLOAT` and
`Engine/Data/Textures/[C]KloofendalPuresky_Prefiltered.R16G16B16A16_SFLOAT`
into the linked worktree, leaving tracked files modified while
`Reset-AgentWorktree.ps1` exited `0`. Because
`Start-AgentWorktreeSession.ps1:104-106` invokes the same
`Initialize-AgentWorktreeSession.ps1` on new worktree creation, newly created
session worktrees share the same missing post-setup check.

Confirmed root cause from current source: neither
`Initialize-AgentWorktreeSession.ps1:124-131` nor
`Reset-AgentWorktree.ps1:115-127` checks Git working-tree cleanliness after
session setup completes.

## Design

Author's recommendation (the claiming session's plan review may revise it):

1. Extract the pre-reset cleanliness check from
   `Reset-AgentWorktree.ps1:47-67,74-80` into a shared helper in
   `.agents/scripts/AgentWorktreeSession.psm1` (for example,
   `Assert-AgentWorktreeClean`) that inspects the session worktree with
   `git status --porcelain=v1 -z --untracked-files=all` (skipping rename/copy
   secondary NUL fields and ignoring untracked `??` entries matching
   `Get-AgentPrivateProjectRepositories` prefixes) and inspects every private
   project clone with `git status --porcelain=v1 -z --untracked-files=all`.
2. Call that helper in `Reset-AgentWorktree.ps1` for its existing pre-reset
   refusal so the logic stays in one place.
3. Call the same helper at the end of `Initialize-AgentWorktreeSession.ps1`,
   after the `ModelViewer` `Build-WorktreeTarget.ps1` call, so both
   `/reset-worktree` and `Start-AgentWorktreeSession.ps1` fail non-zero with a
   diagnostic listing every modified or untracked path if setup dirtied the
   worktree or any private project clone.
4. Fail closed rather than automatically running `git checkout` or reverting
   modified files: hiding setup-induced rewrites would mask underlying
   bootstrap, cache, or DataPacker defects and could discard unexpected
   changes. Leave `.agents/skills/reset-worktree/SKILL.md` updated only if its
   description of setup failure behavior needs alignment.

Exposure: wrapper session setup and reset scripts only; no determinism/CRC,
serialization, `.pack`/`kiVersion`, replay, wire, shader, C++ build, or
cross-session mutex coordination exposure.

## Critical files

- `.agents/scripts/AgentWorktreeSession.psm1` — shared cleanliness helper
- `.agents/scripts/Initialize-AgentWorktreeSession.ps1` — post-setup
  cleanliness verification after `Build-WorktreeTarget.ps1`
- `.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1` — reuse
  shared helper for pre-reset check and propagate post-setup failure exit code
- `.agents/skills/reset-worktree/SKILL.md` — check whether description or
  rules need a one-line alignment (update only if stale)

## In scope

- `.agents/scripts/AgentWorktreeSession.psm1`: add and export the shared
  worktree and private-project-clone cleanliness check helper.
- `.agents/scripts/Initialize-AgentWorktreeSession.ps1`: invoke the shared
  cleanliness check after line 131 (`Build-WorktreeTarget.ps1 -Target
  ModelViewer`) and throw a clear diagnostic naming all dirty/untracked paths
  when non-empty.
- `.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1`: replace the
  inline worktree and private-clone `git status` loops (`lines 47-67,74-80`)
  with the shared helper while keeping existing refusal messages and ordering.
- `.agents/skills/reset-worktree/SKILL.md`: update only if any sentence
  contradicts post-setup cleanliness failure.

## Out of scope

- Fixing the DataPacker IBL OpenCL fallback, `Bootstrap-AgentTools.ps1`
  `Clear-BootstrapDataPackerCache`, or `DataPacker.exe --materialize-data`
  mutex contention (tracked in separate `Engine/` Plans).
- Automatically reverting or discarding dirty files created during setup.
- Changing `Start-AgentWorktreeSession.ps1` creation, sparse-checkout, or
  reattach flow outside what `Initialize-AgentWorktreeSession.ps1` already
  runs.
- Changing `Bootstrap-AgentTools.ps1` or `Build-WorktreeTarget.ps1`.

## Risk triggers and invariants

- **Tier 2**: scoped behavior change inside one subsystem (wrapper session
  setup and reset scripts under `.agents/`); checks local Git status inside
  the session worktree and its local private clones without modifying any
  cross-session lock, primary artifact, or Tier 3 surface.
- **Invariants**:
  - `Reset-AgentWorktree.ps1` never exits `0` when the session worktree or any
    private project clone holds modified, staged, or untracked files (other
    than ignored files and untracked private-project clone prefixes) after
    `Initialize-AgentWorktreeSession.ps1` returns.
  - `Initialize-AgentWorktreeSession.ps1` never auto-reverts or deletes
    tracked or untracked files outside `Temp/`.
  - Pre-reset refusals in `Reset-AgentWorktree.ps1` continue to run before any
    branch fast-forward, ref deletion, or `Temp/` deletion.

## Acceptance criteria

1. `Invoke-StaticChecks.ps1` exits `0`.
2. Code inspection confirms `Reset-AgentWorktree.ps1` and
   `Initialize-AgentWorktreeSession.ps1` share the `AgentWorktreeSession.psm1`
   cleanliness helper, covering both the session worktree (with rename/copy
   `-z` handling and private-project clone prefix filtering) and every private
   project clone, and that `Initialize-AgentWorktreeSession.ps1` runs it after
   both `Build-WorktreeTarget.ps1` calls.
3. Direct PowerShell verification of the exported helper against the session
   worktree confirms:
   - it returns cleanly when the worktree and any private clones are clean
     (including while private project clones are present under `Projects/`);
   - when a temporary untracked file or modified tracked file is present, it
     throws naming that exact path and leaves the file untouched (restore and
     remove the temporary test change afterward).
4. Code-reading trace confirms `Reset-AgentWorktree.ps1:113-124` propagates a
   non-zero exit code and stderr diagnostic when
   `Initialize-AgentWorktreeSession.ps1` throws on post-setup dirtiness, and
   prints neither `Reset worktree` nor exits `0`.

## Notes

- Observed during a `/reset-worktree` run where a primary IBL OpenCL fallback
  left `SharedDataStamp.txt` unwritten, triggering a Local `ModelViewer` build
  that disabled sparse checkout and dirtied two tracked
  `*_Prefiltered.R16G16B16A16_SFLOAT` files while `Reset-AgentWorktree.ps1`
  still exited `0`.
- Independent of the companion `Engine/` Plans for IBL OpenCL/shared-cache
  handling and `--materialize-data` mutex contention; can be claimed and
  landed in any order.
