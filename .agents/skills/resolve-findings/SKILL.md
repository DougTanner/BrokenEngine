---
name: resolve-findings
description: >-
  Resolve an explicitly accepted review finding, compile failure, or runtime
  failure within the Broken Engine Change Workflow. Use for delegated fix work.
allowed-tools: [Read, Grep, Glob, Edit, "Bash(git diff *)", "Bash(git status *)", PowerShell]
---

# Resolve Findings

## Purpose

Fixes only the review findings, compile failures, and runtime failures the
manager explicitly accepted and assigned, and returns the fix handoff. Runs
inside one delegated `implementer` that does not delegate.

## When to use

- The manager has accepted a review finding, compile failure, or runtime failure
  and assigns the fix.

## Inputs

Supply `../../references/subagent-reporting.md` `## Task brief` fields plus:

- which accepted items to fix, each cited per `## Task brief` above, plus:
  - for a finding returned only in a native handoff, its ID, its locator
    (`path:line`, or report path and selector), and only what no readable file
    holds, such as the reason and any replacement text;
  - for a comment such a finding quotes, the first two and last two words of
    each quoted sentence or fragment, in place of the quote;
- classification: intent `conformance` or `plan_delta`, and scope
  `non_structural` or `structural`;
- assigned files/functions, session baseline, and pre-existing ownership
  snapshot;
- known build target/configuration when relevant.

The worker reads the cited files and current source, confirms the cause, and
picks the focused check (`Invoke-StaticChecks.ps1` is main-owned). A detail
those sources hold is not missing. Reconstruct a missing one only when the
assignment and worktree make it unambiguous. Otherwise do not edit; report the
missing input as a residual.

Accept only `conformance + non_structural`. Report
`PLAN DELTA REQUIRED: yes` without editing when the correction would change
approved behavior, scope, acceptance criteria, or verification obligations, or
would add a guard, option, or recovery path for a case the approved plan does
not cover; the manager defers that addition through `/create-follow-up-plans`
or asks the user. Structural work also returns to the manager: an in-scope
acceptance failure blocks the active change; proven pre-existing or
out-of-scope work may become a follow-up; user-approved expanded scope
re-enters `/implement-plan` after the manager updates the authoritative plan.

## Handoff

Return the shared handoff form in `../../references/subagent-handoff.md`,
extended with one compact item table and these fields:

```markdown
| Item | Result | Confirmed root cause and evidence | Fixed region |
|---|---|---|---|
| <item> | <change made, or none with reason> | <review finding ID or locator; else cause and path:line or log evidence; plus any new or narrowed cause and evidence> | <path:line or none> |
```

State each focused check run once, as a shared `Decisive checks` row naming
the items it settles and its result. Each cell holds its value and at most one
clause; the reasoning behind it follows the over-cap file rule in
`../../references/subagent-handoff.md`, `## Handoffs`.

- `PLAN DELTA REQUIRED` — `no`, or `yes` with the reason and the manager
  action.
- `Affected-site triggers` — one row each: kind, symbol/pattern, and search
  scope; or `none found`.
- `External/API verification requests` — one row each: symbol/rule,
  proposition, dependent item, version/configuration, and candidate official
  source; or none.
- `Reviewer focus areas` — the condition the independent verifier must try to
  disprove, or none.

Name each changed file once; past the shared character cap, the overflow file
cited under `Evidence` follows `../../references/subagent-handoff.md`
`## Handoffs`. Each shared `Build required` row names its distinct target and
that target's configuration/platform inline in every case; only the per-file
attribution — which selected project-member `.cpp` belongs to which target, and
which targets consume a changed header — moves with the overflow. Build
requests must be executable without rediscovery wherever the per-`.cpp` detail
sits, inline or in that cited file. Each
shared `Residuals` row names the unresolved or out-of-scope item, its
evidence, and the next owner/action. A requested build is `builder` work
dispatched by the manager, not a passed check. The manager dispatches
independent verification as a separate role after the fix and required checks
complete. Use `PASS` when every assigned item is fixed with no fix-work
residual, `NEEDS_ACTION` when manager action remains, and `BLOCKED` when a
missing required input prevents work.

## References

- [`references/worker.md`](references/worker.md) — private: read it only if you
  are the session executing this skill. Fix steps and rules for the dispatched
  worker.
