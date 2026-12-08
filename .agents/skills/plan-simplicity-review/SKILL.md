---
name: plan-simplicity-review
description: >-
  Review a Tier 2+ implementation plan for YAGNI/KISS violations before
  implementation: ultra-rare edge-case handling, speculative hardening,
  problems a plainly simpler mechanism or a deferred ASSERT would solve, and
  bandaid fixes that suppress a symptom instead of removing its root cause.
  Runs at Tier 2+ inside one delegated `reviewer`, in parallel with
  /plan-audit; Tier 1 skips it. Findings only, with no edits, harness work, user
  interview, or further delegation.
allowed-tools: [Read, Grep, Glob, PowerShell]
---

# Plan Simplicity Review

## Purpose

Judge one question: are the plan's changes the simplest complete way to serve
the repository? Returns findings only, each with a simpler alternative or the
options the user must choose between.

## When to use

Use this skill at Tier 2+ for every implementation plan, tracked executable
Plans and session-prepared plans alike; Tier 1 skips it.

Dispatch it once per `../../references/subagent-reporting.md`
`## Delegated execution context`, in parallel with `/plan-audit` on the same
plan snapshot.

The Change Workflow Plan review step owns the one difference rerun; any further
expansion is a separately approved planning stage.

## Inputs

Supply `../../references/subagent-reporting.md` `## Task brief` fields plus:

- Change Workflow preparation: final complete plan snapshot path (with execution
  card and resolved refinements), cited per `## Task brief`.
- Difference rerun: pre-write-in and updated plan snapshot paths, citing changed
  sections and accepted findings by selector and finding ID per `## Task brief`,
  with only review trigger and new focus inline; review only the diff between
  snapshots, using the updated snapshot as context.
- User intent and known residuals.

## Handoff

For each finding:

> `PSR-F-###` Critical|High|Medium|Low `plan-path:line` — class — concrete
> problem — simpler alternative — disposition: simplify | user-judgment —
> evidence: `<locator>`

Each finding's concrete problem, simpler alternative, and disposition appear
exactly once, as one single-line `Findings` row of the shared handoff in the
form above; every other field that refers to a finding names it by its
`PSR-F-###` ID and adds only its own required content, never restating that
finding's problem, alternative, or disposition. The class is one of
`rare-edge-case`, `speculative-hardening`, `overbuilt-mechanism`,
`assert-and-defer`, `bandaid-fix`, `plan-not-worth-executing`. The simpler
alternative is the applicable Q3-Q9 result, including Q6's root-cause fix sketch
for a `bandaid-fix`; for a `user-judgment` disposition it is instead the options
with their one-line costs and a recommendation. The evidence locator is one
stable `repository-path:line`, `plan-path:line`, supplied artifact selector, or
named command output; write `none supplied` only when Q1 classifies the case as
hypothetical because occurrence evidence is missing.

A `plan-not-worth-executing` finding cites the plan's goal or title line and is
always the only finding in the report.

Its row states what replaces the plan — nothing, or a much smaller change.

Return:

```text
Steps reviewed: <added-code and modified-artifact steps>
```

Follow that extension field with the shared handoff lines
(`../../references/subagent-handoff.md`, `## Handoffs`); this findings-only
review never changes a tracked file and never requires a build.

Use `NEEDS_ACTION` for findings and `BLOCKED` only when a required input is
missing.

## References

- [`references/worker.md`](references/worker.md) — private: read it only if you
  are the session executing this skill. The reviewer's steps and judgment rules.
- [`../../references/subagent-reporting.md`](../../references/subagent-reporting.md)
  `## Delegated execution context` — delegated execution context.
- [`../../references/subagent-handoff.md`](../../references/subagent-handoff.md)
  — the shared handoff form.
