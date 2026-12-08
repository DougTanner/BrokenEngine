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
- Acceptance checks: <check and expected observation; rules below>
```

Acceptance checks rules:

- A check comparing against the session baseline — by a read at it (a baseline
  read), a diff from it, or a script `-Baseline` argument — names it as the
  `Baseline` field of the brief that runs the check
  (`.agents/references/subagent-reporting.md` `## Task brief`), never as a
  literal commit.
- A criterion for new or fixed behavior names a check the unedited tree could
  not pass. A bug-fix criterion (one stating a defect no longer occurs) also
  names its pre-change red run: an `/external-diagnose-bug` `Reproducing signal`
  row in `Decisive checks`, a run on a build of the unedited tree (a run
  needing a Local build takes the route in
  `.agents/skills/compile/references/runtime-data-mode.md` `## Mode selection`),
  or, for a defect in the instruction prose `/progressive-disclosure-review`
  reviews, a baseline read that shows the defect unambiguously, citing the
  defective rule by path and line and the case it mishandles.
- A criterion compared against the unedited tree, such as a result that must
  stay unchanged, names that pre-change baseline run, which for that
  instruction prose may be a baseline read.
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
- A criterion for a performance gain the change exists to make covers one
  independent optimization and states that the optimization is reverted when
  the criterion fails. When `query_profile` measures the gain, it also names
  its baseline cohorts and expects a gap outside the cohort-to-cohort range the
  `query_profile` caveat in
  `.agents/skills/agent-harness/references/command-reference.md`
  `## Durable caveats` defines.
- An `/agent-harness` check names a command that reaches the path its criterion
  observes, from that command reference or from a command reference the
  selected project's `Projects/<Project>/Documents/AgentHarness.md` routes.
  When none does, the check is instead the code reading the Change Workflow Run
  targeted pre-review checks step in `.agents/references/change-workflow.md`
  prescribes for a path nothing reaches today.
- Visual/rendering criteria use `.agents/references/visual-verification.md`
  without an `/agent-harness` command or pre-edit red harness run.
