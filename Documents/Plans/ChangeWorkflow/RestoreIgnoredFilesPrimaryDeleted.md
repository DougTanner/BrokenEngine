<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T00:28:22.194Z","dependsOn":[],"tier":2} -->
# Restore an ignored file removed from the index when primary deleted it

## Context

`Repair-AgentWorktreeForkPoint` in `.agents/scripts/AgentWorktreeSession.psm1`
saves a session's uncommitted work with `git stash push --include-untracked`,
replays the branch onto primary, and restores the work with
`Restore-AgentWorktreeLocalWork`. In one setup the restore reports success while
a file the session had on disk is gone.

The setup needs all four of these:

- the session removed a file from the index and kept it on disk
  (`git rm --cached`);
- an ignore rule matches the file;
- the session did not edit the file;
- primary deleted the file.

Severity: the setup is rare, but the failure is silent. The repair prints
"Restored local work" and returns normally, the file is missing from disk, and
`git status --porcelain --ignored` prints nothing. The bytes can be recovered:
they stay in the tree of the retained recovery stash, which the message names
without saying that a file is missing.

Observed by calling `Repair-AgentWorktreeForkPoint` in disposable repositories
with Git 2.54.0.windows.1:

| Ignored | Edited | Primary | Result |
|---|---|---|---|
| yes | no | deleted it | reports success; the file is gone |
| yes | yes | deleted it | reports a partial restore; status `DU`; on disk |
| no | no | deleted it | reports success; on disk as an untracked file |
| yes | no | left it alone | reports success; on disk |

Root cause: the stash's worktree commit (`<snapshot>`) holds the file, because
the base commit tracks it and it is on disk. The untracked commit
(`<snapshot>^3`) does not, because `--include-untracked` leaves ignored files
out. `git stash apply` therefore restores the file only through its three-way
merge of the worktree commit. There the session's side equals the base and
primary's side deletes the file, so the merge takes the deletion without a
conflict and exits 0. The `read-tree` that follows changes only the index and
also exits 0, so the function returns success. `git merge-tree` over the same
three trees gives a tree without the file. A file that is not ignored survives
because `<snapshot>^3` holds a second copy.

## Design

Recommended: write the missing file back from the stash's worktree commit. In
`Restore-AgentWorktreeLocalWork`, after the `read-tree` and before the test that
decides success:

1. List the paths that `<snapshot>` holds and `<snapshot>^2`, the saved index,
   does not:
   `git diff --name-only --no-renames --diff-filter=D <snapshot> <snapshot>^2`.
   These are the files removed from the index and kept on disk. Read the names
   so that spaces and non-ASCII characters survive, for example with `-z`.
2. For each listed path with nothing on disk, run
   `git --literal-pathspecs restore --source=<snapshot> --worktree -- <path>`.
   When a parent directory of the path is now a file, do not run it; treat the
   path as failed under step 3.
3. When a path cannot be restored, report the restore as partial, with the usual
   `Lead` and `Recovery` text, and name the path. Return that diagnostic instead
   of throwing: `Repair-AgentWorktreeForkPoint` and
   `Resume-AgentWorktreeForkPoint` add `Data['Rebased']` only to a returned one.

In the disposable repository of the failing row, the listing named exactly the
lost file, and the `restore` command put it back, left it out of the index, and
made the ignored status row return. The complete change has not been run.

This is preferred over only reporting the file as lost, because the same file
is already restored when no ignore rule matches it, and the bytes are at hand.
It is preferred over saving with `git stash push --all`, which would also stash
and remove every ignored build output and data file in the worktree.

## Critical files

- `.agents/scripts/AgentWorktreeSession.psm1`

## In scope

- `Restore-AgentWorktreeLocalWork`: the step above, its failure diagnostic, and
  the function's comment where the step makes it incomplete.

## Out of scope

- The false partial-restore report for a file removed from the index that is in
  both `<snapshot>` and `<snapshot>^3` and that primary left alone. It is
  accepted behavior, documented in the function's comment; keep it.
- The `DU` conflict reported when the session edited the file.
- How `Repair-AgentWorktreeForkPoint` saves work, and the rule that the recovery
  stash is never dropped.
- The commands `Format-AgentWorktreeStoppedReplay` prints.

## Risk triggers and invariants

Tier 2: the change is the runtime behavior of one tool, inside one function.
A session's uncommitted work passes through that function, so:

- every failure leaves the recovery stash in place and names it;
- the step writes no file over one that is on disk, including a file primary
  now has at the path or at one of its parent directories;
- the step does not change the index, including the skip-worktree marks of a
  sparse checkout.

## Acceptance criteria

Check each in a disposable repository by calling
`Repair-AgentWorktreeForkPoint`:

1. With an ignored, unedited file removed by `git rm --cached` and kept on disk,
   and a tip that deletes it, the repair does not throw, the file is on disk
   with its original bytes, and it is not in the index. This fails before the
   change. It also holds when the path has a space or a non-ASCII character.
2. The other three rows of the table in `## Context` give the same result as
   before the change.
3. A file the session deleted with `git rm`, both from the index and from disk,
   stays deleted.
4. In a sparse checkout, the skip-worktree marks are the same before and after.
5. The recovery stash still exists after every case.

## Notes

The defect predates the function comment that documents the accepted false
report; that comment changed no behavior.
