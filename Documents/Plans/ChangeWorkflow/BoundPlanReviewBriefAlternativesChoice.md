<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T20:53:40.870Z","dependsOn":["Documents/Plans/ChangeWorkflow/BoundResolveFindingsBriefInputs.md"],"tier":2} -->
# Fix: `.agents/skills/next-plan` — Plan-review briefs inline the chosen alternative's mechanism instead of citing snapshot `## Mechanism`

## Context

Four `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` rows for
key "`.agents/skills/next-plan` — Plan-review briefs inline the chosen
alternative's mechanism instead of citing snapshot `## Mechanism`" passed the
three-session threshold and were deleted from `WorkflowIncidents.md` when this
Plan was created:

- 2026-12-01, `agy/4bdf13ae-6cdb-4dbe-8e70-a92800d2670b`: `/plan-audit` and
  `/plan-simplicity-review` briefs; bounding: retain the user's Option 3 choice
  and cite the preparation snapshot's `## Mechanism`.
- 2026-12-03, `claude/589865cc-1056-48c5-a72d-681b7fd8bba2`: `/plan-audit`
  brief `Fixed decisions`; mechanism details were repeated inline; bounding:
  record that the user chose the drafted approach and cite snapshot
  `## Mechanism`.
- 2026-12-05, `agy/dd84479f-9b6c-43ee-a796-78b80dea15e4`: `/plan-audit` and
  `/plan-simplicity-review` briefs; an Option 3 summary was inlined (chars
  unmeasured); bounding: retain the Option 3 decision and cite snapshot
  `## Mechanism` for both reviewers.
- 2026-12-05, `claude/85023718-ac84-48ab-a71e-d445a935ae63`: `Fixed decisions`
  of the `/plan-audit` and `/plan-simplicity-review` briefs in both review
  rounds; chars unmeasured; bounding: keep the user's choice inline and cite
  snapshot `## Mechanism` and scope sections. The same session's `/next-plan`
  run checkpoint review classified it as a fixable defect with emitter
  `.agents/skills/next-plan/SKILL.md`.

Current-tree observations (root cause unconfirmed):

- `.agents/references/subagent-reporting.md:76-80` (`## Task brief`) already
  directs a brief to cite a plan snapshot by path plus `##` selectors, "never
  repeating planned mechanism", yet every incident restated the mechanism of
  the `/plan-alternatives` pick.
- `.agents/references/plan-alternatives.md:115-127` (pick routing) sends a
  non-drafted pick back to `/prepare-change` as a fixed decision for a redraft,
  and a kept drafted plan straight to Plan review, but says nothing about how
  the pick is carried into the Plan review briefs once the snapshot holds it.
- `.agents/skills/next-plan/SKILL.md:93-108` (`## Steps` steps 4-5) runs
  `/plan-alternatives` and then defers to `.agents/references/change-workflow.md`
  `#### Step 3 — Plan review` (lines 265-316), which names "the common fields"
  for the initial `/plan-audit` and `/plan-simplicity-review` dispatches
  without saying the alternatives pick is passed as a one-line decision with
  the mechanism cited by snapshot selector.
- `.agents/skills/plan-audit/SKILL.md:33-51` and
  `.agents/skills/plan-simplicity-review/SKILL.md:54-64` (`## Inputs`) ask for
  "user intent" without separating the user's choice from the mechanism the
  snapshot already holds.
- The snapshot heading the bounding names (`## Mechanism`) is the one these
  sessions' snapshots carried; `.agents/skills/prepare-change` does not
  mandate that heading, so the fix cites whichever snapshot sections hold the
  chosen mechanism and scope.

