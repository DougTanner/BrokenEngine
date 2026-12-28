<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T00:17:56.468Z","dependsOn":[],"tier":2} -->
# Replay a private project clone's unlanded commits during a session sync

## Context

A session brings itself up to date with
`.agents/scripts/Repair-SessionForkPoint.ps1 -Advance`, the sync row of
`.agents/scripts/Get-ChangeWorkflowSteps.ps1`. The two sides are treated
differently today:

- The session branch: its own commits are replayed onto the primary tip, and a
  conflict goes to a worker under
  `.agents/references/session-fork-point-repair.md` `## Conflict resolution`.
- A private project clone: it is only ever fast-forwarded. When the clone is
  behind its upstream and also holds a commit of the session, the run stops with
  `fork-point.repair-refused` and moves nothing.

Root cause, confirmed in source: the clone preflight in
`Repair-SessionForkPoint.ps1` (lines 143-169 at `c57b0c91f`) refuses whenever
`git rev-list '@{upstream}..HEAD'` is not empty (lines 153-156). Its message
says to report this to the user, "who decides how to resolve it".
`session-fork-point-repair.md` `## Behavior and result` tells the caller to
return that result as a blocker. The step script prints only the sync row while
a review round is owed, so the whole run waits there for the user.

Observed on 2026-12-28 in a session with one unlanded commit in a private
project clone: `-Advance` refused as above. The commit was then replayed by
hand with `Repair-AgentWorktreeForkPoint`
(`.agents/scripts/AgentWorktreeSession.psm1`), and the same `-Advance` command
passed, with no conflicts and all 16 changed paths unchanged.

The user's words when this happened: "Rebase and fix merge conflicts
automatically, the repo instructions should tell you to do that automatically".

The wanted outcome: a sync replays the session's own unlanded commits in a
private project clone, a worker resolves any conflict, and the run stops for the
user only on a conflict that cannot be settled safely. Landing still asks for
its usual confirmation.

## Design

These are the author's recommendations. The replay needs no new mechanism:
`-Advance` already calls `Repair-AgentWorktreeForkPoint` for each clone it
moves, but passes the clone's `HEAD` as the fork point, so nothing is replayed.

1. In the clone preflight, replace the refusal with the clone's fork point:
   `git merge-base HEAD '@{upstream}'`. Record it in the `$clonesToSync` entry
   in place of `Head`, and pass it to `Repair-AgentWorktreeForkPoint`. For a
   clone with no commit of its own the merge base is `HEAD`, so that case stays
   a fast-forward and needs no separate path.
2. Keep one refusal: when there is no merge base, or when
   `git merge-base --fork-point '@{upstream}' HEAD` names a different commit,
   the clone's upstream was rewritten under it. A replay from the merge base
   would then bring dropped upstream commits back as the session's own. Refuse
   before anything moves, naming both commits. An empty `--fork-point` answer is
   not a refusal, because the reflog may simply not hold the commit.
3. Finish a stopped clone replay on a rerun. `Resume-AgentWorktreeForkPoint` is
   called only for the current directory, and a stopped clone has a detached
   `HEAD`, for which `@{upstream}` does not resolve, so a rerun would fail in
   the preflight. Under `-Advance`, after `$privateRepos` is read and before the
   preflight, call `Resume-AgentWorktreeForkPoint` with each clone's root:
   - no stopped replay: it returns `$null` and changes nothing;
   - finished: add the clone to `$syncedNames`, so that `buildInputsChanged` is
     true, and go on with the normal sync;
   - still stopped, or the restore of local work failed: return
     `fork-point.repair-refused` with its message and the unchanged session
     baseline, as the existing clone sync `catch` does.
4. Say "replayed or fast-forwarded" where the result messages now say that a
   clone was fast-forwarded.
