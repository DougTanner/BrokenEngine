<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-01T15:16:26.602Z","dependsOn":[],"tier":3} -->
# Let a landing repair leftover Plan names and folders itself

## Context

A landing that has passed every review can still be refused for two leftovers
another session's landing caused. `Test-FinalizePlanDependencies`
(`.agents/scripts/FinalizeWorkflowCommon.psm1:964`) returns:

- `plans.outdated-dependency` (line 1006): a Plan would still name a Plan that
  was finished or moved in its `dependsOn`.
- `plans.support-orphan` (line 1018): a support folder would stay although its
  Plan is gone. Git merges a deleted Plan cleanly with a file the other side
  added to its folder.

The landing preparation already removes outdated names
(`Update-OutdatedDependencies` in
`.agents/scripts/Invoke-PlanSchedulerStateCheck.ps1`), so the first stop comes
only when primary moved after that preparation. Both landing scripts then end
with the `recovery` disposition (`Assert-LandingCandidateGates` in
`Invoke-FinalizeLanding.ps1:712`, and the refusal block after
`Test-FinalizePlanDependencies` in `Invoke-FinalizePrivateProject.ps1:523`). A
fresh worker rebases, makes the repair by the bullets in
`.agents/skills/finalize-changes/references/worker.md:310-321`, and the whole
preparation runs again.

Root cause: both leftovers have one mechanical repair, but the landing scripts
only detect them.

The user approved having the landing scripts make the repair and go on, as a
Plan of its own. The choices below on how to do that are the author's
recommendations.

## Design

1. **Compute the repair in one place.** Move the part of
   `Update-OutdatedDependencies` that computes a Plan's new `dependsOn` array
   and puts it into line 1 (with `Set-DependencyArray`) into
   `FinalizeWorkflowCommon.psm1`, so the preparation check and the landing
   scripts share it. Add a function there that takes a repository, a commit or
   tree, its outdated rows, and its orphaned folders, and returns a repaired
   tree built through a temporary index, as `New-HistoryOverlayTree` does. It
   moves no ref and touches no checkout. `Test-FinalizePlanDependencies` returns
   the rows and folders it found instead of only a message that names the first
   three.
2. **Engine landing.** Run the review-round check on the commit as it is today,
   then repair. Use the repaired tree as the source tree of the history overlay
   in `New-LandingHistoryCommit`, so the landing commit still has one parent and
   the confirmed metadata. `LandingCommit` itself stays the confirmed or rebased
   commit, so the retry after a lost compare-and-swap still compares an
   unrepaired patch in `Invoke-FinalizeVerifiedRebase`, and every restore still
   goes back to the confirmed commit.
3. **Private project landing.** Repair each pending project's `LandCommit` and
   put the clone's branch on the repaired commit, keeping the confirmed commit's
   message, author, and dates. Every failure path that calls
   `Restore-RebasedProjects` must restore a repaired clone too. An outdated row
   or an orphaned folder in the engine repository does not stop this script: the
   engine landing that follows in the same batch, under the same lock, repairs
   it.
4. **Recovery after a crash.** A repaired commit no longer has the confirmed
   patch, so three comparisons would reject it: `Find-LandedCommit` and
   `Test-RecoveredSessionHead` in `Invoke-FinalizeLanding.ps1`, and
   `Test-MatchesApprovedPatch` in `Invoke-FinalizePrivateProject.ps1`. Let them
   accept exactly two extra differences: a changed `dependsOn` array in line 1 of
   a Plan, and deleted files in a support folder whose Plan is absent from that
   commit. Any other different byte is still refused.
5. **Report.** Both results list the repaired Plans, with the dropped name and
   its new path when it moved, and every deleted support file. Each deleted file
   also becomes a residual that names a commit which still holds it, because
   `Documents/Plans/AGENTS.md` `## Plan files` asks the session to file any work
   in it that is not done as a new Plan.
6. **Documents.** `worker.md` `## Recovery`, `landing-recovery.md`, and
   `scripts.md` `### Landing and recovery` lose the repair steps the scripts now
   do and keep only the stop `## Unresolved decisions` leaves. The sentence in
   `Documents/Plans/AGENTS.md` `## Plan files` that allows only
   `Remove-PlanSupportFolder.ps1` to delete a support folder also names the
   landing scripts.

## Unresolved decisions

