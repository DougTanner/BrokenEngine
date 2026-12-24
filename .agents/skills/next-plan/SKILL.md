---
name: next-plan
description: >-
  Validates and deterministically claims one Git-backed executable Plan through
  WorktreeCli, resolves it against current code, presents the
  `/plan-alternatives` candidates before the Plan reviews, and presents the
  execution card's summary, the Plan review changes, and unresolved decisions
  as its implementation approval rule directs. Use only when the latest user
  request explicitly asks to execute `/next-plan` or `$next-plan` and claim a
  Plan.
disable-model-invocation: true
argument-hint: "[tier1 | tier2 | tier3 | Documents/Plans/... | Projects/<Project>/Documents/Plans/... | kind of Plan | partial pattern]"
allowed-tools: [Read, Write, Grep, Glob, Agent, Edit, PowerShell, Skill, AskUserQuestion]
---

# Next Plan

## Purpose

Claim one executable Plan through WorktreeCli and run it through the whole
Change Workflow in [change-workflow.md](../../references/change-workflow.md),
which owns the cross-skill stage order.

## When to use

Only when the latest user request explicitly asks to execute `/next-plan` or
`$next-plan` and claim a Plan. An audit, inspection, explanation, or quoted
mention of either name does not invoke this skill.

## Inputs

The `argument-hint` value selects the Plan:

- Bare invocation selects the newest eligible Plan by immutable `createdUtc`,
  then normalized UTF-8 path.
