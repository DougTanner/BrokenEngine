<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T14:34:18.053Z","dependsOn":[],"tier":2} -->
# Replay a session whose primary branch was moved back

## Context

When the engine primary branch is moved back to an older commit that a session
still holds, the session can never finish its sync. The step script prints the
sync row, the sync reports success without changing anything, and the next run
prints the same row again.

Root cause, confirmed in source:

- `Get-AgentWorktreeSessionContext` in
  `.agents/scripts/AgentWorktreeSession.psm1` sets `OrphanedBaseline` when the
  recorded session baseline is no longer on the primary tip's history but is
  still on `HEAD`'s.
- `Get-SessionSyncRequirement` in `.agents/scripts/SessionChangeInventory.psm1`
  owes a sync whenever `OrphanedBaseline` is set (lines 2223-2225).
- The `-Advance` branch of `.agents/scripts/Repair-SessionForkPoint.ps1` sets
  `$engineBehind` only from whether the primary tip is an ancestor of `HEAD`
  (lines 83-84). A primary that was moved back is an ancestor, so the script
  skips the replay and returns `pass` with "nothing was changed" (lines
  192-195). The recorded baseline stays orphaned, so the sync stays owed.

Observed in disposable repositories. Primary went from `B0`, `B1` back to `B0`,
and the session worktree, started at `B1`, had `B1` as its recorded baseline:

| Session | Sync owed | `-Advance` | Owed again |
|---|---|---|---|
| untracked file only | yes, orphaned baseline `B1` | exit 0, nothing changed | yes |
| one own commit on `B1` | yes, orphaned baseline `B1` | exit 0, nothing changed | yes |

This was found as an out-of-scope leftover while preparing a change for the
similar case in private project clones. No acceptance criterion of that change
covers it. No session is known to have met it.

## Design

These are the author's recommendations.

Treat the session branch as needing a replay also when
`$context.OrphanedBaseline` is set, by adding that test to the assignment of
`$engineBehind`. The code that follows needs no change: it already proves the
fork point from primary's reflog, replays only the session's own commits, and
records the new baseline.

This one-line change was tried on a scratch copy of the scripts:

- In both setups above, `-Advance` replayed the session from `B1` onto `B0`,
  recorded `B0` as the baseline, and no sync was owed afterwards. The session's
  own commit and its untracked file were kept, and `B1` was gone from the
  session's history.
- With primary's reflog expired, `-Advance` returned
  `fork-point.not-recoverable` with exit 2 and changed nothing, so the workflow
  stops with a blocker instead of repeating the row.

Replaying is recommended over refusing because the sync already replays a
session when primary is rewritten in any other way, and dropping the commits
that left primary is what that replay is for. Dropping the reason from
`Get-SessionSyncRequirement` instead would end the repeat but leave the session
holding the dropped commits.

## Critical files

- `.agents/scripts/Repair-SessionForkPoint.ps1`
- `.agents/references/session-fork-point-repair.md`

## In scope

- `Repair-SessionForkPoint.ps1`, `-Advance` branch: the assignment of
  `$engineBehind`.
- `session-fork-point-repair.md` `## Behavior and result`: the paragraph on
  `-Advance`, only where it says which sides run, so that a session with an
  orphaned recorded baseline counts as one.

## Out of scope

- A private project clone whose upstream was moved back. The user was shown
  that case and chose to do nothing about it beyond a note in the sync
  documentation.
- `Get-SessionSyncRequirement` and `Get-AgentWorktreeSessionContext`.
- The run without `-Advance`, which already starts from the orphaned baseline.
- Recovering the fork point under `-Advance` once primary's reflog has expired.
- The landing scripts.

## Risk triggers and invariants

Tier 2: scoped behavior of the session sync tool. It changes no lock, lease,
landing rule, result format, or replay step.

- A session whose recorded baseline is still on primary's history syncs as it
  does today, and one that already holds the primary tip is not replayed.
- The replay starts only from a proven fork point; otherwise nothing changes.
- Local work is kept as in every other replay.

## Acceptance criteria

Check each with disposable repositories: a primary with commits `B0` and `B1`,
and a linked worktree on a `claude/<uuid>` branch at `B1` whose worktree config
records `main` as `brokenengine.session.targetBranch` and `B1` as
`brokenengine.session.baseline`. Then reset primary to `B0`. The setups are
independent, so run them at the same time; together they should finish in about
a minute.

1. With only an untracked file in the session, `-Advance` with the baseline
   `Get-SessionSyncRequirement` returns exits 0 with `rebased` true and
   `baseline` `B0`, the file is still there, and `Get-SessionSyncRequirement`
   then returns no reason. This fails before the change.
2. The same holds with one session commit on `B1`, and the session's history is
   then that commit on `B0`. This fails before the change.
3. With primary's reflog expired, `-Advance` exits 2 with
   `fork-point.not-recoverable` and leaves the session branch unmoved. This
   fails before the change.
4. With primary not moved back, `-Advance` changes nothing for a session that
   holds the primary tip, and replays one that is behind it, as today.

## Notes

Line numbers are from the tree this Plan was written in; find the code by the
named functions and variables if they have moved.
