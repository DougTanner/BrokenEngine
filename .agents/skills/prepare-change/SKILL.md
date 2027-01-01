---
name: prepare-change
description: >-
  Prepare a change before Plan review: gather risk-tier evidence and draft the
  plan or resolved claimed-Plan snapshot with its execution card. Use for
  Change Workflow Approve and classify / Prepare and explore alternatives
  `planner` preparation (omit `mode:`), and `/next-plan` step 4 claimed-Plan
  preparation (`mode: claimed-plan`). Preparation only; never implements.
allowed-tools: [Read, Write, Edit, Glob, Grep, PowerShell]
---

# Prepare Change

## Purpose

One `planner` gathers risk-tier evidence and drafts the plan or resolved
claimed-Plan snapshot with its execution card before Plan review; an ordinary
Tier-1 classify-only dispatch returns the evidence alone.

## When to use

- Change Workflow Approve and classify and Prepare and explore alternatives
  `planner` preparation — Tier 2+, or any tier needing repository evidence to
  classify (omit `mode:`).
- `/next-plan` step 4 claimed-Plan preparation, redraft, and difference
  preparation (`mode: claimed-plan`).
- Delegated execution context:
  [`subagent-reporting.md`](../../references/subagent-reporting.md)
  `## Delegated execution context`.

## Inputs

Supply [`subagent-reporting.md`](../../references/subagent-reporting.md)
`## Task brief` fields plus:

- `mode: claimed-plan` — sole mode override for `/next-plan` step 4; omit
  `mode:` for ordinary preparation;
- triggered Change Workflow step, as main states it;
- session baseline;
- `Required sections`: `all fields`, which the worker expands to every
  extension field `## Handoff` declares for the brief's mode, less
  `Candidate zero` in any preparation dispatched after `/plan-alternatives` has
  run; instead, a classify-only dispatch with no plan or card names
  `Classification` alone, and a card update (Plan-review write-in or approval
  update) names `Pre-edit checks`, `Harness checks`, `Edit-interleaved checks`,
  and `Approval summary`, plus, for a claimed Plan, `Slices`, whether or not
  the brief sets `mode:`, citing affected snapshot sections and saved review
  outputs in `Continuation capsule:` per `subagent-reporting.md`
  `## Task brief` and `### Continuation capsule`.

Ordinary preparation (omitted `mode:`) adds:

- user intent, quoted where exact wording binds;
- request text, or non-claimed plan document.

`mode: claimed-plan` adds:

- ordinary claim: the claim result's `claim.plan` as the Plan's identity, plus
  `claim.sections` line ranges from `Invoke-NextPlanClaim.ps1`
  (`path:line-range`). Main reads none of the Plan's text, follows
  `subagent-reporting.md` `## Pre-dispatch inventory and bounded reading` for
  workflow-reference reads, leaves target source and non-exempt references to
  the `planner`, and delegates a decision the Plan and handoff cannot settle
  per `change-workflow.md` `### Resolving Ambiguity`;
- difference re-entry (per
  [`claim-exceptions.md`](../next-plan/references/claim-exceptions.md)
  `## Changes requested at landing` or
  [`claim-results.md`](../next-plan/references/claim-results.md)
  `## Claim-exit result fields` for `completion.plan-cited`): the original
  claimed Plan path as an identity field (for the filename-based citation rule,
  including after Plan deletion), the existing `Temp/` snapshot with its
  `## In scope` and `## Out of scope` as source, the requested difference, and
  for `completion.plan-cited` whether the refused exit was completion or
  `-Reject`;
- alternatives redraft (the `/next-plan` claim route of
  [`plan-alternatives.md`](../../references/plan-alternatives.md)
  `## User presentation`): the ordinary claim inputs plus the pick under
  `Fixed decisions`; the pick replaces the parts of the claimed Plan's
  `## In scope` and `## Out of scope` it supersedes, and the `Decisive checks`
  `headings` values need only both headings present;
