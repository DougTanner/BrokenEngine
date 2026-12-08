<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:38:13.971Z","dependsOn":[],"tier":2} -->
# Streamline `/next-plan` step-6 sync dispatch, touch rule, and empty-change routing

## Context

Five audited workflow incident keys (six rows, 2026-12-01 through 2026-12-06)
show avoidable context reads, broad re-preparation, and routing ambiguity in
`/next-plan` step 6 and its sync/empty-change rules:

- Step 6 unconditionally sends main to
  `.agents/skills/next-plan/references/claim-results.md`
  `## Final-refresh sync brief` and `## Session baseline and the sync object`
  (`.agents/skills/next-plan/SKILL.md:117-120`), forcing main to read those
  sections and manually construct `sync.from..sync.to` and
  `sync.privateProjects.<Name>` ranges (`claim-results.md:101-120`) even on an
  unmoved claim where `sync.to` and the raw `sync` object suffice (3 rows).
- `claim-results.md:121-123,139-142` treats any diff touching a statement the
  preparation handoff or execution card relies on (excluding only
  unrelated-section diffs and wording-intact moves) as a touch requiring full
  step-4 re-entry, step-5 reruns, and a repeated step-6 refresh, even when the
  sync researcher confirms the change does not invalidate the preparation
  (e.g., gained headroom on a character-count limit) (1 row).
- When a sync touch does require re-preparation, `claim-results.md:121-123`
  ("return to step 4") and `.agents/skills/prepare-change/SKILL.md:56-80`
  define no bounded sync-touch re-preparation sub-mode, causing broad
  re-verification across untouched sections (1 row).
- `.agents/skills/next-plan/SKILL.md:266-267` directs an empty realized change
  "straight to `### Implementation approval` at any tier, skipping Plan
  review", while step 6 (`SKILL.md:107-115`) exempts only
  `Unless step 10 already ran`, leaving ambiguous whether step 6 runs or is
  skipped before approval (1 row).

## Design

Recommended approach:

1. In `.agents/skills/next-plan/SKILL.md`:
   - Inline the unmoved-sync fast path in step 6: update session baseline to
     `sync.to`, pass the raw `sync` object and snapshot `##` selectors to the
     sync `researcher` citing `claim-results.md` `## Sync researcher steps`,
     and open `claim-results.md` only on `claim.plan-moved`.
   - State explicitly at `SKILL.md:107` and `SKILL.md:266-267` whether an empty
     realized change runs step 6's claim refresh before
     `### Implementation approval` or skips it (recommended: run step 6's
     refresh before approval so the held claim is verified and synced before
     step 10 completion, or explicitly exempt it if approval alone gates step 10
     — keep both locations consistent).
2. In `.agents/skills/next-plan/references/claim-results.md`:
   - Move range derivation from raw `sync` fields into
     `## Sync researcher steps` (`:131-151`) and keep `claim.plan-moved` sync
     merging in `## Final-refresh sync brief`.
   - Narrow the touch definition (`:139-142`) so a touch requires a diff that
     invalidates or alters a relied-on fact, constraint, scope, mechanism, or
     acceptance check; benign shifts that preserve or relax the relied-on
     assumption count as non-touches.
   - Route genuine touches to a bounded sync-touch re-preparation pass carrying
     the sync range, touched paths, and affected snapshot `##` selectors.
3. In `.agents/skills/prepare-change/SKILL.md`:
   - Add a concise bounded sync-touch re-preparation rule under
     `mode: claimed-plan` (`:56-80`) scoping the `planner` to verify and update
     only the sync diff, touched paths, and affected snapshot sections.

Rationale: delegating range parsing to the sync `researcher`, gating re-entry
on actual invalidation, and bounding re-preparation remove repeated main-session
reads and unnecessary full re-preparations while keeping sync safety intact.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/references/claim-results.md`
- `.agents/skills/prepare-change/SKILL.md`

## In scope

- Step 6 sync dispatch fast path and empty-realized-change routing clarity in
  `.agents/skills/next-plan/SKILL.md`.
- `## Final-refresh sync brief` and `## Sync researcher steps` range
  derivation, touch invalidation rule, and bounded re-preparation routing in
  `.agents/skills/next-plan/references/claim-results.md`.
- Bounded sync-touch re-preparation inputs/behavior under `mode: claimed-plan`
  in `.agents/skills/prepare-change/SKILL.md`.

## Out of scope

- Modifying `Invoke-NextPlanClaim.ps1` sync-object schema or `WorktreeCli`
  claim refresh behavior.
- Changing step-8+ mid-run sync handling in `Get-ChangeWorkflowSteps.ps1`.

## Risk tier and invariants

- **Tier 2** (instruction edits changing agent behavior, per
  `.agents/references/risk-tiers.md`).
- Invariants: `claim.plan-moved` still merges pre-move and post-move sync
  ranges; real invalidating diffs still trigger re-preparation and affected
  Plan review reruns before approval; progressive disclosure is preserved
  (each rule stated once at its owning layer).

## Acceptance criteria

- `next-plan/SKILL.md` step 6 states the unmoved-sync fast path inline without
  requiring main to read `claim-results.md` unless `claim.plan-moved` occurs.
- `claim-results.md` `## Sync researcher steps` derives engine and private
  ranges from raw `sync` fields and defines touches by invalidation/alteration
  of relied-on statements.
- `next-plan/SKILL.md` step 6 and `## Rules` agree unambiguously on whether
  empty-realized-change runs step 6.
- `prepare-change/SKILL.md` bounds sync-touch re-preparation to the sync diff,
  touched paths, and affected snapshot `##` selectors.
- The static-checks runner (`Invoke-StaticChecks.ps1`) reports every triggered
  row passing.

## Notes

- Pre-existing workflow friction consolidated from audited `WorkflowIncidents.md`
  entries for `.agents/skills/next-plan` and `claim-results.md`.
