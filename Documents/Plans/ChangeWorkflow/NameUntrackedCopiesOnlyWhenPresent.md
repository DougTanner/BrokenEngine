<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T14:13:29.443Z","dependsOn":[],"tier":2} -->
# Name untracked copies only when the recovery stash holds some

## Context

When a session sync can only partly restore the session's local work,
`Restore-AgentWorktreeLocalWork` in
`.agents/scripts/AgentWorktreeSession.psm1` adds the sentence "The session's
untracked copies are in <stash>^3." to its message, even when the session had no
untracked file. The reader is then sent to an empty tree to look for files that
never existed.

Root cause, confirmed in source: the function adds the sentence when
`git rev-parse --verify --quiet "$Snapshot^3"` succeeds (lines 290-291). That
tests whether the stash has a third parent, not whether the parent holds a file.
`Repair-AgentWorktreeForkPoint` saves the work with
`git stash push --include-untracked` (line 312), which writes the third parent
even when nothing is untracked.

Observed in a disposable repository with Git 2.54.0.windows.1, where the only
local change was an edit to one tracked file: after
`git stash push --include-untracked`, the stash had three parents, and
`git ls-tree -r --name-only` on the third printed no entry.

This was found as an out-of-scope leftover of a change to the same function's
conflict instructions. No acceptance criterion of that change covers it.

## Design

These are the author's recommendations. Decide on the sentence by whether
`git ls-tree --name-only "$Snapshot^3"` prints anything, in place of the
`rev-parse` test. One command then covers both cases: a third parent that is
missing and one that is empty print no entry. Discard the command's error
output, as the present test does. The listed names are only counted, never
shown, so Git's quoting of names does not matter.

## Critical files

- `.agents/scripts/AgentWorktreeSession.psm1`

## In scope

- `Restore-AgentWorktreeLocalWork`: the test that sets `$untracked`.

## Out of scope

- The wording of the sentence and the rest of the message.
- The earlier return for a restore that changed nothing because primary now
  tracks a path the session left untracked. An untracked copy exists there, so
  its mention of `$Snapshot^3` is right.
- How the stash is saved, applied, or kept.

## Risk triggers and invariants

Tier 2: scoped behavior of one tool; a recovery message it prints changes. No
lock, lease, landing, replay, or restore step changes.

- When the stash holds an untracked file, the message stays as it is today.

## Acceptance criteria

Check each in a disposable repository by calling
`Repair-AgentWorktreeForkPoint`, with an uncommitted edit to a tracked file that
conflicts with primary's edit to the same file:

1. With no untracked file, the partial-restore message does not mention
   untracked copies. This fails before the change.
2. With one untracked file as well, the message still says that the untracked
   copies are in the stash's third parent, and that tree holds the file.
