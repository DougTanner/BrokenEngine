<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-03T22:11:40.345Z","dependsOn":["Documents/Plans/ChangeWorkflow/FixPlanningStepContradictions.md"],"tier":2} -->
# Fix: `.agents/skills/external-grill-plan` — Tier-3 grill planner returns Snapshot difference summary inline instead of citing decision rows

## Context

Three distinct sessions recorded the same friction key in
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`:

- 2026-11-29 (`agy/008b2f34-64cc-461c-85d1-4545ab204663`): Tier-3 grill and
  write-in planner handoff returned 5,915 characters inline instead of returning
  `Plan delta` and citing the decision detail file's `## Decision rows` section
  for the difference reviewer.
- 2026-12-02 (`agy/9321b33e-b98f-403c-851d-f537853ef802`): `/external-grill-plan`
  Q1 closeout handoff returned 5,093 characters repeating implementation details
  from the brief in `Evidence` instead of citing the decision detail file's
  `## Decision rows` section.
- 2026-12-03 (`agy/f0f1f1ed-d19e-45ee-b7b3-a482798d7375`): `/external-grill-plan`
  card update returned 5,212 characters with a seven-part delta that main then
  copied into the difference `/plan-simplicity-review` brief instead of keeping
  only the review trigger and new focus inline and giving the reviewer one delta
  section alongside the updated snapshot.

Inspection of the current tree shows four contract gaps behind this behavior:

- `.agents/skills/external-grill-plan/SKILL.md:54-57` puts decision-and-refinement
  rows in the `Decision detail file` "never as inline text", while
  `.agents/skills/external-grill-plan/SKILL.md:96-97` states they remain live
  handoff data "inline or in that file".
- `.agents/skills/external-grill-plan/references/worker.md:38-39` (step 12)
  states "Return all refinements to the manager. Done when every refinement is
  in the handoff" rather than in the `Decision detail file` cited by selector.
- `.agents/skills/next-plan/references/tier3-workflow.md:36-41` and
  `.agents/skills/plan-simplicity-review/SKILL.md:59-61` do not specify passing
  the grill/card-update snapshot difference to the difference
  `/plan-simplicity-review` by citing one delta section alongside the updated
  snapshot rather than copying the delta inline.
- `.agents/references/subagent-handoff.md:32-34` and
  `.agents/references/subagent-reporting.md:79-80` both direct workers and
  briefs to keep `post-plan deltas` inline without distinguishing a short inline
  decision summary from the exact snapshot delta cited by selector.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: 2fd10c9e-8dd3-4bca-bfba-bbe8d15a45dd
- Worktree/branch UUID: f0f1f1ed-d19e-45ee-b7b3-a482798d7375
- Session branch: agy/f0f1f1ed-d19e-45ee-b7b3-a482798d7375
- Worktree: .agy\worktrees\BrokenEngine\f0f1f1ed-d19e-45ee-b7b3-a482798d7375
- Landing ref: agy/f0f1f1ed-d19e-45ee-b7b3-a482798d7375
  The review ref the invoker passes to /next-plan-review has two cases. When
  the `Observed in an earlier session` line is present, it is that line's
  landed commit hash, with no lookup. When that line is absent, the recording
  session is the observing session, and worktree reuse moves its branch past
  its landing, so the invoker never reviews the ref itself: it resolves the ref
  to the commit that added this Plan with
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
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and, on
Claude or agy, the recorded conversation session ID; a Codex review supplies
the client and that review ref only. Then make the smallest fix inside the
`## In scope` boundary below. Recommended direction: align
`.agents/skills/external-grill-plan/SKILL.md` (`## Handoff`),
`.agents/skills/external-grill-plan/references/worker.md` (the refinement-return
step in `## Steps`), `.agents/skills/next-plan/references/tier3-workflow.md`
(`## Plan review`), `.agents/skills/plan-simplicity-review/SKILL.md`
(`## Inputs`), `.agents/references/subagent-handoff.md` (`## Handoffs`), and
`.agents/references/subagent-reporting.md` (`## Task brief`) so the grill and
card-update planner keeps refinements and exact cumulative snapshot deltas —
covering all accepted changes since the initial Step 3 review, not only the
latest round's edits — in the `Decision detail file`'s decision-rows/delta
section (never inline in the handoff), the shared handoff and brief rules
distinguish a short inline decision summary from the exact snapshot delta cited
by selector, and the difference `/plan-simplicity-review` brief cites that
section alongside the updated snapshot while keeping only the review trigger and
new focus inline. If root-causing shows the fix lies outside that boundary,
surface it for re-planning instead of expanding scope.

## Critical files

- `.agents/skills/external-grill-plan/SKILL.md`
- `.agents/skills/external-grill-plan/references/worker.md`
- `.agents/skills/next-plan/references/tier3-workflow.md`
- `.agents/skills/plan-simplicity-review/SKILL.md`
- `.agents/references/subagent-handoff.md`
- `.agents/references/subagent-reporting.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/skills/external-grill-plan/SKILL.md` (`## Handoff`)
  - `.agents/skills/external-grill-plan/references/worker.md` (the
    refinement-return step in `## Steps` and `## Rules`)
  - `.agents/skills/next-plan/references/tier3-workflow.md` (`## Plan review`)
  - `.agents/skills/plan-simplicity-review/SKILL.md` (`## Inputs` difference
    rerun bullet)
  - `.agents/references/subagent-handoff.md` (`## Handoffs` inline-fields
    sentence distinguishing the inline decision summary from the exact snapshot
    delta cited by selector)
  - `.agents/references/subagent-reporting.md` (`## Task brief` inline-fields
    sentence distinguishing the inline decision summary from the exact snapshot
    delta cited by selector)

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — instruction behavior across the
Tier-3 grill and difference simplicity-review handoff contract); escalate if
the fix reaches build/bootstrap coordination. Never embed transcript paths or
home paths.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  `.agents/skills/external-grill-plan/SKILL.md` and `references/worker.md`
  unambiguously place refinements and exact cumulative snapshot deltas
  (covering all accepted changes since the initial Step 3 review) in the
  `Decision detail file` cited by selector rather than inline in the handoff,
  `.agents/references/subagent-handoff.md` and
  `.agents/references/subagent-reporting.md` distinguish the short inline
  decision summary from the exact snapshot delta cited by selector, and
  `.agents/skills/next-plan/references/tier3-workflow.md` plus
  `.agents/skills/plan-simplicity-review/SKILL.md` route the difference review
  brief to cite that delta section alongside the updated snapshot.
- A representative Tier-3 grill card-update handoff and difference
  `/plan-simplicity-review` run under the updated rules — including a
  multi-round case where an earlier round added a mechanism and the final round
  has no new edits — keep the card-update handoff within the shared
  4,000-character cap (`.agents/references/subagent-handoff.md` `## Handoffs`),
  cite the cumulative delta section in the `Decision detail file` covering all
  accepted changes since the initial Step 3 review rather than copying it inline
  into the handoff or brief, and verify the difference reviewer reads that cited
  delta alongside the updated snapshot without requesting missing inline delta
  text.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.
