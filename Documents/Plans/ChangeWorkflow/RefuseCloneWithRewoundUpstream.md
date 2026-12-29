<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T14:01:18.483Z","dependsOn":[],"tier":2} -->
# Refuse a private clone whose upstream was moved back

## Context

A session's private project clone can count dropped upstream commits as the
session's own work. This happens when the project's upstream branch is moved
back to an older commit that is still in the clone's history.

Root cause, confirmed in source:

- The `-Advance` branch of `.agents/scripts/Repair-SessionForkPoint.ps1` compares
  the clone's merge base with its reflog fork point and refuses when they differ
  (lines 157-163). That comparison sits inside the block at line 156, which runs
  only when `@{upstream}` is not an ancestor of the clone's `HEAD` (line 154).
  An upstream that was moved back is an ancestor, so the clone is skipped.
- `Get-SessionSyncRequirement` in `.agents/scripts/SessionChangeInventory.psm1`
  tests only that the tracking ref matches the remote and is an ancestor of
  `HEAD` (lines 2290-2300). Once the clone has fetched, both hold, so no sync is
  owed.
- The session inventory then takes the merge base of `HEAD` and `@{upstream}` as
  the clone's baseline (`SessionChangeInventory.psm1:1941`). That is the older
  commit, so every dropped commit is listed as a session change, and a landing
  would push it back upstream.

Git's part was observed in disposable repositories with Git 2.54.0.windows.1.
Upstream went from `U0`, `U1` back to `U0`, and the clone, which held `U1`, then
fetched:

| Clone `HEAD` | Upstream is an ancestor | Merge base | Reflog fork point | `@{upstream}..HEAD` |
|---|---|---|---|---|
| `U1` | yes | `U0` | `U1` | `U1` |
| `S1`, a session commit on `U1` | yes | `U0` | `U1` | `U1`, `S1` |

A clone with its own commit and an upstream that was not moved back gave the
same commit for the merge base and the reflog fork point.

No session is known to have met this. It needs someone to move a private
project's upstream back while a session clone holds the dropped commit. The
engine repository's own branch is not affected.

## Design

These are the author's recommendations.

1. In the clone preflight loop of `Repair-SessionForkPoint.ps1`, run the
   existing merge base and reflog fork point comparison for every clone, before
   the check that skips a clone that is not behind. Keep it a refusal through
   the same `fork-point.repair-refused` route, and keep an empty reflog fork
   point as no refusal.
2. Reword that refusal so it is true for a clone that is not behind, and end it
   with the command that drops the old upstream commits:
   `git -C '<clone>' rebase --onto <upstream tip> <reflog fork point> <branch>`.
   In the second setup above, that rebase left `S1` on `U0`, and the two commits
   were equal again.
3. In `Get-SessionSyncRequirement`, add a reason for a clone whose reflog fork
   point is not its merge base with the tracking ref. Without it the refusal
   shows once: the refused run has already fetched, so the next step script run
   finds no sync owed and continues with the wrong baseline.

Refusing is recommended over replaying from the reflog fork point automatically,
because the same comparison already refuses for a clone that is behind, and
whoever moved the upstream may want the dropped commits back.

## Critical files

- `.agents/scripts/Repair-SessionForkPoint.ps1`
- `.agents/scripts/SessionChangeInventory.psm1`

## In scope

- The clone preflight loop of the `-Advance` branch in
  `Repair-SessionForkPoint.ps1`: where the comparison runs, and its message.
- The private clone loop of `Get-SessionSyncRequirement`: the added reason.

## Out of scope

- The clone baseline at `SessionChangeInventory.psm1:1941`. The owed sync stops
  the workflow before a review round uses it.
- Replaying a clone onto a rewritten upstream automatically.
- An upstream moved back whose old tip is no longer in the clone's reflog:
  nothing local then records that the commit was upstream.
- The run without `-Advance`, and how the session branch is replayed.
- `AgentWorktreeSession.psm1` and the landing scripts.

## Risk triggers and invariants

Tier 2: scoped behavior of the session sync tooling. It widens an existing
refusal and changes no lock, lease, landing rule, or result format.

- The refusal starts no new clone replay and moves neither the session branch
  nor any clone's branch.
- A clone that is level with, ahead of, or behind an upstream that was not
  rewritten syncs as it does today.
- A clone left stopped by an earlier replay is still finished first.

## Acceptance criteria

Check each with a disposable session worktree that has a private project clone:

1. Upstream moved back from `U1` to `U0`, clone at `U1`: `-Advance` returns
   `fork-point.repair-refused`, names both commits and the command, and leaves
   the clone's branch and the session branch unmoved. This fails before the
   change.
2. The same holds with a session commit on `U1`.
3. After that refusal, `Get-SessionSyncRequirement` still returns a reason
   naming the clone. This fails before the change.
4. After the command from the message is run, `-Advance` passes,
   `Get-SessionSyncRequirement` returns no reason for the clone, and only the
   session's own commit is listed as its change.
5. A clone with its own commit and an upstream that was not rewritten passes,
   both when level with that upstream and when behind it.

## Notes

Line numbers are from the tree this Plan was written in; find the code by the
named functions if they have moved.