5. In `session-fork-point-repair.md`, state that `-Advance` replays each clone's
   own commits onto its upstream, and that a rerun also resumes a stopped clone
   replay. In the exit 2 row, name a stopped replay in either the session
   worktree or a private project clone as one the caller recovers under
   `## Conflict resolution`. That section already limits the stop to a conflict
   the approved decisions do not settle; make its replay target cover a clone's
   upstream tip where it says only "primary".
6. `.agents/skills/next-plan/references/claim-results.md` says that the script
   "replays only the session branch". Limit that statement to a run without
   `-Advance`, which is the route it describes.

The step script's sync row needs no edit: it already sends a non-zero exit to an
`implementer` with the full message, instead of to the user.

## Critical files

- `.agents/scripts/Repair-SessionForkPoint.ps1`
- `.agents/references/session-fork-point-repair.md`
- `.agents/skills/next-plan/references/claim-results.md`

## In scope

- `Repair-SessionForkPoint.ps1`, the `-Advance` branch only: the clone resume,
  the clone preflight from `$privateRepos` to `$clonesToSync`, the loop that
  moves the clones, and the wording about clones in the result messages here and
  in `Complete-FinishedReplay`.
- `session-fork-point-repair.md`: `## Behavior and result` and
  `## Conflict resolution`, for the statements in Design step 5.
- `claim-results.md`: the one statement in Design step 6.

## Out of scope

- `Repair-AgentWorktreeForkPoint`, `Resume-AgentWorktreeForkPoint`, and the
  other functions of `AgentWorktreeSession.psm1`; they are called as they are.
- The run without `-Advance`, and how the session branch itself is replayed.
- The refusals of `/next-plan` and `/reset-worktree` for a clone that holds
  unlanded commits: starting other work with those commits unlanded is a
  different decision.
- The rebases inside landing, and landing confirmation.
- A clone whose upstream was rewritten, beyond the refusal in Design step 2.

## Risk triggers and invariants

Tier 2 (`.agents/references/risk-tiers.md`): the behavior of one tool, plus
instruction text that changes what an agent does. No build, claim, or landing
coordination changes.

- Every clone is still checked before any clone or the session branch moves, and
  the session branch moves only after every clone did.
- Local work in a clone is saved and restored by the shared helper, and the
  recovery stash is never dropped.
- `baseline` stays the session branch's baseline; a stopped clone replay returns
  it unchanged. A clone's baseline needs no record, because its readers derive
  it from the merge base with its upstream.
- An open review round still refuses the sync.
- The one-line result keeps its schema, codes, and exit codes.

## Acceptance criteria

Check 1-5 with scratch repositories under `Temp/`: a session worktree on a
session branch whose `Projects/` folder holds a clone with an upstream. No game
run is needed.

1. The clone holds one session commit, its upstream has moved on without a
   conflict, and the clone has staged, unstaged, and untracked edits. One
   `-Advance` run exits 0, the commit sits on the upstream tip with the same
   changed paths, the edits are restored, and `buildInputsChanged` is true. This
   fails before the change with `fork-point.repair-refused`.
2. The same with a conflict: the run exits 2 with a `message` that names the
   conflicted path and the abandon commands, and the session branch has not
   moved. After the path is resolved and staged, the same command exits 0,
   restores the local edits, and also syncs a session branch that is behind.
3. A clone with no commit of its own is still fast-forwarded, and a clone that
   is not behind is left alone.
4. With the clone's upstream rewritten so that the clone's fork point is no
   longer in it, and still in the tracking branch's reflog, the run exits 2,
   names both commits, and moves nothing.
5. With two clones, one of them failing the check in step 2 of the Design,
   neither clone nor the session branch moves.
6. Neither the script's messages nor `session-fork-point-repair.md` sends an
   unlanded private project commit to the user during a sync; the only stop left
   for the user in `## Conflict resolution` is a conflict those rules cannot
   settle.

## Notes

`RestoreIgnoredFilesPrimaryDeleted.md` and `StartSharedBranchSessions.md` in
this folder touch the same script family, but not these regions. The order does
not matter.
