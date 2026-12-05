<!-- broken-engine-plan/v3 {"createdUtc":"2026-11-30T21:09:37.805Z","dependsOn":[],"tier":2} -->
# Fix Planning-Step Contradictions in the Change Workflow

## Context

An audit of the Change Workflow planning phase (Steps 1-3 of
`.agents/references/change-workflow.md`, hereafter CW, and the skills those
steps run) found rules that contradict each other or name inputs nobody
produces. Every item below was first confirmed from source at revision
`e1c6ef90f` and re-confirmed at `13a33f2b7`; line numbers are at `13a33f2b7`.
All are pre-existing.

1. Ordinary Tier 1 has no plan for the plan reviews. CW Step 2 runs
   `/plan-alternatives` at every tier, Tier 1 on one axis (CW:241-243), and CW
   Step 3 runs `/plan-simplicity-review` "every tier" (CW:276-281), yet
   ordinary Tier 1 has no plan file and no card (CW:227-228, CW:233-235;
   `.agents/skills/prepare-change/references/worker.md:17-20`). The simplicity
   review requires "the final complete plan ... including the execution card"
   (`.agents/skills/plan-simplicity-review/SKILL.md:56-58`) and its worker
   returns `BLOCKED` on a missing input (`references/worker.md:8-10`). No step
   says who writes Tier-1 plan text or applies a Tier-1 finding: CW:305-308
   covers only "Tier 1-2 with a plan snapshot".
2. CW:179-182 says Tier 1 and Tier 2 have "No approval round-trip", while
   `/plan-alternatives` stops for a user pick whenever a researcher returns a
   candidate, on every route including Tier 1
   (`.agents/skills/plan-alternatives/SKILL.md:20-24`;
   `.agents/references/plan-alternatives.md` `## User presentation`, `:63`,
   `:110-129`).
3. The simplicity trigger has no producer. `/plan-simplicity-review` requires
   "The manager's trigger evidence: which plan steps add code or modify
   non-documentation artifacts" (`SKILL.md:62-63`), and CW makes main decide
   both triggers, but main reads no plan text beyond the preparation
   `Mechanism` row (CW:250-252; `.agents/skills/next-plan/SKILL.md:165`) and
   the `/prepare-change` handoff declares no trigger field
   (`.agents/skills/prepare-change/SKILL.md:91-97`). Main guesses, or the
   "dispatch when unsure" fallback (CW:280) fires every time.
4. Card `Roles` has no reader and no derivable value. Ordinary preparation
   must fill `Roles` from "role assignments, as main states them"
   (`prepare-change/SKILL.md:38`) before the tier is classified; the claimed
   route derives roles from CW `### Delegation roles` and `### Steps`
   (`prepare-change/references/claimed-plan.md:16-21`), but `### Steps` no
   longer lists post-edit roles: the step script owns them (CW:340-341). The
   only consumer is `Harness checks`, keyed on card `Roles` naming `runner`
   (`prepare-change/SKILL.md:108-111`), which sets Step 4's `-HarnessChecks`
   (CW:334-335). `/plan-audit` also routes C++ and GLSL reviews
   (`.agents/skills/plan-audit/references/worker.md:112-117`), a second owner
   of what `.agents/scripts/Get-ChangeWorkflowSteps.ps1` decides from the diff.
   On the claimed route, main itself reads the claimed Plan's risk-tier
   statement with `Select-String` "(for role assignments)" before dispatching
   the preparation (`prepare-change/SKILL.md:58-64`, reached from
   `next-plan/SKILL.md` `## Steps` step 4, `:66-75`), bringing Plan text into
   main although the `planner` verifies the tier and returns it as
   `Classification` (`prepare-change/SKILL.md:92`). Three sessions recorded
   this friction ("main runs `Select-String` on claimed Plan for tier before
   `/prepare-change` instead of letting planner classify":
   `agy/30497a8b-8111-40a8-b80e-3c8c2e2e04f6` on 2026-11-30,
   `agy/8581bfca-cc54-4a7e-854e-1d274985656b` on 2026-12-02, and
   `agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7` on 2026-12-03), each bounding it
   by leaving the Plan read and tier to the preparation `planner` and using its
   `Classification` row.
