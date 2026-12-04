<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-03T23:59:50.767Z","dependsOn":[]} -->
# Remove the Change Workflow script tests

## Context

- The review-round scenario suite (`.agents/scripts/ReviewRoundScenarios/`,
  run by the `review-round-scenarios` row of
  `.agents/scripts/Invoke-StaticChecks.ps1`) took 604-736 s when the session
  that wrote this Plan timed it on the user's machine on 2026-12-03 (a
  measurement recorded in no other tracked file), past the row's deadline
  (`$script:ReviewRoundScenarioDeadlineSeconds`), blocking every landing that
  touched a script the suite runs. The
  `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` rows for
  `review-round-scenarios` dated 2026-12-01 record the resulting case and
  lock-wait timeouts and the reruns they cost.
- An independent re-evaluation found the cost is process launches (Git and
  PowerShell), that about half the checks test decisions and half test Git
  mechanics, and that porting the Change Workflow scripts into WorktreeCli C++
  was not a fit for test speed. The user rejected that port series and chose
  to remove the Change Workflow script tests entirely.
- The user chose to keep WorktreeCli's built-in C++ suite
  (`WorktreeCli.exe self-test`, `Tools/WorktreeCli/AGENTS.md`). Today it is
  launched only from the `review-round-scenarios` row
  (`Invoke-ReviewRoundScenarioCheck`), so removing the row would stop it; this
  Plan moves it to its own row.
- Root `AGENTS.md` `## Directives` "Unit tests" bullet currently requires tests
  for Change Workflow scripts; no other instruction file requires or names the
  test scripts (search at baseline
  `d5314e02cfc32bea816d1579343661c086c29eaf`).

## Design

Decisions:

- Delete every Change Workflow PowerShell test script and the suite directory
  (list under `## In scope`). Nothing replaces them.
- Replace the `review-round-scenarios` static-check row with a
  `worktreecli-self-test` row that runs only `WorktreeCli.exe self-test`,
  keeping today's launch mechanics unchanged: candidate-first resolution from
  `Temp\AgentToolsCandidate\WorktreeCli.exe`, then the canonical
  `Tools\WorktreeCli\Platforms\VisualStudio2026\Output\WorktreeCli.exe` under
  the transient WorktreeCli operation claim and the AgentTools bootstrap mutex
  held from canonical lookup through process exit; the scratch directory under
  `Temp/`; the deadline; and the JSON validation and fail/blocked mapping.
- The row triggers on exactly today's WorktreeCli paths: any path (or rename
  old path) under `Tools/WorktreeCli/` or `Tools/ToolCommon/`, or
  `Common/ProcessPriority.h`. The scenario script list and the
  `ReviewRoundScenarios/` prefix leave the trigger.
- Keep the cross-worktree suite lock around the row (the self-test's worker
  pool already uses every physical core), renamed with the suffix
  `_WorktreeCliSelfTest`; keep the deadline value, renamed
  `$script:WorktreeCliSelfTestDeadlineSeconds`. Delete
  `$script:ReviewRoundScenarioMaxConcurrency`, `$script:ScenarioCommonScript`,
  and the PowerShell case loop.
- Row detail: `caseCount` and `passCount` from the self-test JSON and a
  `failures` list; a failure entry carries `name` and `message` for a failing
  self-test case, or `message` plus `exitCode` and `lastStderr` when available
  for a blocked run. The `runner`, `caseFile`, and `lastStep` keys go.
- Bump `Invoke-StaticChecks.ps1`'s `schemaVersion` by one from its value when
  this Plan executes (a row name and detail shape change; no compatibility).
- Rename `Test-AgentReviewRoundScenarioTriggerPath` to
  `Test-AgentWorktreeCliSelfTestTriggerPath` with the three WorktreeCli paths
  only, and keep both callers on it.
- Root `AGENTS.md` "Unit tests" bullet becomes, rewrapped:
  "Unit tests: write none — not for game or engine code, whose rendering
  visuals and gameplay are opinionated with no specification to test, and not
  for Change Workflow scripts, whose process launches slow every landing more
  than the defects they catch justify. WorktreeCli's native `self-test` is the
  one kept suite."
- Other live Plans: this session updates or removes every live executable Plan
  related to Change Workflow script tests, as the user directed. At execution,
  search every Plan under `Documents/Plans/` and, in a session with private
  clones, `Projects/*/Documents/Plans/` for scope, steps, acceptance checks, or
  citations that concern a removed test file, a planned new Change Workflow
  script test (such as `HardenChangeWorkflowGuardrails.md`'s new
  `.agents/scripts/Test-Hooks.ps1`), or the `review-round-scenarios` row; that
  search, not the baseline list under `## In scope`, is authoritative. Delete
  as rejected, under the user's direction, any Plan whose only purpose is those
  tests (none at baseline): delete the Plan file and run
  `Remove-PlanSupportFolder.ps1` for it, per `Documents/Plans/AGENTS.md`
  `## Plan files`. In every other matching Plan, drop or rewrite the steps,
  `## In scope` and critical-file entries, acceptance criteria, and citations
  that concern those tests, so the Plan stays consistent and executable
  without them and names no removed or planned test file.
- Delete `Documents/Investigations/ChangeWorkflow/WorktreeCliMigrationBaseline.md`:
  it only baselines the suite for the rejected port series, and its planned
  `## After Migration` stage no longer exists.

## Critical files

- `.agents/scripts/Invoke-StaticChecks.ps1`
- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `AGENTS.md`

## In scope

