<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T22:31:02.026Z","dependsOn":[],"tier":3} -->
# Clear the batch marker when landing cleanup is incomplete

## Context

A landing that includes a private project writes the incomplete-batch marker
`worktree-landing-batch.lock` in the Git common directory
(`.agents/skills/finalize-changes/scripts/Invoke-FinalizePrivateProject.ps1:555-588`).
When an engine commit lands with the project, only
`Invoke-FinalizeLanding.ps1` removes the marker. If another worktree stays in a
Git operation for the whole cleanup wait, the landing ends as
`cleanup.incomplete` and the marker stays, although every repository of the
batch has landed.

Found by reading the code while adding the optional post-landing script for
private projects; it has not been observed in a run, so there is no recorded
setup that reproduces it. The gap is older than that change: the same early
return is in the script at engine commit 049147300, lines 287-290. Other line
numbers below are those of the tree this Plan was added to.

Root cause, confirmed in source:

- `Release-LandingLockIfSafe` in
  `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1` calls
  `Test-FinalizeAllWorktreesClear` and returns at lines 297-300 when a worktree
  is not clear. The marker removal is after that return, at lines 303-330.
- The documented next step for `cleanup.incomplete`
  (`.agents/skills/finalize-changes/references/scripts.md`
  `### Landing and recovery`) is
  `Invoke-FinalizeLockClaim.ps1 -Release`, whose release branch (lines 53-77)
  releases the lease and never touches the marker.

While the marker remains, even after the lease is released:

- `IsLandingOrBatchActive` (`Tools/WorktreeCli/PlanSchedulerClaims.cpp:149-158`)
  reports an active landing, so `plan claim-next` answers `landing-in-progress`
  in every session of the repository
  (`Tools/WorktreeCli/PlanScheduler.cpp:671-673`), and `/next-plan` stops with
  `claim.landing-in-progress` and asks the user to inspect the marker
  (`.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1:325-328`).
- `Assert-NoForeignBatchMarker` (`Invoke-FinalizePrivateProject.ps1:282-332`)
  blocks every other session's private project landing.
- `/reset-worktree` refuses in the session that owns the marker
  (`.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1:43-45`).

## Design

These are the author's recommendations.

1. In `Release-LandingLockIfSafe`, remove the session's own marker before the
   `Test-FinalizeAllWorktreesClear` call instead of after it. Keep the existing
   conditions: `$result.status` is `landed`, `Refresh-LandingOwner` has just
   proven the lease, and the marker's session and worktree match. The marker
   says that a batch is incomplete, and at that point the batch is complete.
   Whether other worktrees are clear decides only whether the lease may be
   released.
2. A failed owner refresh or marker removal in the moved block adds a residual,
   as now, and the function continues to the worktree check. Keep the second
   `Refresh-LandingOwner` before the lease release, because the wait between
   the two can be long.
3. In the `cleanup.incomplete` paragraph of `scripts.md`, say that a skipped
   post-landing script (`.agents/skills/finalize-changes/references/worker.md`
   `## Steps` step 13) is retried only once the lease is released and the marker
   is gone. After this fix the marker is normally gone already; it can remain
   only when a residual reports that its removal failed.

Teaching `Invoke-FinalizeLockClaim.ps1 -Release` to remove the marker is not
recommended: it also releases leases of batches that stopped halfway, whose
marker must stay.

## Critical files

- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`
- `.agents/skills/finalize-changes/references/scripts.md`
- `.agents/skills/finalize-changes/references/worker.md`

## In scope

- `Invoke-FinalizeLanding.ps1`: `Release-LandingLockIfSafe`, the order of the
  marker removal and the worktree check.
- `scripts.md` `### Landing and recovery`: the `cleanup.incomplete` paragraph.
- `worker.md` `## Steps` step 13: only if the retry condition cannot be stated
  in `scripts.md` alone.

## Out of scope

- `Invoke-FinalizeLockClaim.ps1`, `Invoke-FinalizePrivateProject.ps1`,
  `/reset-worktree`, `/next-plan`, and WorktreeCli.
- When the landing lease may be released, and the length of the cleanup wait.
- Running post-landing scripts on a `cleanup.incomplete` result, and deleting
  the review-round chain on one.
- Clearing a marker left by a landing that ran before this fix.

## Risk triggers and invariants

Tier 3: landing coordination that can block other sessions.

- The marker of a batch in which any repository has not landed stays.
- A marker that names another session or worktree is never removed.
- The marker is removed only while this landing's lease is proven live and
  owned.
- The lease is still retained while any registered worktree is in a Git
  operation, and the result is still blocked `cleanup.incomplete`.
- No runtime, determinism, wire, or save exposure.

## Acceptance criteria

1. In a landing of an engine commit with a private project, with another
   worktree in a Git operation through the whole cleanup wait, the result is
   `cleanup.incomplete`, the lease is retained, and the marker is gone.
2. After that worktree is clear and `Invoke-FinalizeLockClaim.ps1 -Release` has
   passed, `plan claim-next` no longer answers `landing-in-progress`, and
   `/reset-worktree` in the landed session no longer refuses because of the
   marker.
3. A landing that fails before it is `landed` leaves the marker in place.
4. A landing with all worktrees clear removes the marker, releases the lease,
   and runs the post-landing scripts as before.

## Notes

- Check criteria 1 to 3 in a disposable clone, never on the real primary.
- Keep private project names and details out of the engine commit and this Plan.