Related Plans: `Documents/Plans/ChangeWorkflow/BoundResolveFindingsBriefInputs.md`
covers the difference `/plan-simplicity-review` brief after write-ins and the
`### Subagents` citation rule; `Documents/Plans/ChangeWorkflow/BoundImplementPlanSliceBriefs.md`
covers `/implement-plan` slice briefs. Neither covers the initial Plan review
briefs that carry the `/plan-alternatives` pick.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: claude
- Conversation session ID: 7ce68d78-ab16-469d-938d-10d3d2c3df12
- Worktree/branch UUID: 85023718-ac84-48ab-a71e-d445a935ae63
- Session branch: claude/85023718-ac84-48ab-a71e-d445a935ae63
- Worktree: .claude\worktrees\BrokenEngine\85023718-ac84-48ab-a71e-d445a935ae63
- Landing ref: claude/85023718-ac84-48ab-a71e-d445a935ae63, which survives
  exactly as long as the worktree recorded above.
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
`## Context`, including why the existing `subagent-reporting.md`
`## Task brief` rule against repeating planned mechanism did not stop it. Only
when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client (`claude`)
and the recorded conversation session ID
(`7ce68d78-ab16-469d-938d-10d3d2c3df12`). Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

Recommended direction (author's recommendation): at the initial Plan review
dispatch in `change-workflow.md` `#### Step 3 — Plan review`, state that a
`/plan-alternatives` pick enters both reviewers' briefs as one inline decision
row (which option the user chose) with its mechanism and scope cited by
snapshot section selector, referencing the single `## Task brief` rule rather
than restating it; touch `next-plan/SKILL.md` step 5 or the two reviewer
`## Inputs` only if root-causing shows the gap is there. Rationale: the
citation rule already exists, so one pointer at the dispatch point is the
smallest change that reaches the brief author.

## Critical files

- `.agents/references/change-workflow.md`
- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/plan-audit/SKILL.md`
- `.agents/skills/plan-simplicity-review/SKILL.md`
- Context only: `.agents/references/subagent-reporting.md` (`## Task brief`)
  and `.agents/references/plan-alternatives.md` (pick routing)

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/references/change-workflow.md` (`#### Step 3 — Plan review`, the
    initial `/plan-audit` and `/plan-simplicity-review` dispatch bullets and
    their common fields)
  - `.agents/skills/next-plan/SKILL.md` (`## Steps` step 5)
  - `.agents/skills/plan-audit/SKILL.md` (`## Inputs`)
  - `.agents/skills/plan-simplicity-review/SKILL.md` (`## Inputs` Change
    Workflow preparation bullet and user-intent bullet)

## Out of scope

- The landed changes the observing sessions produced
- The `#### Step 3 — Plan review` difference rerun bullet, the
  `plan-simplicity-review` difference rerun bullet, and the `### Subagents`
  citation rule (owned by
  `Documents/Plans/ChangeWorkflow/BoundResolveFindingsBriefInputs.md`)
- `/implement-plan` slice briefs (owned by
  `Documents/Plans/ChangeWorkflow/BoundImplementPlanSliceBriefs.md`)
- `.agents/references/subagent-reporting.md` and
  `.agents/references/plan-alternatives.md`
- Worker-authored handoff forms (each skill's `## Handoff`)
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — Change Workflow Plan review brief
guidance); escalate if the fix reaches build/bootstrap coordination. Never
embed transcript paths or home paths. Keep the single citation rule in
`.agents/references/subagent-reporting.md` `## Task brief` and reference it
rather than restating it. No C++, shader, determinism/CRC, serialization,
replay, wire, affinity, threading, allocation, or live-verification surfaces
are affected.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  the governing text unambiguously directs main to carry a `/plan-alternatives`
  pick into the initial `/plan-audit` and `/plan-simplicity-review` briefs as
  an inline decision naming the chosen option, citing the snapshot sections
  that hold its mechanism and scope by selector, without restating the
  mechanism inline.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.

## Notes

Depends on `Documents/Plans/ChangeWorkflow/BoundResolveFindingsBriefInputs.md`
because both edit `change-workflow.md` `#### Step 3 — Plan review` and
`plan-simplicity-review/SKILL.md` `## Inputs`, and this fix should point at that
Plan's widened citation rule.
