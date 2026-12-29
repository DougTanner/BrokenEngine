<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T13:06:23.086Z","dependsOn":[],"tier":2} -->
# Name conflicted paths unquoted in the replay recovery messages

## Context

When restoring a session's local work ends in a conflict,
`Restore-AgentWorktreeLocalWork` in
`.agents/scripts/AgentWorktreeSession.psm1` prints a `git reset` command that
marks the conflicted paths resolved. For a path with a non-ASCII character the
command does nothing and exits 0, so the caller believes the conflict is
settled.

Root cause, confirmed in source and by running the function: the paths come from
`git diff --name-only --diff-filter=U` (line 291) without `-z`. Git then prints
such a path in its quoted form, and the function puts that form into the command
(lines 293-294). `--literal-pathspecs` makes Git look for a file with exactly
that name, and `git reset -q` does not fail when nothing matches.

Observed in a disposable repository with Git 2.54.0.windows.1, where primary and
the session's uncommitted work both changed `café.txt`:

- the printed command ended in `reset -q -- '"caf\303\251.txt"'`;
- running it exited 0 and left all three unmerged index entries;
- the same command with `'café.txt'` removed them;
- the same setup with `plain.txt` printed a command that worked.

`Format-AgentWorktreeStoppedReplay` builds its list of unmerged paths with the
same call (line 239), so the message of a stopped replay names
`"caf\303\251.txt"` as the path to resolve and stage.

## Design

These are the author's recommendations. Read the unmerged paths in both places
with `-z` through `Invoke-AgentProcess` from
`.agents/scripts/AgentScriptCommon.psm1`, which the module already imports, and
split the output on the NUL character. Put the call in one small module-private
function, because both places need the same list. `Invoke-AgentProcess` does not
throw on a non-zero exit, so that function throws as `Invoke-AgentGit` does
today.

`-c core.quotePath=false` on the existing `Invoke-AgentGit` call is not enough:
that call decodes Git's output with the console's encoding. With the console set
to code page 437, a direct Git call with that option returned a wrong name for
`café.txt`, while `Invoke-AgentProcess`, which always decodes UTF-8, returned
the right one.

## Critical files

- `.agents/scripts/AgentWorktreeSession.psm1`

## In scope

- `Restore-AgentWorktreeLocalWork`: how `$unmerged` is read.
- `Format-AgentWorktreeStoppedReplay`: how `$unmerged` is read.
- One module-private function that both use.

## Out of scope

- The test in `Resume-AgentWorktreeForkPoint` that only counts unmerged paths.
- `Invoke-AgentGit`, `Invoke-AgentProcess`, and their other callers.
- The other text of the two messages, and the commands that abandon a replay.

## Risk triggers and invariants

Tier 2: scoped behavior of one tool; the recovery command it prints changes. No
lock, lease, landing, or replay step changes.

- The printed command keeps `--literal-pathspecs` and the single-quote escaping
  of each path.
- With no unmerged path, both messages stay as they are today.

## Acceptance criteria

Check each in a disposable repository by calling
`Repair-AgentWorktreeForkPoint`:

1. With an uncommitted edit to `café.txt` that conflicts with primary's edit,
   the printed `reset` command names `café.txt`, and running it leaves no
   unmerged index entry. This fails before the change.
2. The printed command names the paths correctly with the console output
   encoding set to code page 437, and for two conflicted paths at once, one of
   them with a space and a single quote in its name.
3. With a committed edit to `café.txt` that conflicts, the stopped-replay
   message names `café.txt` in its list of unmerged paths.
4. For `plain.txt`, the path list and the `reset` command have the same form as
   before the change.

## Notes

`RefuseReplayOverIgnoredFiles.md` in this folder changes another function of the
same script. The order does not matter.
