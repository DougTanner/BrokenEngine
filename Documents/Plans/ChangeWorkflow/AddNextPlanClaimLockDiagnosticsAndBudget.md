<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:38:11.816Z","dependsOn":[],"tier":2} -->
# Add landing-lock diagnostics and wall-clock budget to `Invoke-NextPlanClaim.ps1`

## Context

Two workflow incidents against `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`
expose blind spots when a claim waits on the repository landing lock or runs
long:

- A bare `Invoke-NextPlanClaim.ps1` call with the documented 600000 ms host
  timeout (`.agents/skills/next-plan/SKILL.md:64-65`) ran ~681 s and moved to
  the background before returning `code: ok`, `nextAction: prepare`, even
  though `$landingWaitBudgetMs` is `300000`, with no phase attribution showing
  whether landing wait, sync, or private-clone fetch consumed the extra time
  (2026-12-07).
- Five `-Plan` refresh calls hit `claim.landing-in-progress` (`retry-later`)
  after full 300000 ms waits while omitting both the polled `--repo` lock key
  and the live lease expiry, causing a manual `lock status` probe on the
  checkout-root key to read `held: false` and forcing a locator trace and an
  extra user round (2026-12-07).

Current source confirms both root causes:

- `Invoke-NextPlanClaim.ps1:147-150,177-180,188-192` emit
  `claim.landing-in-progress` without the polled lock key
  (`$Context.CommonDirectory`) or the live lease holder and expiry
  (`$lockState.ExpiresAt`, `$lockState.Status.owner`, `session`, `worktree`),
  even though `Get-FinalizeLandingLockState`
  (`.agents/scripts/FinalizeWorkflowCommon.psm1:333,348-356`) already returns
  them and `Wait-ForLandingLockClear` reads `$lockState.ExpiresAt` at
  `Invoke-NextPlanClaim.ps1:194-197`.
- `Invoke-NextPlanClaim.ps1:261-263` starts `$landingWaitClock` only after
  `Get-NextPlanContext` (`:242`), `Get-NextPlanClaimStatus` (`:250`), and
  `Get-PrivateProjectStates` `git fetch` (`:256`), and subsequent `WorktreeCli`
  and `git` calls are neither tracked by phase nor bounded by a single total
  wall-clock budget below 600000 ms.

## Design

Recommended approach:

1. In `Invoke-NextPlanClaim.ps1`:
   - Start one script-level `[Diagnostics.Stopwatch]` at entry and record
     per-phase elapsed milliseconds (context/precheck, private-fetch,
     landing-wait, sync, validate, claim-next).
   - Bound `Wait-ForLandingLockClear` by the smaller of `$landingWaitBudgetMs`
     and remaining script wall-clock budget (keeping total wait comfortably
     below the 600000 ms host timeout), and emit phase timings on
     `claim.landing-in-progress` (and slow runs) so backgrounded or timed-out
     claims identify the slow phase directly.
   - Populate `claim.landing-in-progress` output with the polled lock key
     (`$Context.CommonDirectory`), wait cause (`live`, `guard-contention`, or
     `incomplete-batch-marker`), and when `live`, the lease `owner`, `session`,
     `worktree`, and `expiresAt` from `$lockState`.
2. In `.agents/skills/next-plan/references/claim-results.md` and
   `.agents/skills/next-plan/SKILL.md`:
   - Document the new `claim.landing-in-progress` diagnostic fields and
     wall-clock budget behavior concisely, keeping `SKILL.md:64-65` aligned.

Rationale: surfacing fields already returned by `Get-FinalizeLandingLockState`
and timing existing phases removes diagnostic blind spots without changing lock
ownership or WorktreeCli contracts.

## Critical files

- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`
- `.agents/skills/next-plan/references/claim-results.md`
- `.agents/skills/next-plan/SKILL.md`

## In scope

- Adding entry-to-exit wall-clock budget enforcement and per-phase timing
  recording in `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`.
- Adding polled lock key (`$Context.CommonDirectory`), wait cause, and live
  lease holder/expiry fields to `claim.landing-in-progress` results in
  `Invoke-NextPlanClaim.ps1`.
- Updating `.agents/skills/next-plan/references/claim-results.md` and
  `.agents/skills/next-plan/SKILL.md` to match the emitted result fields and
  wait budget.

## Out of scope

- Modifying `WorktreeCli.exe` lock acquisition, lease lifetime, or
  `FinalizeWorkflowCommon.psm1` lock-file semantics.
- Changing landing-lock retry behavior in `/finalize-changes`.

## Risk tier and invariants

- **Tier 2** (scoped tool behavior and instruction edits changing agent
  behavior, per `.agents/references/risk-tiers.md`).
- Invariants: no change to landing-lock ownership or exclusion rules; existing
  `claim.landing-in-progress` exit code (`2`), `status` (`blocked`), and
  `nextAction` (`retry-later` vs `stop-report-to-user` on orphaned batch
  marker) remain unchanged; no machine-local claim inspection added.

## Acceptance criteria

- A simulated `claim.landing-in-progress` result from `Invoke-NextPlanClaim.ps1`
  reports the polled `--repo` lock key, wait cause, phase timings, and (when a
  live lease is present) the holder and `expiresAt` from
  `Get-FinalizeLandingLockState`.
- Wait-budget exhaustion accounts for pre-wait elapsed time from the
  script-entry stopwatch rather than starting a fresh 300000 ms clock after
  initial fetches.
- The static-checks runner (`Invoke-StaticChecks.ps1`) reports every triggered
  row passing.

## Notes

- Pre-existing workflow friction consolidated from audited `WorkflowIncidents.md`
  entries for `Invoke-NextPlanClaim.ps1`.
