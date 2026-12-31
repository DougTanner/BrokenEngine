<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T16:02:29.405Z","dependsOn":[],"tier":1} -->
# Correct the Codex audit's citation of removed incident lines

## Context

`Documents/Investigations/ChangeWorkflow/CodexCliWorkaroundAudit.md`
`## 5. Windows sandbox and ACL restrictions`, under `### Current workaround`
(lines 235-238), says that
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` "(lines 33, 51,
and 57)" records two failures of the Codex `read-only` sandbox. Nothing there
records them now:

- `WorkflowIncidents.md` was a table of incidents when the audit was written
  (commit `81c17f92c`). Today it holds only the rules for recording incidents
  and is shorter than line 51.
- Commit `6f12e8753` (2026-12-08) deleted the three table rows that held the
  facts. No entry file under
  `Documents/Investigations/ChangeWorkflow/WorkflowIncidents/` holds them.

The deleted rows, all with owner `.agents/scripts/Invoke-Codex.ps1`, said:

- 2026-11-22, `/adversarial-review`: the sandbox's Git ownership check refused
  access to the primary checkout.
- 2026-11-23, `/external-skill-creator` in `validate` mode, checking
  `/next-plan`: `Get-NextPlanContext` exited 1 for the same reason.
- 2026-11-23, `/external-skill-creator` in `validate` mode: the run was
  `BLOCKED` because it could not create its disposable test fixtures.

A session that runs the audit is therefore sent to evidence it cannot find.

## Design

Recommended: rewrite the bullet so it states the two failures itself, with the
dates they were seen, and cites no file for them. The facts are short, and the
audit's own checks under `### How to check if the issue still exists` already
test both. Citing the old commit instead is not recommended, because the reader
would need Git history to learn two short facts.

## Critical files

- `Documents/Investigations/ChangeWorkflow/CodexCliWorkaroundAudit.md`

## In scope

- `CodexCliWorkaroundAudit.md` `## 5. Windows sandbox and ACL restrictions`,
  `### Current workaround`: the one sub-bullet that cites
  `WorkflowIncidents.md`.

## Out of scope

- Running the audit, or changing any item's status, checks, or cleanup steps.
- `WorkflowIncidents.md` and the incident entry files.
- `.agents/scripts/Invoke-Codex.ps1` and the sandbox behavior itself.

## Risk tier and invariants

Tier 1: a documentation correction that changes no behavior
(`.agents/references/risk-tiers.md`).

- The audit still names both failures, so its checks keep their reason.

## Acceptance criteria

- The bullet states both failures and cites no line of `WorkflowIncidents.md`.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.
