<!-- broken-engine-plan/v3 {"createdUtc":"2026-11-30T21:12:58.861Z","dependsOn":[],"tier":2} -->
# Align review, fix, and follow-up skill text with the review-round loop

## Context

An audit of the unchanged Change Workflow at e1c6ef90f found review, fix,
diagnosis, and follow-up skill text, and three shared references, that predate
the review-round loop the step script
(`.agents/scripts/Get-ChangeWorkflowSteps.ps1`) drives, or that a delegated
worker or main cannot follow. Each defect below was confirmed from source at
e1c6ef90f and re-confirmed at 13a33f2b7; line numbers are at 13a33f2b7. The
step-script and round-planner side of the loop is
`.agents/scripts/Get-ChangeWorkflowSteps.ps1` and
`.agents/scripts/SessionChangeInventory.psm1`.

1. Propagation fields nothing acts on. `resolve-findings/SKILL.md:68` and
   `implement-plan/SKILL.md:60` (with `implement-plan/references/worker.md`
   step 7, `:45-47`) require a `Propagation required` handoff field naming
   `/update-affected-code`. The step script prints `/update-affected-code` from
   the inventory trigger, and only when no round exists or the last closed
   `done` (`Get-ChangeWorkflowSteps.ps1:496`, `:520`); no Change Workflow
   sentence reads the field. `resolve-findings/references/worker.md` step 3
   already checks the sites a fix affects. `update-affected-code/SKILL.md:7-8`
   and `:24` still trigger "for candidates outside a scoped review-fix round",
   a term no current file defines.
2. Check-round Medium filing has no rule that lets it pass. A check round that
   closes at Medium prints the `/create-follow-up-plans` scope "round N's
   accepted Medium findings that need a change (filed regardless of Step 8
   Leftovers)" and "accepted Low findings are neither fixed nor filed"
   (`Get-ChangeWorkflowSteps.ps1:409`, `:413`). The follow-up worker must
   prove each proposal pre-existing or outside the approved boundary
   (`create-follow-up-plans/references/worker.md:14-15`), its `## Rules`
   exemptions (`:118-194`) do not cover this case, and its `SKILL.md:8-11`
   forbids routing an in-scope failure out. `change-workflow.md` states the
   disposition nowhere: Step 6 "Main decides each finding once" (`:427-443`)
   has no check-round bullet, and Step 8 (`:456-457`) restricts the filing
   skill to out-of-scope leftovers while Leftovers (`:459-485`) fixes small
   ones in-change.
3. Diagnosis instrumentation that needs a rebuild cannot be observed.
   `external-diagnose-bug/references/worker.md` step 2.3 (`:38-41`) returns
   builds to main through `Build required`, steps 12-13 prefer temporary logs,
   step 14 (`:101-103`) removes all instrumentation before the handoff, and
   step 18 (`:118-121`) verifies that removal before reporting; `SKILL.md:72`
   says a diagnosis never edits a file. A `// TEMP` log is useful only after a
   build, which only a later dispatch can see, and root `AGENTS.md` never
   resumes a finished subagent.
4. The diagnosis worker is told to talk to the user. Worker step 5 (`:56-61`)
   asks the user, step 11 (`:86-88`) shows the ranked list to the user, and the
   first `## Rules` bullet (`:150-151`) reports progress for the user to
   re-rank. The skill always dispatches one `implementer` (`SKILL.md:31`), but
   `SKILL.md:76-79` substitutes `BLOCKED` for those asks only on a Review and
   resolve correctness step dispatch.
5. `/implement-plan` audit-only mode is dead. `implement-plan/SKILL.md:6-7`,
   `:22-23`, `:38-41` and `references/worker.md:11`, `:83-85` define a mode that
   must "continue only in the context that made the named changes", while the
   skill dispatches a fresh worker (`SKILL.md:28-33`) and no file outside the
   skill names the mode.
6. `change-workflow.md:343-344` says "Review-fix exceptions belong to
   `/resolve-findings`"; neither `resolve-findings` file has a slicing
   exception, so how a round's fixes are split into `/resolve-findings`
   dispatches (`:389-390`, "each `/resolve-findings` it names") is undefined.
