<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T20:13:21.102Z","dependsOn":["Documents/Plans/ChangeWorkflow/FixPlanningStepContradictions.md"],"tier":2} -->
# Fix: `.agents/skills/next-plan` — main reads `plan-simplicity-review` `## When to use` and `## Inputs` in one call instead of separate section-bounded calls

## Context
Three `/next-plan` sessions recorded the same context-efficiency incident in
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` (rows deleted
when this Plan was filed):

- 2026-12-05, agy/dd84479f-9b6c-43ee-a796-78b80dea15e4: `read_file` on
  `.agents/skills/plan-simplicity-review/SKILL.md:26-65` pulled two sections
  (unmeasured characters) into main; bounding named: read `## When to use` for
  trigger selection and `## Inputs` for dispatch in separate section-bounded
  calls.
- 2026-12-05, claude/e88f9b72-7da6-4342-9d35-15180a808f2f: `Read` on the same
  lines 26-65; bounding named: read
  `### Trigger: when an instruction edit is behavior` for trigger selection and
  `## Inputs` separately at dispatch.
- 2026-12-05, claude/ff3384b3-d498-41ac-8a79-7d1ff7d3be1b: `Read` on the same
  lines 26-65; bounding named: open the `### Trigger` subsection and
  `## Inputs` as separate ranges and cite `## Handoff` in the brief's return
  field.

Source facts at this revision:

- `.agents/skills/plan-simplicity-review/SKILL.md` lines 26-65 are exactly
  `## When to use` (26-46), its `### Trigger: when an instruction edit is
  behavior` subsection (47-52), and `## Inputs` (54-64), so one contiguous read
  covers both sections.
- `.agents/references/change-workflow.md` Step 2 alternatives bullet tells main
  to check `/plan-simplicity-review` `## When to use` bounded per
  `subagent-reporting.md` `## Pre-dispatch inventory and bounded reading`;
  Step 3 tells main to read each dispatched skill's `## Inputs` and, for the
  simplicity bullet, to reuse the Step 2 trigger definition or otherwise read
  `## When to use`.
- `Documents/Plans/ChangeWorkflow/FixPlanningStepContradictions.md` section B
  recommends a `/prepare-change` `Simplicity trigger` handoff field that would
  replace main's own trigger reading in Step 2 and Step 3; this Plan depends on
  it so the fix session measures the symptom after that decision lands.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 4956a223-f355-474d-a631-e73c58a91fa3
- Worktree/branch UUID: ff3384b3-d498-41ac-8a79-7d1ff7d3be1b
- Session branch: claude/ff3384b3-d498-41ac-8a79-7d1ff7d3be1b
- Worktree: .claude\worktrees\BrokenEngine\ff3384b3-d498-41ac-8a79-7d1ff7d3be1b
- Landing ref: claude/ff3384b3-d498-41ac-8a79-7d1ff7d3be1b, which survives
  exactly as long as the worktree recorded above.
  The review ref the invoker passes to /next-plan-review: this recording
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
`## Context`, including whether the landed
`FixPlanningStepContradictions.md` change already removed main's
`## When to use` read. Only when the transcript is genuinely needed, in a new
session run `/next-plan-review <review ref>` in bounded friction mode, with the
review ref the provenance block above defines, supplying the recorded client
and the recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

## Critical files
- `.agents/skills/next-plan/SKILL.md`
- `.agents/references/change-workflow.md`
- `.agents/skills/plan-simplicity-review/SKILL.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: `/next-plan`
  steps 4-5, the `.agents/references/change-workflow.md` Step 2 alternatives
  bullet and Step 3 `/plan-simplicity-review` bullet and `## Inputs` read rule,
  and the `/plan-simplicity-review` `## When to use`,
  `### Trigger: when an instruction edit is behavior`, and `## Inputs` sections

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
