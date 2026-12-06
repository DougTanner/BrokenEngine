<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:00:37.085Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/skills/resolve-findings` — review fixes add new mechanisms that the next rounds then review, and nothing detects the churn

## Context
- 2026-12-06, ff96043d: round-1 `/resolve-findings` fixes added
  automatic stranded-lock recovery and lost-reply recovery, new mechanisms the
  approved change did not have. 8 of the 12 serious findings of round 3, and
  the round-4 Critical, were in that new code, costing about 110k tokens of
  main context.
- `.agents/references/change-workflow.md` Step 6 (`:441-443`) says: churn, a
  new finding at the site of an applied fix that undoing that fix would
  resolve, should first consider undoing or reworking that fix. It is prose
  only; no script output prints it, and it was not applied.
  `### Delegation roles` (`:68-71`) warns main about findings that add guards,
  options, or machinery for unobserved cases, but only when accepting a finding.
- `resolve-findings/SKILL.md` (`:39-45`) returns `PLAN DELTA REQUIRED: yes`
  only when a correction would change approved behavior, scope, acceptance
  criteria, or verification obligations; its worker step 2 (`:20-24`) applies
  the smallest change that restores approved behavior. Neither names a remedy
  that adds a new guard, option, or recovery path.
- `Get-ChangeWorkflowSteps.ps1 -CloseRound` (`:369-425`) takes one severity
  per key and prints no row comparing a finding's site with an earlier fix.
- Proposed by the analysis that filed this Plan: a `/resolve-findings` remedy
  that adds a new guard, option, or recovery path is deferred to a follow-up
  Plan or put to the user; the step script flags a finding whose site lies in
  a prior fix's changed region and prints an undo/rework-or-defer row.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields of each entry name a session that observed the
friction — a session `/next-plan-review` must reach — while the `Landing ref`
line names a ref whose tree actually contains this Plan:
- ff96043d, one run — Client: claude;
  Conversation session ID: df61b2d4-fa37-4381-8d7e-8931a6703e32;
  Worktree/branch UUID: ff96043d-3b73-4029-8fef-e581c519b7ee;
  Session branch: claude/ff96043d-3b73-4029-8fef-e581c519b7ee;
  Worktree: .claude\worktrees\BrokenEngine\ff96043d-3b73-4029-8fef-e581c519b7ee
- Observed in an earlier session: every entry above is an observing session's,
  not the recording session's. The recording session did not attribute each
  observing session's landed commit hash; the reviewing session resolves it
  from that session's landings on primary and passes that hash as the review
  ref, never the observing branch, which worktree reuse moves past its
  landing.
- Landing ref: the recording session's branch
  claude/dfd806c6-114c-4c20-81ae-eabf93bd0e71, which survives exactly as long
  as its worktree. To find the commit that added this Plan, run
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  omitting `<ref>` when the ref is gone or the command prints nothing; review a
  result only when it is attributable to one session alone, never an aggregate
  or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktrees recorded
  above: Claude review requires the conversation session IDs above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode, with the review
ref the provenance block above defines, supplying the recorded client and
conversation session ID. Then make the smallest fix inside the `## In scope`
boundary below; if the fix lies outside it, surface it for re-planning instead
of expanding scope.

The author recommends two parts:

1. In `/resolve-findings`, a remedy that would add a new guard, option, or
   recovery path is not applied: the worker returns it as
   `PLAN DELTA REQUIRED: yes` with that reason, and main defers the finding
   through `/create-follow-up-plans` or puts it to the user. Rationale: it
   reuses the existing plan-delta return instead of a new field.
2. `-CloseRound` already knows each round's snapshot, so it can print, beside
   its `/resolve-findings` row, the paths and line ranges the previous round's
   fixes changed (the diff between the two snapshots), with the instruction
   to undo, rework, or defer any accepted finding inside them before fixing on
   top. Rationale: it needs no new input, where flagging individual findings
   would need main to pass finding sites to the script. Whether to add such an
   input instead is a choice for preparation.

No determinism, CRC, wire, save, `.pack`, threading, C++, build, or live
verification exposure.

## Critical files
- `.agents/skills/resolve-findings/SKILL.md`
- `.agents/skills/resolve-findings/references/worker.md`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/references/change-workflow.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to: `resolve-findings/SKILL.md`
  `## Inputs` plan-delta paragraph and its worker step 2; the `-CloseRound`
  branch and header text of `Get-ChangeWorkflowSteps.ps1`; the churn bullet
  under "Main decides each finding once" in `change-workflow.md`
  `#### Step 6 — Review and resolve correctness`

## Out of scope
- The diagnosis trigger and its counting rule
- Findings main accepts that add a mechanism the approved Plan requires
- The landed changes the observing sessions produced
- Unrelated skills or scripts; any transcript path or transcript text in the
  repository

## Risk tier and invariants
Tier 2, trigger: one subsystem's tool behavior (the fix skill and the step
script's close output). Never embed transcript paths or home paths.

## Acceptance criteria
- A `/resolve-findings` brief whose remedy adds a new guard, option, or
  recovery path returns `PLAN DELTA REQUIRED: yes` without editing.
- After a round whose fixes changed files, the next `-CloseRound` output names
  the regions those fixes changed and the undo, rework, or defer instruction.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.
