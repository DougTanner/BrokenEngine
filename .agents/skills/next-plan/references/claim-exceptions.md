# Claim Exceptions

Read this reference when a `/next-plan` run meets one of the rare branches
below: a deferral, a runtime criterion only rendered pixels can settle, a
retained-work resume, a targeted `none-available` result naming another
session's or computer's claim or an `agentCliLock`, changes requested at the
landing confirmation, or a preparation `BLOCKED` handoff with unconfirmed root
cause. The workflow stays in [`/next-plan`](../SKILL.md).

## Deferral

Deferral uses
`pwsh -NoProfile -NonInteractive -File .agents/skills/next-plan/scripts/Defer-NextPlan.ps1`
and only an ordinary live claim, on the user instruction
[`../SKILL.md`](../SKILL.md) `## Rules` requires; nothing else unlocks it.
Deferral never touches the worktree, so uncommitted implementation work stays
exactly as it is.

Before [the `/next-plan` steps](../SKILL.md#steps) step 10 prepares
completion, a reply choosing to defer the whole Plan at
[`### Implementation approval`](../SKILL.md#implementation-approval) is not an
approval: it is that explicit current-session user instruction, and the run
takes this deferral route instead of implementation. After that, such a reply
is a refused approval, which retains the claim.

A yes to step 4's split question, including one accepted as its recommendation,
defers stages 2 to M; the preparation `planner` that records the yes — either
the approval-update worker in
[`### Implementation approval`](../SKILL.md#implementation-approval) or the
post-grill `/prepare-change` write-in pass in
[`tier3-workflow.md`](tier3-workflow.md) `## Plan review` — marks each card
acceptance check and citation rewrite of stages 2 to M deferred to its stage's
Plan, never deleting it, and names those stages in the card's `Out of scope`.

After the preparation handoff that records a yes to step 4's split question
([`### Implementation approval`](../SKILL.md#implementation-approval)) — a
stage deferral, not a `Defer-NextPlan.ps1` deferral — and before
[the `/next-plan` steps](../SKILL.md#steps) step 8, and never earlier, because
`/create-follow-up-plans` rejects in-scope work, main sends stages 2 to M, as
leftovers the user chose to defer, through the Change Workflow Verify the
acceptance table step's Leftovers rule, with a brief citing as evidence the
claimed Plan path and the snapshot path with its `## Unresolved decisions`,
`## Execution card`, `## Decisions`, and `## Design` selectors, citing the
claimed Plan's matching section for either of the last two the snapshot lacks,
and stating that each stage Plan restates in its own words the decisions and
design its stage needs, and that the dispatch also performs the citation
rewrites the card marks deferred to each stage, renaming each such pending
claim in its citing Plan to that stage Plan's file name.

## Pixel-evidence deferral

When preparation or a harness run shows that a runtime acceptance criterion of
the claimed Plan can be settled only by reading values off rendered pixels,
because no harness query exposes them, the pixel-evidence prohibition in
`/agent-harness` `## Handoff` binds main too: never settle it from a screenshot
yourself. Report the gap and, on the explicit user deferral instruction
[`../SKILL.md`](../SKILL.md) `## Rules` requires, dispatch
`/create-follow-up-plans` (citing the lacking command doc, client-computed
values, and narrowest query) to file the missing query and add its path to the
claimed Plan's `dependsOn`: for a new Plan, that worker adds its chosen path
before `New-PlanFile.ps1`
([`new-plan-file.md`](../../../references/new-plan-file.md#invocation)); for a
reused Plan, update `dependsOn` (dependency-change case) and validate — on
`dependency-cycle`, stop without deferring and ask the user rather than drop an
existing prerequisite. Defer only after creation or reuse and validation
succeed. That prerequisite and edit are already in the worktree at the
checkpoint and feed the followup-only landing gate of
[claim-results.md](claim-results.md) `## nextAction`
`checkpoint-followup-gate`. Deferral is not waiver: the criterion stays unmet
and the Plan stays unimplemented in the tree.

## Retained resume

Resuming retained work, on the user instruction [`../SKILL.md`](../SKILL.md)
`## Rules` requires, uses the targeted claim with `-ResumeRetained` appended:
`pwsh -NoProfile -NonInteractive -File .agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1 -Plan 'Documents/Plans/example.md' -ResumeRetained`
That switch is valid only with `-Plan` and changes no file. Clean-worktree
exemptions to [the `/next-plan` steps](../SKILL.md#steps) step 1 are owned by
[claim-results.md](claim-results.md) `## Session baseline and the sync object`.

## Takeover

A targeted `none-available` result naming another session's claim keeps its
`nextAction`: report the result's `holder`
and that worktree's state, read only with
`git --no-optional-locks -C <holder worktree> status --porcelain` plus a
read-only check whether its HEAD is already on the primary branch, never a
plain `git status`. Taking the Plan over, on the user instruction
[`../SKILL.md`](../SKILL.md) `## Rules` requires, uses the targeted claim with
`-UserAuthorizedTakeover` appended:
`pwsh -NoProfile -NonInteractive -File .agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1 -Plan '<Plan path in message>' -UserAuthorizedTakeover`
Nothing else releases another session's claim.

A Plan held on another computer has no `holder`. Offer or run its takeover only
from the time the message names, first telling the user that the work may be
unfinished there, or finished and not pushed.

## Agent CLI override

On a targeted `none-available` result with `agentCliLock`, report the Plan and
`agentCliLock` CLI and ask to override before following `nextAction`. If
declined, follow `nextAction`. On explicit user confirmation
([`../SKILL.md`](../SKILL.md) `## Rules`), rerun step 3's claim with canonical
`-Plan` (never bare or partial) and `-AllowAgentCliMismatch`. If also peer-held,
`-UserAuthorizedTakeover` alone keeps the peer's claim and returns
`agentCliLock`; pass both switches once both are confirmed.

## Changes requested at landing

When the user requests changes at the `/finalize-changes` landing confirmation,
the claim stays held. A request that only sets values the user states exactly
(numbers, strings, or constants), each in a file that a `Slices` row's file
scope or the user names, takes the value-only route, which skips steps 4 and
5; main judges this only from the request and the `Slices` rows of the latest
handoff that returned `Slices`, never searching code for the values. Any other
request prepares only the difference at
[the `/next-plan` steps](../SKILL.md#steps) step 4 using the difference
re-entry brief in [`prepare-change/SKILL.md`](../../prepare-change/SKILL.md)
`## Inputs` (`mode: claimed-plan`) and runs step 5. Then run step 8 on top of
the unlanded candidate commit, because the request is a choice under
[`### Implementation approval`](../SKILL.md#implementation-approval), which
decides whether step 7 presents. On the value-only route, step 8 runs its
pre-slice gate but dispatches only the rows it assigns the values to, citing
the snapshot step 8 last cited; an implementer `Residuals` row naming a value
outside its row's scope or contradicting a card acceptance check or invariant
moves the whole request to the other route at step 4. Skip steps 6, 9, and 10,
which already ran, and skip the checkpoint for every later outcome of the run;
then dispatch a fresh `implementer` for the `/finalize-changes` preparation
with the step-10 result, because the claim exit already ran.

## Unconfirmed root cause

When preparation at [the `/next-plan` steps](../SKILL.md#steps) step 4 returns
`Status: BLOCKED` with unconfirmed root cause in `Residuals`:

- dispatch one `implementer` for `/external-diagnose-bug` citing baseline and
  unread `claim.sections` investigation ranges (`Documents/Plans/AGENTS.md`
  `## Plan files`);
- route a proven root cause to a fresh `/prepare-change`
  (`mode: claimed-plan`) `planner` whose `subagent-reporting.md`
  `### Continuation capsule` carries inline only `Root cause` and the
  `Reproducing signal:` row from `Decisive checks` (`/external-diagnose-bug`
  `## Handoff`) plus `Evidence` references; its handoff feeds step 4;
- else follow the retained-claim blocker route in
  [claim-results.md](claim-results.md) `## nextAction`.
