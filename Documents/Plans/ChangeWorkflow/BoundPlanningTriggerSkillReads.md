<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-01T16:14:55.019Z","dependsOn":["Documents/Plans/ChangeWorkflow/FixPlanningStepContradictions.md"]} -->
# Fix: `.agents/skills/next-plan` — main's `## When to use` trigger reads of `/plan-alternatives` and `/plan-simplicity-review` run on into `## Inputs`

## Context
Five sessions recorded the same friction under the
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` key "main's
`## When to use` trigger reads of `/plan-alternatives` and
`/plan-simplicity-review` run on into `## Inputs`":

- 2026-11-30, `claude/edb713b1-c7bb-4407-b00b-17bcecea053d`: main read
  `plan-alternatives/SKILL.md` lines 26-48 and `plan-simplicity-review/SKILL.md`
  lines 26-65; `## Inputs` rows main did not need, including the
  difference-rerun row, entered main; the recorded bounding was to end each read
  at `## When to use` and select only the initial-review input rows for the
  brief.
- 2026-11-30, `claude/dccf378a-e57f-4279-9867-366099678f31`: main read
  `plan-alternatives/SKILL.md` lines 18-205 (10,400 chars in one read,
  `## Purpose` and `## Inputs` included); the recorded bounding was to read
  `## When to use` for the trigger and `## Handoff` for comparison and
  presentation.
- 2026-11-30, `claude/0d93fcfe-197a-4ef6-9f02-335e27a0b57b`: main read
  `plan-alternatives/SKILL.md` lines 26-48; `## Inputs`, which only points to
  the dispatch recipe main already holds, entered main; the recorded bounding
  was to end the read at `## When to use`.
- 2026-11-30, `claude/c4fbcc4b-af9d-4230-b084-e7b900291fbb`: main read
  `plan-alternatives/SKILL.md` lines 26-48; `## Inputs` entered main (chars
  unmeasured); the recorded bounding was to end the read at `## When to use` and
  take the dispatch fields from the Change Workflow Prepare and explore
  alternatives step.
- 2026-12-01, `agy/143d1c03-8e30-4d90-824d-214a883f10d2`: main read
  `.agents/skills/plan-alternatives/SKILL.md` lines 26-48 (chars unmeasured);
  the recorded bounding was to read only `## Inputs` for dispatch and use the
  trigger already named by the Change Workflow.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: 0898f7b8-dd36-4abc-a1de-77a7e04648cd
- Worktree/branch UUID: 143d1c03-8e30-4d90-824d-214a883f10d2
- Session branch: agy/143d1c03-8e30-4d90-824d-214a883f10d2
- Worktree: .agy\worktrees\BrokenEngine\143d1c03-8e30-4d90-824d-214a883f10d2
- Landing ref: agy/143d1c03-8e30-4d90-824d-214a883f10d2, which survives exactly
  as long as the worktree recorded above.
  The review ref the invoker passes to /next-plan-review: the recording session
  is the observing session, and worktree reuse moves its branch past its
  landing, so the invoker never reviews the ref itself: it resolves the ref to
  the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), it runs the same command with
  `<ref>` omitted. A periodic Plan-history squash can make either command return
  an unrelated aggregate commit, and a landing that also deletes a similar file
  can make it return another session's commit, so review the result only when
  the commit is attributable to the observing session recorded above alone (its
  diff limited to that session's files); never review an aggregate or
  multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above:
  Codex discovery requires a registered worktree, and Claude or agy review
  requires the conversation session ID above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, passing the review
ref the provenance block above defines, the incident key from `## Context` as
the one recorded friction, the recorded client, and — on Claude or agy only —
the recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

## Critical files
- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/plan-alternatives/SKILL.md`
- `.agents/skills/plan-simplicity-review/SKILL.md`
- `.agents/references/change-workflow.md` (Steps 2-3 trigger bullets only)

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: steps 4-5
  trigger dispatch references in `.agents/skills/next-plan/SKILL.md`, the
  `## When to use` and `## Inputs` boundaries in
  `.agents/skills/plan-alternatives/SKILL.md` and
  `.agents/skills/plan-simplicity-review/SKILL.md`, and the Steps 2-3 trigger
  bullets in `.agents/references/change-workflow.md`

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior — Change Workflow planning and dispatch
instructions); escalate if the fix reaches build/bootstrap coordination. Never
embed transcript paths or home paths. If `.agents/references/change-workflow.md`
changes, keep each session-context part within
`Write-SessionWorkflowContext.ps1`'s budget.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
