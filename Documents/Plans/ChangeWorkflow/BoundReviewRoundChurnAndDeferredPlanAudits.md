<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T00:27:18.110Z","dependsOn":[]} -->
# Fix: Change Workflow review-round loop — deferred-Plan and doc-review churn

## Context

- 2026-12-03, `agy/3e9cb568-be3f-4f23-af51-112426474c77`,
  `Get-ChangeWorkflowSteps.ps1` / `/coherence-review` / `/adversarial-review` /
  `/progressive-disclosure-review`: during a Tier-3 session, all 15 Stage 1
  C++ and GLSL files passed review by Round 5 (with one Round 15
  transfer-queue fix), yet the session ran 18 review rounds and consumed ~600k
  main-session context. Three compounding mechanisms drove the loop:
  1. Deferred follow-up Plan over-auditing: `/coherence-review`
     (`.agents/skills/coherence-review/references/worker.md:17-31`) and
     `/adversarial-review`
     (`.agents/skills/adversarial-review/references/worker.md:16-20`)
     repeatedly audited micro-level design details of a newly filed deferred
     follow-up Plan
     (`Documents/Plans/Engine/ShoreDirectedBeachWavesAndSwash.md`) as if it
     were an about-to-be-implemented execution card, even though a deferred
     Plan receives its own full `/prepare-change`, `/plan-audit`, and
     `/external-grill-plan` when claimed.
  2. Doc-review ping-pong: `/progressive-disclosure-review`
     (`.agents/skills/progressive-disclosure-review/references/worker.md:12-20`)
     flags changed `AGENTS.md` prose that copies values or restates code-owned
     detail, while `/coherence-review`
     (`.agents/skills/coherence-review/references/worker.md:17-25`) flags
     rewritten sentences that drop a number, unit, condition, or scope,
     producing back-and-forth edits on `AGENTS.md` wording across Rounds 11,
     13, 14, 15, and 17.
  3. Unbounded `favor wrap-up` loop: `Get-ReviewRoundKeyFold`
     (`.agents/scripts/SessionChangeInventory.psm1:968-997`) and
     `Get-DiagnosisRow`
     (`.agents/scripts/Get-ChangeWorkflowSteps.ps1:323-329`, `:405-413`)
     emitted diagnosis triggers #2 through #13 (`favor wrap-up`) and kept
     scheduling `/external-diagnose-bug` and `/resolve-findings` loops with no
     hard cap or forced user-escalation stop in
     `.agents/references/change-workflow.md` Step 6.
- Corroborating session (`FixLightingSpreadPhaseBrightnessSkew`): all primary
  C++, GLSL, `AGENTS.md`, build, and harness checks passed by Round 5/8, yet a
  single newly filed follow-up Plan
  (`InvestigateEarlyPassLightingSpreadResolution.md`) caused 7 extra
  `/coherence-review` rounds (Rounds 3-9, `COH001`-`COH035`). `COH001` rejected
  it as non-decision-complete (citing `Documents/AGENTS.md`) and pushed it into
  a 270-line inline harness script, triggering a cascade of single-issue review
  rounds while `Get-ChangeWorkflowSteps.ps1` emitted diagnosis triggers #1-#5
  (`favor wrap-up`) that could neither defer findings (the churning file was
  itself a follow-up Plan) nor back it out (user-requested).
- User request: "file a followup plan to avoid this situation in the future,
  600k session context is too much for a single session".

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: c7b27902-8b46-4c1f-9ecc-9abd38f05bd8
- Worktree/branch UUID: 3e9cb568-be3f-4f23-af51-112426474c77
- Session branch: agy/3e9cb568-be3f-4f23-af51-112426474c77
- Worktree: .agy\worktrees\BrokenEngine\3e9cb568-be3f-4f23-af51-112426474c77
- Landing ref: agy/3e9cb568-be3f-4f23-af51-112426474c77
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

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode, with the review
ref the provenance block above defines, supplying the recorded client and
recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

Author's recommendations to evaluate during root-cause analysis (not binding;
the claiming session's approval step decides):

1. Scope-bound review of newly filed deferred follow-up Plans: in
   `/coherence-review` and `/adversarial-review`, bound review of session-added
   deferred Plans under `Documents/Plans/` to metadata/validation, factual
   accuracy of cited evidence and source locations, goal and scope clarity,
   non-duplication, recorded user decisions, and absence of `Temp/` or
   transcript references — not auditing a future Plan as an immediately
   executable script or execution card, and leaving deep design auditing to the
   claiming session's `/prepare-change`, `/plan-audit`, and
   `/external-grill-plan`. Rationale: eliminates repeated micro-design churn on
   deferred work without weakening review of the active change.
2. Bound decision-completeness for investigation and deferred follow-up Plans:
   in `/create-follow-up-plans` (and `Documents/AGENTS.md` /
   `Documents/Plans/AGENTS.md`), require objective, observed evidence,
   hypotheses or questions, acceptance thresholds, and owning source files or
   skills — not a multi-hundred-line inline harness script or pre-coded shader
   math; leave exact command sequences and execution-card mechanics to
   `/prepare-change` when claimed later. Rationale: prevents reviewers from
   demanding fragile inline procedures on deferred work.
