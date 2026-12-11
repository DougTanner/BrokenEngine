---
name: create-follow-up-plans
description: >-
  Converts proven pre-existing or out-of-scope Change Workflow residuals into
  evidence-backed follow-up Plans under `Documents/Plans/<area>/` (or
  `Projects/<Project>/Documents/Plans/<area>/` for private project files) with
  tracked scheduler metadata. Never route an in-scope retained-core acceptance
  failure out of the active change; only an accepted Review and resolve
  correctness deferral of a separable finding or cleanly backed-out sub-part
  qualifies. Also records non-duplicate review findings, three-entry workflow
  incidents, and standing-landing, `/save-plan`, or Review and resolve
  correctness wrap-up follow-up Plans.
allowed-tools: [Read, Write, Edit, Glob, Grep, PowerShell]
---

# Create Follow-up Plans

## Purpose

Turn eligible residuals into evidence-backed executable debt Plans, placed and
given tracked scheduler metadata as `Documents/Plans/AGENTS.md`
`## Git-backed scheduler` and `## Plan files` define.

## When to use

- A Change Workflow residual is proven pre-existing or outside the approved
  implementation boundary of the active change.
- Review findings must be recorded without duplicating an existing Plan.
- A key of `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`
  reaches its third entry.
- Standing landing confirmation
  ([`landing-recovery.md`](../finalize-changes/references/landing-recovery.md))
  needs a follow-up Plan, `/save-plan` needs a companion Plan for saved-file
  gaps bare `/next-plan` will not pick up, or under
  [`change-workflow.md`](../../references/change-workflow.md) Review and
  resolve correctness main accepts a separable deferral or a back-out whose
  removal has been verified.
- Not for these proposals, which the worker rejects, stating why:
  - an in-scope working-core acceptance failure, or broken code or a regression
    the active change would leave behind, including required structural work:
    it remains a blocker in the active change;
  - a worker's deviation from a handoff form the emitting skill correctly
    declares: the skill's text is already correct and the deviation is
    worker conduct;
  - a stale, disproven, fixed, stylistic-only, or evidence-free proposal.

## Inputs

Dispatch one `implementer` per `../../references/subagent-reporting.md`
`## Task brief` with these fields:

- `Objective` — the active intent or plan the proposals arose from.
- `Scope` — affected symbols and files, session changed files, and any
  completing `/next-plan` Plan's repo-relative path.
- `Fixed decisions` — prior reviewer or user decisions to preserve.
- `Evidence` — cite readable review outputs, diagnostic/measurement files, and
  handoffs per `## Task brief`; keep disposition, proven root cause, originating
  step/unmet criterion, residuals, and `/verify-external-claims` rows inline, or
  supply the standing-landing, `/save-plan`, or Review and resolve correctness
  wrap-up evidence in [`references/worker.md`](references/worker.md) `## Rules`.
- `Session provenance` — tooling-friction follow-ups only (else `none`);
  `/next-plan` runs source values per
  `.agents/skills/next-plan/references/follow-up-provenance.md`.

The worker uses the repository Plan-file writer script; omit any writer from the
brief.

## Handoff

Return the shared handoff (`.agents/references/subagent-handoff.md`
`## Handoffs`), including every proposal once. `Findings` and `Build required`
are `none`. `Changed files` carries only path and disposition: created Plan
path, updated Plan path with each changed region (`prose`, `dependsOn`,
`tier`), support-folder file with its Plan path, or each deleted
`WorkflowIncidents/<id>.json` entry path with its key. `Decisive checks`
carries only the machine-checked `plan validate` verdict, or `not run` when no
Plan was created or extended, and the verification/finalization route.
`Residuals` names unrecorded items, conflicts, or blockers with reason, or
`none`. One declared extension field above `Findings` carries one row per filed
or duplicate-mapped proposal, taking a created Plan's tier from the writer
result and any other Plan's from its metadata marker:

```text
Plan mapping:
<proposal ID, else its path:line in a cited list, else the brief's name for it> — <Plan path> ## <each section holding its evidence> — created | extended | mapped unchanged — Tier <n> — <original criterion ID, else its position in the approved request or brief, or none when no criterion applies>
```

## References

- [`references/worker.md`](references/worker.md) — private: read it only if you
  are the session executing this skill. Worker entry: the steps and the rules
  governing them.