1. **An outdated name in a private project this landing does not change.** When
   an engine Plan is finished, a private project's Plan may still name it. The
   preparation repairs that in the session's clone and adds the project to the
   landing. When the name appears only after the preparation, the landing script
   would need a new commit in a repository the session may not have cloned and
   the user has not confirmed a landing for.
   - Option 1: keep `plans.outdated-dependency` for this case only. The current
     recovery handles it. It is simple and rare, but it is still a stop.
   - Option 2: the landing script also makes a commit of its own in that
     project's primary checkout. No stop is left, but the batch marker, the
     restore paths, and the crash recovery must then cover a repository that was
     not in the batch.
   - Option 3: land with the old name in place for this case. The scheduler
     already treats a missing prerequisite as done, so only the wait for a Plan
     that was moved is lost, until a landing that changes the project repairs the
     name.
   - Recommendation: Option 1.

## Critical files

- `.agents/scripts/FinalizeWorkflowCommon.psm1`
- `.agents/scripts/Invoke-PlanSchedulerStateCheck.ps1`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizePrivateProject.ps1`
- `.agents/skills/finalize-changes/references/worker.md`
- `.agents/skills/finalize-changes/references/landing-recovery.md`
- `.agents/skills/finalize-changes/references/scripts.md`
- `Documents/Plans/AGENTS.md`

## In scope

- `FinalizeWorkflowCommon.psm1`: `Test-FinalizePlanDependencies`, the shared
  repair functions of `## Design` item 1, and the comparison of item 4.
- `Invoke-PlanSchedulerStateCheck.ps1`: `Set-DependencyArray` and
  `Update-OutdatedDependencies`, only to call the shared computation.
- `Invoke-FinalizeLanding.ps1`: `Assert-LandingCandidateGates`,
  `New-LandingHistoryCommit`, `New-HistoryOverlayTree`, `Find-LandedCommit`,
  `Test-RecoveredSessionHead`, and the result fields of item 5.
- `Invoke-FinalizePrivateProject.ps1`: the check block around
  `Test-FinalizePlanDependencies`, `Restore-RebasedProjects` and the list it
  works on, `Test-MatchesApprovedPatch`, and the result fields of item 5.
- The document passages `## Design` item 6 names.

## Out of scope

- Refusing or delaying a landing because its files overlap another Plan.
- Every other refusal: review rounds, rebase conflicts, deferral paths, locks,
  receipts, and the layout rules of `Get-AgentPlansLayoutViolation`.
- What counts as outdated or orphaned. `Get-FinalizePlanDependencyState` keeps
  its rules, and a name that never landed is still left alone.
- The preparation check's behavior and result, `Tools/WorktreeCli/`, and the Plan
  metadata format.
- Landings on shared branches.
- New unit tests.

## Acceptance criteria

Use small scratch repositories below `Temp/` with their own `LOCALAPPDATA`, so
no check touches the real primary, its lock, or a real claim.

- Engine, outdated name: a session is prepared, then a peer's landing deletes a
  Plan that another Plan names. The first run of the landing script returns
  `landed`. The landed commit drops the name, changes no other byte of that
  Plan, has one parent, and keeps the confirmed message, author, and dates. The
  result lists the repair.
- The same with a moved Plan: the name becomes the new path, and the array is
  unique and ordinal-sorted.
- Support folder, both orders (the peer deletes the Plan, or this landing deletes
  it while the peer added a file): `landed` in one run, the folder is gone, and a
  residual names the deleted file and a commit from which `git show` prints it.
- The first two cases again in a private project repository. In a batch of a
  private project and the engine, an outdated engine Plan does not stop
  `Invoke-FinalizePrivateProject.ps1 -Land`, and the engine landing repairs it.
- Crash: after a repaired landing moved the primary ref but not the checkouts, a
  second run with the same arguments reports `landed` with the same commit. A
  commit that also differs in one other byte is not accepted as that landing.
- A landing refused for another reason after the repair was computed leaves the
  session branch, each clone, and primary where they were.
- A landing with neither leftover lands the same tree as before this change.

## Notes

Tier 3 (`.agents/references/risk-tiers.md`): the change decides which bytes reach
primary beyond the ones confirmed and how a crashed landing is recognized, under
the landing lock every session shares, and it spans the engine repository and the
private project repositories.

Invariants:

- Only the two repairs may differ from the confirmed patch.
- Primary moves only by compare-and-swap under a live lease.
- A failed landing restores the confirmed state or keeps the lock.

No game code, determinism, save, replay, or network protocol is touched, and no
build is needed.
