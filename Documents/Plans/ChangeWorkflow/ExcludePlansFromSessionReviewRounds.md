<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T13:15:25.715Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/scripts/Get-ChangeWorkflowSteps.ps1` — a review brief can bring session Plans into Review and resolve correctness rounds

## Context
- 2026-12-06, `claude/e31f1b2f-796d-4401-bc7d-49712a5b0eda`, selector: Change
  Workflow Review and resolve correctness rounds 6 and 7 of a Tier 3
  `/next-plan` run that had filed two follow-up Plans
  (`Documents/Plans/Engine/AlignBeachBreakerFoamWithFilteredCrests.md`,
  `Documents/Plans/Engine/CloseWaterBorderGapFromVerticalDisplacement.md`).
  Main's round 6 `/coherence-review` brief and round 7 `/coherence-review`,
  `/repo-code-review`, and `/glsl-review` briefs called the two Plans "part of
  this change (review them as artifacts ...)" and asked reviewers to check the
  Plans' consistency and `file:line` citations against the round `Head`. The
  reviewers did so. Every round 7 finding (four `/coherence-review`, three
  `/glsl-review`, two `/repo-code-review`, several High) was on Plan text, and
  round 6's accepted findings were also all on Plan text. The round 7
  `Get-ChangeWorkflowSteps.ps1 -CloseRound` then printed a diagnosis trigger
  #4 user-escalation row for `/coherence-review` (three High results in a row),
  which was a false escalation: no landing code was at fault. The user chose to
  drop the Plan-text findings, fix only landing-code findings, and file this
  structural fix.

Observed state of the tree at baseline
`14afeb3afd968c864230116a429aadae4c37fffc`:
- The rule "A Plan is reviewed when claimed, not in the session that files or
  edits it." exists only as a comment on `$script:CoherenceReviewClasses`
  (`.agents/scripts/SessionChangeInventory.psm1:29-31`, `plan` absent from the
  list), applied through `Test-CoherenceReviewEntry` when `-CoherenceOnly` is
  set (`:1789-1793`), and in the per-entry `roundReviewPaths` that drop a Plan
  side (`:1796-1800`).
- The plain `-Regions` inventory that `/repo-code-review`
  (`.agents/skills/repo-code-review/SKILL.md` `## Inputs`) and `/glsl-review`
  (`.agents/skills/glsl-review/SKILL.md` `## Inputs`) run keeps `plan`-class
  entries in `entries` and `counts`; only those skills' class-selection prose
  (`repo-code-review/SKILL.md` `## Inputs`,
  `glsl-review/references/worker.md` step 2) keeps Plans out.
- `/coherence-review` runs the inventory with `-CoherenceOnly`
  (`.agents/skills/coherence-review/SKILL.md` `## Inputs`), so its inventory
  already excluded both Plans, yet its reviewer still reviewed them because
  the brief named them: the script-side exclusion does not bind brief text.
- The step script's `$reviewRows` (`.agents/scripts/Get-ChangeWorkflowSteps.ps1`
  near `:173-178`) print each review's first-pass scope ("changed C++",
  "changed shaders", "changed non-C++ artifacts", "every inventory entry's
  roundReviewPaths") and say nothing about Plans, and
  `.agents/references/change-workflow.md` `#### Step 6 — Review and resolve
  correctness` gives main no rule on what a review brief may put in scope.

Related live Plan, not a duplicate:
`Documents/Plans/ChangeWorkflow/CutReviewRoundCost.md` cites the
`roundReviewPaths` Plan exclusion only as background and changes round-owing
rules, not review scope.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 3b472388-b52c-4a6a-aa97-ec467569f2a1
- Worktree/branch UUID: e31f1b2f-796d-4401-bc7d-49712a5b0eda
- Session branch: claude/e31f1b2f-796d-4401-bc7d-49712a5b0eda
- Worktree: .claude\worktrees\BrokenEngine\e31f1b2f-796d-4401-bc7d-49712a5b0eda
- Landing ref: claude/e31f1b2f-796d-4401-bc7d-49712a5b0eda, which survives
  exactly as long as the worktree recorded above.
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

Goal: no Review and resolve correctness reviewer reviews an executable Plan
under `Documents/Plans/**` (or a private project's `Documents/Plans/**`) that
the session filed or edited, whatever the brief says. The executing session
chooses the mechanism. Candidate mechanisms, none decided:

- A. The step script's review rows state the exclusion in the scope they print
  (for example, appending that session Plans are reviewed when claimed and are
  never in scope), so the text main copies into a brief carries it.
- B. Each review skill's `## Inputs` states that a reviewer drops any Plan path
  a brief puts in scope and reports that as a residual, so brief text cannot
  override the exclusion.
- C. The plain `-Regions` inventory omits `plan`-class entries and regions from
  its emitted `entries`/`regions` (keeping `counts` and `triggers` complete),
  making the existing exclusion a script result for every review consumer.

The author recommends B, with A only if B alone leaves the step script's rows
contradicting it, because Context shows a script-side exclusion (C, already in
force for `/coherence-review` through `-CoherenceOnly`) did not stop a brief
from adding the Plans, while a reviewer-side rule binds whatever the brief
says. Rationale and choice belong to the executing session's approval step.

No determinism, CRC, wire, save, `.pack`, threading, C++, or shader exposure;
no build or live verification.

## Critical files
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/skills/repo-code-review/SKILL.md`
- `.agents/skills/glsl-review/SKILL.md`
- `.agents/skills/glsl-review/references/worker.md`
- `.agents/skills/coherence-review/SKILL.md`
- `.agents/skills/adversarial-review/SKILL.md`
- `.agents/references/change-workflow.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to: `Get-ChangeWorkflowSteps.ps1`
  `$reviewRows` scope text and the header text describing it;
  `SessionChangeInventory.psm1` `Get-SessionChangeInventory` entry and region
  emission and the `$script:CoherenceReviewClasses` comment;
  the `## Inputs` sections of `repo-code-review/SKILL.md`,
  `glsl-review/SKILL.md`, `coherence-review/SKILL.md`, and
  `adversarial-review/SKILL.md`; `glsl-review/references/worker.md` step 2;
  and `change-workflow.md` `#### Step 6 — Review and resolve correctness`
  only where the chosen mechanism must be stated there

## Out of scope
- The landed change the session produced, including its two follow-up Plans
- Plan review at claim time (`/plan-audit`, `/plan-simplicity-review`,
  `/external-grill-plan`) and the landing acceptance table's executable Plan
  check
- Round-owing, round-kind, and diagnosis-trigger counting rules in
  `Get-ReviewRoundPlan` and `-CloseRound` (owned by
  `Documents/Plans/ChangeWorkflow/CutReviewRoundCost.md`)
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior: Change Workflow review scope);
escalate if the fix reaches build/bootstrap coordination. Trigger: tool
behavior of one subsystem (the Change Workflow review step). `counts` and
`triggers` keep describing the complete inventory, so landing-owed rows and
`plan`-class routing are unchanged. Never embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  for a session diff holding a changed executable Plan and a brief that names
  that Plan in scope, each of `/repo-code-review`, `/glsl-review`,
  `/coherence-review`, and `/adversarial-review` leaves the Plan out of review
  by the chosen mechanism, confirmed by reading the printed review rows and
  the reviewer-facing `## Inputs` text (or the inventory output, for C)
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
