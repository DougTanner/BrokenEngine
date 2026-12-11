<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T18:10:52.770Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — task briefs restate cited review remedies

## Context
Workflow-incident key `.agents/skills/next-plan` /
`task-brief-restates-cited-review-remedies` reached three entries. In each
`/next-plan` run, main's dispatch brief or continuation capsule cited a saved
review output and also paraphrased the remedy of each accepted finding inline,
although `.agents/references/subagent-reporting.md` `## Task brief` and the
Plan-review write-in bullet of `.agents/skills/prepare-change/SKILL.md`
`## Inputs` already require citing each finding by review output path and
finding ID, keeping only dispositions and user decisions inline.

- 2026-12-11, `agy/09a8e4cc-177e-4a29-8eb1-1e7d0e5f7778`: the Plan-review
  write-in brief and five `/resolve-findings` round briefs restated remedies
  from the cited review outputs instead of passing only finding IDs, assigned
  files, dispositions, and overrides.
- 2026-12-11, `claude/78733314-cf84-43b7-9c8b-675e16a43331`: the Plan-review
  write-in `planner` continuation capsule carried a paraphrase of each
  `/plan-audit` and `/plan-simplicity-review` finding's fix beside the cited
  review output.
- 2026-12-11, `claude/b6869fdf-75c3-4d85-a8d9-23107f8481b6`: the
  `/prepare-change` Plan-review write-in capsule described the test fixture and
  guarantee wording of two accepted `/plan-audit` findings instead of citing
  the plan-audit output by finding ID with dispositions only; the run
  checkpoint review classified it as a fixable defect emitted by
  `.agents/skills/next-plan/SKILL.md`.

A second key under the same owner, "Main Tier-3 grill and adversarial briefs
restate accepted audit-finding remedies and rejection rationale inline instead
of citing the audit output and decision rows", reached four entries with the
same symptom at later dispatch points:

- 2026-12-11, `claude/0f7008fb-eee9-45e2-828d-0fc52567d187`: round-1
  adversarial and round-2 shared review briefs carried prior findings'
  rejection reasons and fix descriptions inline instead of each prior review
  output path, finding ID, and disposition.
- 2026-12-11, `claude/b6869fdf-75c3-4d85-a8d9-23107f8481b6`: the grill round 1
  dispatch and its adversarial review prompt restated accepted remedies instead
  of sending accepted IDs and citing the plan-audit output and the grill
  `## Decision` rows.
- 2026-12-11, `claude/d46ea26a-8534-4e3f-8b90-4a513fb16d79`: the
  `references/tier3-workflow.md` `## Plan review` grill round 1 brief restated
  an external-claim verdict's implications and repository applicability
  instead of passing the exact claim, verdict, and disposition with citations
  for the planner to check.
- 2026-12-11, `claude/e906c07a-55e1-4312-8be9-736ee93549ea`: a
  `/resolve-findings` dispatch for a round-1 coherence finding paraphrased the
  finding although the saved review output held it.

The cost is duplicated context in main and the worker, and a paraphrase that
can drift from the reviewer's finding. The rule text exists, so the open
question is why main does not follow it at the `/next-plan` dispatch points.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: a90437c6-2a3b-4432-a594-f89c2cbcef5b
- Worktree/branch UUID: b6869fdf-75c3-4d85-a8d9-23107f8481b6
- Session branch: claude/b6869fdf-75c3-4d85-a8d9-23107f8481b6
- Worktree: .claude\worktrees\BrokenEngine\b6869fdf-75c3-4d85-a8d9-23107f8481b6
- Landing ref: claude/b6869fdf-75c3-4d85-a8d9-23107f8481b6, the session branch
  above, which survives exactly as long as the worktree recorded above.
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
  Claude review requires the conversation session ID above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`: find what the `/next-plan` dispatch text for the Plan-review
write-in (step 5, and `references/tier3-workflow.md` `## Plan review`) gives main that leads it to restate remedies — for
example a pointer that routes main to the citation rule only indirectly, or
wording that asks for the finding's content rather than its ID. Only when the
transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and the
recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. The author recommends preferring a fix a program
can enforce over more prose, per root `AGENTS.md` `## Directives` instruction
changes, and replacing or tightening existing wording before adding any. If
root-causing shows the fix lies outside that boundary (for example in
`.agents/references/subagent-reporting.md` `## Task brief`, which already
states the rule, or in the `/resolve-findings` dispatch text the first entry
also names, which `/next-plan` does not own), surface it for re-planning
instead of expanding scope.

## Critical files
- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/references/tier3-workflow.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: the
  `.agents/skills/next-plan/SKILL.md` step 5 Plan-review dispatch text and the
  `.agents/skills/next-plan/references/tier3-workflow.md` `## Plan review`
  grill-round and write-in dispatch text

## Out of scope
- The landed change the session produced
- `.agents/references/subagent-reporting.md`,
  `.agents/references/change-workflow.md`, and
  `.agents/skills/prepare-change/SKILL.md`, whose citation rules are already
  correct
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Tier 2: scoped instruction-text change to one skill's dispatch wording
(`.agents/references/risk-tiers.md`); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  a `/next-plan` Plan-review write-in brief or grill-round capsule cites each
  accepted finding by review output path and finding ID, and each grill
  decision by its `## Decision` row, with only its disposition, external-claim
  verdict, and user decisions inline
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
