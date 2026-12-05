<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T20:40:18.138Z","dependsOn":[],"tier":2} -->
# Fix: `/plan-audit` `## Inputs` scope wording can read as keeping a claimed Plan's scope verbatim after an alternatives redraft

## Context

Observed symptom: during `/next-plan` step 4, after the user picked a
non-drafted `/plan-alternatives` option, main's redraft brief to
`/prepare-change` (`mode: claimed-plan`) told the `planner` to keep the claimed
Plan's `## In scope` and `## Out of scope` verbatim so the Plan review heading
checks would pass. The superseded scope stayed operative, both Plan reviewers
flagged it, and a fresh `planner` rewrote it. On 2026-11-27
(`agy/c713a8cd-3dd5-4c92-99cc-62d286502180`) the brief treated the
heading-presence flags as requiring the verbatim original scope; two further
sessions (2026-11-23 and 2026-12-05) recorded the same friction.

The `/prepare-change` side of that friction is addressed in
`.agents/skills/prepare-change/SKILL.md` `## Inputs` (an alternatives-redraft
input form stating that the pick replaces the parts of the claimed Plan's scope
sections it supersedes, and that the `headings` values need only both headings
present) and `.agents/skills/prepare-change/references/claimed-plan.md`
`## Snapshot`.

Remaining candidate, raised by Plan review as finding `PA-F-002` (Low,
accepted) and not confirmed: `.agents/skills/plan-audit/SKILL.md:35-41`
(`## Inputs`, first bullet) requires the supplied plan file to carry its
`## In scope` and `## Out of scope` sections "headings verbatim, with their
content intact". Main reads `/plan-audit` `## Inputs` when briefing the audit
right after a claimed-Plan redraft, and that phrase can read as requiring the
claimed Plan's original scope content rather than the redrafted snapshot's,
matching the 2026-11-27 heading-presence wording. The check the phrase
justifies reads heading presence only:
`.agents/skills/plan-audit/scripts/Invoke-PlanCitationsCheck.ps1:358-361`
(`headings.inScopePresent`, `headings.outOfScopePresent`).

Root cause unconfirmed: whether this wording, rather than the `/prepare-change`
gap alone, pushed a brief toward verbatim claimed-Plan scope has not been
shown.

## Design

First confirm or rule out the root cause from the current tree and this
Plan's `## Context`: decide whether `/plan-audit` `## Inputs` wording can still
lead main to brief a redraft `planner`, or the audit, to keep superseded
claimed-Plan scope, given the current `/prepare-change` `## Inputs`
alternatives-redraft form. If it cannot, record that finding and complete with
an empty realized change.

If it can, make the smallest fix inside `## In scope`. Recommended direction
(the author's, because the phrase's purpose is the heading-presence check): word
the first `## Inputs` bullet so the supplied file's two scope sections are the
plan's current scope, the snapshot's own after any approved redraft, with the
headings present for the citation check, instead of implying the claimed Plan's
original content. If root-causing shows the fix lies outside that region,
surface it for re-planning instead of widening scope.

## Critical files

- `.agents/skills/plan-audit/SKILL.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to `.agents/skills/plan-audit/SKILL.md`
  `## Inputs` first bullet (`:35-41`)

## Out of scope

- `.agents/skills/plan-audit/SKILL.md` outside the `## Inputs` first bullet
- `.agents/skills/plan-audit/references/worker.md`
- `Invoke-PlanCitationsCheck.ps1` behavior
- `.agents/skills/prepare-change/`, `.agents/skills/next-plan/SKILL.md`, and
  `.agents/references/plan-alternatives.md`
- Any transcript path or transcript text in the repository

## Risk tier and invariants

Tier 2 (scoped tool behavior: the `/plan-audit` input contract main briefs
from, `.agents/references/risk-tiers.md` `### Risk tiers`). Invariants: the
audit still takes the plan only as a file path whose body carries both scope
headings; the two scope-heading checks in `Invoke-PlanCitationsCheck.ps1`
(`headings.inScopePresent`, `headings.outOfScopePresent`) stay presence-only.
No C++, shader, determinism/CRC, serialization, replay, wire, affinity,
threading, allocation, build, or live `/agent-harness` exposure.

## Acceptance criteria

- The recorded symptom no longer reproduces: a read of
  `.agents/skills/plan-audit/SKILL.md` `## Inputs` shows it no longer states or
  implies that the supplied plan's scope sections must hold a claimed Plan's
  original content after an approved alternatives redraft, while still
  requiring both headings present for the citation check; or the root-cause
  investigation records why the current wording cannot cause it and the change
  is empty.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.

## Notes

- Minor independent file overlap with
  `Documents/Plans/ChangeWorkflow/FixPlanningStepContradictions.md`, which
  edits other regions of `.agents/skills/plan-audit/SKILL.md`
  (`## Purpose` and the approved-card `## Inputs` bullet); no directional
  dependency.
