<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T16:05:00.424Z","dependsOn":[],"tier":2} -->
# Restore a session's staged files without writing a binary patch

## Context

`Restore-AgentWorktreeLocalWork` in `.agents/scripts/AgentWorktreeSession.psm1`
puts a session's saved work back after `Repair-SessionForkPoint.ps1` moves the
branch. It runs `git stash apply --index`. To restore the index, Git runs
`git diff-tree --binary` between the stash's base commit and its index commit
and applies the output as a patch. That command does no rename detection, so
every staged rename of a binary file writes the whole file twice, once as a
deletion and once as an addition.

Observed on 2026-12-27:

- A session with 521 staged renames, about 1.2 GB, ran
  `Repair-SessionForkPoint.ps1 -Advance`. Git wrote the patch at about 1.5 MB/s
  toward an estimated 2.3 GB. The restore was stopped by hand after about 10
  minutes, and the repair returned `fork-point.repair-refused`. A plain
  `git stash apply` of the same stash restored the files correctly. A second
  repair finished well within its timeout after `git reset -q` had unstaged the
  work first and `git add -A` staged it again afterwards.
- A scratch repository reproduced it with Git 2.54.0.windows.1: three staged
  renames of 150 MB random files, one file with both staged and unstaged edits,
  one untracked file, and a tip one unrelated commit ahead of the stash base.
  `git stash apply --index` was still inside its `git diff-tree --binary` child
  when a 500-second limit stopped it. In the same repository `git merge-tree`
  computed the staged tree for the new tip in 0.03 seconds.

Git may also refuse a patch this large when it applies it. That was not
observed.

`.agents/references/session-fork-point-repair.md` `## Behavior and result`
promises that the repair restores local work with its index. For a large staged
rename it cannot do so in a usable time.

## Design

Compute the index as a tree instead of a patch. This is the recommended fix,
because Git then reuses the stored objects and never writes file contents:

1. `git merge-tree --write-tree --merge-base=<snapshot>^1 HEAD <snapshot>^2`
   gives the staged tree on the new tip. A conflict here takes the place of
   Git's refused index: restore nothing and return the existing refused-index
   diagnostic, which already names the plain `git stash apply` command.
2. `git stash apply <snapshot>`, without `--index`, restores the worktree and
   the untracked files.
3. Only when that succeeds, `git read-tree <tree>` sets the index. After a
   failed apply, keep the existing partial-restore diagnostics and leave the
   unmerged index entries alone.

In the scratch repository above, these steps took under two seconds and brought
back every status row, with the staged and unstaged edits of the one file still
separate and the new tip's own change kept. A conflict was not tried.

Unstaging the work before the save was rejected: the unstaged and staged states
of one file would then be lost.

## Critical files

- `.agents/scripts/AgentWorktreeSession.psm1`

## In scope

- `Restore-AgentWorktreeLocalWork`: the restore command, the branch that detects
  a refused index, and the function's comment.

## Out of scope

- How `Repair-AgentWorktreeForkPoint` saves work, and the rule that the recovery
  stash is never dropped.
- The `git stash apply --index` commands printed for a person to run, in
  `Format-AgentWorktreeStoppedReplay` and in
  `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`.
- `Repair-SessionForkPoint.ps1` result codes and timeouts.

## Risk triggers and invariants

Tier 2: the behavior of one tool in one session worktree. A session's
uncommitted work passes through this function, so every failure must leave the
recovery stash in place and name it.

## Acceptance criteria

Check each in a scratch repository under `Temp/`:

1. With at least 400 MB of staged binary renames and a tip one unrelated commit
   ahead, the restore succeeds within a minute, and
   `git status --porcelain --untracked-files=all` prints the same rows as before
   the save.
2. A file with different staged and unstaged edits gets both back, and an
   untracked file stays untracked.
3. When a staged edit conflicts with the new tip, the function returns a
   diagnostic that names the recovery stash, and the stash still exists.
