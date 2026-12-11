---
name: implement-plan
description: >-
  Dispatch and perform one assigned slice of an approved Broken Engine plan,
  followed by a same-context audit of the implementation assumptions. Use for
  Change Workflow implementation work, including disjoint slices.
allowed-tools: [Read, Write, Edit, Glob, Grep, "Bash(git diff *)", "Bash(git status *)", PowerShell]
---

# Implement Plan

## Purpose

One `implementer` makes the smallest complete change for its assigned slice of
an approved plan, then audits its own implementation assumptions in the same
context, and returns a handoff of changed files, triggers, and residuals.

## When to use

- Change Workflow implementation work, including one disjoint slice of it.
- If already running as the assigned worker, do not dispatch again.

## Inputs

The main session reads this skill, then dispatches exactly one `implementer`
with a self-contained brief and no inherited conversation context — fresh on
Claude or `fork_turns: "none"` on Codex, per the authoritative default in
[`../../references/subagent-reporting.md`](../../references/subagent-reporting.md)
`## Delegated execution context`.
That worker performs both implementation and its same-context assumption audit.

Supply the task-brief fields
([`../../references/subagent-reporting.md`](../../references/subagent-reporting.md)
`## Task brief`): set `Acceptance` to the assigned items' focused self-checks
when no plan/card is cited (`none` otherwise), and `Fixed decisions` on
snapshot-backed dispatches to un-snapshotted post-plan user changes (`none`
otherwise), plus:

- `Scope`: final approved plan/card (cited once per `## Task brief` when
  present), assigned items (section and label/bullet), and allowed file scope;
- session baseline used for all attribution;
- pre-existing ownership snapshot naming every already changed or untracked
  path and its owner/outcome (`none` is valid).

## Handoff

Return the shared handoff form in
[`../../references/subagent-handoff.md`](../../references/subagent-handoff.md)
(`## Handoffs`), extended with the fields below; a field naming a plan or card
check also gives its criterion ID:

- `Affected-site triggers` — one row each: kind, symbol/pattern, and search
  scope; or `none found`.
- `Reviewer focus areas` — verify X holds when Y, or for a check the plan or
  card holds, its citation plus only the new focus; or none.
- `Runtime acceptance requests` — cite the plan/card path plus needed `##`
  selector per `subagent-handoff.md` `## Handoffs`, then add one row per
  criterion missing setup, action, observation, or required evidence there
  (only the missing parts); give all four parts when no cited home exists; or
  none.

Each shared `Build required` row names its distinct target and that target's
configuration/platform inline in every case; when the field would push the
handoff past the shared character cap, only the per-file attribution — which
selected project-member `.cpp` belongs to which target, and which targets
consume a changed header — moves with the overflow below. Each shared
`Residuals` row names a contradiction, incomplete item, or blocker with
evidence, using `none` when absent. Shared `Decisive checks` rows carry
recorded build, static-check, or test command output, one verdict row per
brief `Acceptance` item when no plan or card is cited, and one
`same-context audit: <n> risks checked, <m> open` row, never a row per other
focused read, search, or trace, even one run as a shell command; a successful
command row carries its verdict and decisive count or value, not matched lines
or symbols. Each open risk also appears as a `Residuals` or
`Reviewer focus areas` row.

In each shared `Changed files` row, give as its region the changed functions,
types, or sections (or `whole file` for a file the slice adds or deletes), and
the assigned item (section and label/bullet) each one realizes, and only those.
Past the shared character cap, the overflow file cited under `Evidence` follows
`../../references/subagent-handoff.md` `## Handoffs`. Build requests must be
executable without rediscovery wherever the per-`.cpp` detail sits, inline or
in that cited file: it names the exact target, configuration/platform, and
selected project-member path, and each changed header names every consuming
target and configuration/platform. The manager dispatches the assigned
build/runtime role and routes its concise result or later fix work.

## References

- [`references/worker.md`](references/worker.md) — private: read it only if you
  are the session executing this skill. The steps and rules the dispatched
  worker follows.
- [`../../references/subagent-reporting.md`](../../references/subagent-reporting.md)
  `## Task brief` — task-brief fields.
- [`../../references/subagent-handoff.md`](../../references/subagent-handoff.md)
  — the shared handoff form.
