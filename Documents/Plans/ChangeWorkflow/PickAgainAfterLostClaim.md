<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T23:19:56.045Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — no route for a Plan picked by kind that another session claims before step 3

## Context

Incident entries for this key:

- 2026-12-23, `claude/3194c72b-b7ed-46f3-b61e-ea903f7e00b0`:
  `Invoke-NextPlanClaim.ps1 -Plan` on a Plan main picked by kind returned
  `none-available` with `nextAction` `stop-no-checkpoint`, because another
  session claimed it after the listing. Main listed the queue again and claimed
  the next fitting Plan, against the rule for `-Plan` runs.
- 2026-12-23, `claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99`: the same result
  twice, in claim runs of 97 s and 50 s. Main listed again, then made a bare
  claim, which succeeded in 19 s but ignores the requested kind.
- 2026-12-23, `claude/ff6ee0c2-a8d8-4ead-bb2f-21346688850f`: two consecutive
  picks were lost the same way. Cost: two extra claim runs, and a later Plan
  chosen without a documented route.

Cause, read from the tree at `0f69b00b5`:

- `.agents/skills/next-plan/SKILL.md` `## Steps` step 2 (lines 56-68) has main
  list the queue once and pick one row, and step 3 (lines 69-81) claims that
  path with `-Plan`. The listing is an unguarded snapshot
  (`.agents/skills/next-plan/references/claim-results.md:120-123`), so another
  session can claim the Plan in between.
- `Invoke-NextPlanClaim.ps1` then returns `none-available` with
  `stop-no-checkpoint` (lines 660 and 666), the same result as for a path the
  user typed. It cannot tell the two apart.
- `claim-results.md:210-213` tells main to report that result and stop, and
  `SKILL.md:283-284` forbids claiming another candidate on a `-Plan` run. Both
  fit a Plan the user named. For a kind of Plan the user named no path, so the
  run ends although other fitting Plans may be free.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction in the
second entry, while the `Landing ref` line names a ref whose tree contains this
Plan:

- Client: claude
- Conversation session ID: 2cf04792-42e6-45e6-b13c-2f4f5986989c
- Worktree/branch UUID: f78a6450-0a31-41e9-8221-45fe2cd7cb99
- Session branch: claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99
- Worktree: .claude\worktrees\BrokenEngine\f78a6450-0a31-41e9-8221-45fe2cd7cb99
- Landing ref: claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99. Never review the ref
  itself: resolve it to the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  omitting `<ref>` when it is gone or prints nothing, and review the result only
  when its diff is limited to the observing session's files.
- Run the review before /cleanup-worktrees removes the worktree recorded above.

## Design

First confirm the cause above against the current tree. Only when the transcript
is genuinely needed, in a new session run `/next-plan-review <review ref>` in
bounded friction mode with the client and conversation session ID above.

Recommended fix, in instruction text only: when step 3's claim of a Plan that
step 2 picked by kind returns `none-available` without `agentCliLock`, main
repeats step 2 and claims the new pick, skipping every Plan already refused in
this run. When no fitting `eligible` row is left, main reports each refused Plan
with its reason and stops per `stop-no-checkpoint`, as step 2 does today when
nothing fits.

Skipping the refused Plans is what ends the loop. The listing knows only this
computer's claims, so a Plan held by another computer stays `eligible` in every
new listing and would otherwise be picked forever.

State the route once, in step 3, and rewrite the existing sentences that
contradict it instead of adding a second description.

This is recommended over three alternatives:

- Taking the next fitting row of the first listing saves one listing call, but
  the rows are older by one claim run (50 to 97 s in the second entry), so
  another lost claim run is more likely.
- A bare claim after a lost pick ignores the kind the user asked for.
- Passing several candidate paths to `Invoke-NextPlanClaim.ps1` adds a parameter
  and result handling to a script whose current answer is correct.

If the cause turns out to need a fix outside `## In scope`, surface it for
re-planning instead of expanding scope.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/references/claim-results.md`
- `.agents/skills/next-plan/references/claim-exceptions.md`

## In scope

- Confirming the cause as `## Design` states.
- `SKILL.md` `## Steps` steps 2 and 3: the repeat of step 2 after a refused pick
  by kind, the skipped Plans, and the end when none is left.
- `SKILL.md` `## Rules`: the sentence that forbids another candidate on a
  `-Plan` run, and the bullet that routes targeted `none-available` results,
  only as far as they contradict that route.
- `claim-results.md` `## nextAction`, `stop-no-checkpoint` bullet, and
  `claim-exceptions.md` `## Takeover`, first sentence: only as far as they
  contradict that route.

## Out of scope

- `Invoke-NextPlanClaim.ps1`, `Get-NextPlanList.ps1`, and WorktreeCli.
- A Plan the user named by path or partial name, and a bare or `tierN` run.
- Step 6's claim refresh, which passes `-Plan` for a Plan the run already
  prepared and must never move to another Plan.
- The `agentCliLock` and `claim.plan-moved` routes.
- The landed change the observing session produced; any transcript path or
  transcript text in the repository.

## Risk tier and invariants

Tier 2: the edit changes agent behavior in instruction files under `.agents/`
(`.agents/references/risk-tiers.md`). Escalate if the fix reaches build or
bootstrap coordination. A session still holds at most one claim, another
session's claim is never released without the user's instruction, and a claim
still goes only through step 3.

## Acceptance criteria

- Reading the edited text for a pick by kind that returns `none-available`
  because another session claimed it gives one next action: repeat step 2
  without that Plan, then claim the new pick.
- Reading it for a refused Plan that a new listing still shows as `eligible`
  (held by another computer) never picks that Plan again, and with no other
  fitting row the run reports the refusals and stops with nothing claimed.
- Reading it for `none-available` on a Plan the user named, and on step 6's
  refresh, still gives report and stop, with no other Plan claimed.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

Line numbers refer to `0f69b00b5`; the section and step names locate the text if
they have moved.