5. `/prepare-change` appears in both Step 1 (CW:222-223) and Step 2 (CW:240)
   for Tier 2+, reading as two dispatches, while one run both classifies and
   drafts (`prepare-change/references/worker.md:13-20`). Step 1 also locks
   "the roles, and the acceptance checks" (CW:225-227) before the card that
   carries them exists.
6. Ordinary preparation returns `Unresolved decisions`
   (`prepare-change/SKILL.md:120`), but no step in CW:230-313 says when main
   settles them; ordinary Tier 2 has no approval presentation (CW:179-182), so
   they can reach `/plan-audit`, which requires a complete plan
   (`.agents/skills/plan-audit/SKILL.md:35`), unpresented.
7. Tier-3 grill rounds (`.agents/skills/external-grill-plan/`):
   - Each round is a card update that edits the plan snapshot
     (`.agents/skills/next-plan/references/tier3-workflow.md:37-41`;
     `prepare-change/SKILL.md:119`, `:165-167`), but the grill worker treats the
     plan as frozen, never edits it, and stops when the supplied revision
     differs from the audited one (`references/worker.md:43-48`; `SKILL.md:28-29`
     requires audit evidence for "this exact plan revision"). Round 2 always
     meets that stop.
   - `SKILL.md:54-57` sends "the execution card itself, the refined
     implementation plan" to a separate `Temp/` decision file, while every
     downstream consumer reads the snapshot (CW:282-291;
     `next-plan/SKILL.md:159-165`;
     `prepare-change/references/claimed-plan.md:12-14`).
   - Worker steps 9-10 (`references/worker.md:31-35`) record answers and return
     the next round after step 8 has already returned, which a one-shot worker
     cannot do; main dispatches a fresh `planner` per round
     (`tier3-workflow.md:30-33`) carrying the answers in the continuation
     capsule (`SKILL.md:37-40`).
   - `references/library-gate.md:9-19` raises `EGP-EXT-###` external-claim
     requests, but `SKILL.md:61-72` declares only `External claim verdicts`; CW
     Step 3 (CW:302-304) has main verify the claims a grill round raises.
   - `SKILL.md:30-31` requires "the text of every Plan the plan references,
     carried in the preparation `planner`'s brief", which
     `.agents/references/subagent-reporting.md:84-85` forbids pasting; the
     worker reads referenced Plans itself (`references/worker.md:96-97`).
8. `tier3-workflow.md:5` says "Tier 3 adds no approval gate", while CW:315-318
   has main present the resolved Tier-3 plan for approval.
9. `plan-audit/SKILL.md:16-18` has Tier-2 findings resolved "directly with the
   user", while CW:66-77 has main decide each finding and send only an
   outside-repository reason to the user, and the same file's
   `Required next step` (`:72`) says "Tier 2 -> manager decision".
10. `plan-audit/SKILL.md:47-48` supplies an approved card and baseline "only
    when the Change Workflow Approve and classify step triggers them"; that
    step triggers neither (CW:220-228), every brief carries `Baseline`
    (`subagent-reporting.md` `## Task brief`), and the card is approved only
    after Plan review (CW:186-189).
11. `prepare-change/SKILL.md:71-73` cites `completion.plan-cited` to
    `.agents/skills/next-plan/references/claim-exceptions.md`, which never
    mentions it; it is defined in `claim-results.md` `## Claim-exit result
    fields` (`:189`, `:196`).
12. `.agents/skills/external-design-interface/SKILL.md:50-55` dispatches an
    `implementer` to write the design brief, while the CW role table
    (CW:40-44) gives design to `planner` and does not list design briefs for
    `implementer`. The `implementer` choice was deliberate (commit
    `ce6443aed`), but its message records no reason and the table was not
    updated.
13. `.agents/references/risk-tiers.md:10-19`: after the em-dash parenthetical,
    Tier 2's last two items ("build/bootstrap coordination, and independently
    owned cross-subsystem integration") read either as Tier-2 exclusions,
    which makes Tier 3's "that can block other sessions" qualifier decide
    nothing, or as Tier-2 inclusions; the text does not say which.
14. `.agents/references/execution-card.md:11` heads the template
    `Execution card:`, while `prepare-change/SKILL.md:119` requires the heading
    `## Execution card` and CW:285 and CW:291 cite that selector.

## Design

Two items change policy rather than repair wording (items 1-2 and item 4).
The user asked for every audited issue to be addressed and has seen these
fixes as suggestions without choosing them; the choices below are the author's
recommendations, to be confirmed at implementation approval.

