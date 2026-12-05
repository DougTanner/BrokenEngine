<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-05T14:45:35.317Z","dependsOn":[]} -->
# Fix: `.agents/skills/next-plan` — Step 4 redraft brief preserves superseded scope verbatim instead of updating snapshot scope sections

## Context

Three sessions recorded the same friction — after a user chose a
`/plan-alternatives` option during `/next-plan` step 4, the redraft brief to
`/prepare-change` (`mode: claimed-plan`) instructed the planner to preserve the
superseded claimed Plan's `## In scope` and `## Out of scope` verbatim, leaving
operative snapshot scope contradicting the user's pick until `/plan-audit`
flagged it and a fresh planner rewrote it:

- 2026-11-23, `agy/0dd9242c-5f71-4111-812c-71056a74cb82`: `/prepare-change`
  `mode=claimed-plan` Option 2 redraft; the brief required verbatim Plan scope
  for the citations check while superseded scope stayed operative, so `PA-F-001`
  required a planner scope rewrite.
- 2026-11-27, `agy/c713a8cd-3dd5-4c92-99cc-62d286502180`: `/next-plan` Step 4
  Option 2 redraft via `/prepare-change`; the brief treated heading-presence
  flags as requiring verbatim original scope, so both Plan reviewers flagged
  stale scope and a fresh planner rewrote it.
- 2026-12-05, `agy/dd84479f-9b6c-43ee-a796-78b80dea15e4`: `/prepare-change`
  Option 3 redraft; the brief required verbatim original scope and `PA-F-001`
  found operative scope excluded user-selected edits, so a fresh planner rewrote
  scope before approval.

Current-tree observations (root cause unconfirmed):

- `.agents/skills/next-plan/SKILL.md:93-101` (`## Steps` step 4) says that when
  `/plan-alternatives` ran, a non-drafted pick is redrafted and `Decisive
  checks` reports both `headings` values `true`, without stating that the
  redraft updates the snapshot's `## In scope` and `## Out of scope` to the
  chosen alternative rather than copying the superseded Plan's scope verbatim.
- `.agents/references/plan-alternatives.md:121-127` (`## User presentation`)
  sends a non-drafted `/next-plan` pick back to `/prepare-change`
  (`mode: claimed-plan`) as a fixed decision for a redraft without stating that
  the redraft replaces the snapshot's superseded scope sections.
- `.agents/skills/prepare-change/SKILL.md:56-78` (`## Inputs`
  `mode: claimed-plan`) lists ordinary claim and difference re-entry inputs but
  does not state how an alternatives redraft treats the claimed Plan's original
  scope sections, while `:118` (`### Ordinary preparation`) requires verbatim
  `## In scope` and `## Out of scope`.
- `.agents/skills/prepare-change/references/claimed-plan.md:8-14`
  (`## Snapshot`) directs copying the claimed Plan's `## In scope` and
  `## Out of scope` verbatim as top-level headings and writing later accepted
  Plan review refinements and user-approved scope changes into those copies,
  without explicitly distinguishing a Step 4 alternatives redraft from initial
  preparation.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: b700327f-8c4e-4375-be4e-cc7aed3eae0e
- Worktree/branch UUID: dd84479f-9b6c-43ee-a796-78b80dea15e4
- Session branch: agy/dd84479f-9b6c-43ee-a796-78b80dea15e4
- Worktree: .agy\worktrees\BrokenEngine\dd84479f-9b6c-43ee-a796-78b80dea15e4
- Landing ref: agy/dd84479f-9b6c-43ee-a796-78b80dea15e4, which survives exactly
  as long as the worktree recorded above.
  The review ref the invoker passes to /next-plan-review: the recording session
  is the observing session, and worktree reuse moves its branch past its
  landing, so the invoker never reviews the ref itself: it resolves the ref to
  the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), it runs the same command with
  `<ref>` omitted. A periodic Plan-history squash can make either command
  return an unrelated aggregate commit, and a landing that also deletes a
  similar file can make it return another session's commit, so review the
  result only when the commit is attributable to the observing session recorded
  above alone (its diff limited to that session's files); never review an
  aggregate or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above:
  Codex discovery requires a registered worktree, and Claude or agy review
  requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode, with the review
ref the provenance block above defines, supplying the recorded client (`agy`)
and the recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

Recommended direction: state at the single owning point in
`.agents/skills/prepare-change/references/claimed-plan.md` (`## Snapshot`) —
and cross-reference from `.agents/skills/next-plan/SKILL.md` step 4,
`.agents/skills/prepare-change/SKILL.md` (`## Inputs`), or
`.agents/references/plan-alternatives.md` only where a dispatcher would
otherwise preserve verbatim scope — that on a `/plan-alternatives` redraft, the
user's chosen option is an approved scope change written directly into the
snapshot's `## In scope` and `## Out of scope` headings (which still satisfy
`Invoke-PlanCitationsCheck.ps1` heading presence without keeping superseded
scope operative).

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/prepare-change/SKILL.md`
- `.agents/skills/prepare-change/references/claimed-plan.md`
- `.agents/references/plan-alternatives.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to `.agents/skills/next-plan/SKILL.md`
  (`## Steps` step 4), `.agents/skills/prepare-change/SKILL.md` (`## Inputs`
  `mode: claimed-plan`), `.agents/skills/prepare-change/references/claimed-plan.md`
  (`## Snapshot`), and `.agents/references/plan-alternatives.md`
  (`## User presentation`)

## Out of scope

- The landed change the session produced
- `Invoke-PlanCitationsCheck.ps1` behavior (unless root-cause proves a script
  defect, which must be surfaced for re-planning)
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — `/next-plan` step 4 and
`/prepare-change` alternatives-redraft scope contract); escalate if the fix
reaches build/bootstrap coordination. Never embed transcript paths or home
paths. No C++, shader, determinism/CRC, serialization, replay, wire, affinity,
threading, allocation, build, or live `/agent-harness` exposure.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation: a
  `/next-plan` step 4 redraft brief and `/prepare-change` (`mode: claimed-plan`)
  snapshot for a user-chosen `/plan-alternatives` option update the snapshot's
  `## In scope` and `## Out of scope` to the chosen option instead of keeping
  superseded claimed-Plan scope operative, while still passing
  `Invoke-PlanCitationsCheck.ps1` heading checks
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes

- Independent minor file overlap with
  `Documents/Plans/ChangeWorkflow/FixPlanningStepContradictions.md` (which
  edits `next-plan/SKILL.md` step 4 tier source, `prepare-change/SKILL.md`,
  `prepare-change/references/claimed-plan.md` `Roles`, and
  `plan-alternatives.md` Tier-1 routing); no directional dependency exists.
