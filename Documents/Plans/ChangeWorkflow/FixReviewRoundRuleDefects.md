<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-30T21:07:55.635Z","dependsOn":[]} -->
# Fix review-round rule defects in the step script and Change Workflow

## Context

An audit of the unchanged Change Workflow at e1c6ef90f found the review-round
rules in `.agents/scripts/Get-ChangeWorkflowSteps.ps1` (the step script), the
round planner in `.agents/scripts/SessionChangeInventory.psm1`, and the
Change Workflow text that drives them (`.agents/references/change-workflow.md`
Steps 4, 6, and 8) disagree with each other or give main an order it cannot
follow. Each defect below was confirmed from source at e1c6ef90f; line numbers
are at that commit.

1. A first pass runs as a check pass. `Get-ReviewRoundPlan`
   (`SessionChangeInventory.psm1:1002`) sets `Kind` to `check` whenever the last
   round closed `check`, whatever keys the new round prints; the step script
   header (`Get-ChangeWorkflowSteps.ps1:59`) states the same rule. After a
   code-phase round closes `check` and the fix owes no code key (a doc fix, or a
   comment-text-only fix, which owes no code key), the next round is a words
   round with `Kind: check`, so `/comment-review` and
   `/progressive-disclosure-review` make their first pass as a check pass. Its
   Medium close then files the change's own defects through
   `/create-follow-up-plans` and drops its Low ones (`:330-331`), instead of
   fixing them once as the ordinary-round rule does (`:328`). The only check-kind
   scenario (`ReviewRoundScenarios/ReviewRowsRetests.ps1:168-187`) reruns a code
   key.
2. A review with no result closes as `none`. The close-row fill rule
   (`Get-ChangeWorkflowSteps.ps1:246`) counts only findings main accepted from
   PASS or NEEDS_ACTION handoffs, so a `BLOCKED` handoff, a NEEDS_ACTION handoff
   holding only an incomplete-trace residual (`repo-code-review/SKILL.md:95-100`),
   or a finding still waiting on the user (`change-workflow.md:66-67`) or on
   `/verify-external-claims` (`:361-363`) fills `none`. A result below High moves
   that key's since point (`SessionChangeInventory.psm1:979`), so the unreviewed
   bytes are never owed again and landing coverage passes.
3. The `/external-skill-creator` row scope is the fixed text `changed
   .agents/skills/*/ packages` (`Get-ChangeWorkflowSteps.ps1:167`), while the
   skill takes one package `Path` per dispatch
   (`external-skill-creator/SKILL.md:36-37`). `Get-RoutingTrigger` returns only
   the boolean `validateSkill` (`SessionChangeInventory.psm1:396-401`, `:416`),
   so main must derive the package set itself; the `/update-vcxproj` row prints
   its paths (`vcxprojCandidates`, `:419`; script `:403`).
4. The diagnosis row is mis-ordered and mis-counted. On a repeat close the
   instruction "send every accepted finding ... to /resolve-findings, then rerun
   the step script" (`:327`) prints before the diagnosis row whose scope says
   "before the next /resolve-findings" (`:290`, `:336-337`), and the default
   run repeats that row (`:404`, `:424`) only after main followed the first
   line. `Get-ReviewRoundConsecutiveHigh` (`SessionChangeInventory.psm1:945-951`)
   counts consecutive rounds whose highest result is High from any keys, so
   three unrelated Highs fire it, and both call sites test `-eq 3`, so a fourth
   or later High round prints no row (`ReviewRoundScenarios/ReviewRows.ps1:18-31`
   asserts that). The row's scope ("why rounds n-2 to n each had an accepted
   Critical or High") is not one symptom `/external-diagnose-bug` can take.
5. `/verify-acceptance` rows end `; Head <sha>` like every review row
   (`Get-ChangeWorkflowSteps.ps1:227-228`), but `verify-acceptance/SKILL.md`
   `## Inputs` has no `Head`, so the reviewer reads the working tree.