### A. Plan reviews at ordinary Tier 1 (items 1-2)

Recommended: run `/plan-alternatives` and `/plan-simplicity-review` only at
Tier 2+ or on a claimed Plan (any tier, keeping Tier 1 axis 1 for a claimed
Tier-1 Plan). Rationale: both review a drafted plan, ordinary Tier 1 drafts
none and is mechanical, behavior-preserving work (`risk-tiers.md:8-9`), and
the post-edit review rounds still cover the Tier-1 diff. Edits:

- CW Step 2 alternatives bullet (CW:241-259): scope it to Tier 2+ or a claimed
  Plan; CW Step 2 `Order` (CW:232-238): drop the ordinary Tier-1 briefing
  route and the "at Tier 1 there is no plan file" clause.
- CW Step 3 simplicity bullet (CW:276-281): scope it to Tier 2+ or a claimed
  Plan.
- `plan-simplicity-review/SKILL.md` description and `## When to use`
  (`:11-13`, `:28-31`, `:39-42`): same scope; drop "standalone where it does
  not (Tier 1)".
- `plan-alternatives/SKILL.md` `## When to use` (`:28-34`): drop the Tier-1
  case.
- `.agents/references/plan-alternatives.md` `## User presentation`: drop the
  Tier-1 route (`:128-129`) and the "writing both from the request otherwise"
  clause (`:69`).

The alternative is to keep both at ordinary Tier 1 and state in CW Step 3 that
main supplies the request plus the chosen approach inline as the plan, with no
card, that the simplicity review accepts that input, and that main applies an
accepted Tier-1 finding to the approach it briefs to `/implement-plan`; this
has main author plan text the role table gives to `planner` (CW:42), and the
reviewer then reviews main's paraphrase.

Either way, CW:179-182 adds the one user stop Tier 2 keeps: no approval
round-trip apart from the `/plan-alternatives` pick when a candidate returns.

### B. Simplicity trigger field (item 3)

Add one line to the `/prepare-change` common `## Handoff` block, included in
`all fields` and not in the card-update recipe:

`Simplicity trigger: no | yes — <plan steps that add new code or change non-documentation behavior, per /plan-simplicity-review ## When to use>`

Return `Candidate zero: none` when it is `no`. CW Step 2 and Step 3 cite that
field as the trigger for both skills, and main passes its row to
`/plan-simplicity-review` as the trigger evidence (`SKILL.md:62-63` names it);
the CW:280 "dispatch when unsure" fallback is replaced by the field.
Under section A's recommendation every triggered run follows a preparation, so
the field always exists; under its alternative, ordinary Tier 1 keeps main's
judgment from the request.

### C. Card `Roles` (item 4)

Recommended: drop the card `Roles` field, since nothing but `Harness checks`
reads it and its pre-edit value cannot be derived now that the step script
owns post-edit roles. Edits:

- `execution-card.md:71`: remove the `Roles` bullet.
- `.agents/skills/plan-audit/scripts/Invoke-PlanCitationsCheck.ps1`: remove
  the `roles` entry of `$script:CardFields` (`:35`) and make the header
  comment's field count (`:4`, "all eight fields") match.
- `prepare-change/SKILL.md`: key `Harness checks` (`:108-111`) on at least one
  active-stage `/agent-harness` check remaining in card `Acceptance checks`;
  drop "and role assignments" from the inputs (`:38`) and "(not card `Roles`)"
  (`:139`); in the `mode: claimed-plan` ordinary-claim input (`:58-64`), delete
  main's `Select-String` risk-tier read "(for role assignments)" and its
  `Test-IsHeadingLookupPattern` note, so main reads none of the claimed Plan's
  text before dispatch.
- `next-plan/SKILL.md` `## Steps` step 4 (`:66-109`): main takes the claimed
  Plan's tier from the preparation `planner`'s returned `Classification` row.
- `prepare-change/references/claimed-plan.md:16-21`: delete the role-filling
  and role-derivation sentences, keeping the Leftovers sentence.
- `plan-audit/references/worker.md`: drop the roles clause from step 21
  (`:98-100`) and delete step 23 (`:112-117`).
