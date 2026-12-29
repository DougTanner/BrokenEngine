<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T13:06:27.464Z","dependsOn":[],"tier":2} -->
# Refuse a replay that would overwrite the session's ignored files

## Context

`Repair-AgentWorktreeForkPoint` in `.agents/scripts/AgentWorktreeSession.psm1`
replays a session branch, or a private project clone, onto a new tip. It can
delete or overwrite an ignored file the session has on disk and still return
success. When the session edited the file, the edits exist nowhere else.

Root cause, confirmed in source and by running the function: the function saves
local work with `git stash push --include-untracked` (line 311), which leaves
ignored files out, and its clean-tree tests use `git status` without
`--ignored`, so an ignored file neither causes a stash nor is named. The
`git rebase --onto` that follows (line 325) checks out the new tip, and Git by
default overwrites an ignored file that is in the way.

Observed in disposable repositories with Git 2.54.0.windows.1. In every row the
function returned without throwing:

| Setup | Result on disk |
|---|---|
| The session committed `git rm --cached` of an ignored file and kept it; primary still tracks it | the file is gone, edited or not |
| Primary newly tracks a path the session has only as an ignored file | primary's content replaces the session's |
| Primary newly tracks `d/f.txt`; the session has an ignored file `d` | the session's file is gone |
| Primary newly tracks a file `d`; the session has an ignored file `d/f.txt` | the session's file is gone |

In the first row no stash exists when nothing else was uncommitted. When
something else was, the stash exists but does not hold the file, and the message
is an ordinary "Restored local work". The same setup with a file that no ignore
rule matches keeps the file and its edits, because the stash saves it.

The defect is older than the comments in `Restore-AgentWorktreeLocalWork`, which
describe other cases.

## Design

These are the author's recommendations. Let Git make the check. In
`Repair-AgentWorktreeForkPoint`, after local work is saved and before the
rebase:

1. Run `git checkout --quiet --detach --no-overwrite-ignore <PrimaryTip>`. Git
   refuses, names the path or its directory, and changes nothing when an ignored
   file is in the way.
2. When it refuses, skip the rebase and take the existing "Git refused to start
   replaying this session" route with the checkout's output. That route already
   restores the saved local work and tells the caller to correct the cause Git
   reports and rerun. `Repair-SessionForkPoint.ps1` already returns it as
   `fork-point.repair-refused`.
3. When it succeeds, run the rebase as today; it names `<Branch>`, so it still
   replays and ends on that branch. When that rebase refuses to start, return
   `HEAD` to `<Branch>` before restoring local work, because the checkout left
   it detached.
4. Extend the function's comment with the reason for the checkout: the stash
   does not hold ignored files, and a rebase overwrites them.

The checkout command was run by hand on copies of all four repositories: it
exited 1, named the path or its directory, stayed on the session branch, and
left the session's bytes on disk. With an ignored file that is not in the way,
the checkout and the rebase both succeeded and the file was untouched. The
change to the function has not been run.

Alternatives not recommended:

- Saving with `git stash push --all` would also stash and remove every ignored
  build output and data file in the worktree.
- Copying the files aside and back would need its own record to survive a
  stopped replay, for a rare case the caller can settle by moving one file.

## Critical files

- `.agents/scripts/AgentWorktreeSession.psm1`

## In scope

- `Repair-AgentWorktreeForkPoint`: the checkout, its refusal, the return to
  `<Branch>` after a rebase that refuses to start, and the function's comment.

## Out of scope

- `Restore-AgentWorktreeLocalWork` and the behavior its comments accept,
  including an uncommitted `git rm --cached` of a file primary deleted.
- `Resume-AgentWorktreeForkPoint`: it continues a replay whose checkout already
  passed.
- An ignored file that only a replayed session commit writes: the session
  committed adding the file, then committed `git rm --cached` of it, and primary
  never had it. The file was observed to be lost there too, but the tip does not
  hold it, so the checkout does not refuse. It needs a separate mechanism for a
  rarer setup.
- `Repair-SessionForkPoint.ps1` and
  `.agents/references/session-fork-point-repair.md`, whose text stays true.

## Risk triggers and invariants

Tier 2: scoped behavior of one tool, inside one function. It adds a refusal at
an existing refusal route and changes no lock, lease, or landing rule.

- A refusal leaves the branch, `HEAD`, the index, and every file as they were.
- The recovery stash is never dropped, and every failure names it when it
  exists.
- The skip-worktree marks of a sparse checkout stay the same.
- `git rebase --abort` after a stopped replay still returns to `<Branch>`.

## Acceptance criteria

Check each in a disposable repository by calling
`Repair-AgentWorktreeForkPoint`:

1. Each of the four setups in `## Context`, with the ignored file edited, throws
   a message that names the path or, for the last setup, its directory. The
   file keeps its bytes, and the session branch is checked out at its old
   commit. This fails before the change.
2. The same holds for the first setup when a tracked file also has staged and
   unstaged edits, and those edits are restored with their index state.
3. After the file is moved away, a rerun completes the replay.
4. With an ignored file that is not in the way, the replay completes and the
   file is untouched.
5. A replay that stops on a conflict can still be finished with
   `Resume-AgentWorktreeForkPoint`, and `git rebase --abort` still returns to
   the session branch.
6. In a sparse checkout, the skip-worktree marks are the same before and after,
   both on a refusal and on a completed replay.

## Notes

`NameConflictedPathsUnquoted.md` in this folder changes other functions of the
same script. The order does not matter.
