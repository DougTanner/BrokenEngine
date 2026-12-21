<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T17:57:10.231Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — Plan-review write-in brief repeats saved finding remedies

## Context
The rule this friction breaks is already stated:
`.agents/references/subagent-reporting.md` `## Task brief` says saved review
findings pass only the review output path, finding ID, disposition, and added
manager/user decisions. The Plan-review write-in dispatch — the fresh
preparation `planner` running `/prepare-change` with card-update
`Required sections` that writes accepted Plan review findings into a new plan
snapshot (`.agents/references/change-workflow.md` Plan review bullets, reached
from `.agents/skills/next-plan/SKILL.md` step 5 and, at Tier 3,
`.agents/skills/next-plan/references/tier3-workflow.md` `## Plan review`) —
only points at that rule and gives no bounded row form for the accepted
findings. The incident is cost-only: extra main-context characters in each
write-in brief.

- 2026-12-18, session branch `agy/1914e456-77ef-4352-9577-619226b7ffc0`:
  selector — `/prepare-change` difference-review write-in dispatch for
  `/plan-simplicity-review` finding PSR-F-001; result — the brief's
  `Fixed decisions` repeated the saved recommendation beside the added manager
  decision; bounding — pass only the review output path, finding ID, accepted
  disposition, and added manager decision.
- 2026-12-18, session branch `agy/bc75f221-c235-4205-8972-52fdd7da44cf`:
  selector — `/prepare-change` card-update dispatch; result — the brief
  repeated the remedies of `/plan-simplicity-review` findings PSR-F-001 and
  PSR-F-002 and `/plan-audit` findings PA-F-002 and PA-F-003 instead of citing
  the saved outputs by path, finding ID, and disposition; bounding — pass saved
  review output paths with finding IDs and dispositions only, keeping only new
  manager decisions.
- 2026-12-21, session branch `claude/7c60965d-1141-40f5-b99d-04952a9716ea`:
  selector — Plan-review write-in `/prepare-change` card-update dispatch after
  `/plan-audit`; result — the dispositions for PA-F-001 through PA-F-004
  restated parts of each saved finding's remedy; cost — unmeasured
  main-context characters; bounding — let the `planner` read the saved audit
  output and pass only IDs, dispositions, and added decisions. The run
  checkpoint review classed the dispatch as a fixable defect emitted by
  `.agents/skills/next-plan/SKILL.md`.

The same symptom on the `/resolve-findings` dispatch was fixed separately by
giving the `-CloseRound` `/resolve-findings` row of
`.agents/scripts/Get-ChangeWorkflowSteps.ps1` a printed cite-only form
(`<review output path> — <finding ID> — <disposition> — <added decision, or none>`,
with none of the finding's claim, evidence, or remedy text), which
`.agents/skills/resolve-findings/SKILL.md` `## Inputs` names. That fix does not
reach the Plan-review write-in brief, which no script row prints.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: ceb68233-20d2-4b5e-9942-2d87ac0d9f1b
- Worktree/branch UUID: 7c60965d-1141-40f5-b99d-04952a9716ea
- Session branch: claude/7c60965d-1141-40f5-b99d-04952a9716ea
- Worktree: .claude\worktrees\BrokenEngine\7c60965d-1141-40f5-b99d-04952a9716ea
- Landing ref: claude/7c60965d-1141-40f5-b99d-04952a9716ea, which survives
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
  Claude review requires the conversation session ID above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and the
recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

The author recommends reusing the row form the `/resolve-findings` fix
introduced rather than adding more prose, because the prose rule already exists
and was missed three times across two clients: state, at the one place the
Plan-review write-in brief is defined, that each accepted saved finding is
briefed only as
`<review output path> — <finding ID> — <disposition> — <added decision, or none>`,
so the brief has no slot for a finding's claim or remedy. Replace the existing
pointer wording rather than adding beside it, and keep the Tier-2 and Tier-3
write-in paths parallel.

## Critical files
- `.agents/references/change-workflow.md`
- `.agents/skills/next-plan/references/tier3-workflow.md`
- `.agents/skills/prepare-change/SKILL.md`
- `.agents/skills/next-plan/SKILL.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the Plan review bullet in
  `.agents/references/change-workflow.md` that sends accepted Plan review
  findings to the fresh `/prepare-change` `planner`,
  `.agents/skills/next-plan/references/tier3-workflow.md` `## Plan review`
  (the post-grill write-in dispatch sentence),
  `.agents/skills/prepare-change/SKILL.md` `## Inputs` (the card-update
  `Required sections` clause citing saved review outputs), and
  `.agents/skills/next-plan/SKILL.md` step 5 only if the fix must be visible
  there

## Out of scope
- The landed change the session produced
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1` and
  `.agents/skills/resolve-findings/SKILL.md` (the `/resolve-findings` brief form)
- `.agents/references/subagent-reporting.md` `## Task brief`, unless
  root-causing shows the shared saved-findings sentence itself must change
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Tier 2: edits to instruction files covered by root `AGENTS.md`
(`.agents/references/risk-tiers.md`, Tier 2 trigger). Escalate if the fix
reaches build/bootstrap coordination. Never embed transcript paths or home
paths. Follow root `AGENTS.md` Instruction changes: rewrite existing text before
adding any.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation: a
  Plan-review write-in `/prepare-change` card-update brief composed from the
  governing text carries accepted saved review findings only as path, finding
  ID, disposition, and added decisions
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