3. Prohibit unverified inline procedures or formulas during `/resolve-findings`
   on a follow-up Plan: prefer deleting or delegating fragile procedural detail
   (referencing existing skills or recipes by name) rather than writing inline
   command sequences or formulas that create a new review surface for the next
   round. Rationale: stops fix rounds on follow-up Plans from spawning new
   single-issue review cascades.
4. Break `/progressive-disclosure-review` vs. `/coherence-review` ping-pong on
   `AGENTS.md`: clarify in `/coherence-review` that removing a duplicated
   code-owned value or code-owned detail in favor of its owning symbol per
   `/progressive-disclosure-review` is an intended progressive-disclosure
   reduction rather than an accidental dropped-fact defect. Rationale: stops
   contradictory review rules from oscillating across rounds.
5. Enforce a hard review-round or diagnosis-trigger escalation cap and break
   the `favor wrap-up` dead-end on follow-up Plans in
   `Get-ChangeWorkflowSteps.ps1` / `SessionChangeInventory.psm1` and
   `change-workflow.md` Step 6: when diagnosis trigger #2 (`favor wrap-up`)
   fires solely on a newly created follow-up Plan while the core change is
   clean, explicitly allow simplifying that follow-up Plan back to an outcome
   or investigation brief, or escalating to the user to land the verified core
   and refine the follow-up separately; and after a bounded number of diagnosis
   triggers (or total review rounds), stop automatic `/external-diagnose-bug`
   and `/resolve-findings` looping and emit an explicit mandatory
   user-escalation row (even under standing confirmation) so a session cannot
   grow to ~600k context. Rationale: puts a deterministic ceiling on session
   churn and removes the follow-up-Plan dead-end.

## Critical files

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/scripts/ReviewRoundScenarios/`
- `.agents/skills/coherence-review/SKILL.md`
- `.agents/skills/coherence-review/references/worker.md`
- `.agents/skills/adversarial-review/SKILL.md`
- `.agents/skills/adversarial-review/references/worker.md`
- `.agents/skills/progressive-disclosure-review/SKILL.md`
- `.agents/skills/progressive-disclosure-review/references/worker.md`
- `.agents/skills/create-follow-up-plans/SKILL.md`
- `.agents/skills/create-follow-up-plans/references/worker.md`
- `.agents/skills/resolve-findings/SKILL.md`
- `.agents/skills/resolve-findings/references/worker.md`
- `.agents/references/change-workflow.md`
- `Documents/AGENTS.md`
- `Documents/Plans/AGENTS.md`

## In scope

- Root-cause investigation as `## Design` states.
- The smallest resulting fix, confined to the files in `## Critical files`:
  - `Get-ChangeWorkflowSteps.ps1` (`Get-DiagnosisRow`, `-CloseRound`, and
    header rules) and `SessionChangeInventory.psm1` (`Get-ReviewRoundKeyFold`,
    `Get-ReviewRoundPlan`) plus corresponding `ReviewRoundScenarios/` tests.
  - Deferred and investigation follow-up Plan authoring, review scoping,
    procedural-detail delegation, and `AGENTS.md` progressive-disclosure
    precedence in `coherence-review`, `adversarial-review`,
    `progressive-disclosure-review`, `create-follow-up-plans`,
    `resolve-findings`, `Documents/AGENTS.md`, and `Documents/Plans/AGENTS.md`.
  - Mandatory escalation/cap wording and the `favor wrap-up` follow-up-Plan
    escape in `.agents/references/change-workflow.md`
    `#### Step 6 — Review and resolve correctness`.

## Out of scope

- The landed change the session produced (Stage 1 beach waves/shore foam
  implementation and
  `Documents/Plans/Engine/ShoreDirectedBeachWavesAndSwash.md`).
- Unrelated skills/scripts; any transcript path or transcript text in the repo.
- The three separate round-cost optimizations already tracked in
  `Documents/Plans/ChangeWorkflow/CutReviewRoundCost.md`.

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — Change Workflow step script, review
skills, and workflow rules; no determinism/CRC, wire, serialization, save,
threading, or build/bootstrap exposure); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria

- The recorded symptoms no longer reproduce:
  - A newly filed deferred or investigation follow-up Plan under
    `Documents/Plans/` stays at a brief level (objective, observed evidence,
    hypotheses/questions, acceptance thresholds, owning source files or skills)
    without inline harness scripts or pre-coded math, and is checked only for
    its bounded follow-up contract (metadata, factual accuracy of cited
    evidence/source locations, goal/scope clarity, non-duplication, user
    decisions, no `Temp/` or transcript references) during the filing session's
    review rounds.
  - `/resolve-findings` prohibits adding unverified inline procedures or
    formulas to a follow-up Plan, preferring deletion or skill/recipe
    delegation.
  - Replacing a duplicated code-owned value in `AGENTS.md` with its owning
    symbol does not trigger a contradictory `/coherence-review` dropped-fact
    finding.
  - A `ReviewRoundScenarios/` test verifies that repeated diagnosis triggers
    hit the escalation cap instead of looping indefinitely on `favor wrap-up`,
    and Step 6 / `Get-ChangeWorkflowSteps.ps1` breaks the `favor wrap-up`
    dead-end when only a newly created follow-up Plan is churning while the
    core change is clean.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing (including `review-round-scenarios`).
