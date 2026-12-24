<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T01:22:15.817Z","dependsOn":[],"tier":2} -->
# Fix: .agents/scripts/Get-ChangeWorkflowSteps.ps1 — the printed sync row does not bound what the worker reports

## Context

When the session is behind primary and a review round is owed,
`Get-ChangeWorkflowSteps.ps1` prints one row that has an `implementer` run
`Repair-SessionForkPoint.ps1 -Advance`. Three sessions report handoffs from that
row filling the main session with details of unrelated primary changes:

- 2026-12-22, `claude/ee096387-0342-4bbd-9613-d95c00c4b7dd`: three handoffs
  listed every path the primary advance changed (6, 7, and 24 paths), after main
  asked for the list.
- 2026-12-23, `claude/1b005436-ac1b-4ebc-9edd-5163eae32c89`: three dispatches in
  one run each returned every path primary changed, metrics history, incident,
  and Plan files included.
- 2026-12-23, `claude/49200d96-8e7a-4d93-90bf-840dd8a7fc71`: eight handoffs ran
  2,504 to 3,476 characters each, with unrelated upstream commits, per-file
  hashes, and recovery-stash IDs.

The cause is the row's text. In the main body of
`.agents/scripts/Get-ChangeWorkflowSteps.ps1`, the `Exit-Printed` call under
`$behind.Reasons.Count -gt 0` builds a `Scope` that ends with "follow any
recovery guidance named in script output on non-zero exit, and report baseline;
then main reruns this script with that baseline as -Baseline". It names one
value to report and sets no limit on the rest, so each brief and each worker
chooses what else to add.

All three entries name the same four facts as enough: the new baseline, whether
the session's edits are intact, which session files the advance also changed,
and which build targets it affects.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction, while the
`Landing ref` line names a ref whose tree contains this Plan:

- Client: claude
- Conversation session ID: b998d2ee-324f-4163-a5d3-0a88ab012a8a
- Worktree/branch UUID: 49200d96-8e7a-4d93-90bf-840dd8a7fc71
- Session branch: claude/49200d96-8e7a-4d93-90bf-840dd8a7fc71
- Worktree: .claude\worktrees\BrokenEngine\49200d96-8e7a-4d93-90bf-840dd8a7fc71
- Landing ref: claude/49200d96-8e7a-4d93-90bf-840dd8a7fc71. Worktree reuse moves
  this branch past the landing, so first resolve it to the commit that added
  this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and pass that commit to `/next-plan-review`. When the ref is gone or the
  command prints nothing, run it again without `<ref>`. Review the result only
  when its diff is limited to this session's files; never review an aggregate or
  multi-session squash commit.
- Run any such review before `/cleanup-worktrees` removes the worktree above.

## Design

First confirm the row still reads as `## Context` quotes it. Run
`/next-plan-review` in bounded friction mode only if the facts above are not
enough. If the fix proves to lie outside `## In scope`, surface it for
re-planning instead of widening scope.

Recommended fix: replace "and report baseline" in the row's `Scope` with a
closed list, so the limit reaches every dispatch without main having to add it.
The row should ask for only:

- the new `baseline`;
- whether the session's edits are intact, as yes or no;
- the session-changed files the advance also changed, or none;
- the build targets the advance affects, or none.

It should also say to leave out the other paths and commits primary brought in.
A sync that did not pass still returns the script's `message` as the blocker,
as `.agents/references/session-fork-point-repair.md` `## Behavior and result`
directs, so word the limit to cover a completed sync only.

Keep the rest of the row, including the instruction for main to rerun the script
with that baseline. The script's header comment says the implementer "reports
its baseline"; adjust those words only if the new row makes them untrue.

The author recommends the row over `session-fork-point-repair.md` because a
worker is sent to that file only on a non-zero exit, so a limit written there
would miss the ordinary passing sync.

## Critical files

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`

## In scope

In `.agents/scripts/Get-ChangeWorkflowSteps.ps1`:

- The `Scope` text of the `Repair-SessionForkPoint.ps1` row.
- The header comment's sentence describing that row, if it becomes untrue.

## Out of scope

- When the row is printed, its role, and every other row.
- `.agents/scripts/Repair-SessionForkPoint.ps1`, its JSON result, and
  `.agents/references/session-fork-point-repair.md`.
- The shared handoff form in `.agents/references/subagent-handoff.md`.
- The landed change the session produced; any transcript path or transcript text
  in the repository.

## Risk tier and invariants

Tier 2: the printed text directs what an agent reports, so changing it changes
tool and agent behavior within one subsystem
(`.agents/references/risk-tiers.md` `### Risk tiers`). It touches no Tier 3
surface. Escalate if the fix reaches build or bootstrap coordination.

- Main still receives the baseline it passes to the next run.
- A blocked or failed sync still reports its reason in full.

## Acceptance criteria

- On a session branch that lacks the primary tip and owes a review round, the
  script's default run prints the sync row with the four facts, the instruction
  to leave out other primary paths and commits, and main's rerun instruction. If
  no such state is at hand, reading the row's source settles this.
- By reading, the row does not limit what a sync that did not pass reports.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.
