<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T15:05:35.827Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — main shell command with a sleep is refused by the hook

## Context

Incident entries for this key:

- 2026-12-20, `claude/cbd023d0-8cc4-44ba-9529-7cfc175e3be7`: an image-viewer
  launch followed by `Start-Sleep -Seconds 4` in one PowerShell call was refused
  by `.agents/scripts/Invoke-PreToolUseHook.ps1`; the launch was repeated
  without the delay.
- 2026-12-22, `claude/f4be5d6f-02b6-4ad9-a50f-2124de4d1dbe`: `Start-Process`
  followed by a 3-second `Start-Sleep` in one call was refused; the launch was
  repeated and the process check moved to its own call.
- 2026-12-23, `claude/1b005436-ac1b-4ebc-9edd-5163eae32c89`:
  `Get-NextPlanList.ps1 -Top 500` returned no `eligible` row and 40 rows
  excluded as `landing in progress`; a `Start-Sleep -Seconds 90` before a second
  listing was refused; an immediate rerun showed 39 eligible rows. Cost: one
  refused call and one repeated full listing.

The entries have two different causes, read from the current tree at
`1de0054e5`.

The third entry comes from `.agents/skills/next-plan/SKILL.md` `## Steps`
step 2 (lines 56-68). For a kind of Plan it accepts only an `eligible` row, and
with none it ends the run with the listing's reason. While any landing is
active, `RunList` in `Tools/WorktreeCli/PlanScheduler.cpp:476-480` reports every
row that would otherwise be `eligible` as `excluded` with the diagnostic
`landing in progress`; blocked, claimed, CLI-locked, and invalid rows are
decided before that branch and keep their own state. So one short landing by
another session leaves the step without a pick, and main tried to wait it out.
That wait already exists one step later: `Invoke-NextPlanClaim.ps1`
(`Wait-ForLandingLockClear`, `$landingWaitBudgetMs`) waits for the landing,
moves the session to the new primary tip, and validates the picked Plan there.

The first two entries are a delay added after starting a process. No text in
`.agents/skills/next-plan` asks for such a launch or delay, and the hook's
refusal cost one repeated call each time. No fix in this owner removes them.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction in the third
entry, while the `Landing ref` line names a ref whose tree contains this Plan:

- Client: claude
- Conversation session ID: 816a9bb5-f3c5-4620-a106-bdf4c572277a
- Worktree/branch UUID: 1b005436-ac1b-4ebc-9edd-5163eae32c89
- Session branch: claude/1b005436-ac1b-4ebc-9edd-5163eae32c89
- Worktree: .claude\worktrees\BrokenEngine\1b005436-ac1b-4ebc-9edd-5163eae32c89
- Landing ref: claude/1b005436-ac1b-4ebc-9edd-5163eae32c89. Never review the ref
  itself: resolve it to the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  omitting `<ref>` when it is gone or prints nothing, and review the result only
  when its diff is limited to the observing session's files.
- Run the review before /cleanup-worktrees removes the worktree recorded above.

## Design

First confirm the third entry's cause above against the current tree. Only when
the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode with the client and
conversation session ID above.

Recommended fix: in step 2, let the pick for a kind of Plan treat a row excluded
with the diagnostic `landing in progress` the same as an `eligible` row, giving
as the reason that step 3's claim waits for the landing. The stop for a listing
without a usable row then applies only when neither sort of row exists. Rewrite
the existing sentences instead of adding a paragraph.

This is recommended over the two alternatives because it needs no wait at all:

- A bounded wait inside `Get-NextPlanList.ps1` would repeat the wait the claim
  script already owns.
- Telling main to rerun the listing gives no bound, and a longer landing would
  bring the refused sleep back.

A Plan that the landing removes or blocks is still caught: step 3 validates the
exact `-Plan` path at the new primary tip and routes the result.

If the cause turns out to need a fix outside `## In scope`, surface it for
re-planning instead of expanding scope.

## Critical files

- `.agents/skills/next-plan/SKILL.md`

## In scope

- Confirming the third entry's cause as `## Design` states.
- `.agents/skills/next-plan/SKILL.md` `## Steps` step 2: the row states accepted
  for a kind of Plan, and the condition of the no-row stop.

## Out of scope

- `.agents/scripts/Invoke-PreToolUseHook.ps1`: its refusal is correct and its
  message already names the host wait tools.
- The two process-launch entries, and any new rule about launching a process.
- `Get-NextPlanList.ps1`, `Invoke-NextPlanClaim.ps1`, and WorktreeCli.
- The landed change the observing session produced; any transcript path or
  transcript text in the repository.

## Risk tier and invariants

Tier 2: the edit changes agent behavior in an instruction file under `.agents/`
(`.agents/references/risk-tiers.md`). Escalate if the fix reaches build or
bootstrap coordination. Rows that are blocked, claimed, or excluded for any
other reason stay unpickable, and a claim still goes only through step 3.

## Acceptance criteria

- Reading step 2 against the third entry's listing (no `eligible` row, 40 rows
  excluded as `landing in progress`) gives a pick and goes to step 3 without a
  wait, a sleep, or a second listing.
- Reading step 2 against a listing whose rows are all blocked, claimed, or
  excluded for another reason still reports the reason and claims nothing.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

The process-launch entries are recorded so that a later incident under this key
is judged against them: another delay after a launch is not a failure of this
fix.