7. `code-style-review/references/worker.md`: step 1 (`:7-14`) takes the session
   scope "from the implementation handoff and conversation edits", which a
   fresh `mechanic` lacks, while step 3 (`:18-31`) derives it from the
   inventory; `:291-292` cites `Common/AGENTS.md:79` for "`ASSERT` always
   throws", but that line is about allocation guards and the rule is the
   bullet at `Common/AGENTS.md:121-126`; `:300-301` calls "not a landing gate" a
   Change Workflow definition, and the landing-gate definition
   (`change-workflow.md:190-194`) says nothing about style review.
8. A comment finding routed to `/repo-code-review` has no owner.
   `comment-review/references/comment-classes.md:37-39` routes a false runtime
   claim to `/repo-code-review` "because ... only that review decides which",
   and `comment-review/references/worker.md:63-66` routes missing enforcement
   the same way (`SKILL.md:60` lists the slot). A words round prints no code
   row, and neither Step 6 nor any close instruction mentions routed rows.
9. `/external-skill-creator` validate mode judges the whole package
   (`references/semantic-review.md:28`) and `SKILL.md:79` calls Medium and Low
   findings advisory, while every round close sends every accepted finding
   that needs a change to `/resolve-findings`
   (`Get-ChangeWorkflowSteps.ps1:402-403`); its sibling
   `progressive-disclosure-review/references/worker.md:53-54` scope guard
   judges only session-changed bytes.
10. `repo-code-review/SKILL.md` `## Inputs` (`:29-61`) never asks for the risk
    tier its worker needs (`references/worker.md:60`, the `Scope` handoff value
    `not applicable (Tier 1)` at `SKILL.md:74-75`), and still offers path
    prefixes and `-PathPrefix` from `Scope` (`:34-37`, `:44-45`), although every
    review row's first pass re-reads the whole session change for its file types
    (`Get-ChangeWorkflowSteps.ps1:63-64`).
11. `subagent-reporting.md:156` (`Status` row) sends NEEDS_ACTION fixes straight
    to `/resolve-findings`, while Step 6 (`change-workflow.md:383-390`) closes
    the round first and lets the close output name what follows.
12. Main-facing text cites worker-only files main never opens
    (`subagent-reporting.md:141-142`): `change-workflow.md:414` cites
    `.agents/skills/compile/references/worker.md` step 4 beside `/agent-harness`
    `## When to use` for the harness hold, and `subagent-handoff.md:123-124`
    grades Medium by "a comment class `comment-classes.md` rates `Medium`", a
    bare filename linked only from the comment-review worker.
13. Visual verification has no place in the loop. `visual-verification.md:14-29`
    has the reader implement, run `/compile`, and iterate on adjustments until
    sign-off, while main never implements or builds and no file may change
    during an open round (`change-workflow.md:385-386`); nothing says when the
    user loop runs relative to the rounds.

## Design

Recommendations, each with its reason; the executing session confirms them.

1. Delete the `Propagation required` field from both skills' `## Handoff` and
   its clause from `implement-plan/references/worker.md` step 7's Done line;
   delete the "scoped review-fix round" clause from the `update-affected-code`
   description and its `## When to use` bullet. The inventory trigger already
   schedules propagation, and `/resolve-findings` step 3 already covers the
   sites a fix touches, so the field only invites an unprinted dispatch.
2. Keep the script's check-round disposition and make the text agree with it.
   Add a `## Rules` bullet to `create-follow-up-plans/references/worker.md`
   exempting a Medium finding a check round's `-CloseRound` output routes here
   from step 1.3, and name that case in `SKILL.md` `## When to use` beside the
   review-findings bullet and in the description's "Never route" sentence. Add
   one Step 6 "Main decides each finding once" bullet: after a check round,
   follow the close output's disposition; widen the Step 8
   `/create-follow-up-plans` bullet to "or a check-round Medium finding".
   Reason: the exemption is the one change that lets the existing printed route
   succeed; whether to file at all is outside this Plan.
