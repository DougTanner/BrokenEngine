<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T23:40:12.274Z","dependsOn":[],"tier":3} -->
# Stop a paused landing from deleting another session's batch marker

## Context

A landing of several repositories writes the incomplete-batch marker
`worktree-landing-batch.lock` in the Git common directory. It says which session
and worktree own a batch that has not completely landed. A landing removes only
its own marker, but both landing scripts read the marker first and then delete
the file by its path. Nothing ensures that the file deleted is still the file
that was read.

Found by a plan review that read the code; it has not been observed in a run, so
there is no recorded setup that reproduces it. Line numbers are those of the
tree this Plan was added to.

Root cause, confirmed in source, in both scripts under
`.agents/skills/finalize-changes/scripts/`:

- `Invoke-FinalizeLanding.ps1`, `Complete-LandedState`: the marker is read at
  line 757, its session and worktree are compared at line 766, and it is deleted
  at line 768.
- `Invoke-FinalizePrivateProject.ps1`, `Remove-LandingBatchMarker`: the marker
  is read at line 339, compared at lines 348-353, and deleted at line 354. Its
  callers are lines 460 and 696, and line 594 through
  `Clear-BatchMarkerIfUnadvanced`.

The order that deletes another session's marker:

1. Run A of a session reads its own marker and pauses before the delete.
2. Run B of the same session and worktree continues under A's live lease. This
   is allowed: `Invoke-FinalizeLanding.ps1` accepts the lease at lines 255-275
   and 898-908 when it recovers a landing, and `Test-LiveLandingLease`
   (`Invoke-FinalizePrivateProject.ps1:154-169`) accepts it for the same owner
   token. The transient operation claim does not exclude B either, because
   `Register-WorktreeCliSession` allows two claims in one worktree
   (`.agents/scripts/WorktreeCliSessionExclusion.psm1:156-158`).
3. B removes the marker and releases the lease.
4. Another session claims the lease and creates its own marker
   (`Invoke-FinalizePrivateProject.ps1:566-588`).
5. A resumes and deletes that marker.

The other session's batch then has no marker. While its lease is live, other
sessions stay excluded. If its landing stops between two repositories and the
lease ends, nothing shows that the batch is incomplete:
`IsLandingOrBatchActive` (`Tools/WorktreeCli/PlanSchedulerClaims.cpp:149-192`)
lets other sessions claim Plans, `Assert-NoForeignBatchMarker`
(`Invoke-FinalizePrivateProject.ps1:282-332`) lets them land private projects,
and `/reset-worktree` no longer refuses in the session that owns the batch.

It takes two runs of one session at the same time, for example when a caller
starts a recovery while the first run is still alive.

## Design

The approach is open; see `## Unresolved decisions`. Whichever is chosen, both
scripts use one shared function in `.agents/scripts/FinalizeWorkflowCommon.psm1`
that checks the owner and removes the marker, because the two blocks are near
copies today. It takes the marker path, the session, the worktree, and the
optional owner token that `-RequireOwner` compares, and returns whether it
removed the marker and which projects the marker names. The landing script needs
those two values for its post-landing scripts.

## Unresolved decisions

How should the ownership check and the delete become one step?

- Option 1, a named mutex (recommended). Both scripts hold one mutex per
  repository from the read to the delete. While A holds it, B cannot remove the
  marker, and nobody can create a new one, because the marker is created only
  when no file exists (`FileMode::CreateNew`, line 572). So the file A deletes
  is the file A read. Windows frees the mutex when its process ends, and
  `Invoke-LedgerTransition`
  (`.agents/scripts/WorktreeCliSessionExclusion.psm1:98-132`) already shows the
  pattern, including an abandoned mutex. Cost: B waits for a paused A, so the
  wait needs a limit, after which B reports the marker as a residual. A marker
  deleted by hand in between stays uncovered.
- Option 2, delete through the open file. The script opens the marker without
  letting others delete it, reads it, and deletes it through the same handle. It
  needs no second lock and also covers a delete by hand. Cost: it needs a
  Windows API call from PowerShell, and the exact sharing and delete behavior
  must first be verified with `/verify-external-claims`.

Not recommended: refreshing the lease just before the delete. It only makes the
gap shorter, and a landing whose lease was lost after primary advanced would
leave its marker behind, although its batch is complete.

## Critical files

- `.agents/scripts/FinalizeWorkflowCommon.psm1`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizePrivateProject.ps1`

## In scope

- `FinalizeWorkflowCommon.psm1`: one new exported function that checks the
  marker's owner and removes the marker as one step, by the chosen option.
- `Invoke-FinalizeLanding.ps1`, `Complete-LandedState`: the marker block at its
  start calls that function.
- `Invoke-FinalizePrivateProject.ps1`, `Remove-LandingBatchMarker`: its read,
  comparison, and delete are replaced by a call to that function.

## Out of scope

- When each script removes the marker, and the marker's name and content.
- Creating the marker, `Assert-NoForeignBatchMarker`, and the other readers:
  WorktreeCli, `/next-plan`, and `/reset-worktree`.
- Which runs may continue under a live lease, and refusing a second run of the
  same session.
- Restoring a marker that was already deleted.

## Risk triggers and invariants

Tier 3: landing coordination that can block other sessions
(`.agents/references/risk-tiers.md` `### Risk tiers`).

- A landing never deletes a marker that names another session or worktree, also
  when the marker changes while the landing runs.
- The removal does not require a live lease or a lease refresh.
- A marker that cannot be removed is a residual and never fails a landing that
  is already on primary.
- A process that ends during the removal does not block later landings.
- No runtime, determinism, wire, or save exposure.

## Acceptance criteria

1. With run A paused between its read and its delete, run B of the same session
   and another session's new batch cannot lead to A deleting that session's
   marker. Checked once for each of the two scripts as run A.
2. When run A is ended while paused there, a later run of the same session
   removes the marker.
3. Without a second run, a mixed landing, a landing of only private projects,
   and a batch stopped before its first advance remove their own marker as
   before, and the post-landing scripts run as before.
4. A marker that names another session or worktree stays, and so does a marker
   with another owner token when `-RequireOwner` is given.
5. A marker file that another process holds open is reported as a residual, and
   the landing is still `landed`.

## Notes

- Run every check in a disposable repository, never on the real primary. The
  pause can be placed in the disposable copy of the scripts.
- Keep private project names and details out of the engine commit and this Plan.
