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

Claim one executable Plan through WorktreeCli and run it through
[change-workflow.md](../../references/change-workflow.md), which owns
cross-skill stage order.

## When to use

Only when the latest user request explicitly invokes `/next-plan` or
`$next-plan` to claim a Plan — never for an audit, inspection, explanation, or
quoted mention.

## Inputs

`argument-hint` selects the Plan:

- Bare: the first eligible Plan in the scheduler's selection order
  (`Documents/Plans/AGENTS.md` `## Git-backed scheduler`) that
  [overlaps](references/claim-results.md#reading-the-queue-listing) no Plan
  another session holds.
- Exact `tier1`, `tier2`, or `tier3` (case-sensitive): bare selection restricted
  to that tier with no fallback; step 3 reports its claim and
  [`### Implementation approval`](#implementation-approval) lists a tier
  mismatch.
- Full `Documents/Plans/...` or `Projects/<Project>/Documents/Plans/...` path:
  that Plan.
- Plan kind (e.g. `a cleanup`, `refactor`): step 2.
- Anything else, or a missing `Documents/Plans/...` path: case-sensitive partial
  match on CLI-visible executable Plan paths, below each Plans root unless it
  starts with `Documents/Plans/`; one match selects it, zero or multiple select
  nothing.

## Steps

1. Resolve session context from a clean wrapper worktree root in one shell call:
`Import-Module ./.agents/skills/next-plan/scripts/NextPlanWorkflowCommon.psm1; Get-NextPlanContext`
   Done when it reports authoritative primary, owner, and provisioned
   WorktreeCli.
2. Only for a queue listing or Plan kind, run:
   `pwsh -NoProfile -NonInteractive -File .agents/skills/next-plan/scripts/Get-NextPlanList.ps1`
   It only fetches: session private project clones and a shared target's tips;
   pass `-Top <n>` only when needed. For a kind, run once with `-Top 500`, read
   titles without opening Plan files via:
`Select-String -Path 'Documents/Plans/*/*.md','Projects/*/Documents/Plans/*/*.md' -Pattern '^# ' -List`
   and pick every `eligible` row whose file name or title clearly fits. With no
   `eligible` row, skip the search and report the reason; with no fit, say so.
   Both claim nothing and stop per `stop-no-checkpoint` in
   [claim-results.md](references/claim-results.md) `## nextAction`. Done when
   the listing is shown or picks are settled.
3. Claim the selection in its own shell call — bare:
`pwsh -NoProfile -NonInteractive -File .agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`
   with `-Tier N` for `tierN`, quoted `-Plan '<arg>'` for other arguments, or
   for a kind (bare selection among those Plans):
`pwsh -NoProfile -NonInteractive -Command "& '.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1' -Among '<path>','<path>'"`
   Use max host timeout (`>= 600000` ms when unbounded; enforced on Claude Code
   by `Invoke-PreToolUseHook.ps1`); it waits up to `$landingWaitBudgetMs`. Route
   targeted `agentCliLock` first to
   [claim-exceptions.md](references/claim-exceptions.md#agent-cli-override), and
   other non-`prepare` results to
   [claim-results.md](references/claim-results.md) `## nextAction`. When
   `claim.workflowMode` is `autonomous`, read `Projects/AGENTS.md`
   `## Autonomous Project Mode`. Done when `nextAction` is `prepare` and, when
   `claim.workflowMode` is `autonomous`, that section is read.
4. Dispatch one preparation `planner` (`Skill: /prepare-change`,
   `mode: claimed-plan`, `Return:` by citation) to verify the Plan against
   current code, passing
   [prepare-change/SKILL.md](../prepare-change/SKILL.md) `## Inputs` in
   [subagent-reporting.md](../../references/subagent-reporting.md)
   `## Task brief` form (`## Pre-dispatch inventory and bounded reading`). If
   any claim carried `sync`, apply
   [claim-results.md](references/claim-results.md)
   `## Session baseline and the sync object`.

   The Plan is immutable; current code wins. Delegations treat Plan/card claims
   as hypotheses and report contradictions per `/prepare-change` `Verification`.
   On `Status: BLOCKED` with unconfirmed root cause in `Residuals`, follow
   [claim-exceptions.md](references/claim-exceptions.md)
   `## Unconfirmed root cause`.

   Take the Plan's tier from `Classification`. On an `autonomous` run, check
   every planned path in `/prepare-change`'s `Slices` after step 4, step 6
   re-entry, and card updates; if any path leaves opted-in private project(s),
   downgrade immediately to `interactive` before `/plan-alternatives`,
   `/external-grill-plan`, and `### Implementation approval`. Before step 5, run
   `/plan-alternatives` once when triggered (`change-workflow.md`,
   [plan-alternatives.md](../../references/plan-alternatives.md)); re-entry
   keeps the earlier pick without re-presenting.

   Done when `Evidence` cites the snapshot by `##` selectors, `Decisive checks`
   reports both `headings` `true` and `card.missingFields` empty, and any
   alternatives pick has arrived (non-drafted redrafted or routed to rejection).
5. Run the Plan review step in
   [change-workflow.md](../../references/change-workflow.md) before the final
   claim refresh; Tier 3 adds
   [tier3-workflow.md](references/tier3-workflow.md) `## Plan review`. Done when
   required reviews complete and accepted findings resolve, or a missing
   mandatory reviewer is reported as a blocker.
6. Unless step 10 already ran
   ([claim-exceptions.md](references/claim-exceptions.md)
   `## Changes requested at landing`), after step 5's pre-claim join (or step 4
   on empty realized change / problem gone, skipping step 5 at any tier), rerun
   step 3's `Invoke-NextPlanClaim.ps1` idempotently with `-Plan '<claim.plan>'`,
   never bare (same timeout; another session can release a claim, letting a bare
   run claim another Plan).

   On `claim.plan-moved`, set baseline to `sync.to` if `sync` is present and
   follow [claim-results.md](references/claim-results.md)
   `## Final-refresh plan move`; route other non-`prepare` results per step 3.
   On `nextAction: prepare`, adopt refreshed `claim.workflowMode` with one-way
   downgrade to `interactive` whenever it returns `interactive` (even without
   `sync` or when `sync.planChanged` is `false`; never upgrade `interactive`
   back to `autonomous`): without `sync`, keep baseline and finish with zero
   subagents; with `sync`, set baseline to `sync.to`, then finish with zero
   subagents if `sync.planChanged` is `false` and preparation reported neither
   empty realized change nor problem gone; else re-enter step 4 with refreshed
   `claim.plan`, `claim.sections`, and latest `Temp/` snapshot (path + `##`
   selectors) to reconcile accepted Plan-review fixes and recorded user
   decisions while preserving any prior `/plan-alternatives` pick without
   re-presenting, run step 5 unless still skipped, and repeat step 6 before step
   7. Repeat step 6 for any later primary advance known before step 8.

   Done when the claim is held and either `sync` is absent, or
   `sync.planChanged` is `false` with neither empty realized change nor problem
   gone.
7. Present per `### Implementation approval` unless that section routes directly
   to implementation. Done when the user's decision arrives, an earlier choice
   stands, or autonomous mode resolves it.
8. Implement the approved change. After `change-workflow.md`'s Implement and
   propagate pre-slice gate runs remaining/stale pre-edit checks (using step 6's
   baseline per [claim-results.md](references/claim-results.md)
   `## Session baseline and the sync object`), dispatch one `/implement-plan`
   `implementer` per `Slices` row of the latest handoff returning `Slices`. Each
   brief cites the latest preparation/card-update `Temp/` snapshot path from
   `Evidence` as the approved plan (covering Plan-review write-in, approval card
   update, and difference preparation) and copies its row as assigned items and
   allowed file scope; never read `## In scope`. Assign each post-plan
   user-approved change to one row (adding a slice if none fits) and pass `none`
   to all others. `Slices: none` dispatches none. If step 4's split question is
   answered no (including via recommendation), no stage lands mid-run while the
   claim is held: run stages in listed order, dispatching a stage's `Slices`
   only after the prior stage's acceptance checks pass; each non-final stage
   completes without landing via its acceptance checks and
   `change-workflow.md`'s Verify the acceptance table step, and step 10 +
   `/finalize-changes` land all stages together. Done when the final stage's
   acceptance checks pass (a single-stage change is its own final stage).
9. Run the checkpoint once unless `nextAction` skips it, per
   [run-checkpoint.md](references/run-checkpoint.md) `## Dispatch` (overlap gate
   and pre-step-10 / pre-preparation join); main never performs the review. Done
   when all applicable `## Follow-up routing` outputs exist (or none apply).
10. Only after implementation is accepted and verified, or after explicit
   user-authorized rejection, exit the held claim before landing-commit creation
   in its own PowerShell call:
`pwsh -NoProfile -NonInteractive -File .agents/skills/next-plan/scripts/Complete-NextPlan.ps1`
   (no args for completion; `-Reject` only after explicit user-authorized
   rejection). Result fields:
   [claim-results.md](references/claim-results.md)
   `## Claim-exit result fields`. Pass that result verbatim into every
   `/finalize-changes` brief (acceptance, rejection, or changes requested at
   landing confirmation). Done when the success result returns; the claim stays
   held until `/finalize-changes` deletes it after primary advances.
11. End per `### IMPORTANT: Session-complete marker`; any blocker or refused
   approval ends per [claim-results.md](references/claim-results.md)
   `## nextAction`. Done when the final message matches that rule.

## Handoff

### Implementation approval

Preparation and claim need no approval. Pure autonomous project runs
self-resolve per `Projects/AGENTS.md` `## Autonomous Project Mode` (preserving
explicit-authority exceptions: rejection, takeover, CLI override). Otherwise,
unless an earlier user choice approved implementation (below), present only:

- `Approval summary` (`/prepare-change` `## Handoff`) from the latest
  card-emitting `planner` handoff whose summary is not `unchanged`, without
  reading `## Execution card`.
- `### Plan review changes` listing each Plan-review change to the approach, or
  `none`.
- `### User decisions needed` when any decision is unresolved (options,
  trade-offs, recommendation). On a `tierN` run where preparation
  `Classification` or a card-update tier-change `Residuals` row gives tier M !=
  N, continue at tier M and list each new
  `You asked for Tier N; this Plan is Tier M.` with options proceed at Tier M
  (recommended) or defer ([claim-exceptions.md](references/claim-exceptions.md)
  `## Deferral`); never rewrite metadata `tier`.

Never repeat `/plan-alternatives` options already shown or the full Plan/card.

Delivery and user-choice rules:

- Deliver per `change-workflow.md` `### User Interaction`: on Codex, one
  complete `<proposed_plan>` block and end the turn without an approval
  question; on other hosts, rendered text ending with the approval question so
  the user's next message decides.
- Approval accepts the recommendation for every unanswered decision except
  rejection, which still requires an explicit answer (whether a reply answered
  follows [`authority-order.md`](../../references/authority-order.md)).
- Choosing a different approach returns to preparation and Plan review. Yes to
  step 4's split question (including via recommendation) defers stages 2..M per
  [claim-exceptions.md](references/claim-exceptions.md) `## Deferral`.
- Any user choice (`/plan-alternatives` pick, `/external-grill-plan` answer,
  approval choice, or landing change request) approves implementation unless it
  rejects, refuses, or defers the whole Plan
  ([claim-exceptions.md](references/claim-exceptions.md) `## Deferral`).
- A `/plan-alternatives` pick also approves later `### Plan review changes`
  entries (report them in the next message instead of asking). Without that
  pick, a choice approves only if every non-`none` entry was already shown;
  otherwise present unseen entries for the user's next choice.
- Present any remaining unanswered questions before implementation, combining
  `### Plan review changes` and `### User decisions needed` in the delivery form
  above (after a `/plan-alternatives` pick on non-Codex hosts, end with those
  questions instead of an approval question).
- When the approved presentation differs from the execution card, dispatch
  before step 8 one fresh `planner` with a continuation capsule
  ([subagent-reporting.md](../../references/subagent-reporting.md)
  `### Continuation capsule`) carrying the step-8 snapshot (`##` selectors) and
  approval answers, naming card-update `Required sections`
  ([`/prepare-change`](../prepare-change/SKILL.md) `## Inputs`), to update the
  card's affected fields to the approved scope so step 8 dispatches from its
  `Slices`. Never read or edit the card or snapshot.

### IMPORTANT: Session-complete marker

The user treats this line alone as run completion. When, and only when, the
`/finalize-changes` handoff carries `SESSION COMPLETE` and satisfies
[`/finalize-changes`](../finalize-changes/SKILL.md#handoff) `## Handoff`
(including
[Post-landing AgentTools promotion](../finalize-changes/references/agenttools.md#post-landing-agenttools-promotion)
when triggered), end main's final message with bare line `SESSION COMPLETE` then
bare last line `/reset-worktree?` (order: `/reset-worktree` `## When to use`),
asking nothing else. Every other ending (retained claim, blocker, refused
approval, deferral, unknown claim state, or unlanded work) prints neither line.

## Rules

- Follow `nextAction` without reconstructing script transitions, except targeted
  `agentCliLock`
  ([claim-exceptions.md](references/claim-exceptions.md#agent-cli-override)
  first) and step 6's confirmed `claim.plan-moved` (replaces
  `stop-report-to-user`). Never select or claim another candidate on a `-Plan`
  run outside `claim.plan-moved`.
- Never create/adopt a worktree or inspect machine-local claims directly.
- Run scheduler operations only via WorktreeCli's
  [scheduler surface](../../../Tools/WorktreeCli/AGENTS.md#executable-and-commands).
- On empty realized change or problem gone, skip step 5 at any tier and run step
  6 before `### Implementation approval`. Approval counts as accepted
  implementation (step 8 empty checks, then step 10); refusal ends per
  [claim-results.md](references/claim-results.md) `## nextAction`.
- Any post-approval Plan, card, scope, invariant, or acceptance change requires
  re-presenting the difference unless `### Implementation approval` or
  `completion.plan-cited` ([claim-results.md](references/claim-results.md)
  `## nextAction`) proceeds without one.
- Deferral (after final preparation handoff), pixel-evidence deferral,
  retained-work resume, takeover, and agent CLI override each require an
  explicit current-session user instruction recorded in the handoff; see
  [claim-exceptions.md](references/claim-exceptions.md) for these and targeted
  `none-available` naming another session's or computer's claim or an
  `agentCliLock`.
- When a run stops for the user over a visible problem, main first makes one
  picture that shows the marked problem in context and opens it in ImageGlass
  through [`/show-images`](../show-images/SKILL.md).

## References

- [references/claim-results.md](references/claim-results.md) — claim, listing,
  and claim-exit result fields.
- [references/claim-exceptions.md](references/claim-exceptions.md) — rare claim
  branches (deferrals, retained resume, takeover, CLI override, landing changes,
  unconfirmed root cause).
- [`../prepare-change/SKILL.md`](../prepare-change/SKILL.md) — step-4
  preparation `planner` contract (`mode: claimed-plan`).
- [references/tier3-workflow.md](references/tier3-workflow.md) — Tier-3
  preparation route.
- [references/run-checkpoint.md](references/run-checkpoint.md) — end-of-run
  checkpoint mechanics.
- [references/follow-up-provenance.md](references/follow-up-provenance.md) —
  session ID and provenance block.
