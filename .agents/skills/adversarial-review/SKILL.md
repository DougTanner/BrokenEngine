---
name: adversarial-review
description: >-
  Scoped fresh-eyes review that tries to disprove a Tier-3 change across every
  changed artifact type. Use automatically only for Tier-3 changes, when
  correctness review leaves one concrete reachable unresolved failure
  hypothesis, or when the user requests an adversarial second opinion on a
  supplied diff. Findings only; never edits.
allowed-tools: [Read, Grep, Glob, PowerShell]
---

# Adversarial Review

## Purpose

Attempt to disprove a change across every changed artifact type and report the
reachable failures that survive refutation.

## When to use

- A Tier-3 change (see `.agents/references/risk-tiers.md`).
- Correctness review leaves one concrete unresolved reachable hypothesis.
- The user requests an adversarial second opinion on a supplied diff.

## Inputs

Dispatch one delegated `reviewer` per
[`subagent-reporting.md`](../../references/subagent-reporting.md)
`## Delegated execution context`.

Require the complete changed-artifact list; plan or intent with declared
invariants; approved Tier-3 triggers (see `.agents/references/risk-tiers.md`)
or the exact unresolved reachable hypothesis; and relevant prior findings,
residuals, and focus areas. Cite prior findings under the readable
review-output rule in `.agents/references/change-workflow.md` `### Subagents`.

Whenever a session baseline exists, the complete changed-artifact list is the
`entries` rows and their `class` values from the read-only inventory, which the
caller hands the reviewer as a file: create `Temp/` if absent, in a call of its
own, then run
`pwsh -NoProfile -NonInteractive -File .agents/scripts/Get-SessionChangeInventory.ps1 -RepositoryRoot '<absolute repository toplevel>' -Baseline <full 40-character SHA> -OutputPath Temp/adversarial-review-inventory.json`
(add `-Head <commit>` for a committed head, `-IncludeUntracked` for untracked
files, and `-SinceLastRound` when the printed row's scope carries it). Pass
that path to the reviewer only after the run's summary line names status
`pass`; otherwise, or with no summary line, do not dispatch and report the
complete changed-artifact list unavailable. The reviewer reads `status` and
`truncated` from the file and returns `BLOCKED` unless they are `pass` and
false. Never enumerate the changed artifacts inline.

For a direct user request about a supplied diff, treat the supplied intent,
declared invariants, and behavioral or contract statements expressed by the diff
as the authorized hypotheses. If no briefing exists, reconstruct these inputs
from conversation history. Do not turn either case into an open-ended repository
audit.

## Handoff

Return the shared handoff form in
[`../../references/subagent-handoff.md`](../../references/subagent-handoff.md),
extended with these fields:

- `API verification requests` — one row each: symbol/rule, exact proposition,
  dependent finding ID, applicability, official source; or none.
- `Traced clean` — one row each on the form
  `<hypothesis> — <decisive refutation> path:line`; or not applicable. A longer
  trace follows the over-cap file rule in
  [`../../references/subagent-handoff.md`](../../references/subagent-handoff.md),
  `## Handoffs`.

Each shared `Residuals` row names a pre-existing/out-of-scope defect or missing
evidence; use `none` when absent.

Each `Findings` row is one line on this form:

```text
ADV### Critical|High|Medium|Low path:line — claim — reachable evidence and smallest correction
```

`Changed files` and `Build required` are `none` because this findings-only
review never edits a file.

Use `NEEDS_ACTION` for findings or pending external verification and `BLOCKED`
only when required evidence could not be obtained. Grade each finding by
[`../../references/subagent-handoff.md`](../../references/subagent-handoff.md)
`## Severity`. Use `PASS` only when the disproof attempt is complete and clean.

## References

- [`references/worker.md`](references/worker.md) — private: read it only if you
  are the session executing this skill. The steps and rules the dispatched
  reviewer follows.
