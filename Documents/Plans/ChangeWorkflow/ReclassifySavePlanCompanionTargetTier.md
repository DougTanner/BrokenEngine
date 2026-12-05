<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T18:36:45.187Z","dependsOn":[],"tier":2} -->
# Reclassify a Saved Plan's Tier in Its /save-plan Companion Write-back

## Context

Each executable Plan carries a mandatory metadata `tier` (the Change Workflow
risk tier of its change, `.agents/references/risk-tiers.md`), which
`Documents/Plans/AGENTS.md` `## Git-backed scheduler` says is rewritten when an
extension re-derives it. `/save-plan` step 9
(`.agents/skills/save-plan/SKILL.md`) passes `-Tier` to `New-PlanFile.ps1`
even when a risk-trigger gap stays queued for step 8, so a saved Plan whose
risk trigger depends on an open decision gets a provisional stored tier.

The `/save-plan` companion Plan resolves that decision. Its write-back
obligation, the `## Unresolved decisions` bullet in `Documents/Plans/AGENTS.md`
`## Plan files`, is to record the resolved answer into the target saved file
and update or clear its open sections before completion. Nothing there, nor in
`/save-plan` step 8's companion requirements, tells the companion to re-derive
the target's tier or rewrite its metadata `tier`. The only tier rewrite route
is an existing-Plan extension in
`.agents/skills/create-follow-up-plans/references/worker.md` `### 2. Draft and
classify`, which a companion's own implementation session does not run. So a
target whose resolved answer moves it to another tier (for example Tier 2 to
Tier 3) lands with a stale stored tier.

Consequence bound: `/next-plan` preparation classifies the claimed Plan, runs at
its real tier, and lists a mismatch with a `tierN` request at approval without
rewriting metadata (`.agents/skills/next-plan/SKILL.md`, the approval
presentation paragraph). No change executes at the stale tier. The remaining
effects are that the footer row and `/next-plan tierN` selection use the stale
value.

Originating finding: adversarial review finding ADV003 (accepted, Medium) at the
Change Workflow Review and resolve correctness step of the change that added
`tier` to v3 Plan metadata, deferred there as separable and non-blocking.

## Design

Extend the companion's write-back obligation so that, when it records the
resolved answer into the target executable Plan, it also re-derives the
target's tier from its now-resolved change by `.agents/references/risk-tiers.md`
and rewrites the target's metadata `tier` in the same edit when it differs,
preserving every other marker byte. The author recommends stating the
obligation once, in the `Documents/Plans/AGENTS.md` `## Unresolved decisions`
bullet that owns the write-back, and having `/save-plan` step 9 name it only
where its tier clause already sits, so the step 9 provisional-tier wording and
the owning rule do not drift.

The companion write-back applies only to an executable target; a
`Documents/Features/` or `Documents/Investigations/` target has no metadata and
is unchanged.

## Critical files

- `Documents/Plans/AGENTS.md`
- `.agents/skills/save-plan/SKILL.md`

## In scope

- `Documents/Plans/AGENTS.md` `## Plan files`, the `## Unresolved decisions`
  bullet's `/save-plan` companion clause: add the re-derive-and-rewrite-`tier`
  obligation for an executable target.
- `.agents/skills/save-plan/SKILL.md` step 9, the `-Tier` clause for a queued
  risk-trigger gap: mark the stored tier as provisional until the companion's
  write-back reclassifies it, citing the owning rule.

## Out of scope

- WorktreeCli metadata parsing, validation, or selection.
- `/next-plan` claim-time classification and its approval mismatch listing.
- `.agents/skills/create-follow-up-plans/references/worker.md` extension rules.
- Rewriting the stored tier of any existing Plan.

## Acceptance criteria

- `Documents/Plans/AGENTS.md` requires a `/save-plan` companion's write-back to
  re-derive an executable target's tier and rewrite its metadata `tier` when it
  differs.
- `/save-plan` step 9 identifies the tier it writes with an open risk-trigger
  gap as provisional and points to that rule without restating it.
- The static-checks runner passes for both files.

## Notes

Risk tier trigger: Tier 2, scoped behavior of one subsystem (the `/save-plan`
companion workflow); no determinism, wire, serialization, threading, or trust
surface. Instruction-change edits follow root `AGENTS.md` `## Directives`
(rewrite existing text before adding).
