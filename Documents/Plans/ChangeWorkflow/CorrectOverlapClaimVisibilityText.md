<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-01T15:22:24.785Z","dependsOn":[],"tier":1} -->
# Correct which claims the Plan overlap check compares

## Context

A `/next-plan` claim without `-Plan` passes over an eligible Plan that overlaps
a Plan another session holds. The last sentence of the first paragraph of
`.agents/skills/next-plan/references/claim-results.md`
`## Reading the queue listing` (lines 133-135) says which claims that check
sees:

> It compares only claims this listing shows, so none on a Plan the session's
> tree lacks, such as one only on a shared branch.

In that paragraph "this listing" is the output of `Get-NextPlanList.ps1`, which
the same paragraph calls a bounded projection. That is the wrong boundary:

- `.agents/skills/next-plan/scripts/Get-NextPlanList.ps1:28-29` drops every row
  with an `agentCliMismatch` and keeps only the first `-Top` of the rest.
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1` does not use that
  output. `Get-PlanListing` (lines 190-195) runs WorktreeCli `plan list` itself,
  and `Get-OtherHeldPlans` (lines 205-210) reads every row of it that carries
  another session's `claim`.
- `RunList` in `Tools/WorktreeCli/PlanScheduler.cpp` (lines 466-476) writes
  `claim` on every row with a live claim, including a row it also marks with
  `agentCliMismatch`.

So a claim on a Plan locked to another agent CLI, or on a Plan past the `-Top`
cut, can still make the claim run pass over an overlapping Plan, while the text
says it cannot. The rest of the sentence is right: `plan list` takes its rows
from the session's tree, so a Plan that tree lacks has no row.

The script is right and the text is wrong. This was found in review of the
change that added the overlap check, and deferred as a separable correction of
wording. No acceptance criterion of that change depends on it.

## Design

Recommended: rewrite that one sentence so it names WorktreeCli's `plan list` as
the boundary, and add no other text. A wording that keeps the word count:

> It compares only claims WorktreeCli `plan list` shows, so none on a Plan the
> session's tree lacks, like one only on a shared branch.

Then rewrap that paragraph only.

## Critical files

- `.agents/skills/next-plan/references/claim-results.md`

## In scope

- `## Reading the queue listing`: the last sentence of the first paragraph,
  which starts "It compares only claims".

## Out of scope

- The overlap check and its cutoff in `Invoke-NextPlanClaim.ps1`, which are
  correct as they are.
- What `Get-NextPlanList.ps1` hides or cuts, and WorktreeCli `plan list`.
- The rest of `claim-results.md`, and the `/next-plan` skill body.

## Acceptance criteria

- The sentence names WorktreeCli's `plan list`, not the bounded listing, as what
  limits the claims the check compares, and still says that a claim on a Plan
  the session's tree lacks is not compared.
- It matches `Get-PlanListing` and `Get-OtherHeldPlans` as they stand when the
  edit is made.
- The paragraph has no more words than before the edit (root `AGENTS.md`
  `Instruction changes`).

## Notes

Tier 1 (`.agents/references/risk-tiers.md`): documentation only. It corrects the
description of unchanged script behavior with no net text added, and changes no
agent step, script, result format, or build input.
