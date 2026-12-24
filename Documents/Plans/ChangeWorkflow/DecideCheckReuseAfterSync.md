<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T04:07:51.415Z","dependsOn":[],"tier":2} -->
# Fix: change-workflow.md — nothing tells main whether earlier checks survive a sync

## Context

Incident entries for owner `.agents/references/change-workflow.md`, symptom
"main runs an upstream diffstat itself to judge whether prior checks still apply
after a fork-point advance":

- 2026-12-11, `claude/5349d1f1-947a-4c77-9800-7ea741dc7c42`: main appended
  `git diff --stat` to a `Get-ChangeWorkflowSteps.ps1` run; the upstream file
  list entered main's context.
- 2026-12-23, `claude/1efa2570-3c4c-4d2b-a827-2ada4d9f41ac`: main ran `git log`
  and `git diff --stat` on the advanced range, plus a search of
  `change-workflow.md`, after the advance worker had already returned a
  changed-file summary.
- 2026-12-23, `claude/237f78e2-c3b3-473f-b474-de05b6de36d3`: main ran
  `git diff --stat` between the old and new baseline plus
  `git status --short`; a 35-file listing entered main's context.

Cause, confirmed from the current tree:

- The sync row (`.agents/scripts/Get-ChangeWorkflowSteps.ps1:614-620`) has main
  run `Repair-SessionForkPoint.ps1 -Advance`, then rerun the step script with
  the new baseline. The sync's JSON result names the new `baseline` but says
  nothing about what the range changed.
- The rerun prints rows under `$prepareDispatch`
  (`.agents/scripts/Get-ChangeWorkflowSteps.ps1:222-226`), which has main skip a
  row whose earlier passing result "still applies to the current edited inputs".
  Neither that text nor the sync row says how a moved baseline bears on that
  test, so main inspects the range itself.
- `change-workflow.md` Step 4 (`.agents/references/change-workflow.md:350-353`)
  already has a silent test for this question, a `git diff --quiet` command with
  a list of excluded paths, added by commit `9478779c0`. It covers only
  `before the first edit` checks. The third incident happened with that rule
  already in the session's tree, because the results in question were from after
  the edits.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: claude
- Conversation session ID: 2b6ec679-5408-4537-a345-175e154da08c
- Worktree/branch UUID: 237f78e2-c3b3-473f-b474-de05b6de36d3
- Session branch: claude/237f78e2-c3b3-473f-b474-de05b6de36d3
- Worktree:
  .claude\worktrees\BrokenEngine\237f78e2-c3b3-473f-b474-de05b6de36d3
- Landing ref: claude/237f78e2-c3b3-473f-b474-de05b6de36d3. Worktree reuse moves
  that branch past its landing, so resolve it to the commit that added this Plan
  with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and review that commit; when the ref is gone or the command prints nothing,
  run it with `<ref>` omitted. Review the result only when its diff is limited
  to the observing session's files, never a squash of several sessions.
- Run the review before /cleanup-worktrees removes the worktree recorded above:
  the review requires the conversation session ID above.

## Design

The cause above is confirmed, so the transcript should not be needed. If it is,
run `/next-plan-review <review ref>` in bounded friction mode in a new session
with the client and conversation session ID above.

Recommended fix: reuse the Step 4 test for results from after the edits.

- In `change-workflow.md`, make the Step 4 bullet the one owner of the test for
  every earlier build or harness result after the baseline moves, not only
  `before the first edit` checks. Keep its command, its excluded paths, and its
  limit to game, ModelViewer, and DataPacker builds and runs of what they
  built. The SHA to compare from is the session baseline in force when the check
  ran. A non-zero exit, or a changed private project `HEAD`, means the result is
  stale and the check reruns, with no look at which files changed.
- In `Get-ChangeWorkflowSteps.ps1`, have the text main reads after a sync name
  that rule: the sync row's `Scope`, or `$prepareDispatch` where it says "still
  applies to the current edited inputs", whichever one place suffices. Point to
  the rule; do not copy the command or its excluded paths.
- The existing "current edited inputs" test stays: a passing command settles
  only what the sync changed, not what the session edited since the check ran.
- `Invoke-StaticChecks.ps1` results fall outside the test, because they read the
  Markdown it excludes; they rerun after a sync.

Reason for this over a new field in the `Repair-SessionForkPoint.ps1` result:
the command already prints nothing and answers by exit code, whereas a field
would put a second copy of the excluded paths in a script and change the
`broken-engine-fork-point-repair/v1` result.

If the fix proves to lie outside `## In scope`, surface it for re-planning
instead of expanding scope.

## Critical files

- `.agents/references/change-workflow.md`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`

## In scope

- `.agents/references/change-workflow.md` `#### Step 4 — Implement and
  propagate`: the bullet beginning "when only the engine baseline SHA changed"
  and the sentence before it that refers to it
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`: the text of the
  `Repair-SessionForkPoint.ps1` sync row's `Scope` or of `$prepareDispatch`, and
  the header comment lines that describe the changed text

## Out of scope

- `Repair-SessionForkPoint.ps1`, its result, and
  `.agents/references/session-fork-point-repair.md`
- Which rows the step script prints, their order, and the review rounds
- The command's excluded paths
- Which handoffs still apply at landing
  (`.agents/skills/finalize-changes/references/landing-acceptance-table.md`)
- Telling main which workflow rules a sync changed
- The landed change the observing session produced; any transcript path or
  transcript text in the repository

## Risk tier and invariants

Tier 2: the trigger is an edit to instruction files and a script's instruction
text that changes agent behavior, within one subsystem. Escalate if the fix
reaches build or bootstrap coordination. Never embed transcript paths or home
paths.

- A result is reused only when both the sync and the session's own later edits
  left its inputs unchanged; any doubt reruns the check.
- The command and its excluded paths exist in exactly one place.

## Acceptance criteria

- After a sync, the text main reads (the printed sync row or dispatch line, and
  the rule it names) decides whether an earlier `/compile` or `/agent-harness`
  result still applies by exit code alone, with no step needing a file list.
- That rule gives "stale" for the third incident's range: the command, run from
  `875aa10aa` to `c9f76836a`, exits 1.
- `Get-ChangeWorkflowSteps.ps1` still runs and prints the changed text where it
  applies.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

- The three incident entry files were deleted when this Plan was created; their
  evidence is restated in `## Context`.
