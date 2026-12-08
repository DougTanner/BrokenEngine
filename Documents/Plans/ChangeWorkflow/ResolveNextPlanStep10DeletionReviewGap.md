<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:38:15.946Z","dependsOn":[],"tier":2} -->
# Resolve step-10 `Complete-NextPlan.ps1` deletion review-round gap before `/finalize-changes`

## Context

After the last review round passes, `/next-plan` step 10 runs
`.agents/skills/next-plan/scripts/Complete-NextPlan.ps1`, which deletes the
claimed Plan and its support folder in the working tree and returns
`nextAction: finalize-changes` (`Complete-NextPlan.ps1:41-44`). On 2026-12-06,
`Invoke-FinalizeLanding.ps1` blocked landing with
`inventory.review-round-unfinished` after `Complete-NextPlan.ps1` deleted the
claimed Plan past round 1, even though `/finalize-changes` preparation's
`-Landing` inventory had reported the round check passed, forcing a recovery
rebase and a second review round.

Current source confirms the gap:

- `.agents/scripts/SessionChangeInventory.psm1:279` classifies only non-binary
  support-folder files as `plan`, so deleted binary files under
  `Documents/Plans/<Area>/<Name>/` fall through to `binary` (`:295`), which is
  in `$script:CoherenceReviewClasses` (`:32`), and `Test-ReviewExemptEntry`
  (`:324-327`) exempts only modified `RefactorCandidates.md` and
  `WorkflowIncidents.md`.
- `.agents/skills/next-plan/references/claim-results.md:204-207` notes that
  deleted binary support files still owe a review round, yet neither
  `.agents/skills/next-plan/SKILL.md:155-169` nor
  `.agents/skills/next-plan/references/run-checkpoint.md:34-37` routes step-10
  worktree deletions to `Get-ChangeWorkflowSteps.ps1` before `/finalize-changes`
  preparation.
- Preparation's `-Landing -Head <tip>` checks the committed tip rather than the
  uncommitted step-10 worktree deletions, so the missing review round surfaces
  only at `Invoke-FinalizeLanding.ps1`.

## Design

Recommended approach (choose one cohesive fix during implementation; option A
is recommended as the simpler, root-cause removal):

- **Option A (recommended)**: Exempt mechanical `Complete-NextPlan.ps1`
  deletions of the completed Plan and its support folder (including binary
  support files) in `.agents/scripts/SessionChangeInventory.psm1`
  (`Get-PathClass` / `Test-ReviewExemptEntry`), and align
  `.agents/skills/next-plan/references/claim-results.md:204-207` and
  `.agents/skills/finalize-changes/references/landing-acceptance-table.md`
  `## Acceptance table` so no post-step-10 review round is owed for mechanical
  support-folder removal.
- **Option B**: Keep deleted binary support files review-owed and update
  `.agents/skills/next-plan/SKILL.md:155-169` and
  `.agents/skills/next-plan/references/run-checkpoint.md:34-37` to run
  `Get-ChangeWorkflowSteps.ps1` whenever `Complete-NextPlan.ps1` deletes
  non-exempt files before `/finalize-changes` preparation.

Rationale for Option A: `Remove-PlanSupportFolder.ps1` mechanically deletes
only the completed Plan's own support folder; requiring an extra coherence
review round solely because a completed Plan had a binary support file adds
landing friction without catching defects.

## Critical files

- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/references/claim-results.md`
- `.agents/skills/next-plan/references/run-checkpoint.md`
- `.agents/skills/finalize-changes/references/landing-acceptance-table.md`

## In scope

- Resolving the post-step-10 deletion review-round gap in
  `SessionChangeInventory.psm1` and/or `/next-plan` step-10 routing so
  `Invoke-FinalizeLanding.ps1` never fails unexpectedly with
  `inventory.review-round-unfinished` after a passing step-10
  `Complete-NextPlan.ps1`.
- Updating the matching review-exemption or routing prose in
  `next-plan/SKILL.md`, `claim-results.md`, `run-checkpoint.md`, and
  `landing-acceptance-table.md`.
- Updating any affected review-round scenario assertions in
  `.agents/scripts/ReviewRoundScenarios/`.

## Out of scope

- Changing `WorktreeCli` `plan complete` or `Remove-PlanSupportFolder.ps1`
  deletion scope.
- Relaxing review-round enforcement for non-Plan binary deletions or other
  unreviewed session edits.

## Risk tier and invariants

- **Tier 2** (scoped tool behavior and instruction edits changing agent
  behavior, per `.agents/references/risk-tiers.md`).
- Invariants: non-Plan binary additions, modifications, and deletions remain
  review-owed; Plan additions and edits remain review-owed; landing still
  refuses any unreviewed non-exempt change.

## Acceptance criteria

- Completing a Plan whose support folder contains a binary file via
  `Complete-NextPlan.ps1` after the final review round does not fail at
  `Invoke-FinalizeLanding.ps1` with `inventory.review-round-unfinished`.
- Non-Plan binary file deletions still trigger `/coherence-review` and fail
  landing if unreviewed.
- The static-checks runner (`Invoke-StaticChecks.ps1`, including
  `review-round-scenarios`) reports every triggered row passing.

## Notes

- Pre-existing high-impact landing blocker from audited `WorkflowIncidents.md`
  entry for `.agents/skills/next-plan` step 10.