- Exactly `tier1`, `tier2`, or `tier3` (case-sensitive) is a bare invocation
  whose fresh selection claims a Plan of that tier or nothing, never falling
  back to another tier; step 3 reports its claim, and
  [`### Implementation approval`](#implementation-approval) lists a tier
  mismatch.
- A full `Documents/Plans/...` or `Projects/<Project>/Documents/Plans/...` path
  selects that Plan.
- A kind of Plan (e.g. `a cleanup`, `refactor`) goes to step 2.
- Any other argument, or a `Documents/Plans/...` path that names no Plan, is a
  case-sensitive partial match on the executable Plan paths visible to the
  current CLI, below each Plans root unless it starts with `Documents/Plans/`;
  one match selects it; zero or multiple select nothing.

## Steps

1. Resolve session context in a clean wrapper-created session worktree, as one
   shell call from its root:
`Import-Module ./.agents/skills/next-plan/scripts/NextPlanWorkflowCommon.psm1; Get-NextPlanContext`
   Done when it reports the authoritative primary, owner, and provisioned
   WorktreeCli.
2. Only when the user asks to see the queue or for a kind of Plan, run:
   `pwsh -NoProfile -NonInteractive -File .agents/skills/next-plan/scripts/Get-NextPlanList.ps1`
   Its only write is fetching session private project clones; widen with
   `-Top <n>` only when a decision needs more. For a kind, main runs it once
   with `-Top 500` and picks every `eligible` row whose file name or title
   clearly fits, reading titles with one run of this search and opening no Plan
   file:
`Select-String -Path 'Documents/Plans/*/*.md','Projects/*/Documents/Plans/*/*.md' -Pattern '^# ' -List`
   With no `eligible` row, skip the search and report the listing's reason; with
   no fit, say so. Both claim nothing and stop per `stop-no-checkpoint` in
   [claim-results.md](references/claim-results.md) `## nextAction`. Done when
   the listing is shown or the picks are settled.
3. Claim the selection as its own shell call in the canonical invocation
   form — bare:
`pwsh -NoProfile -NonInteractive -File .agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`
   or with `-Tier N` for `tierN`, or any other argument quoted after `-Plan`;
   for a kind, with every picked `path`, which claims the newest still free:
`pwsh -NoProfile -NonInteractive -Command "& '.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1' -Among '<path>','<path>'"`
   Give every claim call the host's maximum timeout (at least 600000 ms when
   unbounded; enforced on Claude Code by `Invoke-PreToolUseHook.ps1`); it
   waits up to `$landingWaitBudgetMs` for a landing.
   Route targeted `agentCliLock` first to
   [claim-exceptions.md](references/claim-exceptions.md#agent-cli-override),
   and any other non-`prepare` result to
   [claim-results.md](references/claim-results.md) `## nextAction`.
   Done when `nextAction` is `prepare`.
4. Dispatch one preparation `planner` to verify the Plan against current code.

   Pass `Skill: /prepare-change`, `mode: claimed-plan`, `Return:` by citation,
   and [prepare-change/SKILL.md](../prepare-change/SKILL.md) `## Inputs` in the
   [subagent-reporting.md](../../references/subagent-reporting.md)
   `## Task brief` form, following `subagent-reporting.md`
   `## Pre-dispatch inventory and bounded reading`; when any claim result of
   this run carried `sync`, apply
   [claim-results.md](references/claim-results.md)
   `## Session baseline and the sync object`.

   The Plan is immutable; current code wins. Delegations treat Plan/card claims
   as hypotheses and report contradictions per `/prepare-change` `Verification`.

   On `Status: BLOCKED` with unconfirmed root cause in `Residuals`, follow
   [claim-exceptions.md](references/claim-exceptions.md)
   `## Unconfirmed root cause`.

   Main takes the claimed Plan's tier from the preparation `planner`'s returned
   `Classification` row. Before step 5, run `/plan-alternatives` once per run
   when triggered per the Prepare and explore alternatives step in
   `change-workflow.md` and
   [plan-alternatives.md](../../references/plan-alternatives.md); re-entry keeps
   the earlier pick without re-presenting.

   Done when the handoff cites the snapshot by `##` section selectors under
   `Evidence`, its `Decisive checks` row reports both `headings` values `true`
   and `card.missingFields` empty, and, when that presentation ran, its pick has
   arrived and a non-drafted pick is redrafted or routed to rejection.
5. Run the Plan review step in
   [change-workflow.md](../../references/change-workflow.md) after preparation
   and alternatives and before the final claim refresh; Tier 3 adds
   [tier3-workflow.md](references/tier3-workflow.md) `## Plan review`.

   Done when every required review completes and accepted findings resolve, or
   main reports a missing mandatory reviewer as a blocker.
6. Unless step 10 already ran
   ([claim-exceptions.md](references/claim-exceptions.md)
   `## Changes requested at landing`), after step 5's pre-claim join (or
   directly after step 4 on an empty realized change or problem gone, skipping
   step 5 at any tier), invoke step 3's `Invoke-NextPlanClaim.ps1` idempotently
   with `-Plan '<claim.plan>'`, never bare (keeping step 3's timeout rule;
   another session can release a claim and a bare run could claim another Plan).

   On `claim.plan-moved`, set baseline to `sync.to` if `sync` is present and
   follow [claim-results.md](references/claim-results.md)
   `## Final-refresh plan move`; route other non-`prepare` results per step 3.
   On the held claim (`nextAction: prepare`): without `sync`, keep the baseline
   and finish with zero subagents; with `sync`, set baseline to `sync.to`, then
   finish with zero subagents when `sync.planChanged` is `false` and
   preparation did not report an empty realized change or problem gone;
   otherwise re-enter step 4 passing the refreshed `claim.plan` and
   `claim.sections` plus the latest `Temp/` snapshot (path and `##` selectors)
   to reconcile prior accepted Plan-review fixes and recorded user decisions,
   preserving any earlier `/plan-alternatives` pick through that snapshot
   without re-presenting; run step 5 unless the step-5 skip exception above
   still applies, then repeat step 6 before step 7 approval. Repeat step 6 for
   any later primary advance learned of before step 8.

   Done when the result holds the claim and either `sync` is absent, or
   `sync.planChanged` is `false` and preparation did not report an empty
   realized change or problem gone.
7. Present for approval per this file's `### Implementation approval`, unless
   that section sends the run to implementation on an earlier user choice. Done
   when the user's decision arrives or that earlier choice stands.
8. Implement the approved change. After the Implement and propagate step's
   pre-slice gate in [change-workflow.md](../../references/change-workflow.md)
   runs any remaining or stale pre-edit checks (using step 6's recorded baseline
   in [claim-results.md](references/claim-results.md)
   `## Session baseline and the sync object`), main dispatches one
   `/implement-plan` `implementer` per `Slices` row of the latest handoff that
   returned that field, each brief citing as the approved plan the latest
   preparation or card-update `Temp/` snapshot path returned under `Evidence`
   (covering Plan-review write-in, approval card update, and difference
   preparation) and copying that row as the assigned items and allowed file
   scope; main never reads the snapshot's `## In scope` itself.
   Main assigns each change the user approved after the plan to exactly one row,
   adding one slice when none fits, and passes `none` for those changes to every
   other row. `Slices: none` dispatches no implementer. When step 4's split
   question is answered no, including one accepted as its recommendation, no
   stage of the claimed Plan lands mid-run while the claim stays held: main runs
   the stages in the order the stage-split entry lists them, dispatching a
   stage's `Slices` rows only after the previous stage's acceptance checks pass;
   each stage but the last completes without landing, through its own acceptance
   checks and the Change Workflow Verify the acceptance table step in
   change-workflow.md, and step 10's one claim exit and one `/finalize-changes`
   landing carry every stage. Done when the last stage's acceptance checks pass;
   a change kept as one stage is its own last stage.
