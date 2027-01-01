<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-01T15:21:14.195Z","dependsOn":[],"tier":2} -->
# Recommend Build Targets for Private Project Changes

## Context

`/compile` builds the requested targets plus every `recommendedTargets` row that
`.agents/skills/compile/scripts/Resolve-CompileContext.ps1` returns, and its
worker instructions call those rows required, not advisory. For a change inside
a private project, which is its own Git repository nested under
`Projects/<Name>/` and ignored by the engine repository, the script returns no
row at all.

Observed at engine commit 6dacf02ea: a session worktree held uncommitted edits
to several `.cpp` and `.h` files of a private game project and no engine change.
The script, run with `-Project <Name>`, exited 0 with `status` `pass`,
`changedPathCount` 0, and an empty `recommendedTargets`. The builder had to read
the project files by hand to find that the server also needed a build. A builder
that trusts the result skips that build, and a compile error in the other
executable goes unnoticed.

Root cause, confirmed by code read and by that run: the changed-path block under
the comment `One baseline diff covers committed, staged, and unstaged tracked
changes` (line 353) runs `git diff --name-only` and `git ls-files --others` only
with `-C $root`, the engine repository. Git does not report files of the nested
repository there. `Get-ContextRecommendedTargets` is not at fault: it already
matches `Projects/<Name>/` paths against that project's own project files, but
it never receives them.

The same script's data mode is not affected, because
`Resolve-AgentSharedDataStatus` already scans the project's own repository.

## Design

These are the author's recommendations.

1. When a game project is resolved, get its repository from
   `Get-AgentProjectRepository` in `.agents/scripts/AgentScriptCommon.psm1`. A
   non-empty `Prefix` means a private project; a tracked project needs nothing
   more.
2. For a private project, run the same two Git listings in the record's `Root`
   and add each path to `$changed` with the `Prefix` in front, so the paths have
   the form `Get-ContextRecommendedTargets` already expects. A failed listing
   stops with the existing `changed-paths.unavailable` code.
3. Measure the private diff from that repository's own baseline, since the
   engine baseline commit does not exist there. In a linked worktree use
   `git merge-base HEAD '@{upstream}'`, the rule `Get-SessionChangeInventory`
   uses for private projects; in the primary checkout, or when that command
   fails, use `HEAD`, as the engine baseline does. `-Baseline` keeps naming an
   engine commit only.

Only the resolved project's repository is read. Another private project's
changes cannot add a target to this project's build, and reading them would let
a problem in an unrelated repository block the build.

Tier 2 (`.agents/references/risk-tiers.md`): scoped behavior of one tool script
and the instruction text that describes it.

## Critical files

- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`
- `.agents/skills/compile/references/worker.md`
- `.agents/scripts/AgentScriptCommon.psm1` (read only)
- `.agents/scripts/SessionChangeInventory.psm1` (read only)

## In scope

- In `Resolve-CompileContext.ps1`, the changed-path block that fills `$changed`,
  with the private baseline it needs.
- In `worker.md` step 2, the `changedPaths`/`changedPathCount` bullet, so that
  it says the set includes the resolved private project's own changes.

## Out of scope

- The target rules in `Get-ContextRecommendedTargets`, and which targets a given
  path selects.
- Data mode selection and the Shared data stamp.
- New result fields, result codes, or a parameter for the private baseline.
- `Invoke-CompileBuild.ps1` and every other script.

## Acceptance criteria

Run the script as `worker.md` step 1 documents it, in a session worktree that
holds a private game project, with `-Project` naming that project. Undo each
temporary edit before review, and keep the private project's name out of every
tracked file and the commit message.

1. With one edited `.cpp` that both of the project's executables compile,
   `changedPaths` holds that path with its `Projects/<Name>/` prefix, and
   `recommendedTargets` holds the client and the server Debug rows.
2. With one edited `.cpp` that only the client compiles, `recommendedTargets`
   holds the client row and no server row.
3. An untracked source file in the private project, and a source edit committed
   in the session's private repository but not yet landed, each appear in
   `changedPaths`.
4. With no private change, `changedPaths` and `recommendedTargets` equal the
   result before the fix.
5. With `-Project TestGame` while the private project has an edit,
   `changedPaths` holds no private path.

## Notes

- Origin: accepted tooling finding from a session whose whole change was inside
  a private project. The script behaved this way before that session.
- Exposure: no game code, determinism, network protocol, save data, or pack
  format.