6. Reruns reprint rows already dispatched. With a round open a default run
   reprints its review rows unchanged (`Get-ChangeWorkflowSteps.ps1:388`); before
   `-StartRound` it reprints every prepare row whose When holds on D(B)
   (`:404-416`), and `/update-affected-code`, `/code-style-review`, the
   over-engineering pair, and `/update-claude-docs` still hold after they return.
   `change-workflow.md:389-391` has main rerun the script after every
   file-changing dispatch "and dispatch what it prints"; the only dispatch line
   (`:197`) says nothing about rows that already ran.
7. A cardless Tier-1 harness check is prescribed but cannot count.
   `change-workflow.md:313-315` has main dispatch `runner /agent-harness`
   directly for cardless Tier 1, yet `verify-acceptance/SKILL.md` `## Inputs`
   and `references/worker.md` `## Tier evidence ceiling` admit no
   `/agent-harness` check at Tier 1, and `-StartRound` waits only for the
   script's own `-HarnessChecks` row (`Get-ChangeWorkflowSteps.ps1:419-420`).
8. Acceptance findings whose remedy is a check go to `/resolve-findings`. The
   repeat and check instructions (`:327-328`) send every accepted finding to
   `/resolve-findings`, while `verify-acceptance/references/worker.md:53-54`
   fails a criterion whose check has not run and
   `resolve-findings/references/worker.md:27-29` returns build and runtime
   verification to the manager, so the fix dispatch has nothing to change.
9. Follow-up Plans proven during a round have no time. `change-workflow.md:368`
   forbids file edits while a round is open; `:452-456` says to author a
   follow-up Plan proven "before Step 6" first and route ones added "after
   Step 6" through the next round; one a round's reviews prove is neither.
10. Step 4 copies the script's row scopes. `change-workflow.md:315-321` restates
    the `/compile` reuse and `runner` citation rules that the step script prints
    in `$compileScope` and `$runnerScope` (`Get-ChangeWorkflowSteps.ps1:340-351`)
    and that `:322-323` says the script owns.

## Design

Recommendations, each with its reason; the executing session confirms them.

1. In `Get-ReviewRoundPlan`, set `Kind` to `check` only when the last round
   closed `check` and every key the new round prints was in that round's
   `Owes`; otherwise `ordinary`. A key's first pass then always gets the
   fix-once pass the check rule assumes. Rewrite header line 59 to match.
2. Append to the close-row tail (`Get-RoundLines`) one clause: a key whose
   handoff is `BLOCKED`, or `NEEDS_ACTION` only for an incomplete trace, has no
   result yet, so re-dispatch its row at this `-Head`; and decide every finding
   of this `-Head`, user questions and `/verify-external-claims` verdicts
   included, before filling `-Results`. The script cannot tell these states
   apart, so the rule stays prose at its one point of use.
3. Have `Get-RoutingTrigger` also return the changed packages' `SKILL.md` paths
   (for example `skillPackages`) beside `validateSkill`, and print them in the
   `/external-skill-creator` row scope with "one dispatch per package; the key's
   result is the highest across them", taken from the whole-session inventory as
   the first-pass scope requires. Adding the field changes the inventory
   document, so bump `broken-engine-session-change-inventory/v2` in
   `Get-SessionChangeInventory.ps1` and `SessionChangeInventory.psm1` together.
4. Count consecutive Critical or High results per key in
   `Get-ReviewRoundConsecutiveHigh`, test `-ge 3` at both call sites, and name
   the key(s) in the row scope: the finding that key re-raised (the Step 6
   re-raise rule) is the symptom main supplies. When the row prints, the repeat
   instruction says to run the diagnosis row first and send its proven cause to
   `/resolve-findings`. Update `ReviewRows.ps1` case ADV009/COH09.