- Delete `.agents/scripts/ReviewRoundScenarios/` whole: `AgentToolsPromotion.ps1`,
  `ApprovalPreparationBaseline.ps1`, `ClaimRefreshCarry.ps1`,
  `LandingCheck.ps1`, `MultiPrivateProjects.ps1`, `ReviewRows.ps1`,
  `ReviewRowsRemovals.ps1`, `ReviewRowsRetests.ps1`, `RoundSequence.ps1`,
  `RoundSequenceChecks.ps1`, `RoundSequenceLanding.ps1`, `ScenarioCommon.ps1`,
  `SessionSync.ps1`, `SweepRound.ps1`.
- Delete `.agents/scripts/Test-InvokePlanSchedulerStateCheck.ps1`,
  `.agents/scripts/Test-InvokeStaticChecks.ps1`,
  `.agents/skills/agent-harness/scripts/Test-ExitSidecarPublish.ps1`,
  `.agents/skills/comment-review/scripts/Test-FindCommentBlocks.ps1`,
  `.agents/skills/next-plan-checkpoint-review/scripts/Test-GetTranscriptProjection.ps1`,
  `.agents/skills/update-claude-docs/scripts/Test-GetAffectedAgentsDocs.ps1`.
  Before deleting, re-run the baseline search (`git ls-files` for `Test-*.ps1`
  and any `.ps1` that dot-sources `ScenarioCommon.ps1` or calls
  `Assert-Equal`) and delete any further match the same way.
- `.agents/scripts/Invoke-StaticChecks.ps1`: the header comment's
  `review-round-scenarios` paragraph and its mentions in the
  writes-to-disk and working-tree sentences; the deadline and concurrency
  constants; `$script:ScenarioCommonScript` and its entry in the composed-script
  setup loop; `Invoke-ReviewRoundScenarioCheck`, replaced by the
  `worktreecli-self-test` row function and its call in the row list;
  `schemaVersion`.
- `.agents/scripts/AgentScriptCommon.psm1`: the trigger function, its comment,
  and the `Export-ModuleMember` list.
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`: `Test-WorktreeCliStaticCheckWait`
  and its comment, calling the renamed trigger function.
- Root `AGENTS.md` `## Directives` "Unit tests" bullet.
- Delete `Documents/Investigations/ChangeWorkflow/WorktreeCliMigrationBaseline.md`.
- Update or delete, per `## Design`, every live Plan related to removed or
  planned Change Workflow script tests. The starting set is these Plans, each
  of which edits, runs, cites, or adds such a test file at baseline:
  `Documents/Plans/ChangeWorkflow/AlignForkPointRepairDocs.md`,
  `BoundDiagnoseBugHandoffProbes.md`, `CleanUpWorkflowCitationsAndDenseProse.md`,
  `CompactAffectedAgentsDocsBriefOutput.md`, `CutReviewRoundCost.md`,
  `FixClaudeBackgroundTaskBridgeDeliveryRows.md`,
  `GateOrphanedBaselineOnHeadAncestry.md`, `HardenChangeWorkflowGuardrails.md`,
  `SweepStaticCheckClassification.md` (all under
  `Documents/Plans/ChangeWorkflow/`); the execution-time search in `## Design`
  is authoritative and adds every further match, including
  `Projects/*/Documents/Plans/` in a session with private clones, and the
  support folder of any deleted Plan.

## Out of scope

- WorktreeCli's `self-test` command and its C++ cases under
  `Tools/WorktreeCli/`; its launch, claim, mutex, and JSON-validation
  mechanics beyond the renames above.
- Game and engine code.
- Every other static-check row and every non-test Change Workflow script's
  behavior.
- History rows in `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`.
- Any part of another Plan that does not concern removed or planned Change
  Workflow script tests or the `review-round-scenarios` row.

## Risk triggers and invariants

- Tier 3: the row holds the AgentTools bootstrap mutex and a WorktreeCli
  operation claim, build/bootstrap coordination that can block other sessions
  if a restructure leaks either.
- Every exit path of the new row releases the suite lock, the bootstrap mutex,
  and the transient claim, kills an overdue self-test process, and removes its
  scratch directory, as today.
- The run still reports inside the host's 600 s foreground limit.

## Acceptance criteria

- `git ls-files` lists no file under `.agents/scripts/ReviewRoundScenarios/`
  and no `Test-*.ps1` test script.
- `git grep -n -E 'ReviewRoundScenario|review-round-scenarios|ScenarioCommon|Test-Invoke(PlanSchedulerStateCheck|StaticChecks)|Test-(ExitSidecarPublish|FindCommentBlocks|GetTranscriptProjection|GetAffectedAgentsDocs)|WorktreeCliMigrationBaseline'`
  finds matches only in `WorkflowIncidents.md` and this Plan.
- The execution-time Plan search in `## Design` finds no remaining live Plan
  whose steps, `## In scope`, critical files, acceptance criteria, or citations
  concern a removed test file, a planned new Change Workflow script test, or
  the `review-round-scenarios` row; every Plan
  whose only purpose was those tests is deleted with no support folder left.
- `Invoke-StaticChecks.ps1 -IncludeUntracked` against the session baseline
  exits 0, has no `review-round-scenarios` row, and reports the
  `worktreecli-self-test` row `skipped` (the change touches none of the three
  trigger paths).
- `Invoke-StaticChecks.ps1 -Baseline <C>^ -Head <C>`, where `<C>` is the
  newest primary commit touching `Tools/WorktreeCli/`, reports the
  `worktreecli-self-test` row `triggered` with status `pass` and a nonzero
  `caseCount`; only that row's result decides this criterion.
