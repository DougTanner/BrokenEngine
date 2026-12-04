<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T00:56:28.804Z","dependsOn":[]} -->
# Fix: .agents/scripts/Get-ChangeWorkflowSteps.ps1 — `-StartRound` exits 2 after primary advances past the default run that printed the start row, so main reruns the default run for the sync row

## Context

Three distinct session branches hit the same friction when primary advanced
between a default run of `.agents/scripts/Get-ChangeWorkflowSteps.ps1` (which
printed the `-StartRound` row) and the subsequent `-StartRound` call:

- 2026-12-03, `claude/2594f0e3-1fa4-4b56-8ed6-7f9d34c049d4`, selector
  `Get-ChangeWorkflowSteps.ps1 -StartRound` for round 3: exited 2 after the
  default run printed a start row and primary then advanced; main reran the
  default command to get the sync row before retrying `-StartRound`.
- 2026-12-03, `agy/f0f1f1ed-d19e-45ee-b7b3-a482798d7375`, selector
  `Get-ChangeWorkflowSteps.ps1 -StartRound` for round 1: `agy` reported exit 1
  for the behind-primary refusal documented as exit 2 and printed a pointer to
  the default run; main reconstructed the fork-point repair dispatch after the
  refusal before retrying `-StartRound`.
- 2026-12-03, `agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7`, selector
  `Get-ChangeWorkflowSteps.ps1 -StartRound` for rounds 7 and 10: `agy` reported
  exit 1 for the behind-primary refusal documented as exit 2 when primary
  advanced and referred main to a default run for the repair row; main
  reconstructed both repair briefs before restarting the rounds.

In `.agents/scripts/Get-ChangeWorkflowSteps.ps1:439-441`, `-StartRound` calls
`Get-SessionBehind` and refuses via `Exit-Refused` with a message telling main
to "run the sync row a default run prints", whereas the default run at lines
473-481 formats and prints the `Repair-SessionForkPoint.ps1 -Advance` sync row
directly. Existing tests in `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1`
(lines 108, 398, 436) currently assert that `-StartRound` exits 2 while behind.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: agy
- Conversation session ID: e2e56ded-3e67-42fb-8d3b-e9bbc2677aa7
- Worktree/branch UUID: ce54549d-0cc9-4ec0-92f6-b6883393dad7
- Session branch: agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7
- Worktree: `.agy\worktrees\BrokenEngine\ce54549d-0cc9-4ec0-92f6-b6883393dad7`
- Landing ref: `agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7`
  The review ref the invoker passes to `/next-plan-review` resolves the ref to
  the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- Documents/Plans/ChangeWorkflow/HandleBehindPrimaryInStartRound.md`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), it runs the same command with
  `<ref>` omitted. A periodic Plan-history squash can make either command
  return an unrelated aggregate commit, and a landing that also deletes a
  similar file can make it return another session's commit, so review the
  result only when the commit is attributable to the observing session recorded
  above alone (its diff limited to that session's files); never review an
  aggregate or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above: `agy` review requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode for the
`.agents/scripts/Get-ChangeWorkflowSteps.ps1` `-StartRound` behind-primary
refusal recorded in `## Context`, with the review ref the provenance block
above defines, supplying the recorded client and conversation session ID. Then
make the smallest fix inside the `## In scope` boundary below so main does not
have to rerun the default command or manually reconstruct the fork-point
repair brief when primary advances before `-StartRound`. If root-causing shows
the fix lies outside that boundary, surface it for re-planning instead of
expanding scope.

## Critical files

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1`
- `.agents/references/change-workflow.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/scripts/Get-ChangeWorkflowSteps.ps1` (the `-StartRound`
  behind-primary handling at lines 439-444, its header contract at lines 81-83
  and 111-117, and shared sync-row formatting with lines 473-481),
  `.agents/scripts/ReviewRoundScenarios/SessionSync.ps1` (behind-primary
  `-StartRound` assertions), and `.agents/references/change-workflow.md` (Step 6
  sync-row wording if needed)

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior in `.agents/scripts/`); escalate if the
fix reaches build/bootstrap coordination. Never embed transcript paths or home
paths. Preserve the invariant that `-StartRound` never freezes a review round
or advances `refs/worktree/review-rounds` while the session is behind primary
or a private project upstream.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  when primary advances after a default run printed `-StartRound`, calling
  `-StartRound` gives main the actionable sync-row dispatch directly without
  freezing the round or requiring a rerun of the default command
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
