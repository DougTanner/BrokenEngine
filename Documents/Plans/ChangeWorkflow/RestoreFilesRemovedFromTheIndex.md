<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T18:19:47.674Z","dependsOn":[],"tier":2} -->
# Restore a file removed from the index but kept on disk without a false failure

## Context

`Repair-AgentWorktreeForkPoint` in `.agents/scripts/AgentWorktreeSession.psm1`
saves a session's uncommitted work with `git stash push --include-untracked`,
moves the branch, and restores the work with `Restore-AgentWorktreeLocalWork`.
When the session holds a file staged with `git rm --cached` and still on disk,
the restore reports "The restore is partial" and the repair throws, although
nothing is missing: the final `git status --porcelain` rows equal the rows from
before the save, and the file keeps its bytes.

Root cause, confirmed in a scratch repository with Git 2.54.0.windows.1: such a
file is in the stash twice, with the same blob. The worktree commit
(`<snapshot>`) holds it because the base commit tracks it and it is on disk,
and the untracked commit (`<snapshot>^3`) holds it because the index does not.
`git stash apply` first restores the worktree commit, which leaves the file on
disk, and then refuses to write the untracked copy over it:

```text
kept.txt already exists, no checkout
error: could not restore untracked files from stash
```

It exits 1, so the function takes its partial-restore path. Git restored a
second untracked file in the same stash all the same, and the `read-tree` that
follows set the index correctly. The result was the same whether or not the kept
file had been edited after `git rm --cached`.

The failure is false but costly: `.agents/scripts/Repair-SessionForkPoint.ps1`
returns `fork-point.repair-refused`, and
`.agents/references/session-fork-point-repair.md` `## Behavior and result`
sends the session to manual recovery with nothing to recover.

The fault is older than the merged-tree index restore the function uses:
`git stash apply --index` fails the same way.

## Design

Recommended: apply a stash-shaped commit whose untracked part leaves out the
files the worktree commit already holds. In `Restore-AgentWorktreeLocalWork`,
after the `merge-tree` step succeeds and before the apply:

1. When `<snapshot>^3` exists, list the paths that are in both `<snapshot>` and
   `<snapshot>^3`, comparing two `git ls-tree -r --name-only` lists. With none,
   which is the usual case, apply `<snapshot>` as today.
2. Otherwise read `<snapshot>^3` into a temporary index file named by
   `GIT_INDEX_FILE`, pipe the listed paths to `git --literal-pathspecs rm -q
   --cached -f --pathspec-from-file=-`, and write the tree with
   `git write-tree`. Restore the environment variable and delete the temporary
   index file by its exact path in a `finally` block. The removal needs `-f`
   when the kept file was edited. This form reads the quoted names `ls-tree`
   prints for non-ASCII paths and the CRLF line ends PowerShell pipes;
   `git update-index --force-remove --stdin` ignored such lines.
3. Make the commits with `git commit-tree`: the reduced untracked commit, then
   one with the tree of `<snapshot>` and the parents `<snapshot>^1`,
   `<snapshot>^2`, and the reduced commit. Pass that last one to
   `git stash apply --quiet`.

Every diagnostic keeps naming `<snapshot>`, the retained stash. A failure in
these steps must return a diagnostic that starts with `Lead` and contains
`Recovery`, not throw through `Invoke-AgentGit`: an exception from this function
carries no `Data['Rebased']`, so `Repair-SessionForkPoint.ps1` would report
`rebased` false after the branch had moved.

In the scratch repository these steps exited 0 for an unedited and an edited
kept file, with equal status rows, the staged and unstaged edits of another file
still separate, and the skip-worktree marks of a sparse checkout kept.

This is preferred over accepting the failed apply when the files look right,
because Git gives one exit code for this collision and for real failures, such
as a file another process holds open. The function would have to tell them apart
from Git's message text or repeat Git's comparison.

## Critical files

- `.agents/scripts/AgentWorktreeSession.psm1`

## In scope

- `Restore-AgentWorktreeLocalWork`: which commit the `git stash apply` call
  receives, the steps that build it, and the function's comment.

## Out of scope

- How `Repair-AgentWorktreeForkPoint` saves work, and the rule that the recovery
  stash is never dropped.
- The commands `Format-AgentWorktreeStoppedReplay` prints.
- A file removed with `git rm --cached` that primary also changed: `merge-tree`
  reports a conflict and nothing is restored, as today.
- `Repair-SessionForkPoint.ps1` result codes and timeouts.

## Risk triggers and invariants

Tier 2: the behavior of one tool in one session worktree. A session's
uncommitted work passes through this function, so every failure must leave the
recovery stash in place and name it. An untracked path that primary now tracks
must still be reported, with primary's bytes kept.

## Acceptance criteria

Check each in a scratch repository under `Temp/`, by calling
`Repair-AgentWorktreeForkPoint` with a tip one unrelated commit ahead:

1. With one file staged by `git rm --cached` and kept on disk, a file with
   different staged and unstaged edits, and another untracked file, the repair
   does not throw, and `git status --porcelain --untracked-files=all` prints the
   same rows as before the save. This fails before the change. It holds when the
   kept file was edited after `git rm --cached`, and when its name has a space
   or a non-ASCII character.
2. With the same setup, and a tip that also adds a file at the other untracked
   path, the repair reports a partial restore that names that path and the
   recovery stash, and does not name the kept file as a collision.
3. In a sparse checkout, the skip-worktree marks are the same before and after.
4. The recovery stash still exists after every case, and no temporary index file
   is left behind.
