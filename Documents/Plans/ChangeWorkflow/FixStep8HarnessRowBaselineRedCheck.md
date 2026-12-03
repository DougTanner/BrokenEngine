<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-03T02:38:48.885Z","dependsOn":[]} -->
# Fix: .agents/scripts/Get-ChangeWorkflowSteps.ps1 — assigns baseline-only red check to edited tree in Step 8 `/agent-harness` row

## Context

Three distinct sessions recorded the same friction under the
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` key
(`.agents/scripts/Get-ChangeWorkflowSteps.ps1`, "assigns baseline-only red
check to edited tree in Step 8 `/agent-harness` row"):

- 2026-11-22, `agy/bfc232ef-cb23-48db-a353-2bd2f14023ec`, selector
  `.agents/scripts/Get-ChangeWorkflowSteps.ps1 -Tier 2 -Landing -HarnessChecks`:
  assigned a baseline-only red check to the edited tree; post-edit runner reused
  saved Check 1 and ran Checks 2-3.
- 2026-11-23, `agy/a5e9b121-473e-4d72-85da-4a43c305f026`, selector
  `Get-ChangeWorkflowSteps.ps1 -Tier 2 -Landing -HarnessChecks`: edited-tree
  runner row included checks marked `before the first edit`; main excluded
  pre-edit check 2 and supplied saved evidence.
- 2026-12-02, `agy/8581bfca-cc54-4a7e-854e-1d274985656b`, selector
  `Get-ChangeWorkflowSteps.ps1 -Tier 2 -Landing -HarnessChecks`: edited-tree
  runner row included checks marked `before the first edit`; post-edit runner
  reused saved AC-1 evidence and ran AC-3 and AC-4 on the edited tree.

In the current source, `.agents/scripts/Get-ChangeWorkflowSteps.ps1:426-430`
builds `$runnerScope` as `every non-deferred /agent-harness check on the
execution card, including those marked before the first edit, on the edited
tree` and emits it in the `/agent-harness` row at `:288` and `:515`. Meanwhile,
`.agents/references/execution-card.md:37-42` defines `before the first edit` as
marking each pre-change red run on a build of the unedited tree and each
pre-change baseline run other than a baseline read, which are captured before
the first slice rather than rerun as red checks on the edited tree.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: agy
- Conversation session ID: c92630fb-7eff-44ea-ae79-827608af84ab
- Worktree/branch UUID: 8581bfca-cc54-4a7e-854e-1d274985656b
- Session branch: agy/8581bfca-cc54-4a7e-854e-1d274985656b
- Worktree: .agy/worktrees/BrokenEngine/8581bfca-cc54-4a7e-854e-1d274985656b
- Landing ref: agy/8581bfca-cc54-4a7e-854e-1d274985656b
  The review ref the invoker passes to `/next-plan-review` resolves this ref to
  the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), run the same command with `<ref>`
  omitted. Review the result only when the commit is attributable to the
  observing session recorded above alone (its diff limited to that session's
  files); never review an aggregate or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above: `agy` review requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's `## Context`
(specifically why `$runnerScope` in `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
unconditionally includes `before the first edit` checks on the edited tree, and
whether some marked checks are baseline-only while others pair with an
edited-tree re-run). Only when the transcript is genuinely needed, in a new
session run `/next-plan-review <review ref>` in bounded friction mode, passing
the review ref the provenance block above defines, the incident key from
`## Context` as the one recorded friction, the recorded client, and — on Claude
or agy only — the recorded conversation session ID. Then make the smallest fix
inside the `## In scope` boundary below so the Step 8 `/agent-harness` row does
not assign baseline-only pre-edit red or baseline captures to the edited tree,
and update or add matching scenario assertions. If root-causing shows the fix
lies outside that boundary, surface it for re-planning instead of expanding
scope.

## Critical files

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/scripts/ReviewRoundScenarios/ReviewRows.ps1`
- `.agents/scripts/ReviewRoundScenarios/RoundSequence.ps1`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to `$runnerScope` and `/agent-harness`
  row emission in `.agents/scripts/Get-ChangeWorkflowSteps.ps1` (`:288`,
  `:426-430`, `:515`) and corresponding assertions in
  `.agents/scripts/ReviewRoundScenarios/ReviewRows.ps1` and
  `.agents/scripts/ReviewRoundScenarios/RoundSequence.ps1`

## Out of scope

- The landed change the session produced
- Unrelated skills or scripts, execution-card format changes outside
  `Get-ChangeWorkflowSteps.ps1`, or `WorktreeCli` migration
- Any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior: changes workflow step-script dispatch
row scope); escalate if the fix reaches build/bootstrap coordination. No C++,
shader, determinism/CRC, serialization, wire, build, or live `/agent-harness`
runtime exposure. Never embed transcript paths or home paths.

## Acceptance criteria

- Running
  `pwsh -NoProfile -NonInteractive -File .agents/scripts/Get-ChangeWorkflowSteps.ps1 -RepositoryRoot '<repo>' -Baseline <baseline SHA> -Tier 2 -Landing -HarnessChecks`
  against a repository or scenario fixture with no open review round — in both
  a prepare-row state (before `-StartRound`, as in `ReviewRows.ps1`) and a
  done state (after the final `-CloseRound`, as in `RoundSequence.ps1`) —
  emits the `- runner /agent-harness:` row in both states and no longer
  assigns baseline-only `before the first edit` checks to the edited tree.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing (including `review-round-scenarios`).

## Notes

- `Documents/Plans/ChangeWorkflow/WorktreeCliWorkflowSteps.md` depends on this
  Plan via its `dependsOn` metadata so this fix lands before that migration
  deletes `.agents/scripts/Get-ChangeWorkflowSteps.ps1` and its scenario files.
