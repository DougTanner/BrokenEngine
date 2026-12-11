<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T02:28:54.548Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — Plan-review write-in briefs restate accepted findings inline instead of citing review outputs

## Context
Three `/next-plan` sessions recorded the same workflow-incident key (owner
`.agents/skills/next-plan`, symptom "Plan-review write-in briefs restate
accepted findings inline instead of citing review outputs"):

- 2026-12-10, `claude/808d0c22-0e30-4efd-98f0-2cf1d199a62d`: the shared
  plan-review brief, the `planner` write-in brief for accepted review findings,
  and a `/repo-code-review` bridge brief each repeated the selected mechanism,
  build change, and lane-preservation expectations already recorded in the plan
  snapshot's `## Mechanism`, `## Out of scope`, and `## Execution card` and in
  the saved `/plan-audit` and `/plan-simplicity-review` outputs; the bounding
  was to cite those sections and finding IDs and keep only the user pick, the
  accepted behavior decision, and new review focus inline. Size unmeasured.
- 2026-12-10, `claude/9f082500-6a6e-4117-9f3b-e7342bebf155`: the redraft
  `planner` brief after Plan review restated the `/plan-audit` and
  `/plan-simplicity-review` finding dispositions inline; the bounding was to
  cite the saved audit and simplicity outputs by finding ID with only user
  decisions and dispositions inline.
- 2026-12-10, `claude/eef2e9df-5d8f-4afa-8208-d3f4274680fb`: the
  `/external-grill-plan` round-1 `planner` brief restated finding dispositions
  together with their remedies inline; the bounding was to pass finding IDs,
  file selectors, and dispositions only.

The citation rule itself is stated in
`.agents/references/subagent-reporting.md` `## Task brief` (cite each readable
review output by path and finding ID; keep only IDs, dispositions, and required
fields inline; never paste or paraphrase claims, rationale, or proposed fixes).
`/next-plan` reaches it only indirectly: step 5 routes to the Plan review step
in `.agents/references/change-workflow.md` `#### Step 3 — Plan review`, whose
Tier-2 write-in bullet names no citation rule, while
`.agents/skills/next-plan/references/tier3-workflow.md` `## Plan review` and
`.agents/skills/prepare-change/SKILL.md` `## Inputs` cite `## Task brief` by
reference. Why main still restates findings at write-in time across both tiers
is not yet confirmed; this is the investigation portion
`Documents/Plans/AGENTS.md` `## Plan files` defines.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 381eee2a-a105-4637-9bfc-8c995e34c36d
- Worktree/branch UUID: eef2e9df-5d8f-4afa-8208-d3f4274680fb
- Session branch: claude/eef2e9df-5d8f-4afa-8208-d3f4274680fb
- Worktree: .claude\worktrees\BrokenEngine\eef2e9df-5d8f-4afa-8208-d3f4274680fb
- Landing ref: claude/eef2e9df-5d8f-4afa-8208-d3f4274680fb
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
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

The author recommends checking first whether the write-in dispatch points
(Tier-2 write-in, Tier-3 grill rounds, post-grill card update, and redraft
after Plan review) state the `## Task brief` citation rule at the point main
composes the brief, since every recorded entry restated content a cited review
output or snapshot section already held.

## Critical files
- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/references/tier3-workflow.md`
- `.agents/references/change-workflow.md`
- `.agents/skills/prepare-change/SKILL.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: `/next-plan`
  step 5 and step 4's redraft route in `.agents/skills/next-plan/SKILL.md`,
  `## Plan review` in `.agents/skills/next-plan/references/tier3-workflow.md`,
  the Plan-review write-in bullet of `#### Step 3 — Plan review` in
  `.agents/references/change-workflow.md`, and the Plan-review write-in bullet
  of `## Inputs` in `.agents/skills/prepare-change/SKILL.md`

## Out of scope
- The landed change the session produced
- The citation rule's own text in `.agents/references/subagent-reporting.md`
  `## Task brief`, which already states the required form
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Tier 2 (trigger: an instruction-file edit under root `AGENTS.md` `Instruction
changes` that changes how main composes Plan-review write-in briefs); escalate
if the fix reaches build/bootstrap coordination. Never embed transcript paths
or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation: a
  Plan-review write-in, grill-round, or redraft `planner` brief cites the review
  outputs and snapshot sections by path and finding ID or `##` selector and
  keeps only IDs, dispositions, and user decisions inline
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
