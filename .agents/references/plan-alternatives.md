# Plan Alternatives

## Comparison

When researcher handoffs contradict each other on a repository fact a
comparison depends on, main dispatches one `locator` to settle that fact,
asking for one single-line row per disputed fact: its ID, settled value, and
settling `path:line`, or `none` when nothing settles it, with no source text.
Main scores from those rows instead of reading source itself.

Main scores candidate zero from the rows of the preparation handoff's
`Candidate zero` field when a preparation handoff returned that field's rows,
and a proposed combination from the rows of the candidates it combines.

Main scores candidate zero and every returned candidate on the shared criteria
in [`change-workflow.md`](change-workflow.md) `### User Interaction`
`Comparing options` (reading invariants kept from `Invariant surfaces`: every
invariant the change must hold still holds on each surface listed) plus:

- objective fully met;
- shape, read from `Mechanism` and `Adds/Deletes`: fixing a fact where it is
  created is simpler than carrying a transient key to reconcile it later;
- retained state and machinery the codebase is left with;
- `Existing guarantees`: relies on what the code already guarantees instead of
  rebuilding it;
- `Self-serving machinery`: adds none;
- deterministic: a script or code path that decides the same way on every run
  is better than one that leaves the decision to agent judgement or
  instruction text;
- codebase improved beyond the objective: removes duplication or simplifies
  the surrounding code.

A requirement that neither the user nor a repository rule states — exact
preservation of current behavior, numbers, or visuals; smoothness of a
debug-only control; and the like — is an assumption. Main names it as an
assumption beside the option it shapes and never counts breaking it against a
simpler option. A repository fact a researcher row reports as unmeasured is
also an assumption: main names it beside the option it shapes and does not
settle it with its own source reads.

The scores inform main's recommendation and the pros and cons stated beside
each option — an objective not fully met, a rebuilt existing guarantee, or
self-serving machinery among the cons; they are not a tally, and they never
decide which candidates the user sees. An empty axis says nothing about whether
candidate zero is the simplest approach; whether the drafted plan itself is
over-built is the `/plan-simplicity-review` question.

## User presentation

IMPORTANT: this step exists to widen the change when wider is better — a
root-cause fix, a refactor that improves the codebase, or a better idea the
draft missed — or to narrow it when a simpler alternative meets the objective
(per root [`AGENTS.md`](../../AGENTS.md) `## Directives`
`Minimum sufficient change`).

When no researcher returned a candidate and neither main-added option below
applies, the original stands and the turn's report carries one line:

```text
Alternatives: original stands (<axes>)
```

Otherwise, before the Plan review step on every route, main first explains the
change per `### User Interaction`: what it does (its goal and the visible
result) and why it is good for the codebase (the problem it solves, and that it
is a prerequisite when a later Plan needs it), using the `Approval summary`
rule in [`next-plan/SKILL.md`](../skills/next-plan/SKILL.md)
`### Implementation approval` when a card-emitting `planner` handoff returned
one, or writing both from the request otherwise.

Main then presents every returned candidate and every main-added option that
applies beside the drafted approach per `### User Interaction`
`Comparing options`, translating researcher rows (`Mechanism`, `Adds/Deletes`,
`Invariant surfaces`, `Pays off when`) into plain outcomes, giving each option,
the drafted plan included:

- Unique advantages: what it offers that the other options do not, each named
  with a short label, such as DRY (reuses an existing mechanism instead of
  adding a second one), KISS/YAGNI (less code, state, or machinery in the
  finished codebase, judged by `Comparing options`), root-cause fix (also
  `Comparing options`), or codebase-improving refactor (the `## Comparison`
  codebase criterion) — or `none`.
- Pros and cons (per `Comparing options`): the `## Comparison` criteria,
  including what it adds and deletes and when it pays off.
- Constraints (omit if none): repository rules, hooks, or limits unique to this
  option, each with why it exists. For shared and unique constraints alike, main
  takes each rule and reason from the handoffs in hand, dispatches the
  `## Comparison` `locator` for any missing reason, and writes
  `reason not recorded` only when that returns none.

Main adds each of these options itself when its condition holds and no
researcher returned it, each presented in the same form:

- Change the rule: when the drafted approach exists only to work around a
  repository rule, hook, or limit, the option is to change that rule instead.
- Do nothing: when the problem is rare, cosmetic, or an edge case that neither
  crashes nor breaks the simulation, the option is to drop the change (on a
  `/next-plan` claim, the rejection route below) and document the behavior as
  acceptable at its owning `AGENTS.md` section or code comment; main recommends
  it when every other option adds machinery. Never offered for a reachable
  race ([`change-workflow.md`](change-workflow.md) `### Resolving Ambiguity`).

Main proposes one combination whenever parts of different options are
compatible and together serve the objective better than either alone, presented
as its own option in the same form. When the recommendation passes over a wider
option that would still improve the codebase, the recommendation names that
option as a follow-up Plan candidate; when the user asks for it, main routes it
through `/create-follow-up-plans`.

Main then gives a recommendation and asks verbatim:

> Which approach should this change use: the drafted plan as written, or one of
> the other options above?

The user picks at most one option or combination, and main takes it down the
route that matches the change:

- Tier-2+ change that is not a claimed Plan: the choice goes back to
  `/prepare-change` as a fixed decision for a redraft, and the Plan review
  reviews run on the redraft.
- `/next-plan` claim: when the user chooses an alternative other than the
  drafted plan, it goes back to `/prepare-change` (`mode: claimed-plan`) as a
  fixed decision for a redraft before the Plan review reviews run on the
  redrafted snapshot; keeping the drafted plan proceeds to Plan review on the
  existing snapshot. A "do nothing" choice is a user-authorized Plan rejection
  routed through [`next-plan/SKILL.md`](../skills/next-plan/SKILL.md)
  `## Steps` step 10.
- Tier 1: there is no plan file, so main adopts the chosen approach directly and
  describes it in the report.
