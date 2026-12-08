<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:38:20.084Z","dependsOn":[],"tier":2} -->
# Enforce `Role:`-first task briefs and align `/update-affected-code` citations

## Context

Four audited workflow incident keys (five rows, 2026-12-05 through 2026-12-08)
show two brief-authoring contract gaps that break automated checkpoint
projection or cause main to restate readable sources inline:

- `.agents/references/subagent-reporting.md:36-41` shows `Role:` first in the
  `## Task brief` template but never states that `Role:` must be the first
  non-blank line with no leading preamble (e.g., `Follow ...`), and
  `.agents/references/change-workflow.md:258` lists `Skill: /plan-alternatives`
  first in its `Brief fields:` recipe without placing `Role: researcher` first.
  `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1:42-43,1158-1159,1178-1189`
  checks `$firstText -like 'Role:*'` and skips all read-to-brief isolation
  matching when anything precedes `Role:` (skipping 3 `/plan-alternatives`
  briefs in one run and 13/13 delegated briefs in another).
- `.agents/skills/update-affected-code/SKILL.md:24-36` was missed when
  readable-source citation rules were consolidated in
  `subagent-reporting.md:74-87` (`## Task brief`). Its `## Inputs` still asks
  main to supply "every note that another code site may be affected. Each
  signature, semantic, layout, and identity note states the old contract and
  new contract explicitly, plus its symbol/pattern and search scope...",
  causing main to restate slice handoff triggers, symbol lists, and search
  scopes inline (3 rows, including a repeated rename/deletion list that
  conflicted with the snapshot).

## Design

Recommended approach:

1. In `.agents/references/subagent-reporting.md` (`## Task brief`, `:36-41`):
   - State explicitly that every task brief begins with `Role:` on its first
     non-blank line with no leading preamble, matching
     `Get-TranscriptProjection.ps1`'s parser contract.
2. In `.agents/references/change-workflow.md` (`Step 2`, `:258`):
   - List `Role: researcher` before `Skill: /plan-alternatives` in the
     `/plan-alternatives` `Brief fields:` recipe.
3. In `.agents/skills/update-affected-code/SKILL.md` (`## Inputs`, `:24-42`):
   - Rewrite `## Inputs` to cite `../../references/subagent-reporting.md`
     `## Task brief` and pass readable sources (approved plan/snapshot, slice
     handoff `## Affected-site triggers` / `## Reviewer focus areas`, and
     session inventory) by path and selector rather than restating contracts,
     symbols, or search scopes inline, keeping only concise inline notes for
     information not held in a readable file.

Rationale: aligning all three instruction sites with `subagent-reporting.md`
`## Task brief` and `Get-TranscriptProjection.ps1` restores automated isolation
checking and eliminates inline restatement conflicts.

## Critical files

- `.agents/references/subagent-reporting.md`
- `.agents/references/change-workflow.md`
- `.agents/skills/update-affected-code/SKILL.md`

## In scope

- Adding the `Role:`-first, no-preamble requirement in
  `.agents/references/subagent-reporting.md` `## Task brief`.
- Placing `Role: researcher` before `Skill: /plan-alternatives` in
  `.agents/references/change-workflow.md` Step 2.
- Aligning `.agents/skills/update-affected-code/SKILL.md` `## Inputs` with
  `subagent-reporting.md` `## Task brief` readable-source citation rules.

## Out of scope

- Changing `Get-TranscriptProjection.ps1`'s `Role:` parser or adding fallback
  heuristics for malformed briefs.
- Modifying `/update-affected-code`'s search execution steps or `## Handoff`
  format.

## Risk tier and invariants

- **Tier 2** (instruction edits changing agent behavior, per
  `.agents/references/risk-tiers.md`).
- Invariants: `subagent-reporting.md` remains the single owner of the
  `## Task brief` citation and field-order rules (progressive disclosure);
  `/update-affected-code` still returns `BLOCKED` when the ownership boundary,
  controlling intent, or a required old/new contract cannot be resolved from
  cited sources or inline notes.

## Acceptance criteria

- `subagent-reporting.md` `## Task brief` states that `Role:` is the first
  non-blank line with no preamble.
- `change-workflow.md` Step 2 `/plan-alternatives` `Brief fields:` lists
  `Role: researcher` before `Skill: /plan-alternatives`.
- `update-affected-code/SKILL.md` `## Inputs` cites `subagent-reporting.md`
  `## Task brief` and directs citing readable slice handoff and snapshot
  sections rather than restating triggers, contracts, or search scopes inline.
- The static-checks runner (`Invoke-StaticChecks.ps1`) reports every triggered
  row passing.

## Notes

- Pre-existing workflow friction consolidated from audited `WorkflowIncidents.md`
  entries for `subagent-reporting.md`, `change-workflow.md`, and
  `.agents/skills/next-plan` (`/update-affected-code` briefs).