9. Run the checkpoint once unless `nextAction` skips it, per
   [run-checkpoint.md](references/run-checkpoint.md) `## Dispatch` (overlap
   gate and pre-step-10 / pre-preparation join). Main never performs the review
   itself. Done when all applicable `## Follow-up routing` outputs in that file
   exist (or none apply).
10. Only after implementation is accepted and verified, or after the user
   explicitly authorizes rejection, exit the held claim before landing-commit
   creation: main runs, as its own shell call from the PowerShell tool,
`pwsh -NoProfile -NonInteractive -File .agents/skills/next-plan/scripts/Complete-NextPlan.ps1`
   with no arguments for completion, appending `-Reject` only after explicit
   user-authorized rejection.

   What that result reports and changes is in
   [claim-results.md](references/claim-results.md)
   `## Claim-exit result fields`. Main passes that result verbatim into every
   `/finalize-changes` brief the run dispatches, after acceptance, after
   rejection, and after changes are requested at the landing confirmation.

   Done when the success result is in hand; the claim stays held until landing
   succeeds, and `/finalize-changes` deletes it after primary advances.
11. End the run per this file's `### IMPORTANT: Session-complete marker`; any
   step's blocker or refused approval ends it per
   [claim-results.md](references/claim-results.md) `## nextAction`. Done when
   the final message's ending matches that rule for the run's outcome.

## Handoff

### Implementation approval

Preparation and claim do not require approval. Before implementation that no
earlier user choice approved (below), present only these sections — never the
alternatives `/plan-alternatives` already showed and never the full Plan and
card (kept in the snapshot for the reviews):

- `Approval summary` (`/prepare-change` `## Handoff`) from the latest
  card-emitting `planner` handoff whose summary is not `unchanged`, without
  reading `## Execution card`.
- `### Plan review changes` listing each change the Plan review step made to
  the approach being approved, or `none`.
- `### User decisions needed` when any decision is unresolved, listing each one
  with its options, trade-offs, and a recommendation. On a `tierN` run whose
  preparation `Classification`, or a later card-update tier-change `Residuals`
  row, gives tier M other than N, the run continues at tier M and this section
  lists each new `You asked for Tier N; this Plan is Tier M.` with the options
  proceed at Tier M (recommended) or defer the Plan
  ([claim-exceptions.md](references/claim-exceptions.md) `## Deferral`); the
  metadata `tier` is not rewritten.

Delivery and user-choice rules:

- Deliver that presentation per the `### User Interaction` rules in
  [`.agents/references/change-workflow.md`](../../references/change-workflow.md):
  on Codex, as exactly one complete `<proposed_plan>` block, then ending the
  turn without an approval question; on Claude Code and every other host, as
  rendered message text whose approval question is the last thing in the
  message, after which the user's next message is the decision.
- An approval accepts the recommendation for every decision it leaves
  unanswered, except a recommendation to reject the Plan, which still needs an
  explicit answer. Whether a reply answered a decision follows
  [`authority-order.md`](../../references/authority-order.md).
- A different approach the user chooses at approval returns the run to
  preparation and Plan review. A yes to step 4's split question, including one
  accepted as its recommendation, defers stages 2 to M per
  [claim-exceptions.md](references/claim-exceptions.md) `## Deferral`.
- Every user choice — the `/plan-alternatives` pick, an `/external-grill-plan`
  answer, a choice at approval, or a change request at the `/finalize-changes`
  landing confirmation — approves implementation unless it rejects the Plan,
  refuses approval, or defers the whole Plan
  ([claim-exceptions.md](references/claim-exceptions.md) `## Deferral`).