3. Let a diagnosis dispatch return `NEEDS_ACTION` with its `// TEMP` blocks in
   place, `Build required` naming the targets, and the blocks listed under
   `Changed files`; a fresh continuation dispatch observes the run and either
   instruments again or removes every block before its final handoff. State it
   in worker steps 2.3, 14, and 18 (its marker-removal bullet) and replace
   `SKILL.md:72` with the matching `Changed files` rule;
   `Instrumentation removed` stays required on the final handoff. Add one
   clause to Step 6's diagnosis sentence: main answers such a handoff with the
   build and a continuation dispatch, and reruns the step script only after the
   handoff that removes the instrumentation, since instrumentation is never
   reviewed. Reason: it is the only cycle that lets steps 12-13 run without
   resuming a subagent.
4. Make the `BLOCKED` substitution in `SKILL.md` `## Handoff` apply to every
   dispatch; rewrite worker step 5 to return `BLOCKED` naming the environment
   or artifact needed; delete step 11 and the progress `## Rules` bullet,
   renumbering later steps and the worker's own step references, including the
   `## Steps` opening paragraph's "steps 1–20", "step 21", and "step 18"
   references (`:8-15`) and step 5's "step 13". Main relays anything the user
   must answer.
5. Delete audit-only mode: the description clause, the `## When to use` bullet,
   the `mode:` field and "in both ... modes" wording in `## Inputs`, worker
   `:11`, and the worker `## Rules` audit-only bullet. Same-context audit stays
   Phase 2 of every dispatch.
6. Replace `change-workflow.md:343-344`'s second sentence with the rule it
   lacks: a round's accepted findings go to one `/resolve-findings` per
   disjoint file set, as implementation slices do. Reason: it reuses the
   slicing rule of the sentence before it instead of adding a new one.
7. In `code-style-review/references/worker.md`, make step 1 take the session
   scope from step 3's inventory; cite the `Common/AGENTS.md` bullet beginning
   "Use `ASSERT`, `CHECK_HRESULT`, and `VERIFY_SUCCESS`" instead of a line
   number; drop the "(a Change Workflow definition)" parenthetical.
8. Give the comment routes one owner: replace the `route: /repo-code-review`
   slot (`SKILL.md:60`, `comment-classes.md` false class, worker missing
   enforcement rule) with `route: /resolve-findings`, stating that main decides
   the row under `### Delegation roles` and the fix worker's confirm-the-cause
   step settles whether the comment or the code is wrong (a code change beyond
   approved scope returns as `PLAN DELTA REQUIRED`). Reason: it needs no
   unprinted review dispatch; the other option, recording the route as a finding
   resolved with `/external-diagnose-bug` evidence, adds a dispatch per row.
9. Add the progressive-disclosure scope-guard bullet to `semantic-review.md`
   `## Rules`: with a session `Baseline` in the brief, judge only bytes changed
   since it and report pre-existing issues as residuals. Delete "A Medium or
   Low finding is advisory." from `external-skill-creator/SKILL.md`.
10. In `repo-code-review/SKILL.md` `## Inputs`, add the change's risk tier and
    drop "path prefixes" and `-PathPrefix` from `Scope`.
11. Rewrite the `subagent-reporting.md` `Status` row: NEEDS_ACTION decides each
    finding; a review round's accepted findings route as its `-CloseRound`
    output names, and accepted plan findings go back into the plan.
12. Drop the `compile/references/worker.md` step 4 citation from
    `change-workflow.md:414`, keeping `/agent-harness` `## When to use`; in
    `subagent-handoff.md` `## Severity`, replace the comment-class clause with
    "a comment `/comment-review` grades `Medium`".
13. In `visual-verification.md` `## Verification loop`, name the roles: an
    `implementer` makes the change and a `builder` runs `/compile`; the user
    loop starts after the step script reports the review rounds done; each
    requested adjustment is a `/resolve-findings` dispatch followed by a step
    script rerun, so it re-enters the rounds before the user looks again.

No determinism, CRC, wire, save, `.pack`, threading, C++, or script exposure; no
build or live verification.

## Critical files

- `.agents/skills/resolve-findings/SKILL.md`
- `.agents/skills/implement-plan/SKILL.md`,
  `.agents/skills/implement-plan/references/worker.md`
