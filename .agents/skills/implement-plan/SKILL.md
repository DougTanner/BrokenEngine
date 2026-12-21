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
`## Task brief`): set `Fixed decisions` on snapshot-backed dispatches to
un-snapshotted post-plan user changes (`none` otherwise), plus:

- `Scope`: final approved plan/card (cited once per `## Task brief` when
  present), assigned items (section and label/bullet), and allowed file scope;
- session baseline used for all attribution;
- pre-existing ownership snapshot naming every already changed or untracked
  path and its owner/outcome (`none` is valid).

## Handoff

Return the shared handoff form in
[`../../references/subagent-handoff.md`](../../references/subagent-handoff.md)
(`## Handoffs`), extended with the fields below; a row that refers to an item,
check, or assumption the plan, card, or brief holds cites it by ID, or by
section and bullet when it has none, in place of its wording:

- `Affected-site triggers` — one row each: kind, symbol/pattern, and search
  scope; or `none found`.
- `Reviewer focus areas` — one row per open risk not under `Residuals`: verify X
  holds when Y, or the criterion ID alone when a plan or card check settles it;
  an area a specialist skill names gets a row only for such a risk; or none.

Each shared `Build required` row names its distinct target and that target's
configuration/platform inline in every case; when the field would push the
handoff past the shared character cap, only the per-file attribution — which
selected project-member `.cpp` belongs to which target, and which targets
consume a changed header — moves with the overflow below. Shared `Residuals`
carries one row, with evidence, for each blocker; each assigned item, and each
check the slice ran or the brief's `Acceptance` lists, that is unfinished,
contradicted, or failed; and each runtime check whose setup, action,
observation, or required evidence no cited source holds, naming the missing
part. `Status: PASS` with `Residuals: none` means every assigned item was
implemented. A shared `Decisive checks` row is
`<check> — <verdict> — <decisive count or value, if any>`: one per recorded
build, static-check, or test command, and one
`same-context audit: <n> risks checked, <m> open` row; any other focused read,
search, or trace gets no row there, even one run as a shell command.

In each shared `Changed files` row, give as its region only the changed
functions, types, or sections, or `whole file` for a file the slice adds or
deletes. Past the shared character cap, the overflow file cited under `Evidence`
follows `../../references/subagent-handoff.md` `## Handoffs`. Build requests
must be executable without rediscovery wherever the per-`.cpp` detail sits,
inline or in that cited file: it names the exact target, configuration/platform,
and selected project-member path, and each changed header names every consuming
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
