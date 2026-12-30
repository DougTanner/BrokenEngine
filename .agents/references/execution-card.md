# Execution Card

The field template every execution card carries. What the card is and when it
is drafted belong to the Change Workflow Definitions in
[`change-workflow.md`](change-workflow.md); `Invoke-PlanCitationsCheck.ps1` in
`/plan-audit` reports each absent field as `card.missingFields`.

## Template

```text
## Execution card
### What does this plan do?
<2-4 plain sentences>
### Why this is good for the codebase
<2-4 plain sentences: what prompted it, who uses the result, and how; when a
later Plan depends on it, that it is a prerequisite for that Plan>
- Goal: <result>
- Out of scope: <boundary>
- Tier trigger: <trigger or none>
- Interfaces and invariants: <contracts, including each behavior the plan's
  design promises to keep, in full or outside a named case>
- Acceptance checks: <non-numeric criterion ID (e.g. AC-1): setup/inputs,
  action, observation, expected result; rules below>
```

Acceptance checks rules:

- Open every check with a non-numeric criterion ID (e.g. `AC-1` or `Check 1`,
  never a bare integer) and give four parts: setup (with exact reproducing
  inputs or fixture path), action, observation, and expected result.
- A check comparing against the session baseline (baseline read, diff, or
  `-Baseline` argument) names the brief's `Baseline` field
  (`.agents/references/subagent-reporting.md` `## Task brief`), never a literal
  commit.
- A criterion for new or fixed behavior names a check the unedited tree could
  not pass. A bug-fix criterion (one stating a defect no longer occurs) also
  names its pre-change red run: an `/external-diagnose-bug` `Reproducing signal`
  row in `Decisive checks`; a baseline read, for any kind of file, that shows
  the defect unambiguously, citing the defective code or rule by path and line
  and the case it mishandles; or, only when neither shows it, a run on a build
  of the unedited tree (a run needing a Local build takes the route in
  `.agents/skills/compile/references/runtime-data-mode.md` `## Mode selection`).
- A criterion compared against the unedited tree (such as an unchanged result)
  names its pre-change baseline: a baseline read when that shows the old result
  unambiguously, and otherwise a baseline run that records its exact reproducing
  inputs (or fixture path) alongside the baseline observation.
- Mark each red run on a build of the unedited tree and each pre-change
  baseline run other than a baseline read with `before the first edit` — the
  literal text the Change Workflow Plan review and Implement and propagate
  steps key on to record that run before the first slice. Keep that literal
  whole on one line and place it on the first line of the check it marks so a
  line-based search finds every marked run. Within a card the literal appears
  only as that mark, so a card with no marked check says so without it. Cite a
  `Reproducing signal` row or a baseline read as-is, unmarked.
- When any file a slice may edit is a data input as `Test-AgentDataInputPath`
  in `.agents/scripts/AgentScriptCommon.psm1` reports it for the game project
  the check targets — counting as a data input a scope entry broader than a
  data-input root that can match one, such as `Engine/**` or `**/*.frag` — the
  marked line also carries the word Local and the form, no-effect or export, it
  takes under `.agents/skills/compile/references/runtime-data-mode.md`
  `## Mode selection`.
- When the proven cause is a general rule, the bug-fix check also covers one
  input beyond the reported case that a patch for only that case would still
  fail. Settle it by a code read of the general fix when the agent settling it
  is confident the change is correct because it is small and self-contained,
  and otherwise by a run.
- A timing measurement, a before/after pixel baseline, or the replay manifest
  matrix goes on the card only when the user's request or the claimed Plan asks
  for that result, and then runs its recipe in full. A performance-gain
  criterion covers one independent optimization, states it is reverted on
  failure, and cites
  `.agents/skills/agent-harness/references/command-reference.md`
  `## Durable caveats` for timing rules and `/agent-harness` `## Inputs` for
  build configurations.
- Every `/agent-harness` check selects its build configuration per
  `.agents/skills/agent-harness/SKILL.md` `## Inputs` and names a reaching
  command from that command reference or the project's
  `Projects/<Project>/Documents/AgentHarness.md`. First apply the code-reading
  rule for `/agent-harness` criteria in `.agents/references/change-workflow.md`
  (Run targeted pre-review checks). A card holds at most one `/agent-harness`
  scenario that launches the game on the edited tree, apart from each requested
  check of the bullet above. That scenario names the runtime fact root
  `AGENTS.md` Live verification allows a launch for, and every check it settles
  shares its launch and setup.
- Visual/rendering criteria use `.agents/references/visual-verification.md`
  without an `/agent-harness` command or pre-edit red harness run.