- `external-grill-plan/SKILL.md:94` row form and `references/worker.md:84`,
  `:113`: drop "role"/"roles".
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1:71` comment: describe
  `-HarnessChecks` by the same `/agent-harness` check condition.

The alternative keeps `Roles` and replaces the claimed-mode derivation with
one rule for both modes; it keeps a field no step reads. The claimed-route
tier-read deletion and the step 4 `Classification` source apply under either
choice, since the `planner` already derives roles for its verified tier
(`claimed-plan.md:16-21`).

### D. One preparation dispatch (item 5)

CW Step 1 keeps its one `/prepare-change` bullet, which drafts the plan and
card in the same run when it classifies Tier 2+. Delete the Step 2 bullet
(CW:240) and reword Step 2 `Order` (CW:232-233) and the card definition
(CW:186, "the Step 2 preparation") to name the Step 1 preparation; a redraft
after the alternatives pick stays in Step 2. In the Step 1 lock sentence
(CW:225-227), main locks the objective, the approved stage decisions, and the
tier and its triggers; the card supplies the acceptance checks, and at cardless
Tier 1 main also locks the acceptance checks. Step 4 no longer holds a cardless
Tier-1 direct-runner clause, so the cardless Tier-1 lock omits whether a
`runner` is needed. Keep the following authorization sentence as is.

### E. Unresolved decisions on ordinary Tier 2/3 (item 6)

Add one CW Step 2 sentence: main settles each preparation `Unresolved
decisions` row under `### Resolving Ambiguity` before the alternatives
presentation (or folds those questions into it when one occurs), and a redraft
records the answers before Step 3.

### F. Tier-3 grill rounds (items 7-8)

- `external-grill-plan/references/worker.md` `## Rules` (`:43-48`): the frozen
  text is the audited revision plus the accepted findings and card updates the
  continuation capsule records; the worker never edits the plan except the
  card update and accepted refinements its brief assigns, written after the
  frozen text is read; stop only when the revision differs other than by those.
  Mirror the input wording in `SKILL.md:28-29`, and make `SKILL.md:83`'s
  `Changed files` name the snapshot when a round writes it.
- `SKILL.md:54-57`: drop "the execution card itself, the refined
  implementation plan" from the `Temp/` decision file; the card and accepted
  refinements live in the snapshot.
- Worker steps: record each answer the capsule carries as a choice and exact
  refinement before the frontier is computed (move step 9 ahead of step 6),
  and delete step 10; main's next dispatch is the next round.
- Add `External claim requests: <one row per request in the library-gate.md
  form, or none>` to `SKILL.md` `## Handoff`.
- `SKILL.md:30-31`: "the path of every Plan the plan references".
- `tier3-workflow.md:5`: delete "Tier 3 adds no approval gate"; CW:315-318 owns
  the gate.

### G. Single-line corrections (items 9-14)

- `plan-audit/SKILL.md:18`: "or by the manager for Tier 2".
- `plan-audit/SKILL.md:47-48`: delete the approved-card bullet.
- `prepare-change/SKILL.md:71-73`: cite `claim-results.md`
  `## Claim-exit result fields` for `completion.plan-cited`, keeping
  `claim-exceptions.md` for `## Changes requested at landing`.
- Design brief role: recommended to switch `external-design-interface/SKILL.md`
  step 1 to `planner`, which the role table already assigns design. The
  alternative, adding design briefs to the `implementer` row, grows CW part 1,
  which `.agents/scripts/Write-SessionWorkflowContext.ps1`
  (`$script:MaximumPartCharacters`) leaves almost no headroom; that route needs
  part 1 shortened first.
- `risk-tiers.md:10-19`: rewrite Tier 2 as a "covers" sentence and an
  "excludes" list, and Tier 3 as "any surface Tier 2 excludes". Recommended
  reading, which keeps Tier 3's existing qualifier meaningful: the exclusions
  are determinism/CRC, wire/protocol, serialization or data layout,
  save/replay compatibility, threading, trust boundaries (keeping the
  existing-boundary carve-out), build/bootstrap coordination that can block
  other sessions, and changes spanning independently owned subsystems.
- `execution-card.md:11`: `## Execution card`.

## Critical files

- `.agents/references/change-workflow.md` (CW:179-189, Steps 1-3)
- `.agents/references/risk-tiers.md`
- `.agents/references/execution-card.md`
- `.agents/references/plan-alternatives.md`
- `.agents/skills/prepare-change/SKILL.md`,
  `references/claimed-plan.md`
- `.agents/skills/next-plan/SKILL.md` (step 4 only)
- `.agents/skills/plan-alternatives/SKILL.md`
- `.agents/skills/plan-simplicity-review/SKILL.md`
- `.agents/skills/plan-audit/SKILL.md`, `references/worker.md`,
  `scripts/Invoke-PlanCitationsCheck.ps1`
- `.agents/skills/external-grill-plan/SKILL.md`, `references/worker.md`
- `.agents/skills/external-design-interface/SKILL.md`
- `.agents/skills/next-plan/references/tier3-workflow.md`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1` (comment only)

## In scope

- CW: the Tier 1/Tier 2 approval paragraph (CW:179-182), the execution-card
  definition (CW:186-189), Step 1 (CW:220-228), Step 2 `Order` and bullets
  (CW:232-259), and the Step 3 simplicity bullet (CW:276-281), as Design A, B,
  D, and E state.
- `risk-tiers.md` `### Risk tiers` Tier 2 and Tier 3 bullets.
- `execution-card.md` `## Template` first line and `Roles` bullet.
- `plan-alternatives.md` `## User presentation`: the Tier-1 route and the
  request clause, as Design A states.
- `next-plan/SKILL.md` `## Steps` step 4: the tier source, as Design C states.
- The skill regions Design A, B, C, F, and G name, plus the
  `$script:CardFields` entry and header comment of
  `Invoke-PlanCitationsCheck.ps1` and the `-HarnessChecks` comment in
  `Get-ChangeWorkflowSteps.ps1`.
- If the user picks an alternative at approval, the regions that alternative
  names in place of the recommended ones.

## Out of scope

- Splitting dense paragraphs (the execution-card `Acceptance checks` bullet,
  the Step 2 blindness rule, the Step 3 pre-edit checks bullet) and step-number
  citations; landing and `/next-plan` claim contracts, apart from step 4's
  tier source.
- Running `/next-plan-review` on the sessions that recorded the claimed-Plan
  tier read, and any transcript path or transcript text in the repository.
- Presenting the alternatives summary from `Approval summary`, moving
  pre-edit marking into a script, merging `/plan-audit` worker steps 9-14 or
  18-21 beyond section C, folding `/external-design-interface` step 12 into
  `/prepare-change`, and reordering its `### Compare and Decide`.
- The session-context part budget itself, CW Steps 4-9, and every other
  Change Workflow reference.
- Any other behavior of `Invoke-PlanCitationsCheck.ps1` or
  `Get-ChangeWorkflowSteps.ps1`, and adding a test suite for
  `Invoke-PlanCitationsCheck.ps1`, which has none.

## Risk tier and invariants

Tier 2 — trigger: one subsystem's tool behavior (the Change Workflow planning
instructions and the card field set `Invoke-PlanCitationsCheck.ps1` checks).
No determinism/CRC, wire, serialization, save/replay, threading, trust, or
build/bootstrap surface is touched.

Invariants: each Change Workflow session-context part stays within
`Write-SessionWorkflowContext.ps1`'s budget; `Invoke-PlanCitationsCheck.ps1`
keeps its result schema and reads only; no transcript or home path enters the
repository.

## Acceptance criteria

- `pwsh -NoProfile -NonInteractive -File .agents/scripts/Write-SessionWorkflowContext.ps1 -Part <n>`
  exits 0 for each of parts 1-4.
- `Invoke-PlanCitationsCheck.ps1` run on a plan whose card carries every
  template field reports `card.missingFields` empty, both with and without a
  `Roles` bullet (section C).
- A search of `.agents/` for card `Roles` finds no remaining reader (section C),
  and for "Tier 3 adds no approval gate", "directly with the user", and
  `Execution card:` as a template heading finds none.
- Under the updated `/next-plan` step 4 and `/prepare-change`
  (`mode: claimed-plan`) instructions, main dispatches `/prepare-change`
  passing `claim.plan` and `claim.sections` line ranges without running
  `Select-String` on the claimed Plan for tier text, and uses the preparation
  `planner`'s returned `Classification` row.
- A baseline read of each item in `## Context` shows the defect, and a read of
  the changed text shows each contradiction resolved one way.
- The static-checks runner reports no failure in the changed files.

## Notes

- Other minor file overlap with Change Workflow Plans editing the same
  references is accepted.
- `/plan-simplicity-review` triggers on this Plan (instruction behavior).
