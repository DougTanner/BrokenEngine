<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T17:13:20.982Z","dependsOn":[]} -->
# Fix: .agents/skills/next-plan step 8 pre-edit reuse citation

## Context

`.agents/skills/next-plan/SKILL.md` `## Steps` step 8 (lines 152-157) says the
Implement and propagate step's pre-slice gate runs any remaining or stale
pre-edit checks "under `/verify-acceptance`'s changed-inputs rule". No text
under `.agents/skills/verify-acceptance/` uses the words "changed-inputs" or
"changed inputs". The nearest rule is
`.agents/skills/verify-acceptance/references/worker.md` `## Rules` (lines
55-56: "Evidence must come from the stage's current bytes. Re-read or re-run a
check whose inputs changed after it first ran."), which governs the dispatched
acceptance reviewer's evidence and sits in a file its `SKILL.md` marks private
to the session executing that skill.

The rule that does decide which pre-edit results main reuses and which it reruns
is `.agents/references/change-workflow.md` `#### Step 4 — Implement and
propagate`, `Order:` paragraph (lines 298-302: rerun deferred, unstarted,
invalidated, or baseline-stale `before the first edit` checks, reusing the
remaining Step 3 results), together with the Step 3 invalidation sentence (lines
272-274). Step 8 already links that file for the gate itself.

Observed effect: in a `/next-plan` run main searched
`.agents/skills/verify-acceptance` twice for the cited rule, found nothing, and
decided reuse of pre-edit results on its own.

## Design

Author's recommendation: delete the clause "under `/verify-acceptance`'s
changed-inputs rule" from step 8's parenthetical, leaving step 6's recorded
baseline citation, because change-workflow.md Step 4's `Order:` paragraph,
which step 8 already names, owns the reuse and rerun rule. If the fixing session
finds step 8 must name that rule explicitly, cite change-workflow.md
`#### Step 4 — Implement and propagate` instead of restating it.

## Critical files

- `.agents/skills/next-plan/SKILL.md`

## In scope

- `.agents/skills/next-plan/SKILL.md` `## Steps` step 8: the parenthetical
  that cites `/verify-acceptance`'s changed-inputs rule, rewrapped per the root
  `AGENTS.md` prose-wrapping directive.

## Out of scope

- `.agents/skills/verify-acceptance/` and `.agents/references/change-workflow.md`
  (their rules are correct for their owners).
- Any other text of `.agents/skills/next-plan/SKILL.md`.

## Risk tier and invariants

Tier 1 (documentation: a citation correction with no behavior, signature, or
invariant exposure). No C++, shader, build, `.pack`, replay, wire, or
live-verification exposure.

## Acceptance criteria

- `.agents/skills/next-plan/SKILL.md` step 8 cites no `/verify-acceptance`
  rule, and any rule it names for pre-edit check reuse resolves to
  change-workflow.md `#### Step 4 — Implement and propagate`.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every row
  the change triggers passing.

## Notes

Found by a `/next-plan` run checkpoint review as untrue instruction text, so it
was filed directly rather than as a
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` row.
