<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T00:09:08.626Z","dependsOn":["Documents/Plans/ChangeWorkflow/BoundExternalGrillPlanDeltaHandoff.md"]} -->
# Fix: `.agents/skills/next-plan` — main copies write-in summaries into difference `/plan-simplicity-review` brief instead of citing snapshot selectors and finding IDs

## Context

Three distinct sessions recorded this friction key in
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`:

- 2026-11-25 (`agy/8546d4d8-447a-43bf-bb88-7607c7955b01`): the difference
  `/plan-simplicity-review` brief copied six write-in summaries inline;
  bounding: cite snapshot `## Corrections` and `## Mechanism` plus the accepted
  finding IDs instead.
- 2026-11-30 (`claude/92eb189e-4947-46c0-890a-0ae05178d60d`): the difference
  brief described each changed snapshot section inline; bounding: cite the
  snapshot's `## Mechanism` items and the accepted finding IDs.
- 2026-11-30 (`claude/edb713b1-c7bb-4407-b00b-17bcecea053d`): five write-in
  summaries copied inline into the difference brief; bounding: cite the
  snapshot `## Mechanism` item and acceptance-check labels, naming the two
  added checks as the trigger.

Current-tree observations (unconfirmed root cause):

- `.agents/references/change-workflow.md` `### Subagents` bullet "Cite readable
  review outputs ... in write-in and `/resolve-findings` briefs" states the
  selector-only citation rule for write-in and `/resolve-findings` briefs but
  does not name the difference `/plan-simplicity-review` brief.
- `.agents/skills/plan-simplicity-review/SKILL.md` `## Inputs` difference rerun
  bullet says "the manager supplies the plan snapshot after the accepted
  findings were written in and the difference those findings added", which
  does not say the difference is cited by snapshot selector and finding ID
  rather than restated.
- `.agents/references/change-workflow.md` `#### Step 3 — Plan review` difference
  rerun bullet does not state how the difference is passed.
- No text under `.agents/skills/next-plan` names the difference brief; the
  recorded owner reflects the run in which the friction was observed.

`Documents/Plans/ChangeWorkflow/BoundExternalGrillPlanDeltaHandoff.md` edits
the same `## Inputs` difference rerun bullet for the Tier-3 grill case (citing
the `Decision detail file` delta section); this Plan covers the remaining case
of accepted `/plan-audit` write-ins, with or without a grill, and depends on
that Plan so it builds on its wording.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: none recorded; the incident row carries only the
  session branch
- Worktree/branch UUID: edb713b1-c7bb-4407-b00b-17bcecea053d
- Session branch: claude/edb713b1-c7bb-4407-b00b-17bcecea053d
- Worktree: .claude\worktrees\BrokenEngine\edb713b1-c7bb-4407-b00b-17bcecea053d
- Observed in an earlier session: the fields above are the most recent
  observing session's (the other two are listed in the rows above). Its row
  landed in `8417211c10c4cdfa762cd5e9788cad3f96cd35ba`, a multi-session
  aggregate commit that also carries the
  `claude/92eb189e-4947-46c0-890a-0ae05178d60d` row; the
  `agy/8546d4d8-447a-43bf-bb88-7607c7955b01` row landed in the aggregate commit
  `81c17f92cb597cb33098ec064fb85e1492a32a4f`. No observing worktree or branch
  remained registered when this Plan was recorded, so no reviewable ref exists.
- Landing ref: claude/06a76bf0-790e-4b51-8e6d-f6336ca75020 (the recording
  session's branch).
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
the client and that review ref only. The provenance block records that both
landed commits are aggregates and no conversation session ID was recorded, so
expect to root-cause from the tree alone. Then make the smallest fix inside the
`## In scope` boundary below. Recommended direction: extend the existing
selector-only citation rule so the difference `/plan-simplicity-review` brief
cites the updated snapshot's changed sections by selector and the accepted
finding IDs, keeping only the review trigger (the added mechanism) and new
focus inline, rather than adding a second rule. If root-causing shows the fix
lies outside that boundary, surface it for re-planning instead of expanding
scope.

## Critical files

- `.agents/references/change-workflow.md`
- `.agents/skills/plan-simplicity-review/SKILL.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/references/change-workflow.md` (`### Subagents` "Cite readable
    review outputs" bullet and the `#### Step 3 — Plan review` difference
    rerun bullet)
  - `.agents/skills/plan-simplicity-review/SKILL.md` (`## Inputs` difference
    rerun bullet)

## Out of scope

- The landed change the session produced
- The Tier-3 grill `Decision detail file` delta contract owned by
  `Documents/Plans/ChangeWorkflow/BoundExternalGrillPlanDeltaHandoff.md`
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — instruction behavior of the Plan
review difference brief); escalate if the fix reaches build/bootstrap
coordination. Never embed transcript paths or home paths.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  the governing text directs main to pass the difference to
  `/plan-simplicity-review` by snapshot section selectors and accepted finding
  IDs, with only the review trigger and new focus inline, and never to copy or
  paraphrase write-in summaries.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
