<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T18:19:52.580Z","dependsOn":[],"tier":2} -->
# Print abandon commands that restore staged work without a binary patch

## Context

When the replay in `Repair-AgentWorktreeForkPoint` or
`Resume-AgentWorktreeForkPoint` stops on a conflict,
`Format-AgentWorktreeStoppedReplay` in
`.agents/scripts/AgentWorktreeSession.psm1` ends its diagnostic with the commands
that abandon the replay: `git rebase --abort`, then
`git stash apply --index <snapshot>`. Agents run these commands too:
`.agents/references/session-fork-point-repair.md` `## Conflict resolution` sends
a session to them when its rules abort a stopped replay.

To restore the index, `git stash apply --index` runs `git diff-tree --binary`
between the stash's base commit and its index commit and applies the output as a
patch. Every staged rename of a binary file is written out in full twice. In a
scratch repository with three staged renames of 150 MB random files, that child
process was still running when a 60-second limit stopped it, and an earlier run
passed 500 seconds. A session with large staged assets that abandons a replay
therefore waits many minutes for its work.

A trace with Git 2.54.0.windows.1 confirmed that the printed command takes this
route after an abort, although `HEAD` is then the stash's own base commit
(`<snapshot>^1`).

`Restore-AgentWorktreeLocalWork` in the same module avoids the patch by setting
the index from a tree. The printed commands do not.

## Design

Recommended: replace the printed `stash apply --index` with two commands:

1. `git -C '<worktree>' stash apply <snapshot>`
2. `git -C '<worktree>' read-tree -m -i '<snapshot>^2'`

After the abort, `HEAD` is the stash's base commit, so the staged tree is exactly
the tree of `<snapshot>^2` and no `git merge-tree` step is needed. `-m -i` keeps
the skip-worktree marks of a sparse session worktree, which a plain `read-tree`
drops.

In a scratch repository with a sparse checkout, a staged rename, a file with
different staged and unstaged edits, and an untracked file, a conflicted rebase
was aborted and these two commands brought back every status row, with the
skip-worktree marks kept and no `diff-tree --binary` child.

Keep the message's "run in order" list form. State that the second command
restores the staged state and runs even when the first reports a path that
already exists, because Git reports that for a file staged with
`git rm --cached` and kept on disk.

## Critical files

- `.agents/scripts/AgentWorktreeSession.psm1`

## In scope

- `Format-AgentWorktreeStoppedReplay`: the commands appended to `$abandon` for a
  non-empty `Snapshot`, and the wording that introduces them.

## Out of scope

- `Restore-AgentWorktreeLocalWork`, and how `Repair-AgentWorktreeForkPoint` saves
  work.
- The `git stash apply --index` text in
  `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`: its stash holds
  only paths under a Plans root, which are small files, so the patch is small and
  the one command that keeps a staged version is the simpler advice.
- `Repair-SessionForkPoint.ps1` result codes and timeouts.

## Risk triggers and invariants

Tier 2: the recovery commands one tool gives an agent or a person. The commands
must never drop the recovery stash, and the message must still end with them,
because `session-fork-point-repair.md` refers to them that way.

## Acceptance criteria

In a scratch repository under `Temp/` with a sparse checkout, a staged rename, a
file with different staged and unstaged edits, an untracked file, and a session
commit that conflicts with the tip:

1. `Repair-AgentWorktreeForkPoint` throws the stopped-replay diagnostic, and it
   does not contain `stash apply --index`.
2. The printed commands, pasted unchanged into PowerShell 7 in order, bring back
   the rows `git status --porcelain --untracked-files=all` printed before the
   repair and the same skip-worktree marks, and the recovery stash still exists.
3. With at least 400 MB of staged binary renames added to that setup, the
   printed commands finish within a minute.
