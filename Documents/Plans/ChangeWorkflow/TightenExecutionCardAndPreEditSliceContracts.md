<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:38:21.461Z","dependsOn":[],"tier":2} -->
# Tighten Execution-Card Check Contracts and Pre-Edit Slice Rules

## Context

Audited workflow incidents across `.agents/references/execution-card.md`,
`.agents/skills/prepare-change/SKILL.md`, and
`.agents/skills/implement-plan/references/worker.md` show five contract gaps in
current source:

1. **Baseline comparison runs omit reproducing inputs**:
   `.agents/references/execution-card.md:41-51` requires naming the pre-change
   baseline run for comparison criteria, without requiring that baseline run to
   record its exact reproducing inputs (viewport/resolution, camera/zoom,
   client ID/seed, or fixture parameters). Omitting those inputs caused
   repeated full runner reruns and planner fixture repairs.
2. **Missing build-configuration rule for `/agent-harness` checks**:
   `.agents/references/execution-card.md:71-76` does not point planners to
   `/agent-harness` `## Inputs` configuration rules (`Debug` default; `Profile`
   for CPU timing; `Release` only for Release-specific behavior; never
   `Profile`/`Release` for replay or `kbDebugInput`). Planners consequently
   mark pre-edit harness checks `Release` without a Release-specific need,
   wasting full Release builds.
3. **Run-time performance criteria settled by proxy counts**:
   `.agents/references/execution-card.md:64-70` covers `query_profile` cohorts
   but does not require run-time performance goals to use paired/alternating
   old-and-new timing instead of proxy counts (such as process starts).
4. **Bare numeric check IDs in `Pre-edit checks` handoff rows**:
   `.agents/skills/prepare-change/SKILL.md:96, 103` allows a bare 1-based
   integer (`2 — implementer — ...`) at the start of a `Pre-edit checks` row,
   which main misread as a count of checks rather than a check identifier.
5. **Implementation slices rerunning pre-edit baseline checks**:
   `.agents/skills/implement-plan/references/worker.md:34-38` step 6 does not
   tell slices to skip `before the first edit` checks already captured before
   slices and return only post-edit checks.

## Design

Recommended approach (minimal, progressive-disclosure-compliant prose edits
citing existing owners rather than restating them):

- In `.agents/references/execution-card.md`:
  - At `:41-43`, require any pre-change baseline run that a post-edit check
    must compare against to record its exact reproducing inputs (or fixture
    path) alongside the baseline observation.
  - At `:64-70`, require run-time performance criteria to measure paired or
    alternating old-and-new timing rather than proxy counts.
  - At `:71-76`, direct `/agent-harness` checks to follow `/agent-harness`
    `## Inputs` for build configuration (`Debug` by default; `Profile` or
    `Release` only when its rule requires it).
- In `.agents/skills/prepare-change/SKILL.md` (`:96, 103`):
  - Require `Pre-edit checks` rows to open with a non-numeric identifier (such
    as `AC-2` or `Check 2`) instead of a bare integer.
- In `.agents/skills/implement-plan/references/worker.md` (`:34-38`, step 6):
  - State that slices skip `before the first edit` baseline checks already
    captured before slices and return only post-edit checks.

## Critical files

- `.agents/references/execution-card.md`
- `.agents/skills/prepare-change/SKILL.md`
- `.agents/skills/implement-plan/references/worker.md`

## In scope

- `.agents/references/execution-card.md`: baseline comparison rule (`:41-43`),
  performance-gain rule (`:64-70`), and `/agent-harness` check rule (`:71-76`).
- `.agents/skills/prepare-change/SKILL.md`: `Pre-edit checks` row format
  (`:96, 101-104`).
- `.agents/skills/implement-plan/references/worker.md`: step 6 focused-check
  rule (`:34-38`).

## Out of scope

- Restating `/agent-harness` `## Inputs` configuration details verbatim in
  `execution-card.md` (cite `/agent-harness` `## Inputs` per progressive
  disclosure).
- Changing `change-workflow.md` Step 3/Step 4 pre-edit scheduling mechanics or
  any PowerShell scripts.

## Risk tier and invariants

Tier 2 — edits to instruction files covered by root `AGENTS.md` `Instruction
changes` that change agent behavior (`.agents/references/risk-tiers.md`). No
C++ or script files are touched.

Invariants to preserve:

- Keep each edit concise and within root `AGENTS.md` progressive-disclosure and
  80-column prose-wrapping rules.
- Preserve existing `before the first edit` literal-marker placement rules in
  `execution-card.md:44-51`.

## Acceptance criteria

- `.agents/references/execution-card.md` requires baseline comparison runs to
  record reproducing inputs, requires paired/alternating old-and-new timing for
  run-time performance goals, and cites `/agent-harness` `## Inputs` for
  harness check build configuration.
- `.agents/skills/prepare-change/SKILL.md` requires a `Check <n>` or
  non-numeric criterion ID prefix on `Pre-edit checks` rows rather than a bare
  integer.
- `.agents/skills/implement-plan/references/worker.md` step 6 instructs slices
  to skip `before the first edit` checks already captured before slices and
  return only post-edit checks.
- `Invoke-StaticChecks.ps1` passes all triggered rows (`line-length`,
  `markdown-links`, `instruction-size`, `validate-skill`, etc.) on the edited
  tree.

## Notes

- Consolidated from five audited workflow-incident keys (7 rows total) across
  `execution-card.md`, `prepare-change`, and `implement-plan`.