- step-6 re-entry (per [`/next-plan`](../next-plan/SKILL.md#steps) step 6): the
  refreshed ordinary claim inputs plus the latest `Temp/` snapshot by path and
  `##` selectors, preserving any earlier `/plan-alternatives` pick through the
  supplied snapshot and its recorded decisions;
- evidence bounds: the card's verification evidence carries no verbatim source
  text except an acceptance item proposing replacement text; bound handoff
  verification to `Verification` rows without enumerating unaffected results.

## Handoff

A card update returns any issue the assigned update itself raises for main to
act on, a tier change included, judged from that update and its brief alone, as
a `Status: NEEDS_ACTION` `Residuals` row and no count row. A card update's
`Evidence` cites, of the new snapshot's `##` sections, exactly those the update
changed, describing each only as
`changed — <all applicable finding, criterion, or decision IDs>` (bare
`changed` for a user approval answer that has none); an update that only
removes a section records the removal and its finding ID in the snapshot's
corrections section and cites that section. Every handoff extends
[`subagent-handoff.md`](../../references/subagent-handoff.md) with the fields
below that `## Inputs` selects:

```text
Classification: Tier 1 | Tier 2 | Tier 3 — trigger, with repository-path:line evidence
Candidate zero: <`Mechanism` through `Pays off when` rows per `.agents/skills/plan-alternatives/SKILL.md` `## Handoff`; `Mechanism` obeys the `/plan-alternatives` brief exclusions in the Prepare and explore alternatives step of `.agents/references/change-workflow.md` and names neither the plan file nor its `Temp/` snapshot; `none` at Tier 1 or when no plan was prepared>
Pre-edit checks: <criterion-id> — <executor> — <build and Local form, or none> — <plan-review | defer-implement (<reason>)> [— changed] | none
Harness checks: no | yes — <comma-separated criterion IDs> — <required /compile targets, configurations, and game project when relevant>
Edit-interleaved checks: <comma-separated criterion IDs> | none
Approval summary: <`unchanged` from a card update that changed neither section; otherwise two single-line rows (`What does this plan do: <text>` and `Why this is good for the codebase: <text>`); `none` when no plan was prepared>
```

`Pre-edit checks` lists each active-stage `before the first edit` check in card
`Acceptance checks` (excluding checks deferred to later stages, keeping
`defer-implement` rows; criterion ID, omitting plan path and card heading), or
`none`. On a card update (`## Inputs`) after Plan review pre-edit dispatch,
append `— changed` to any row added, replaced, or whose steps, expected
observation, or `Local` form changed. If those rows would overflow
`subagent-handoff.md`'s cap, move only them to `## Pre-edit checks` under
`Evidence` (never pointing main to `## Execution card`). `Harness checks` is
`yes` with the criterion IDs of the card's active-stage
[/agent-harness](../agent-harness/SKILL.md) checks (`## Inputs`, excluding
unedited-tree-only and edit-interleaved checks) and the build values they need,
or `no` when the card has none. `Edit-interleaved checks` applies that same
whole-criterion classification (`/agent-harness` `## Inputs` and
[`/compile`](../compile/SKILL.md) `## Purpose`): comma-separated criterion IDs
of active-stage card `Acceptance checks` (excluding deferred-stage and
unedited-tree-only checks) that interleave file edits with builds anywhere —
including only during a pre-edit phase when an edited-tree portion remains — or
`none` (also `none` with no plan). `Approval summary`'s two rows carry the
current card's `### What does this plan do?` and
`### Why this is good for the codebase` text.

### Ordinary preparation (omitted `mode:`)

```text
Prepared plan: <worktree-readable path with verbatim `## In scope` and `## Out of scope`; `none` when no plan was prepared>
Execution card: <`<prepared plan path> ## Execution card` (always head the card `## Execution card`); `none` when no plan was prepared>
Unresolved decisions: <one row each, decision and options for main, or none>
```

When prepared, main passes that one file to
[`../plan-audit/SKILL.md`](../plan-audit/SKILL.md) (`## Inputs`), never
inlining plan or card text in the handoff.

### Claimed-Plan preparation (`mode: claimed-plan`)

- `Claim` — Plan path (or none) with resolved state when claimed.
- `Verification` — one row per unresolved decision, choice settled from the
  project's `AGENTS.md`, contradiction needing a user decision or override,
  problem found gone or empty realized change, scope widened beyond the Plan's
  `## In scope`, and dropped or weakened Plan acceptance criterion or invariant,
  as `<kind> — <Plan citation> — <result and the change it requires>`; then
  `Snapshot corrections: <count>` for all other verified statements requiring
  card or implementation changes (written in the snapshot's corrections
  section, cited under `Evidence`); then `Unaffected statements: <count>`.
  Quantitative feasibility estimates are not repeated here (governed below).
- `Slices` — sole source of the slice partition. One row per disjoint slice:
  owned snapshot work items by section and label or bullet (never text or a
  card `Acceptance checks` item) and allowed file scope; one row when not
  disjoint; `none` for an empty realized change; with a stage split, at least
  one row per in-scope stage naming its stage. Accepted Plan review or grill
  refinements write into the snapshot.

`Candidate zero` also returns `none` for an empty realized change.

A quantitative feasibility estimate returned as a `Findings` row must name the
check proving the measured trial preserved the source document's rule or item
inventory, or report the estimate as unvalidated (dispatch expectation, not a
`/next-plan` step 4 Done gate).

Cite the new `Temp/` snapshot path under `Evidence` with one `##` selector per
section, describing each only as `new` (a card update instead cites and
describes sections as `## Handoff` above states), and report
`Invoke-PlanCitationsCheck.ps1`'s `headings.inScopePresent`,
`headings.outOfScopePresent`, and `card.missingFields` values as one
`Decisive checks` row.

On an unconfirmed-root-cause stop before the snapshot (worker
investigation-portion rule), return `Status: BLOCKED`, `Evidence: none`, and
one short `Residuals` row stating root cause is unconfirmed and diagnosis is
next, citing no card and returning no extension field above (overriding them).

### Execution card

In `mode: claimed-plan`, keep the card
([`execution-card.md`](../../references/execution-card.md) `## Template`) in the
snapshot cited under `Evidence`, never inline; approval follows
[`### Implementation approval`](../next-plan/SKILL.md#implementation-approval).

## References

- [`references/worker.md`](references/worker.md) — private: read it only if you
  are the session executing this skill. The steps and rules the dispatched
  worker follows.
- [`../../references/subagent-reporting.md`](../../references/subagent-reporting.md)
  `## Task brief` — task-brief fields.
- [`../../references/subagent-handoff.md`](../../references/subagent-handoff.md)
  — the shared handoff form.
- [`../plan-audit/SKILL.md`](../plan-audit/SKILL.md) — the plan-file and
  execution-card contract this preparation must satisfy.