- `.agents/skills/update-affected-code/SKILL.md`
- `.agents/skills/create-follow-up-plans/SKILL.md`,
  `.agents/skills/create-follow-up-plans/references/worker.md`
- `.agents/skills/external-diagnose-bug/SKILL.md`,
  `.agents/skills/external-diagnose-bug/references/worker.md`
- `.agents/skills/code-style-review/references/worker.md`
- `.agents/skills/comment-review/SKILL.md`,
  `.agents/skills/comment-review/references/comment-classes.md`,
  `.agents/skills/comment-review/references/worker.md`
- `.agents/skills/external-skill-creator/SKILL.md`,
  `.agents/skills/external-skill-creator/references/semantic-review.md`
- `.agents/skills/repo-code-review/SKILL.md`
- `.agents/references/subagent-reporting.md`,
  `.agents/references/subagent-handoff.md`,
  `.agents/references/visual-verification.md`,
  `.agents/references/change-workflow.md`

## In scope

- `resolve-findings/SKILL.md` `## Handoff`: the `Propagation required` bullet.
- `implement-plan/SKILL.md`: description, `## When to use`, `## Inputs` mode
  wording, `## Handoff` `Propagation required` bullet; its worker's Phase 1
  opening line, step 7 Done line, and audit-only `## Rules` bullet.
- `update-affected-code/SKILL.md`: description and `## When to use`.
- `create-follow-up-plans/SKILL.md` description and `## When to use`; its
  worker's `## Rules` (one new bullet).
- `external-diagnose-bug/SKILL.md` `## Handoff`; its worker's steps 2, 5, 11,
  14, and 18, the numbering after step 11, every step reference to a renumbered
  step (the `## Steps` opening paragraph and step 5 included), and the progress
  `## Rules` bullet.
- `code-style-review/references/worker.md`: step 1, the `ASSERT` citation, and
  the landing-gate `## Rules` sentence.
- `comment-review`: the `SKILL.md` finding-form slot, the `comment-classes.md`
  false-class entry, and the worker's missing-enforcement `## Rules` bullet.
- `external-skill-creator/SKILL.md` advisory sentence; `semantic-review.md`
  `## Rules` (one new bullet).
- `repo-code-review/SKILL.md` `## Inputs`.
- `subagent-reporting.md` `Status` row; `subagent-handoff.md` `## Severity`
  Medium bullet; `visual-verification.md` `## Verification loop`.
- `change-workflow.md`: Step 4's `:343-344` sentence, Step 6's diagnosis
  sentence, one new bullet under "Main decides each finding once", Step 6's
  harness-hold citation, and Step 8's `/create-follow-up-plans` bullet.

## Out of scope

- Step script, round planner, scenario, close-instruction, diagnosis-row,
  skill-validation-row, rerun, and follow-up-timing changes, which the step
  script, the round planner, and `change-workflow.md` Steps 4, 6, and 8
  already carry.
- Round cost changes: `CutReviewRoundCost.md`.
- Whether check-round Medium findings are filed at all; no Plan in this series
  plans that question.
- Step-number citations (including the diagnosis worker's
  `#### Step 5 —` citation) and dense-paragraph splitting:
  `CleanUpWorkflowCitationsAndDenseProse.md`.
- `update-affected-code`'s own `/update-vcxproj` routing and the
  `Project membership trigger` field; `/code-style-review` since-round scope;
  line-length rewrap ownership; the `Build required` overflow wording.

## Acceptance criteria

- The static-checks runner reports no failure.
- `/external-skill-creator` validate passes for each changed skill package.
- No file under `.agents/` contains `Propagation required`, `audit-only`, or
  `route: /repo-code-review`; `update-affected-code/SKILL.md` no longer
  contains `review-fix round`, and `change-workflow.md` no longer contains
  `compile/references/worker.md`.

## Notes

Tier 2, trigger: one subsystem's tool behavior (the Change Workflow's review,
fix, diagnosis, and follow-up instructions change what main and its workers
do). One stage: every edit is instruction text that builds nothing and is
checked together by one review round.
