---
name: plan-alternatives
description: >-
  Explore materially different ways to make a change before its plan reviews:
  dispatch blind, one-shot `researcher` workers on fixed axes, compare their
  candidates against the drafted approach, and present every returned
  candidate to the user. Use when the change adds new code or modifies
  non-documentation behavior (/plan-simplicity-review `## When to use`
  defines both), both at the Change Workflow Prepare and explore alternatives
  step and from a /next-plan claim once the Plan is verified. A new
  Collection, manager, or subsystem API routes to /external-design-interface
  instead, and a saved but unclaimed Plan waits for its claim.
allowed-tools: [Read, Grep, Glob]
---

# Plan Alternatives

## Purpose

Answer one question before the Plan review step: is there a materially different
way to do this? Main dispatches one to three blind `researcher` workers on fixed
axes, compares their candidates against the drafted approach, and reports that
the original stands or puts every returned candidate, and any option main adds
itself, to the user, who picks at most one option or combination.

## When to use

- The Change Workflow Prepare and explore alternatives step, after
  `/prepare-change` drafts the plan at Tier 2+ or after main fixes the intended
  change at Tier 1, whenever the trigger in
  [`../plan-simplicity-review/SKILL.md`](../plan-simplicity-review/SKILL.md)
  `## When to use` fires.
- From a `/next-plan` claim, after the preparation `planner` verifies the Plan
  and before the Plan review reviewers, whenever that same trigger fires.
- Not for a new Collection, manager, or subsystem API:
  `/external-design-interface` already produces three designs and replaces this
  skill for that case.
- Not from a saved but unclaimed Plan; such a Plan gets this step when it is
  claimed.

## Inputs

Main's dispatch recipe, including every field each researcher's brief carries,
is the Change Workflow Prepare and explore alternatives step; the brief itself
is the shared task-brief form in
[`../../references/subagent-reporting.md`](../../references/subagent-reporting.md)
`## Task brief`.

## Handoff

Each researcher returns these extension fields, one row each and each row one
line, followed by the shared handoff lines with `Build required: none` and
`Status: PASS` for a returned candidate or a reported empty axis (neither is a
finding); `BLOCKED` only when the brief or a cited path cannot be read:

```text
Axis: <1 Reuse | 2 Remove the need | 3 Reshape>
Candidate: <name, or "no viable candidate on this axis", which sets every row below Mechanism to none>
Mechanism: <the concrete mechanism, or the reason no candidate exists>
Critical files: <3-5 repository paths>
Adds/Deletes: <what it adds; what it deletes>
Invariant surfaces: <surfaces it touches, or none>
Existing guarantees: <what the code already guarantees that it relies on, such as ordering, ownership, or failure handling; or none>
Self-serving machinery: <new state or code that exists only to make this mechanism work, not to meet the objective; or none>
Pays off when: <the condition that makes it the right call>
```

Keep `Decisive checks` to concise option-specific verdicts (one check/result per
key fact, no verification rationale). Keep supporting or quoted source text out
of every row; cite supporting paths and selectors under `Evidence`. Read-only
researchers stay under the `../../references/subagent-handoff.md` `## Handoffs`
cap (no `Temp/` overflow).

## References

- [`references/worker.md`](references/worker.md) — private: read it only if you
  are the session executing this skill. The steps and rules the dispatched
  researcher follows.
- [`../../references/plan-alternatives.md`](../../references/plan-alternatives.md)
  — main's post-return comparison, presentation, and routing reference.
- [`../../references/subagent-reporting.md`](../../references/subagent-reporting.md)
  `## Task brief` — task-brief fields.
- [`../../references/subagent-handoff.md`](../../references/subagent-handoff.md)
  — the shared handoff form.
- [`../plan-simplicity-review/SKILL.md`](../plan-simplicity-review/SKILL.md) —
  the trigger this skill shares.
