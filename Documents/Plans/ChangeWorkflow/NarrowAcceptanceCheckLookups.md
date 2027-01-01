<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-01T14:38:51.375Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — a `locator` returns whole acceptance checks

## Context

During `/next-plan` runs main asks a `locator` about the execution card's
acceptance checks and gets back the details of every check, when the next step
needed only a few values. One line per incident entry of the key
`Main locator returns full acceptance-check details instead of targets and order`:

- 2026-12-15, `agy/23856179-283d-46db-bbba-2715c5cb510e`: a `locator` dispatch
  for AC-1 to AC-5 returned fixture details and expected observations; only the
  build targets and the order of the checks were needed.
- 2026-12-21, `claude/f2c29059-a686-4d66-b15e-08bb2a443422`: before the
  visual-verification pause, a `locator` dispatch asked for AC-10 plus one row
  per other check, so rows for AC-1 to AC-9 and AC-11 entered main unused. Only
  the visual check's setup, action, and expected observation were needed.
- 2027-01-01, `claude/005df426-1014-45d3-b712-a4c468e8154f`: a `locator`
  dispatch asked how each card criterion is settled and returned one row with a
  quoted setup line for each of ten criteria. Only the IDs of the harness
  criteria not yet covered, and how each runs, decided the next step.

What the current tree shows:

- `.agents/references/change-workflow.md` `### Resolving Ambiguity` has main ask
  a `locator` for one single-line row per finding ID or fact. It does not say to
  limit the ask to the facts the next step uses.
- `.agents/skills/prepare-change/SKILL.md` `## Handoff` gives main the
  `Harness checks` field as `no` or `yes` with the `/compile` targets,
  configurations, and game project, without criterion IDs. `Pre-edit checks` and
  `Edit-interleaved checks` do carry criterion IDs.
- No field of that handoff names the visual criteria, although
  `.agents/references/visual-verification.md` `## Verification loop` step 5 has
  main explain what to look at and which view shows it.
- `.agents/skills/agent-harness/SKILL.md` `## Inputs` already lets a brief cite
  the card's path and heading without restating any check, and the
  `/agent-harness` row of `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
  (`$runnerScope`) says main reads no card check. A first harness dispatch
  therefore needs no check details in main.

Why main asked for more than it needed is not confirmed; that is the
investigation part of this Plan. The missing IDs above are a possible cause, not
a proven one.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach:

- Client: claude
- Conversation session ID: 79a8ce9b-32db-4777-84ce-9efe8e494dfd
- Worktree/branch UUID: 005df426-1014-45d3-b712-a4c468e8154f
- Session branch: claude/005df426-1014-45d3-b712-a4c468e8154f
- Worktree: .claude\worktrees\BrokenEngine\005df426-1014-45d3-b712-a4c468e8154f
- Review target: this Plan's path,
  `Documents/Plans/ChangeWorkflow/NarrowAcceptanceCheckLookups.md`;
  `/next-plan-review` resolves it to the commit that added this Plan. A periodic
  Plan-history squash or a landing that deletes a similar file can make that
  lookup return an unrelated commit, so review the resolved commit only when it
  is attributable to the session recorded above alone (its diff limited to that
  session's files); never review an aggregate or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above: the review requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`: for each entry, find which step left main needing a value about
the acceptance checks and whether a planner handoff field or step-script row
already supplied it. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review Documents/Plans/ChangeWorkflow/NarrowAcceptanceCheckLookups.md`
in bounded friction mode, supplying the recorded client and conversation session
ID. Then make the smallest fix inside the `## In scope` boundary below. If
root-causing shows the fix lies outside that boundary, surface it for
re-planning instead of expanding scope.

The author recommends one of these, in this order, as the evidence allows:

1. If main lacked a value, have the planner handoff carry it, so no lookup is
   needed: criterion IDs in the `Harness checks` field, as its two neighbour
   fields already do, and the visual criteria's IDs if the visual pause proves
   to need them.
2. If main had what it needed or asked too widely, rewrite the existing
   `locator` sentence in `### Resolving Ambiguity` so the ask names only the
   criterion IDs and the values the next step uses, and the other checks stay
   cited by snapshot path, `## Execution card`, and criterion ID.

Rewrite existing text instead of adding a second copy of the rule to
`/next-plan`.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/prepare-change/SKILL.md`
- `.agents/references/change-workflow.md`
- `.agents/references/visual-verification.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/references/change-workflow.md` `### Resolving Ambiguity`: the
    sentences on what main asks a `locator` for
  - `.agents/skills/prepare-change/SKILL.md` `## Handoff`: the `Harness checks`
    field and its description, and at most one added value naming the visual
    criteria
  - `.agents/references/visual-verification.md` `## Verification loop` step 5:
    where its explanation comes from
  - `.agents/skills/next-plan/SKILL.md`: the step or rule the investigation
    names as the cause

## Out of scope

- The landed change the session produced
- Main printing `Temp/` evidence files itself. `bashOutputMaxChars` in
  `.claude/settings.json` already limits what one shell result prints; it does
  not limit what a `locator` returns.
- The execution card's fields and what an acceptance check must state
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2: an instruction edit that changes agent behavior
(`.agents/references/risk-tiers.md` `### Risk tiers`); escalate if the fix
reaches build/bootstrap coordination. Never embed transcript paths or home
paths. Main still never opens `## Execution card` itself, and the `yes` or `no`
that decides the step script's `-HarnessChecks` switch stays readable from the
`Harness checks` field.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented steps: reading
  the changed text, each of the three cases in `## Context` is settled either
  from a planner handoff field without a `locator`, or by a `locator` ask
  limited to the named criteria and values, with no row for any other check
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing
