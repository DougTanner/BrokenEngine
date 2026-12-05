<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-02T21:56:42.403Z","dependsOn":[],"tier":2} -->
# Revalidate unchanged mapped deferral Plans on landing retry and recovery

## Context

`/finalize-changes` permits a deferred acceptance criterion or a filed review
finding to map to an existing unchanged tracked Plan verified as a regular file
(`100644`/`100755`) in the owning repository during preparation
(`.agents/skills/finalize-changes/references/landing-acceptance-table.md:88-99,103-106`,
`.agents/skills/create-follow-up-plans/references/worker.md:24-30`). Three
post-preparation paths can rebase onto an upstream (or advance while an
out-of-set owning repository's primary tip moves) that deleted or replaced an
unchanged mapped Plan without re-verifying that the mapped path is still a
regular-file tree entry (`100644` or `100755`) in the owning repository:

1. **Engine post-confirmation rebase retry**:
   `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1:974-1005`
   performs at most one internal `Invoke-FinalizeVerifiedRebase` onto a newly
   advanced primary tip and retries `Invoke-LandingAdvanceAttempt`. That retry
   rechecks patch identity (`Invoke-FinalizeVerifiedRebase`), generated-history
   isolation (`Assert-NoHistorySourceChanges`), and review-round coverage
   (`Assert-LandingReviewRoundCoverage`, lines 739-755), without checking
   whether unchanged mapped engine Plans remain regular files in
   `$script:LandingCommit` (or, on engine-only landings where
   `Invoke-FinalizePrivateProject.ps1` does not run, whether unchanged mapped
   private Plans remain regular files at their owning primary tip).
2. **Private-project rebase before batch advance**:
   `.agents/skills/finalize-changes/scripts/Invoke-FinalizePrivateProject.ps1:440-470,489-496,551-586`
   rebases pending private-project clones onto moved upstreams via
   `Invoke-FinalizeVerifiedRebase`, checks combined review-round coverage
   (`Test-ReviewRoundCoverage`), and advances each primary checkout, without
   checking whether unchanged mapped private-project Plans remain regular files
   in each owning project's final candidate (`$entry.LandCommit` or primary tip
   when outside the batch), or, on private-only landings where
   `Invoke-FinalizeLanding.ps1` does not run, whether unchanged mapped engine
   Plans remain regular files at engine primary tip.
3. **Clean overlap recovery**:
   `.agents/skills/finalize-changes/references/worker.md:366-376` re-runs only
   changed-region acceptance rows after a clean overlap rebase once the full
   table exists, leaving unchanged mapped deferral Plan rows with stale
   pre-rebase evidence if primary deleted or replaced the mapped Plan before
   the rebase.

These gaps were identified as `High` findings during `/coherence-review` and
`/external-skill-creator` validation of `.agents/skills/finalize-changes` and
deferred outside the active review-loop diagnosis wrap-up change because the
landing scripts and overlap-recovery refresh were outside that change's scope.

## Design

Recommended approach (author recommendation; rationale: reuses the existing
optional-array parameter and pre-advance guard patterns in both landing scripts
without altering lock leases, rebase retry counts, batch-marker protocols, or
review-round coverage semantics):

1. In `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`:
   - Add an optional `[string[]] $MappedDeferralPlanPaths` parameter alongside
     `-SavePlanPaths` (line 27) accepting engine-relative Plan paths
     (`Documents/Plans/...`) and, when no private-project landing runs,
     `Projects/<Project>/Documents/Plans/...` paths whose owning repository is
     outside the landing set.
   - Add a pre-advance guard helper (invoked inside
     `Invoke-LandingAdvanceAttempt` alongside
     `Assert-LandingReviewRoundCoverage`, so both the initial advance and the
     post-rebase retry run it) that verifies every supplied path is a regular
     file by checking `git ls-tree <rev> -- <path>` reports mode `100644` or
     `100755` (excluding symlinks `120000`, trees, and gitlinks): against
     `$script:LandingCommit` for engine paths, and against `<Project>`'s
     primary checkout tip for out-of-set private paths.
   - If any supplied path is absent or not mode `100644`/`100755`, restore the
     session branch to `$ApprovedSessionCommit` when
     `$script:LandingCommit -cne $ApprovedSessionCommit` (matching
     `Assert-LandingReviewRoundCoverage` at lines 750-753) and throw a
     structured landing refusal (`recovery` disposition) naming the missing
     Plan path.
2. In `.agents/skills/finalize-changes/scripts/Invoke-FinalizePrivateProject.ps1`:
   - Add an optional `[string[]] $MappedDeferralPlanPaths` parameter to the
     `Land` parameter set alongside `-SavePlanPaths` (line 24) accepting
     `Projects/<Project>/Documents/Plans/...` paths and, on private-only
     landings where `Invoke-FinalizeLanding.ps1` does not run, engine
     `Documents/Plans/...` paths.
   - After the private-project rebase loop (lines 440-470) and alongside
     `Test-ReviewRoundCoverage` (line 489), before creating the batch marker or
     advancing any primary checkout (lines 510-586), verify each supplied path
     via `git ls-tree <rev> -- <repo-relative-path>` reporting mode `100644` or
     `100755` in its owning repository (`$entry.LandCommit` in `$entry.Root`
     when `<Project>` is in the batch, `<Project>`'s primary tip when
     `<Project>` is outside the batch, or engine primary tip for engine paths
     on private-only landings).
   - If any supplied path is absent or not mode `100644`/`100755`, restore
     every rebased project clone via `Restore-RebasedProjects $rebasedEntries`
     (matching lines 490-496) and exit via `Complete-FinalizePrivateProject`
     with a structured landing refusal (`recovery` disposition) naming the
     missing Plan path.
3. In `.agents/skills/finalize-changes/references/scripts.md`:
   - Document the optional `-MappedDeferralPlanPaths` parameter on both
     `Invoke-FinalizeLanding.ps1` and `Invoke-FinalizePrivateProject.ps1 -Land`
     in `## Invocation` (using the root `AGENTS.md` `-Command "& '...'"` array
     form for multiple paths, matching `-SavePlanPaths`), the routing split
     (including passing out-of-set mappings to whichever landing script runs on
     single-side landings), and the refusal code in `## Contracts`.
4. In `.agents/skills/finalize-changes/references/worker.md` and
   `.agents/skills/finalize-changes/references/landing-acceptance-table.md`:
   - Route mapped deferral Plan paths to their owning repo's landing script
     when that script runs, and pass any mapping whose owning repo is outside
     the landing set to the running landing script (private mappings to
     `Invoke-FinalizeLanding.ps1` on engine-only landings; engine mappings to
     `Invoke-FinalizePrivateProject.ps1 -Land` on private-only landings),
     treating a missing-Plan refusal from either script as a blocked deferral
     requiring recovery before landing.
   - In `worker.md` (`## Recovery`, clean overlap recovery at lines 366-376),
     require rechecking every mapped deferral Plan (changed or unchanged) via
     `git ls-tree <rev> -- <path>` (mode `100644` or `100755`) in its owning
     repository against the refreshed candidate (or primary tip when that repo
     is outside the landing set) before reusing the acceptance table, blocking
     if any mapped Plan is missing or not a regular file.
   - In `landing-acceptance-table.md`, document regular-file (`100644`/`100755`)
     revalidation of unchanged mapped Plans on engine rebase retry,
     private-project rebase, single-side out-of-set landings, and clean overlap
     recovery.

## Critical files

- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizePrivateProject.ps1`
- `.agents/skills/finalize-changes/references/scripts.md`
- `.agents/skills/finalize-changes/references/worker.md`
- `.agents/skills/finalize-changes/references/landing-acceptance-table.md`

## In scope

- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`
  (optional `-MappedDeferralPlanPaths` parameter, pre-advance `git ls-tree`
  regular-file `100644`/`100755` check on initial and rebased engine attempts
  plus out-of-set private primary tips on engine-only landings, branch
  restoration, and structured refusal)
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizePrivateProject.ps1`
  (optional `Land`-set `-MappedDeferralPlanPaths` parameter, pre-advance
  `git ls-tree` regular-file `100644`/`100755` check against each private
  project's candidate commit or primary tip plus engine primary tip on
  private-only landings, `Restore-RebasedProjects` rollback, and structured
  refusal)
- `.agents/skills/finalize-changes/references/scripts.md` (invocation, routing,
  and contract documentation for the new parameter and refusal code)
- `.agents/skills/finalize-changes/references/worker.md` (routing mapped Plan
  paths to their owning or running landing script, routing refusals into
  recovery, and rechecking every mapped Plan as a regular file during clean
  overlap recovery before reusing the acceptance table)
- `.agents/skills/finalize-changes/references/landing-acceptance-table.md`
  (noting regular-file revalidation of unchanged mapped Plans across engine
  retry, private-project rebase, single-side out-of-set landings, and clean
  overlap recovery)

## Out of scope

- Changing the single-retry rebase limit, lock lease duration, batch-marker
  protocol, or `Test-ReviewRoundCoverage` logic
- Parsing or validating Plan file contents or WorktreeCli scheduler state
  inside `Invoke-FinalizeLanding.ps1` or `Invoke-FinalizePrivateProject.ps1`
  beyond verifying each mapped Plan path resolves to a regular-file tree entry
  (`100644`/`100755`) in its owning repository's candidate or primary tip
- Any C++, GLSL, shader, or build-system files

## Acceptance criteria

- In a temporary Git worktree fixture where primary deletes an unchanged mapped
  engine Plan (or replaces it with a directory or mode-`120000` symlink) after
  approval preparation, `Invoke-FinalizeLanding.ps1 -MappedDeferralPlanPaths`
  refuses the post-rebase advance with the documented refusal code (`recovery`
  disposition), restores the session branch to `$ApprovedSessionCommit`, and
  leaves primary at its prior tip; when the mapped Plan remains a regular file
  (`100644`/`100755`) in the rebased candidate tree, it advances primary
  normally.
- In a temporary private-project Git fixture where upstream deletes an
  unchanged mapped private Plan (or replaces it with a directory or symlink)
  before private-project landing rebases,
  `Invoke-FinalizePrivateProject.ps1 -Land` with `-MappedDeferralPlanPaths`
  refuses the batch before any primary advance with the documented refusal code
  (`recovery` disposition), restores any rebased clones via
  `Restore-RebasedProjects`, and leaves every primary checkout at its prior
  tip; when the mapped Plan remains a regular file in the project's rebased
  `$entry.LandCommit`, the batch advances normally.
- In a temporary cross-repo fixture covering single-side landings whose mapped
  Plan's owning repo is outside the landing set (an engine-only landing with a
  mapped private Plan, and a private-only landing with a mapped engine Plan),
  deleting or replacing the mapped Plan with a symlink at the out-of-set
  owning primary tip causes the running landing script to refuse the advance
  with rollback; when the regular file remains at that primary tip, the advance
  succeeds.
- `.agents/skills/finalize-changes/references/worker.md` (`## Recovery`)
  requires rechecking every mapped deferral Plan via
  `git ls-tree <rev> -- <path>` (mode `100644`/`100755`) in its owning
  repository against the refreshed candidate (or primary tip when outside the
  landing set) during clean overlap recovery before reusing the acceptance
  table.
- `Invoke-StaticChecks.ps1` passes (`validate-skill`, `line-length`,
  `markdown-links`, `file-hygiene`, `session-context`) and
  `/external-skill-creator` validate mode passes on
  `.agents/skills/finalize-changes`.

## Notes

- Change Workflow tier: Tier 2 — scoped behavior change to `/finalize-changes`
  landing scripts and recovery documentation (adds pre-advance regular-file
  revalidation of unchanged mapped deferral Plans for engine retries,
  private-project rebases, single-side out-of-set landings, and clean overlap
  recovery without touching Tier-3 invariants, build/bootstrap coordination, or
  cross-subsystem surfaces).
- No C++, GLSL, determinism/CRC, serialization, wire, replay, affinity,
  threading, allocation, or live-harness exposure.
