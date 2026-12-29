<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T21:52:32.756Z","dependsOn":[],"tier":1} -->
# Correct the claim reuse text about a saved sync range

## Context

`.agents/skills/next-plan/references/claim-results.md`
`### Reuse, dirty-worktree, fast-forward, and integrity` describes when a claim
run for the already held Plan returns `reused` early, without `sync` and without
the dirty-worktree and fast-forward gates. Its first paragraph gives one
condition besides the held claim: the engine and every private project clone are
current at their primary tips. It sends the run through the ordinary flow only
when one of them is off its tip, or when the early lookup is busy or unreadable.

The script has one more condition. In
`.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1` the early-reuse gate
(line 451, the `if` that ends in `Complete-Claim 0 'pass' 'reused'`) also
requires `-not $hasCarriedSync`. `$hasCarriedSync` is true when
`Temp/next-plan-partial-sync.json` holds a readable range (lines 444-446).
`Save-PartialSync` writes that file, and a run that ends after its fast-forward
without reaching a `Clear-PartialSync` call, for example with `scheduler.busy`
or `claim.failed`, leaves it for the next run.

So a rerun for the held Plan with every repository at its tip, but with a saved
range, does not return early. It runs the ordinary flow: it waits for a landing
lock, reports uncommitted paths as `retained`, and on success returns `reused`
with `sync`. The text says the same run returns early with neither field.

The script is right and the text is wrong. The exception is deliberate: it lets
the rerun report the changes the earlier run pulled in, through `sync` and its
`planChanged` and `buildInputsChanged` booleans.

The same omission reaches the first of the "Two exceptions" bullets in that
section. It calls the exempt run "That off-tip run", but the script grants the
exemption to any run whose early lookup reported the held claim
(`$exempt=($null -ne $pinnedPlan) -or ...`), so a run at its tips with a saved
range is exempt too.

## Design

Recommended: correct the text only, by rewriting the existing sentences instead
of adding a paragraph.

- In the first paragraph, add to the early-reuse condition that no earlier run
  left a saved sync range, and make the sentence that starts "If either is off
  its primary tip" cover a saved range as well.
- In the first exception bullet, replace "That off-tip run" with words that
  cover both causes, such as "That ordinary-flow run".

Describe the saved range in plain words. The file says it never describes script
internals, so leave out the file name and the variable name.

## Critical files

- `.agents/skills/next-plan/references/claim-results.md`

## In scope

- `### Reuse, dirty-worktree, fast-forward, and integrity`: the first paragraph
  (from "A bare or exact request for the Plan this session already holds"), and
  the opening words of the first bullet under "Two exceptions proceed".

## Out of scope

- Any change to `Invoke-NextPlanClaim.ps1`, including the early-reuse gate and
  when the saved range is written or deleted.
- The rest of `claim-results.md`, and the `/next-plan` skill body.

## Acceptance criteria

- The first paragraph states that a held-Plan run with every repository at its
  tip returns early only when no earlier run left a saved sync range, and that a
  saved range sends it through the ordinary flow, where `reused` can carry
  `sync`.
- The first exception bullet covers the held-Plan run at its tips with a saved
  range.
- Both statements match the early-reuse gate and the `$exempt` assignment in
  `Invoke-NextPlanClaim.ps1` as they stand when the edit is made.

## Notes

Tier 1 (`.agents/references/risk-tiers.md`): documentation only. It corrects the
description of unchanged script behavior and changes no agent step, script,
result format, or build input.
