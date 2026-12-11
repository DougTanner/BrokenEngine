<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T18:46:32.890Z","dependsOn":[],"tier":2} -->
# Fix: .agents/scripts/Get-ChangeWorkflowSteps.ps1 — runner row assigns edit-interleaved harness checks to runner

## Context
`.agents/scripts/Get-ChangeWorkflowSteps.ps1` builds the Verify the acceptance
table `runner` `/agent-harness` row's scope in `$runnerScope` (around line
546), emitted by the default run's prepare table and by `Get-DoneLines`. That
text assigns `runner` "every non-deferred /agent-harness check on the execution
card on the edited tree". Its owner contradicts it:
`.agents/skills/agent-harness/SKILL.md` `## Inputs` has `runner` read only the
card's `/agent-harness` checks that do not interleave file edits with builds,
excluding edit-interleaved checks routed to `implementer` per
`.agents/skills/compile/SKILL.md` `## Purpose`. The script's own header comment
for `-HarnessChecks` already excludes edit-interleaved checks, so the switch is
set correctly while the emitted runner scope is not.

- 2026-12-11, `claude/d46ea26a-8534-4e3f-8b90-4a513fb16d79`: a Tier-3
  `/next-plan` run with `-Landing -HarnessChecks` printed the runner row on two
  runs while the card held one edit-interleaved acceptance check (an
  edit-interleaved build) beside one ordinary harness check; main had to
  supply the `implementer` route for the edit-interleaved check separately on
  both verification dispatches. The run checkpoint review classified it as a
  fixable defect emitted at `$runnerScope`.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 204577b6-4761-4cd5-b938-ae93a4d41e3b
- Worktree/branch UUID: d46ea26a-8534-4e3f-8b90-4a513fb16d79
- Session branch: claude/d46ea26a-8534-4e3f-8b90-4a513fb16d79
- Worktree: .claude\worktrees\BrokenEngine\d46ea26a-8534-4e3f-8b90-4a513fb16d79
- Landing ref: claude/d46ea26a-8534-4e3f-8b90-4a513fb16d79, the session branch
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
The root cause is confirmed from source: `$runnerScope` omits the
edit-interleaved exclusion that `/agent-harness` `## Inputs` states. The author
recommends the smallest fix: reword `$runnerScope` so `runner` takes only the
card's non-deferred `/agent-harness` checks that `/agent-harness` `## Inputs`
takes, and name in the same scope text that edit-interleaved checks go to
`implementer`, which runs their builds itself per `/compile` `## Purpose`,
citing those owners rather than restating them. Rationale: one string edit
removes the contradiction and the separate routing main had to add, with no
new switch or row. A separate `implementer` row is not recommended: the
`-HarnessChecks` switch does not detect edit-interleaved checks, so such a row
would need a new input. If the fix session finds main still cannot route the
check from the reworded text, surface that for re-planning instead of adding a
switch. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and the
recorded conversation session ID.

## Critical files
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`

## In scope
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`: the `$runnerScope` string
  (both rows that emit it read the same variable)

## Out of scope
- The landed change the session produced
- `.agents/skills/agent-harness/SKILL.md`, `.agents/skills/compile/SKILL.md`,
  and `.agents/references/change-workflow.md`, whose routing text is already
  correct
- The `-HarnessChecks` switch definition and the step script's row structure
- Pre-edit (`before the first edit`) harness check routing at Step 3
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Tier 2: scoped tool behavior — the text of one Change Workflow script's emitted
row (`.agents/references/risk-tiers.md`); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria
- A default run of `Get-ChangeWorkflowSteps.ps1` with `-HarnessChecks` prints a
  `runner` `/agent-harness` row whose scope excludes edit-interleaved checks
  and names their `implementer` route, in both the prepare table and the done
  lines
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing

## Notes
- A separate workflow-incident key owned by
  `.agents/references/change-workflow.md` ("Pre-edit harness check whose
  observations span a build and a run is assigned to a runner that cannot
  build") concerns the Step 3 pre-edit dispatch, not this acceptance-step
  row; this fix is not expected to remove it.