5. Add the review row's `Head`, read as `subagent-reporting.md`
   `## Delegated execution context` states, to `verify-acceptance/SKILL.md`
   `## Inputs`.
6. Print one line in every default run that reprints rows (open round and
   prepare output): dispatch only a printed row with no handoff since the last
   round's snapshot, or whose scope gained files after it returned. Covers
   both reprint cases with one rule at the point of use.
7. Delete the cardless Tier-1 direct-runner clause (`change-workflow.md:313-315`):
   the Tier-1 ceiling `verify-acceptance` owns admits no harness check, and a
   criterion only a harness run settles makes the change Tier 2. The other
   option, admitting a Step 1-assigned runner check in the Tier-1 ceiling and
   waiting for it at `-StartRound`, adds a second harness route.
8. In the repeat and check instructions, send a finding whose remedy is running
   a check (build, harness, static check) to that check's row role, and only
   findings that need a change to `/resolve-findings`.
9. In Step 8's Leftovers, state that a leftover a round's reviews prove is
   filed after that round closes, before the rerun.
10. Delete `change-workflow.md:315-321` from "Main passes the handoff's" through
    "matching-build condition.", keeping "Main dispatches rows as the line
    printed before them states."

No determinism, CRC, wire, save, `.pack`, threading, or C++ exposure; no build
or live verification.

## Critical files

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/scripts/Get-SessionChangeInventory.ps1`
- `.agents/scripts/ReviewRoundScenarios/`
- `.agents/references/change-workflow.md`
- `.agents/skills/verify-acceptance/SKILL.md`

## In scope

- `Get-ChangeWorkflowSteps.ps1`: header lines 52-59 and 95-97, the
  `/external-skill-creator` entry of `$reviewRows`, `Get-RoundLines` (scope and
  close-row tail), `Get-DiagnosisRow`, the `-CloseRound` instruction switch and
  diagnosis test, the open-round and prepare default-run output, and
  `$diagnosis`.
- `SessionChangeInventory.psm1`: `Get-RoutingTrigger`,
  `Get-ReviewRoundConsecutiveHigh`, `Get-ReviewRoundPlan` (`Kind` and the
  package list), and the inventory `schemaVersion`; the matching
  `schemaVersion` in `Get-SessionChangeInventory.ps1`.
- `ReviewRoundScenarios/`: update ADV009/COH09 and add cases for items 1, 3, 4,
  and 6.
- `change-workflow.md`: Step 4's second paragraph, Step 6's rerun paragraph
  only where item 6 requires it, and Step 8's last Leftovers bullet.
- `verify-acceptance/SKILL.md` `## Inputs`.

## Out of scope

- Round cost changes (comment review in the code check pass, Low-only closes,
  Tier-3 adversarial re-owing): `CutReviewRoundCost.md`.
- Review-skill text (check-round filing exemption, `/resolve-findings`
  propagation field, diagnosis instrumentation, skill-validation scope guard,
  comment-class routing): `AlignReviewLoopSkillsWithRounds.md`.
- Step-number citations and splitting dense sentences:
  `CleanUpWorkflowCitationsAndDenseProse.md`.
- A user-escalation bound on the loop past the diagnosis row.

## Acceptance criteria

- The static-checks runner reports no failure, including
  `review-round-scenarios`.
- A scenario: a code round closes `check`, a comment-only fix follows, and the
  next words round prints `Kind: ordinary`.
- A scenario: three consecutive High closes of one key print the diagnosis row
  before `/resolve-findings` in the `-CloseRound` output, and a fourth prints it
  again; three Highs from three different keys print none.
- A scenario: two changed skill packages print both `SKILL.md` paths in the
  `/external-skill-creator` row.
- A scenario: an open-round default run prints the already-dispatched line.

## Notes

Tier 2, trigger: one subsystem's tool behavior (the Change Workflow step script
and round planner). Plans for round cost and review-loop skill text build on
this one.
