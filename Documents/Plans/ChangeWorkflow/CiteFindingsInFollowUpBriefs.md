<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T14:01:12.498Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — follow-up briefs restate saved findings

## Context

The incident key is owner `.agents/skills/next-plan`, symptom "main-session
briefs restated saved finding diagnostics instead of citing path and finding
ID". Three sessions recorded it:

- 2026-12-18, `agy/3adbab00-30a8-4f12-94a0-60843cb9a0df`: `/resolve-findings`
  and `/create-follow-up-plans` briefs repeated problem and remedy text that
  saved review and harness files already held.
- 2026-12-26, `agy/8244908b-57f4-461d-9c82-6aedaf8a78ab`: a
  `/create-follow-up-plans` brief repeated a saved residual as its proposal
  source.
- 2026-12-31, `claude/3cbd4117-460d-401d-bf04-987496a0d6e9`: a
  `/create-follow-up-plans` brief for a proven leftover repeated the defect,
  evidence, and remedy that the saved plan-audit output held under one finding
  ID. The only new content was the decision to file it separately.

What the current tree shows:

- The general rule already exists. `.agents/references/subagent-reporting.md`
  `## Task brief` (lines 88-101) forbids repeating what a cited source holds and
  gives the one-line row form for a saved finding (commit `b778dd0b0`,
  2026-12-21).
- The `/resolve-findings` half is already fixed. Commit `673d4b09b`
  (2026-12-21) made the row that `Get-ChangeWorkflowSteps.ps1 -CloseRound`
  prints ask for that form. Both later entries concern only
  `/create-follow-up-plans` briefs.
- `.agents/skills/create-follow-up-plans/SKILL.md` `## Inputs` (lines 53-58)
  still lists "known/proven root cause" and "originating step/unmet criterion or
  residuals" as things `Scope` supplies. It points to `## Task brief`, but does
  not say that a cited source replaces that text.

The likely cause is that `Scope` list: it asks main for the very content the
general rule says to cite. The executing session confirms this first.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach:

- Client: claude
- Conversation session ID: 3cc9ad01-f77b-4040-93d0-4c8490faa1a2
- Worktree/branch UUID: 3cbd4117-460d-401d-bf04-987496a0d6e9
- Session branch: claude/3cbd4117-460d-401d-bf04-987496a0d6e9
- Worktree: .claude\worktrees\BrokenEngine\3cbd4117-460d-401d-bf04-987496a0d6e9
- Review target: this Plan's path,
  `Documents/Plans/ChangeWorkflow/CiteFindingsInFollowUpBriefs.md`;
  `/next-plan-review` resolves it to the commit that added this Plan. Review the
  resolved commit only when its diff is limited to the observing session's
  files; never review an aggregate or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review target>` in bounded friction mode, with the review
target, client, and conversation session ID recorded above. Then make the
smallest fix inside the `## In scope` boundary below. If root-causing shows the
fix lies outside that boundary, surface it for re-planning instead of expanding
scope.

Recommendation, if the likely cause holds: rewrite the `Scope` bullet so that a
proposal a readable file holds is supplied only as its `## Task brief` citation
(the finding row, or path plus selector for a residual), with the disposition
and any added decision. Main then writes out root cause, originating criterion,
or residual only when no readable file holds it. Reword the bullet instead of
adding a second copy of the rule. This one place is enough because the
`/create-follow-up-plans` row that `Get-ChangeWorkflowSteps.ps1` prints sends
main to `## Inputs` for the brief, and it also covers dispatches made outside a
review round.

## Critical files

- `.agents/skills/create-follow-up-plans/SKILL.md`

## In scope

- Root-cause investigation as `## Design` states.
- The smallest resulting fix, confined to the `Scope` bullet of
  `.agents/skills/create-follow-up-plans/SKILL.md` `## Inputs`.

## Out of scope

- The landed changes the three sessions produced.
- `.agents/references/subagent-reporting.md` `## Task brief`, whose rule is
  already correct.
- `/resolve-findings` briefs and `Get-ChangeWorkflowSteps.ps1`.
- A hook or script that inspects brief text for repeated content.
- The worker's own duty to restate scratch evidence as tracked facts in a Plan
  body (`.agents/skills/create-follow-up-plans/references/worker.md`
  `## Rules`).
- Any transcript path or transcript text in the repository.

## Risk tier and invariants

Tier 2: an instruction-file edit that changes agent behavior
(`.agents/references/risk-tiers.md`). It touches no build, bootstrap, or landing
coordination.

- The worker still receives every input its steps need, inline or by a citation
  it can open.
- Evidence that no readable file holds still goes inline in the brief.

## Acceptance criteria

- `/create-follow-up-plans` `## Inputs` no longer asks main to write out a root
  cause, criterion, or residual that a cited file holds; for a saved finding it
  leads to the `## Task brief` row form.
- A brief composed from `## Inputs` for the 2026-12-31 case needs only the
  saved output's path, the finding ID, the disposition, and the decision to file
  separately to describe the proposal.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing.

## Notes

No live Plan covers this key. No live game run is needed.