- The `/plan-alternatives` pick also approves every `### Plan review changes`
  entry made after it; main lists those entries in its next report to the user
  instead of asking for approval. In a run without that pick, a choice approves
  only if every non-`none` entry on that list was shown to the user before it
  was given; otherwise main presents the unseen entries, and the user's next
  choice decides.
- Separately, main presents every question for the user that is still
  unanswered before implementation. Main presents entries in the
  `### Plan review changes` form and questions in the
  `### User decisions needed` form, together and delivered as above, except
  that after the `/plan-alternatives` pick, a message on a host other than
  Codex ends with those questions instead of an approval question.
- When the approved presentation differs from the execution card, main
  dispatches, before step 8, one fresh preparation `planner` whose continuation
  capsule
  ([`../../references/subagent-reporting.md`](../../references/subagent-reporting.md)
  `### Continuation capsule`) carries the snapshot step 8 cites as the approved
  plan with its `##` selectors and the user's approval answers. That worker
  updates the card's affected fields to the approved scope, and the dispatch
  names the card-update `Required sections` in
  [`/prepare-change`](../prepare-change/SKILL.md) `## Inputs`, so step 8
  dispatches from that handoff's `Slices`. Main does not read or edit the card
  or the snapshot for this update.

### IMPORTANT: Session-complete marker

The user decides on this line alone that the run is over, so it must be
unambiguous. When, and only when, the `/finalize-changes` handoff carries its
`SESSION COMPLETE` line and satisfies
[`/finalize-changes`](../finalize-changes/SKILL.md#handoff) `## Handoff`
(including
[Post-landing AgentTools promotion](../finalize-changes/references/agenttools.md#post-landing-agenttools-promotion)
when triggered), main's final message of that turn ends with the bare line
`SESSION COMPLETE` followed by the bare last line `/reset-worktree?` (order:
`/reset-worktree` `## When to use`), and asks the user nothing else. Every
other ending — retained claim, blocker, refused approval, deferral, unknown
claim state, or work still to land — prints neither line.

## Rules

- Act per `nextAction`, never reconstructing script transitions, except
  targeted `agentCliLock` (route to
  [claim-exceptions.md](references/claim-exceptions.md#agent-cli-override)
  before `nextAction`) and step 6's confirmed `claim.plan-moved` route
  (replaces `stop-report-to-user`). Never select or claim another candidate on
  a `-Plan` run outside `claim.plan-moved`.
- Never create or adopt a worktree, or inspect machine-local claims directly.
- Run scheduler operations only through WorktreeCli's
  [scheduler surface](../../../Tools/WorktreeCli/AGENTS.md#executable-and-commands).
- When preparation reports an empty realized change or that the Plan's problem
  is gone, skip step 5 (Plan review) at any tier and run step 6's claim refresh
  before `### Implementation approval`. Approving either counts as
  implementation accepted (step 8 empty checks then step 10 completion);
  refusing ends the run per [claim-results.md](references/claim-results.md)
  `## nextAction`.
- A Plan, card, scope, invariant, or acceptance change after approval requires
  a new presentation of the difference, unless `### Implementation approval`
  or the `completion.plan-cited` route of
  [claim-results.md](references/claim-results.md) `## nextAction` sends it to
  implementation without one.
- Deferral (after the final preparation handoff), pixel-evidence deferral,
  retained-work resume, takeover, and agent CLI override each need an explicit
  current-session user instruction recorded in the handoff; follow
  [claim-exceptions.md](references/claim-exceptions.md) for them and targeted
  `none-available` results naming another session's or computer's claim or an
  `agentCliLock`.

## References

- [references/claim-results.md](references/claim-results.md) — how each claim,
  listing, and claim-exit result is read.
- [references/claim-exceptions.md](references/claim-exceptions.md) — rare claim
  branches (deferrals, retained resume, takeover, agent CLI override, landing
  changes, unconfirmed root cause).
- [`../prepare-change/SKILL.md`](../prepare-change/SKILL.md) — the step-4
  preparation `planner` contract (`mode: claimed-plan`).
- [references/tier3-workflow.md](references/tier3-workflow.md) — the additional
  Tier-3 preparation route.
- [references/run-checkpoint.md](references/run-checkpoint.md) — the end-of-run
  checkpoint mechanics.
- [references/follow-up-provenance.md](references/follow-up-provenance.md) —
  which session ID applies and the provenance block.
