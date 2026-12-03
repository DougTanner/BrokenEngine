<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-02T21:56:54.696Z","dependsOn":[]} -->
# Align coherence-review combined acceptance pass with verify-acceptance

## Context

`.agents/skills/verify-acceptance/SKILL.md:62-74` defines the acceptance pass
condition so that verified Review and resolve correctness back-out deferrals
move out of `<retained>` into the optional `deferred` suffix (citing their
tracked Plan paths in `Decisive checks`) and `Status` is `PASS` when every
retained item passed.

`.agents/skills/coherence-review/references/worker.md:37-42` (step 8) governs
the acceptance component of a Tier-1 combined review
(`.agents/scripts/SessionChangeInventory.psm1:1067`) when a stage completes
without landing, and still states: "This component passes when every approved
criterion and invariant maps to such evidence." Because that wording requires
every approved item rather than deferring to `/verify-acceptance`'s pass
condition, a Tier-1 combined review can reject a stage whose retained items all
passed and whose back-out deferral was verified against a tracked Plan.

This mismatch was identified as a `High` `/external-skill-creator` validate-mode
finding on `.agents/skills/verify-acceptance` and deferred outside the active
review-loop diagnosis wrap-up change because
`.agents/skills/coherence-review/references/worker.md` was outside that change's
scope.

## Design

Recommended approach (author recommendation; rationale: keeps
`/verify-acceptance/SKILL.md` as the single owner of the acceptance pass
condition per root `AGENTS.md` progressive disclosure, matching how step 7 at
`.agents/skills/coherence-review/references/worker.md:34` delegates each carried
cleanup check to its own skill's pass condition):

- In `.agents/skills/coherence-review/references/worker.md` step 8 (lines
  40-41), replace "This component passes when every approved criterion and
  invariant maps to such evidence." with "This component passes on that skill's
  `PASS` condition."

## Critical files

- `.agents/skills/coherence-review/references/worker.md`
- `.agents/skills/verify-acceptance/SKILL.md` (read-only owner of the pass
  condition)

## In scope

- `.agents/skills/coherence-review/references/worker.md` (step 8 pass-condition
  sentence, lines 37-42)

## Out of scope

- `.agents/skills/verify-acceptance/SKILL.md` and `references/worker.md`
- `.agents/skills/coherence-review/SKILL.md`
- `.agents/scripts/SessionChangeInventory.psm1` and all other scripts, C++, or
  GLSL files

## Acceptance criteria

- `.agents/skills/coherence-review/references/worker.md` step 8 defers its
  acceptance component pass condition to `/verify-acceptance` so verified Review
  and resolve correctness back-out deferrals do not fail a Tier-1 combined
  review.
- `Invoke-StaticChecks.ps1` passes (`validate-skill`, `line-length`,
  `markdown-links`, `file-hygiene`) and `/external-skill-creator` validate mode
  passes on `.agents/skills/coherence-review`.

## Notes

- Change Workflow tier: Tier 1 — mechanical instruction alignment in one skill
  reference file, with no script, public signature, or invariant changes.
- No C++, GLSL, determinism/CRC, serialization, wire, replay, affinity,
  threading, allocation, build, or live-harness exposure.
