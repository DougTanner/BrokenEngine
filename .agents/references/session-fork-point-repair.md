# Session Fork-Point Repair

`.agents/scripts/Repair-SessionForkPoint.ps1` repairs one session branch whose
fork point left the primary branch's history because primary was rewritten under
it. `finalize-changes`, the `next-plan` claim script's `claim.session-diverged`
block message, and the `reset-worktree` script's diverged-session refusal are
its documented callers; for the `finalize-changes` route, the `Recovery` entry
in [`worker.md`](../skills/finalize-changes/references/worker.md#recovery) owns
when to run it. Its `-Advance -Baseline <session baseline>` mode is the sync row
of `.agents/scripts/Get-ChangeWorkflowSteps.ps1`. It resolves the session from
the worktree root it is run in, touches no lock, lease, or primary branch, and
never rebases primary.

## Behavior and result

Under `-Advance`, before moving any repo, a behind session's fresh replay
verifies `-Baseline` matches the `HEAD`/primary-tip merge base (unless an
orphaned recorded baseline is on `HEAD`) or a reflog `--fork-point` off primary
at or after any such baseline on `HEAD` (skipped on private-project-only sync or
session resume). It replays each session private project clone's own commits
onto its upstream, then the session's onto primary tip (for a shared target, its
remote branch as this run fetched it); only behind sides run, and an orphaned
baseline counts as behind. Either mode's rerun resumes a stopped session replay
(`primaryTip`, `branch`, and `baseline` null if still stopped); an `-Advance`
rerun also resumes a stopped clone replay. `rebased` true means the session
replay finished and `baseline` is the target tip, which the script's
`Complete-FinishedReplay` records even on restore failure; a failed write
blocks, leaving the recorded baseline unchanged and, without `-Advance`,
`baseline` null. `pass` with `rebased` false, or a clone replay still stopped,
returns the pre-sync baseline (null if the target was deleted).

It emits one compressed JSON line (`broken-engine-fork-point-repair/v2`) with
exactly `schemaVersion`, `status`, `code`, `message` (prefixed with this file's
path on non-zero exits), `exitCode`, `forkPoint`, `primaryTip`, `branch`,
`baseline`, `rebased`, and `buildInputsChanged` (boolean on `pass`, `false`
only when no build/data input or private project clone moved; `null`
otherwise):

| Exit | Status | Codes | Caller action |
| ---: | --- | --- | --- |
| 0 | `pass` | `ok` | Continue. |
| 2 | `blocked` | `fork-point.not-recoverable`, `fork-point.repair-refused` | `fork-point.not-recoverable` (`rebased` false) changed nothing. Under `-Advance`, recover a stopped replay or a restore conflict in the session worktree or a private project clone, or a failed baseline write as its `message` directs, under `## Conflict resolution` below, and treat every other blocked result as exit 1. |
| 1 | `error` | `session.unresolved` | Return it as a blocker with its `message` as the reason. |

`-Advance` passes a private project clone that is not behind its upstream but
still holds commits the upstream has since dropped. They count as session
changes, so a landing would bring them back. This is accepted: after moving a
private project's branch back, check that each open session whose clone holds
the dropped commits has no unlanded work there, then run `git fetch` and
`git reset --hard '@{upstream}'` in that clone; `/reset-worktree` refuses it
until then.

A replay stashes staged, unstaged, and untracked work under a unique name, then
restores it with its index, leaving a failed restoration for manual resolution.
The stash is never dropped; the diagnostic identifies it by SHA and, where Git
commands finish what a rerun cannot, ends with them. The stash omits Git-ignored
files, and Git replaces or deletes one without notice where the incoming version
tracks a file at its path, under its path, or in place of a folder that contains
it. This loss is accepted, here and in the other scripts that move a session
worktree, private project clone, or primary checkout to a new commit (session
setup, claim, reset, and landing).

## Conflict resolution

Resolve hunk by hunk, tracing each side's intent to its originating commit or
Plan before choosing, and preserve both intents where they are compatible. Keep
the resolution to behavior one side already had; never invent new behavior in a
resolution. A conflict on an export-output path (a path in
`changes.exportOutputPaths` from
[`scripts.md#primary-movement-check`](../skills/finalize-changes/references/scripts.md#primary-movement-check),
or, under `-Advance`, a path whose `export-output` attribute is set) resolves to
the bytes at the replay target tip (`tips.livePrimary` or the tip the replay is
onto), except that a modify/delete conflict where the session deleted the path
keeps the session's deletion; that resolution counts as a meaning change. Any
other binary conflict, island textures included, aborts the rebase to return a
blocker. Abort the rebase only to return a blocker when the approved decisions
do not determine a valid resolution; otherwise resolve rather than abort.

Under `-Advance`, where those rules abort a stopped replay, use the abandon
commands `message` ends with. After a restore conflict, an untracked path the
replay target also added keeps the target's bytes. Report as `baseline` the
`Baseline` of `Get-AgentWorktreeSessionContext`
(`.agents/scripts/AgentWorktreeSession.psm1`) after the last repair run.
