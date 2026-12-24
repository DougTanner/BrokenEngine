<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T03:00:36.551Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — no route when every picked Plan of a kind is claimed first

## Context

Three `/next-plan` runs for a kind of Plan lost every pick to other sessions
between the queue listing and the claim. Each got `none-available` with
`nextAction: stop-no-checkpoint`, then departed from that documented stop by
making a second `-Among` claim:

- 2026-12-23, `claude/1b005436-ac1b-4ebc-9edd-5163eae32c89`:
  `Invoke-NextPlanClaim.ps1 -Among` with three picks held nothing after 24 s,
  while fitting eligible Plans main had left out remained.
- 2026-12-23, `claude/cb787bdd-bb7a-46d9-a69b-98329db7c2ed`: `-Among` with one
  pick held nothing after 17 s; main had picked too few fitting rows and claimed
  again with six others.
- 2026-12-23, `claude/1df16273-68dc-4a69-a7f4-a60e7c517a98`: `-Among` with one
  pick held nothing after 18.4 s; main listed and searched titles a second time,
  then claimed again with wider picks.

The cause is in the text. `.agents/skills/next-plan/SKILL.md` `## Steps` step 2
settles the picks from one listing, and step 3 sends any result other than
`prepare` to `.agents/skills/next-plan/references/claim-results.md`
`## nextAction`. Its `stop-no-checkpoint` entry tells main to report and stop
for every `none-available` result. That suits a named Plan or an empty queue,
but after `-Among` the result says only that the passed Plans are unavailable,
not that no Plan of the kind is left.

`Invoke-NextPlanClaim.ps1` behaves as documented: it reports that none of the
Plans passed with `-Among` is available, and it cannot judge which other Plans
fit the kind. Step 2 already asks for every fitting row, so picking too few was
the run's own mistake; the missing route remains even when every fitting row was
picked, because a Plan can land or be released after the listing.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction, while the
`Landing ref` line names a ref whose tree contains this Plan:

- Client: claude
- Conversation session ID: dfe54fd0-0358-45fd-a754-a5c9ed2fa4e8
- Worktree/branch UUID: 1df16273-68dc-4a69-a7f4-a60e7c517a98
- Session branch: claude/1df16273-68dc-4a69-a7f4-a60e7c517a98
- Worktree:
  .claude\worktrees\BrokenEngine\1df16273-68dc-4a69-a7f4-a60e7c517a98
- Landing ref: claude/1df16273-68dc-4a69-a7f4-a60e7c517a98. Worktree reuse moves
  this branch, so resolve it to the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  omitting `<ref>` when it is gone or prints nothing. Review that commit only
  when its diff is limited to the observing session's files.
- Run the review before /cleanup-worktrees removes the worktree recorded above.

## Design

First confirm the cause above from the current tree. Only when the transcript is
genuinely needed, run `/next-plan-review <review ref>` in bounded friction mode
in a new session, supplying the client and conversation session ID above. If the
fix proves to lie outside `## In scope`, surface it for re-planning instead of
widening scope.

Recommended fix: rewrite the `stop-no-checkpoint` entry so that a
`none-available` result of an `-Among` claim repeats `/next-plan` steps 2 and 3,
picking only fitting `eligible` rows whose path this run has not already passed
to `-Among`. When no such row is left, main reports the result and stops as
today. Every other `none-available` result keeps the current stop.

Excluding paths already passed is what ends the repetition, so no retry count is
needed. It matters because the listing shows only this computer's claims: a Plan
another computer holds stays listed as `eligible` and would be picked forever.

Step 2's instruction to run the listing once then holds for each pass, so
`SKILL.md` needs no edit.

## Critical files

- `.agents/skills/next-plan/references/claim-results.md`

## In scope

- Cause confirmation as `## Design` states.
- In `.agents/skills/next-plan/references/claim-results.md` `## nextAction`: the
  `stop-no-checkpoint` entry.

## Out of scope

- `.agents/skills/next-plan/SKILL.md`, including how step 2 picks rows.
- `Invoke-NextPlanClaim.ps1`, `Get-NextPlanList.ps1`, and WorktreeCli.
- Bare, `tierN`, and `-Plan` runs that end in `none-available`.
- Any transcript path or transcript text in the repository.

## Risk tier and invariants

Tier 2: the fix edits an instruction file so that an agent claims again where it
now stops, which `.agents/references/risk-tiers.md` `### Risk tiers` counts as
changed agent behavior. It touches no Tier 3 surface; claims still go only
through the unchanged claim script.

## Acceptance criteria

Read from the finished text, each case has exactly one next step:

| Result | Next step |
|---|---|
| `-Among` `none-available`, a fitting `eligible` row not yet passed | list, pick, and claim again |
| `-Among` `none-available`, every fitting `eligible` row already passed | report and stop, no checkpoint |
| `none-available` on a bare, `tierN`, or `-Plan` run | unchanged |
| listing with no `eligible` row or no fit | unchanged |

- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.
