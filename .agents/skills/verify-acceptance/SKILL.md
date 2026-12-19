---
name: verify-acceptance
description: >-
  Verify a completing stage's acceptance table: map every approved criterion and
  invariant to evidence that settles it on its own. Use at the Change Workflow
  Verify the acceptance table step when a stage completes without landing. Runs
  inside one fresh read-only delegated `reviewer`; findings only, never edits,
  and never the landing acceptance table.
allowed-tools: [Read, Grep, Glob, PowerShell]
---

# Verify Acceptance

## Purpose

Verifies a completing stage's approved acceptance criteria and invariants
against settling evidence and returns the stage's acceptance verdict (see
`## Handoff`).

## When to use

- The Change Workflow Verify the acceptance table step, for a stage completing
  without landing.
- Not for a stage that lands in the same session: that table comes from the
  Verify and land step's landing table, which
  [`/finalize-changes`](../finalize-changes/SKILL.md) owns and builds itself
  from the prepared diff.
- Not as a separate dispatch where the Review and resolve correctness combined
  pass applies:
  [`/coherence-review`](../coherence-review/SKILL.md)'s combined pass is that
  reviewer and runs this skill's mapping as its acceptance component.

Run in the delegated execution context of
[`subagent-reporting.md`](../../references/subagent-reporting.md)
`## Delegated execution context`, in a context
that did not produce the work.

## Inputs

- The approved acceptance criteria and invariants — by citation of the execution
  card where one exists, otherwise verbatim from the approved request — plus
  every deferral claim and its Plan mapping recorded on the execution card (or
  in the acceptance brief when there is no card) under
  [`change-workflow.md`](../../references/change-workflow.md) Review and resolve
  correctness (the reviewer determines eligibility).
- The approved tier, which fixes the evidence ceiling. At Tier 1 that ceiling
  admits no `/agent-harness` acceptance check.
- The changed files and regions the stage covers, plus the review row's `Head`
  when one applies.
- The evidence locations: handoffs, command output, logs, `Temp/` files, or the
  repository paths a check reads.

Return `BLOCKED` naming the missing input when the criteria or the changed
bytes are unavailable.

## Handoff

Return the shared handoff form in
[`subagent-handoff.md`](../../references/subagent-handoff.md) `## Handoffs`,
with one declared extension section above `Findings`:

```text
Criteria: <passed>/<retained> passed[, <deferred> deferred]
<criterion or invariant> — <evidence citation> — FAIL
```

Only the retained criteria and invariants that did not pass (including any
ineligible or missing-Plan deferral) follow the count line, in the approved
order; an unsettled item counts as not passed and its row cites the check it
lacks. Verified deferrals move out of `<retained>` into the optional `deferred`
suffix, citing their tracked Plan paths in `Decisive checks`. The evidence cell
cites where the settling observation lives — a path plus selector, or the
`Decisive checks` row that settles it — and never restates it. `Status` is
`PASS` only when the count line reports every retained item passed; any listed
row is `NEEDS_ACTION` with a matching `Findings` row. A worker running this
skill inside its own task reports its decisive `Criteria` count line under the
run-as-evidence rule in
[`subagent-handoff.md`](../../references/subagent-handoff.md) `## Handoffs`.
`Changed files` and `Build required` are `none`, because this read-only review
changes no file.

## References

- [`references/worker.md`](references/worker.md) — private: read it only if you
  are the session executing this skill. The mapping steps and rules the
  dispatched reviewer runs.
