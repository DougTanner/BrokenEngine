<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T18:09:25.128Z","dependsOn":["Documents/Plans/ChangeWorkflow/StartSharedBranchSessions.md"],"tier":3} -->
# Route Reviews for Shared Branch Sessions

## Context

A landing on a shared branch gets the correctness reviews, and the way to main
gets the full set. That is one of the defaults the user approved. Today the step
script and the landing check know only the full set, stop for the user's visual
check, and expect the landing table of a main landing to replace the acceptance
review.

This is the third of five Plans; the approved design is
`Documents/Plans/ChangeWorkflow/DocumentSharedBranches/Design.txt`
`## Reviews and visual checks`. It needs the shared-target test of the session
module, which the second Plan adds.

## Design

Both readers use one function, `Get-ReviewRoundPlan`
(`.agents/scripts/SessionChangeInventory.psm1`), so the rule changes there once.
For a shared target:

- `/comment-review`, `/progressive-disclosure-review`, and
  `/over-engineering-review` are not owed.
- `/verify-acceptance` is owed whenever the change owes any review, also with
  `-Landing`, and the Tier-1 combined round carries it with `-Landing` too. A
  change that touches only Plans owes none.
- In `.agents/scripts/Get-ChangeWorkflowSteps.ps1`, the two over-engineering
  rows are not printed, and `/update-claude-docs` runs before a code round,
  because no words round follows.
- One new `implementer` row stands before the round that runs
  `/verify-acceptance`: write the landing message to
  `Temp/shared-landing-message.txt`, with one `Evaluate: <what to look at>` line
  for each visual criterion only the user's eye can settle.
- `Get-DoneLines` drops the visual row and gains nothing else.

The acceptance reviewer accepts such a line as a valid deferral without a Plan.
Those document changes belong here and not to the last Plan, because the new row
sends a reviewer to them.

The change is Tier 3 (`.agents/references/risk-tiers.md`): the same function
decides whether any session may land, so a wrong result blocks or wrongly admits
landings, and the change spans independently owned subsystems.

## Critical files

- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/skills/verify-acceptance/SKILL.md`
- `.agents/skills/verify-acceptance/references/worker.md`
- `.agents/references/visual-verification.md`

## In scope

- `SessionChangeInventory.psm1`: `Get-ReviewRoundPlan` only, and what is needed
  to tell it that the target is shared.
- `Get-ChangeWorkflowSteps.ps1`: the header comment's rule; in the prepare rows,
  the two over-engineering rows, the `/update-claude-docs` row, and the new
  message-file row; the visual row in `Get-DoneLines`.
- `verify-acceptance/SKILL.md`: in the frontmatter and `## When to use`,
  "without landing" becomes "without landing on main", and "a stage that lands
  in the same session" becomes "a stage that lands on main in the same session";
  in `## Handoff`, "citing their tracked Plan paths" gains "or on a shared
  target their `Evaluate:` lines".
- `verify-acceptance/references/worker.md` step 2: an `Evaluate:` line is a
  valid deferral without a Plan on a shared target.
- `visual-verification.md` `## Verification loop` step 3: the pause does not
  apply on a shared target.
- Together at most +120 tokens in the `instruction-size` check. Shorten existing
  sentences first; cut text above the limit.

## Out of scope

- Which reviews a main session owes, and their order.
- The review skills other than `/verify-acceptance`.
- The landing script and every script that lands on main.
- `.agents/references/change-workflow.md`.
- New unit tests.

## Acceptance criteria

The fixture is `Design.txt` `## Check fixture`.

- Main unchanged. Before the first edit, record the step script's rows in a
  fixture main session that changes one `.cpp`, one skill file, and one
  `AGENTS.md`, at Tier 1, 2, and 3, with `-Landing`, through its rounds. The
  edited scripts print the same rows, commit IDs aside.
- The same change in a shared session prints rows for the code, coherence, and
  skill reviews, `/update-claude-docs`, the build, the static checks, and
  `/verify-acceptance`, plus `/adversarial-review` at Tier 3. It prints no
  comment, progressive-disclosure, or over-engineering row and no visual pause.
  The message-file row stands before the acceptance round.
- With a message file that holds one `Evaluate:` line, the acceptance handoff
  counts that criterion as deferred.
- `Get-SessionChangeInventory.ps1 -Landing` refuses the shared change before the
  acceptance round has closed and passes after it.
- A Plans-only change in a shared session owes no round.
- `Invoke-StaticChecks.ps1` reports no failure and `instruction-size` stays
  within the limit above.

## Notes

- Origin: the approved second part of shared branches, review routing.
- Invariants this Plan can break: INV-1 and INV-6 in `Design.txt`.
- Exposure: no game code, determinism, network protocol, or save data.

## Coordination

`Documents/Plans/ChangeWorkflow/DocumentSharedBranches/` belongs to the last of
the five Plans, `DocumentSharedBranches.md`, and stays until that one is done.
