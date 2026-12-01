<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-30T21:12:14.539Z","dependsOn":["Documents/Plans/ChangeWorkflow/FixReviewRoundRuleDefects.md"]} -->
# Cut review-round cost in the step script's round rules

## Context

A user-requested audit of the unchanged Change Workflow at e1c6ef90f measured
the review loop's cost and proposed three rule changes that each remove a
whole review round or the most expensive review dispatch. They are
improvements, not defects: the current rules work as written. Line numbers
are at e1c6ef90f; `Get-ChangeWorkflowSteps.ps1` is the step script and
`SessionChangeInventory.psm1` holds the round planner `Get-ReviewRoundPlan`.

Measured baseline: a typical Tier-2 C++-only change whose first
`/repo-code-review` returns one accepted Medium, fixed in code, with
`/update-claude-docs` editing one `AGENTS.md`, runs 3 rounds (6 main
`-StartRound`/`-CloseRound` calls) and 7 review dispatches: round 1 code
(`/repo-code-review`, Medium, closes `check`), round 2 code check pass
(`/repo-code-review`, none, closes `done`), round 3 words (`/comment-review`,
`/progressive-disclosure-review`, `/coherence-review`), plus 2
over-engineering finder rows.

1. Words follow code. `Get-ReviewRoundPlan`
   (`SessionChangeInventory.psm1:1005-1008`) prints no words key
   (`/comment-review`, `/progressive-disclosure-review`) while any code key is
   owed, and the step script header rule 2
   (`Get-ChangeWorkflowSteps.ps1:53-54`) states it. So every C++ change owes a
   separate words round after code clears (round 3 above), with its own
   prepare rows, static-checks run, and round calls. `/update-claude-docs`
   prints only before a words-phase round (`:77-78`, `:416`).
2. An accepted Low buys a check round. The close sets `Next` to `check` on
   Medium or Low in an ordinary round (`Get-ChangeWorkflowSteps.ps1:321`;
   header `:85`), and the check round re-reads the whole session change for
   each owed key's file types (`:62-63`), though Low is "a nit: wording, size,
   or a naming preference" (`.agents/references/subagent-handoff.md`). A check
   round already leaves accepted Low findings neither fixed nor filed
   (`:330-331`).
3. Tier 3 re-owes `/adversarial-review` on any edit. The key fires at Tier 3
   when any review key's trigger fires on its diff
   (`SessionChangeInventory.psm1:986-994`, `$anyFires`), and those triggers
   include `commentReview`, `progressiveDisclosureReview`, and
   `coherenceReview`. So an `/update-claude-docs` edit or a comment-only fix
   after the adversarial pass re-owes a whole-session `reviewer` whose scope is
   every changed artifact type (`Get-ChangeWorkflowSteps.ps1:166`).
   `ReviewRoundScenarios/LandingCheck.ps1:187-192` asserts a doc-only edit
   re-owes it.

`.agents/references/change-workflow.md` Step 6 states none of these rules; it
defers to the step script's printed output (`:365-376`).

## Design

Each item is the author's recommendation with its rationale and cost; the
claiming session's approval step decides them. They build on the fixed rules
of `FixReviewRoundRuleDefects.md` (this Plan's dependency), whose item 1 sets
`Kind` to `check` only when every key a round prints was in the last round's
`Owes`.

1. Run `/comment-review` with the code check pass. The author recommends: when
   the last round closed `check`, print the owed words keys beside the owed
   code keys, and print `/update-claude-docs` before any round that prints a
   words key instead of only before a words-phase round. Test the last close,
   not `Kind`, because the dependency's `Kind` rule reads the printed keys.
   Under that rule the merged round is `ordinary` (the words keys make their
   first pass there), so they keep the fix-once pass; the code key loses
   check-pass filing in that one round, so a Medium there buys one more check
   round. In the measured case round 3 merges into round 2: 2 rounds, 7 review
   dispatches. Rationale: it gets the measured saving with the fewest
   dispatches. Rejected: always printing owed words keys beside owed code
   keys, because `/update-claude-docs` and `/comment-review` would then rerun
   after every C++ fix (about 8-10 review dispatches in the measured case).
   Cost: `/comment-review` (a `mechanic`) may run twice when a code fix
   rewrites comments. This removes the usual route by which the dependency's
   item 1 defect arises; that fix stays needed for comment-only and doc fixes.
2. Close an ordinary round whose highest result is Low as `done`, its accepted
   Low findings neither fixed nor filed, the check round's existing Low
   treatment; `check` stays for Medium. Fixing the Lows and closing `done`
   would save nothing: the fix edits a file, so the owing rule
   (`SessionChangeInventory.psm1:979`, `:992-994`) owes a new round anyway.
   Cost: first-pass wording nits are dropped.
3. At Tier 3, while `/adversarial-review` has no result yet, keep the
   any-trigger rule; once it has a result below High, re-owe it only when its
   diff fires `repoCodeReview` or `glslReview` or holds a `script`-class entry
   (the inventory's `counts.script` on that diff), or its own last result is
   High or Critical. The whole-session condition stays. Cost: doc-only,
   skill-Markdown-only, and comment-only edits after the adversarial pass rely
   on `/coherence-review`, `/progressive-disclosure-review`, and
   `/comment-review`.

Update the header text stating each changed rule and the scenarios whose
assertions change. No determinism, CRC, wire, save, `.pack`, threading, or
C++ exposure; no build or live verification.

## Critical files

- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/scripts/ReviewRoundScenarios/`

## In scope

- `SessionChangeInventory.psm1` `Get-ReviewRoundPlan`: the phase selection
  (item 1) and the `/adversarial-review` owing test (item 3).
- `Get-ChangeWorkflowSteps.ps1`: header rule 2, the `/adversarial-review` key
  description, the `/update-claude-docs` prepare-row When and its header text
  (item 1); the `-CloseRound` `Next` computation, its done instruction, and the
  header `Next` sentence (item 2); header text for item 3.
- `ReviewRoundScenarios/`: update the assertions these rules change (for
  example `RoundSequenceChecks.ps1` cases (c) and (d), the check-kind case at
  `ReviewRowsRetests.ps1:168-187`, `LandingCheck.ps1:187-192`) and add the
  cases below.

## Out of scope

- The round rule defects `FixReviewRoundRuleDefects.md` owns, including the
  `Kind` rule itself.
- Filing check-pass Medium findings, the adversarial reviewer's inventory,
  and the `-CloseRound` owed-next summary.
- `.agents/references/change-workflow.md`, which states none of these rules.
- Review-skill `## When to use` and severity definitions.

## Acceptance criteria

- The static-checks runner reports no failure, including
  `review-round-scenarios`.
- A scenario: a C++ code round closes `check` after a code fix, and the next
  round prints `/repo-code-review` and `/comment-review` together, with
  `/update-claude-docs` before it.
- A scenario: an ordinary round whose highest result is Low closes `done`.
- A Tier-3 scenario: after `/adversarial-review` returns none, a doc-only or
  comment-only edit owes no `/adversarial-review`, while a script edit or its
  own High does.

## Notes

Tier 2, trigger: one subsystem's tool behavior (the step script and round
planner).
