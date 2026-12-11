<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T00:28:18.195Z","dependsOn":[],"tier":3} -->
# Compare the prior Shared data stamp commit against the recorded HEAD, not the live checkout

## Context

The primary AgentTools bootstrap (`.agents/scripts/Bootstrap-AgentTools.ps1`)
reads the prior `SharedDataStamp.txt` commit (`$priorStampCommit`) and records
the primary `HEAD` (`$stampCommit`) before each game's export. After the export,
inside the `foreach ($gameProject in $gameProjects)` loop, it calls
`Get-AgentDataInputChanges $root $stampCommit $gameProject`
(`.agents/scripts/AgentScriptCommon.psm1`), and when that reports no difference
it may preserve the prior commit: it calls
`Get-AgentDataInputChanges $root $priorStampCommit $gameProject` a second time
and, when that is also empty, writes `$priorStampCommit` instead of
`$stampCommit`. The preservation exists so concurrent Shared builds do not hit
false `shared-data.refresh-overlap` aborts.

`Get-AgentDataInputChanges` runs `git diff --name-only <Base> --` and
`git ls-files --others --exclude-standard`, so each call compares the live
working tree at the moment it runs. The two calls therefore compare two
different live snapshots. If the primary data inputs change to match the prior
commit's after the first call succeeds and before the second runs (a user edit,
checkout, or reset in the primary, which the bootstrap mutex does not exclude),
both calls report no difference and the bootstrap stamps `$priorStampCommit`,
whose data inputs differ from the inputs this export was produced from (those
matched `$stampCommit`). Worktree game builds then resolve Shared against
outputs the stamped commit does not describe.

Root cause, from code reading: the prior-stamp check compares the prior commit
against the live checkout instead of against the recorded `HEAD` whose
equality with the exported inputs the first call established. The same two
calls exist unchanged at the baseline revision before the publish-identity
change (`Bootstrap-AgentTools.ps1` at commit `7d7fbd0cf`, lines 268 and 276),
so the defect is pre-existing.

## Design

Author's recommendation: keep the first live-tree call as it is, and replace
the second `Get-AgentDataInputChanges $root $priorStampCommit $gameProject`
call with a commit-to-commit comparison between `$stampCommit` and
`$priorStampCommit` — `git diff --name-only --no-renames <stampCommit>
<priorStampCommit> --` filtered by `Test-AgentDataInputPath` for the project —
preserving the prior commit only when it reports no data-input path. Both sides
are immutable commits, so a later working-tree change cannot alter the result,
and the first call already ties the exported inputs to `$stampCommit`.
Untracked files need no second check: the first call already required none.

Implement the comparison either inline in the bootstrap through
`Invoke-AgentProcess`, failing into the existing `catch` that falls back to
`$stampCommit`, or as one helper beside `Get-AgentDataInputChanges` in
`AgentScriptCommon.psm1`; the author recommends whichever keeps the change
smaller, without changing `Get-AgentDataInputChanges` for its other callers.

Then update `.agents/skills/compile/references/runtime-data-mode.md`
`## Wrapper bootstrap Shared-data refresh`, which says the refresh preserves the
prior stamp "when it still resolves in primary with zero data-input
difference", to say the difference is measured between the prior commit and the
recorded `HEAD`.

## Critical files

- `.agents/scripts/Bootstrap-AgentTools.ps1`
- `.agents/scripts/AgentScriptCommon.psm1` (only if a helper is added)
- `.agents/skills/compile/references/runtime-data-mode.md`

## In scope

- `.agents/scripts/Bootstrap-AgentTools.ps1`: the prior-stamp preservation
  branch (the `$commitToWrite` / `$priorCheck` block) inside the per-project
  export and stamp block of the `foreach ($gameProject in $gameProjects)` loop.
- `.agents/scripts/AgentScriptCommon.psm1`: at most one new helper next to
  `Get-AgentDataInputChanges`.
- `.agents/skills/compile/references/runtime-data-mode.md`
  `## Wrapper bootstrap Shared-data refresh`: the prior-stamp preservation
  sentence.

## Out of scope

- The first post-export `Get-AgentDataInputChanges $root $stampCommit` check,
  the publish-identity check, and inputs edited and reverted during the export
  (`Documents/Plans/ChangeWorkflow/BootstrapExportInputEditRevertGuard.md`).
- The data stamp's format and location, `Resolve-CompileContext.ps1` mode
  selection, and `/compile`'s Shared checks.
- Serializing user edits or Git operations in the primary against the
  bootstrap.

## Risk triggers and invariants

- Tier 3: build/bootstrap coordination that can block other sessions (the
  block runs inside the bootstrap mutex, and a wrong stamp misroutes worktree
  game builds to stale Shared data).
- Invariant: the bootstrap writes a stamp commit only when that commit's data
  inputs equal the inputs the export consumed, as far as the post-export check
  can see; preserving the prior commit never depends on the working tree after
  the first post-export comparison.
- No determinism, CRC, wire, replay, `.pack`, or DataPacker exposure.

## Acceptance criteria

- With the prior stamp commit's data inputs differing from the recorded `HEAD`,
  the bootstrap writes the recorded `HEAD`, whatever the working tree holds
  after the first post-export comparison. Code reading settles this; the
  supplied evidence records no live setup.
- With the prior stamp commit's data inputs equal to the recorded `HEAD`, a
  clean refresh still preserves the prior commit.
- An unresolvable or failing prior-commit comparison still falls back to the
  recorded `HEAD`.

## Notes

- Found by adversarial review while adding the publish identity to the Shared
  data stamp; that change kept the existing preservation logic.
- Separate from the edit-and-revert Plan above: that Plan covers inputs changed
  during the export; this one covers a change after the first post-export
  comparison, with an independent commit-to-commit fix. The two edit the same
  block, so whichever lands second rebases onto the other.
