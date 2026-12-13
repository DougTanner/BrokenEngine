<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-13T15:37:45.123Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/prepare-change — Plan-review write-in brief paraphrases finding remedies instead of citing finding IDs and the review output file

## Context
Three independent sessions recorded the same workflow-incident key under owner
`.agents/skills/prepare-change` (symptom: "Plan-review write-in brief
paraphrases finding remedies instead of citing finding IDs and the review
output file"), even though `.agents/skills/prepare-change/SKILL.md:40-44`
(`## Inputs` Plan-review write-in bullet) and
`.agents/references/subagent-reporting.md:74-87` (`## Task brief`) already
require citing saved review outputs by path and finding ID with only
dispositions and user decisions inline:

- 2026-12-10, `claude/eef2e9df-5d8f-4afa-8208-d3f4274680fb`, Plan review
  write-in planner dispatch: dispositions carried one-line remedy paraphrases
  beside the cited saved review output instead of passing finding IDs,
  dispositions, the review output path, and finding selectors.
- 2026-12-11, `claude/5349d1f1-947a-4c77-9800-7ea741dc7c42`, `/prepare-change`
  Plan-review write-ins (two dispatches): briefs carried disposition rationale
  inline instead of giving the planner the review output path, finding IDs,
  and dispositions.
- 2026-12-13, `agy/61a45a98-761d-4142-a41f-373f4fed2366`, Step 3 Plan-review
  write-in planner dispatch: brief inlined proposed fixes for
  `PA-F-001..PA-F-007` and `PSR-F-001..PSR-F-003` instead of citing the saved
  `/plan-audit` and `/plan-simplicity-review` output files with finding IDs
  and dispositions only.

Why main repeatedly paraphrases remedies at the Step 3 Plan-review write-in
dispatch despite `.agents/skills/prepare-change/SKILL.md:40-44` and
`.agents/references/change-workflow.md:323-327` pointing at that form is not
determinable from the tree alone: root cause is unconfirmed.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: 299042e0-6847-48f7-96e8-3981fb08b0dc
- Worktree/branch UUID: 61a45a98-761d-4142-a41f-373f4fed2366
- Session branch: agy/61a45a98-761d-4142-a41f-373f4fed2366
- Worktree: .agy\worktrees\BrokenEngine\61a45a98-761d-4142-a41f-373f4fed2366
- Landing ref: agy/61a45a98-761d-4142-a41f-373f4fed2366.
  The review ref the invoker passes to `/next-plan-review` resolves this ref
  to the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- Documents/Plans/ChangeWorkflow/PrepareChangeWriteInBriefParaphrasesFindings.md`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), run the same command with `<ref>`
  omitted. Review the result only when the commit is attributable to the
  observing session recorded above alone (its diff limited to that session's
  files); never review an aggregate or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above: `agy` review requires the conversation session ID above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode, with the review
ref the provenance block above defines, supplying client `agy` and the
recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. The author recommends tightening or replacing
existing wording (or using a program-enforced check if within scope) rather
than adding redundant prose, preserving `.agents/references/subagent-reporting.md`
`## Task brief` as the single owner of the citation rule. If root-causing
shows the fix lies outside that boundary (for example a hook or script that
inspects dispatch briefs, or `.agents/references/subagent-reporting.md`),
surface it for re-planning instead of expanding scope.

## Critical files
- `.agents/skills/prepare-change/SKILL.md` (`## Inputs`, lines 40-44)
- `.agents/references/change-workflow.md` (Step 3 Plan-review write-in bullet,
  lines 323-327)

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the Plan-review write-in bullet in
  `.agents/skills/prepare-change/SKILL.md` (`## Inputs`) and the Step 3
  Plan-review write-in bullet in `.agents/references/change-workflow.md`

## Out of scope
- The landed change the session produced
- `.agents/references/subagent-reporting.md` (`## Task brief`) and other
  dispatch sites covered by
  `Documents/Plans/ChangeWorkflow/DispatchBriefsRestateCitedReviewFindings.md`
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Tier 2 (instruction-file edit that changes agent behavior with net text
possibly added, `.agents/references/risk-tiers.md`); escalate if the fix
reaches build/bootstrap coordination. The citation rule keeps its single owner,
`.agents/references/subagent-reporting.md` `## Task brief`; edited sites point
at it and copy none of its content. Any `.agents/references/change-workflow.md`
edit keeps every injected session-context part within
`$script:MaximumPartCharacters` in
`.agents/scripts/Write-SessionWorkflowContext.ps1` and leaves the four
`session-context-part` marker lines unchanged. Never embed transcript paths or
home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation: a
  Step 3 Plan-review write-in brief cites each accepted finding by saved review
  output path and finding ID with only dispositions and user decisions inline.
  Settled by reading the edited text against the root cause the investigation
  confirms; recurrence is observed only by a later run's checkpoint review.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing

## Notes
The three deleted `WorkflowIncidents` entries (`c0aa5148bf57c0a7.json`,
`d901130945231a40.json`, and `1846c3349bb042d0.json`) named gitignored scratch
files of their observing sessions; `## Context` restates their durable symptom
and selector facts without citing scratch paths.
