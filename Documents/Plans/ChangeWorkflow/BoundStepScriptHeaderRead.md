<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-28T14:57:49.466Z","dependsOn":[]} -->
# Fix: `.agents/references/change-workflow.md` — main reads the step script's whole header and parameter block instead of only its `Output:` comment block

## Context
- 2026-11-27, `claude/8c404f57-85e6-4c53-ad73-128dc4a7374c`, selector: the
  first 110 lines of `.agents/scripts/Get-ChangeWorkflowSteps.ps1`; 10,116
  characters entered main to make dispatch decisions; repeated by a second
  `/next-plan` run on the same branch (the same 110 lines, 10,116 characters).
  Bounding mechanism the row names: read only the `Output:` comment block.
- 2026-11-27, `claude/05c17d41-211a-4fa9-9442-cbd6a9f42321`, selector: the
  first 90 lines of the same script, read to fill `-CloseRound -Results`; 8,932
  characters entered main. Bounding mechanism: read only the `-CloseRound`
  parameter paragraph.
- 2026-11-28, `claude/7df2571a-c5d7-47f3-b164-7198cbe13509`, selector: the
  first 110 lines of the same script; 10,116 characters entered main. Bounding
  mechanism: use the default invocation's dispatch rows and the `-StartRound`
  command it emits.

Current tree facts: `.agents/references/change-workflow.md`
`#### Step 4 — Implement and propagate` says main "dispatches rows per the
script header's `Output:` contract" and `#### Step 6 — Review and resolve
correctness` says the script's "header owns the snapshot layout"; neither names
a bounded selector, so main opens the header from line 1. The header comment of
`Get-ChangeWorkflowSteps.ps1` holds, in order, the round-model prose, the
`Parameters:` comment block (ending with the `-CloseRound -Results` paragraph),
the `Output:` comment block, and the `Exit codes:` comment block; the executable
`param(` block follows the header comment. A read from line 1 that reaches the
`-CloseRound` paragraph therefore takes all the round-model prose and the rest
of the `Parameters:` comment block, a read that reaches the `Output:` block
also takes the whole `Parameters:` comment block (the 90-line read ends there),
and the 110-line reads run on through the `Exit codes:` block into the
`param(` block.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 07187c0b-ba15-4dbf-afc8-0da153c77b3b
- Worktree/branch UUID: 7df2571a-c5d7-47f3-b164-7198cbe13509
- Session branch: claude/7df2571a-c5d7-47f3-b164-7198cbe13509
- Worktree: .claude\worktrees\BrokenEngine\7df2571a-c5d7-47f3-b164-7198cbe13509
- Landing ref: claude/7df2571a-c5d7-47f3-b164-7198cbe13509, which survives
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

The two earlier rows were observed in other sessions; only their session
branches are recorded.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and, on
Claude or agy, the recorded conversation session ID; a Codex review supplies
the client and that review ref only. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

The rows name three bounding mechanisms (read only the `Output:` block, read
only the `-CloseRound` paragraph, or act on the default run's printed rows and
its `-StartRound` command); the author recommends choosing among them during
root-causing rather than adopting all three.

## Critical files
- `.agents/references/change-workflow.md`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: in
  `change-workflow.md`, the sentences of `#### Step 4 — Implement and
  propagate` and `#### Step 6 — Review and resolve correctness` that send main
  to the step script's header; in `Get-ChangeWorkflowSteps.ps1`, the header
  comment (its `Parameters:` and `Output:` blocks) and, only if the fix needs a
  bounded selector there, the placement of those blocks

## Out of scope
- The landed change the session produced
- The step script's row computation, round logic, and printed output format
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 1 (instruction wording or header-comment placement, no behavior
change); escalate to Tier 2 if the fix changes what the step script prints, and
further if it reaches build/bootstrap coordination. Never embed transcript
paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  following `change-workflow.md` Steps 4 and 6, main reaches the facts it
  needs for dispatch decisions and for filling `-CloseRound -Results` while
  reading no part of the step script beyond the one comment block or paragraph
  holding that fact (the `Output:` block, or the `-CloseRound` paragraph), or
  reading none of it because the printed rows and commands carry the fact; so
  neither of the `## Context` reads recurs, the 110-line reads into the
  `param(` block nor the 90-line read from line 1 through the `Output:` block
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
