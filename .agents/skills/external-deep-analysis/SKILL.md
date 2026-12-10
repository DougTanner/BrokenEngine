---
name: external-deep-analysis
description: >-
  Run a two-phase C++ analysis pipeline on a file or directory: architecture
  review for cross-file shape, then refactor-clean for in-function mechanics.
  Verify findings, route proven debt through the repository follow-up-plan and
  finalization workflows, and report an area debt score. Use only when the user
  explicitly requests a deep or full code analysis; never select it for routine
  changes or general code questions. Security auditing is excluded.
disable-model-invocation: true
allowed-tools: [Read, Write, Edit, Grep, Glob, Agent, Bash, PowerShell]
---

# Deep Analysis Pipeline

## Purpose

After Phase-0 metric evidence, run the two analysis skills in order, verify
their findings independently, then hand proven residuals to the repository's
plan-authoring and finalization workflows.

## When to use

- The user explicitly requests a deep or full code analysis.
- Never for routine changes or general code questions.
- Security auditing is excluded.

## Inputs

Require a target path. For a directory, default to files directly within it;
include descendants only when the user explicitly requests recursion. State the
resolved mode and exact target in every phase invocation. An exact-file target
remains exact-file scope.

## Steps

### Execution context

1. Run from the main invoking context. Done when the run holds a context that
   may dispatch.
2. Invoke every skill and dispatch every role from the main context. Give each
   role a scoped manifest or report slice and forbid child delegation; schedule
   rounds within the host's available concurrency. Done when every dispatch
   carries its slice and that prohibition.
3. Read root and target-applicable `AGENTS.md` files before dispatch. Plan
   authoring needs the checkout for `create-follow-up-plans`. Done when those
   files are read.

### Phase 0: Scoped Metric Evidence

4. Before architecture analysis, dispatch one `researcher` running
   `/code-quality-metrics` `Snapshot` once with the resolved relative-POSIX
   target, the same `Exact`, `Directory`, or `Recursive` scope mode, the
   absolute checkout root, and the Phase-0 hints digest requested. Its brief's
   `Required sections` name the `Phase-0 summary` of
   [`/code-quality-metrics`](../code-quality-metrics/SKILL.md) `## Handoff`,
   which carries each `hints` category's `total` and `emitted` counts and the
   digest file under `Evidence`. Done when exactly one Snapshot run has covered
   both the target and the corpus.
5. Consume the handoff's `profile`, `targetSelection` values, and `coverage`.
   Done when those values are in hand.
6. Keep the four `verbosity` and `excessDecisions` values, the `hints` counts,
   and the parse omissions, inline or cited, from that handoff for the final
   summary. Done when all four values, the counts, and the omissions are in
   hand.
7. Judge every `excessDecisions` reading by the interpretation bar in
   `.agents/skills/code-quality-metrics/references/MetricContract.md`
   `## Output`. Done when every `excessDecisions` reading is judged that way.
8. Treat an operational failure as a pipeline blocker: it exits `2` with
   diagnostics on stderr and no digest on stdout. Done when the run either
   produced a digest or its failure is reported as a blocker.
9. Treat every reported parse omission as an explicit metric residual, not a
   pipeline failure. Done when every reported omission is recorded as a
   residual.
10. Forward the digest file to both analysis phases unchanged; never
    reconstruct the `hints` selection, ordering, or truncation inline. Done
    when the file is forwarded unchanged.
11. Retain corpus coverage and all parse-omission residuals for the final
    summary even when only target omissions are forwarded. Done when both are
    retained.

### Phase 1: Architecture Shape

12. Read
    [.agents/skills/external-architecture-review/SKILL.md](../external-architecture-review/SKILL.md)
    directly and run its workflow with the resolved target and scope mode. Do
    not open a client-specific skill installation or reproduce its workflow
    here. Done when that review has returned.
13. Include the Phase-0 scoped hints as investigation evidence without expanding
    the target. Done when those hints reached that review and the target is
    unchanged.
14. Retain its scoped manifest, authorities, verified findings, external-claim
    residuals, and handoff note for Phase 2. Done when each of those results is
    retained.
15. Do not choose plan locations, filenames, groups, collisions, dependencies,
    or duplicate decisions at this stage. Done when no such choice has been made
    at this stage.

### Phase 2: In-Function Mechanics

16. Read
    [.agents/skills/external-refactor-clean/SKILL.md](../external-refactor-clean/SKILL.md)
    directly and run its workflow with the same target and scope mode. Done when
    that analysis has returned.
17. Include the Phase-0 scoped hints and Phase-1 investigation paths as evidence
    to inspect, without expanding the original finding boundary. Done when that
    evidence reached the analysis and the boundary is unchanged.
18. Treat every forwarded `hints.extremeComplexityFunctions`,
    `hints.extremeCognitiveComplexityFunctions`,
    `hints.longLowComplexityFunctions`, `hints.deepNestingFunctions`,
    `hints.sameNameForwarderFunctions`, `hints.uncalledFunctions`, and
    `hints.highParamCountFunctions` item whose `path` lies in the resolved
    target as navigation evidence to inspect. Do not require a decomposition or
    a threshold verdict from those hints.

    A `hints.extremeComplexityFunctions`,
    `hints.extremeCognitiveComplexityFunctions`, or
    `hints.highParamCountFunctions` entry (selection:
    `.agents/skills/code-quality-metrics/references/MetricContract.md`
    `## Output`) is a reason to read that function, never a reason to split it.
    CC is inflated by counted `&&`/`||`, the one-`if`-per-guard style of
    `Documents/C++StyleGuide.txt` rule 62, both client/server `#if` branches
    counted together, lambdas folded into the enclosing function, and
    per-check validation at trust boundaries.
    Complexity and wide parameter lists are often earned — one cohesive
    dispatch, per-check rejections at a trust boundary, ordered setup sharing
    local state, or SIMD/SoA and rendering helpers — and code that belongs
    together stays together. A finding names a specific unearned piece, such as
    a fused separate job or a copy-paste, never size or parameter count alone.

    Done when every in-target item has been inspected as navigation evidence and
    every finding drawn from a complexity or parameter-count hint names its
    unearned piece.
19. Keep hints outside the resolved target evidence-only; they never become
    checklist items. Done when no out-of-target hint became a checklist item.
20. Judge excess-decision candidates and claimed simplifications by the
    excess-decision paragraph of
    `.agents/skills/code-quality-metrics/references/Remediation.md`. Done when
    every excess-decision candidate and every claimed simplification meets that
    paragraph.
21. Keep its file-size triage separate from ordinary findings. Every oversized
    file retains the explicit instruction `run /reduce-file <path>`; do not
    analyze it inline or silently convert it into a generic refactor item. Done
    when every oversized file carries that instruction.

### Phase 3: Findings Verification

22. After both reports complete, have the main context dispatch fresh `reviewer`
    roles in scoped slices. Done when every slice has been dispatched and has
    returned.
23. Keep reviewers findings-only: they may read the scoped source, authorities,
    and reports supplied by the main context, but must not write, rewrite,
    delete, score, or relocate a plan and must not delegate. Done when no
    reviewer wrote, scored, or relocated a plan, and none delegated.
24. For every candidate, require a verdict and evidence for:

    1. Correctness — cited path, symbol, behavior, and repository authority
       exist and support the claimed root cause.
    2. Benefit and safety — the proposed outcome is functional or structural,
       not cosmetic, pattern-breaking, or more risky than the proven debt.
    3. Actionability — the unmet acceptance criterion and smallest correction
       boundary are concrete enough for a plan author.
    4. External claims — non-obvious API, specification, license, maintenance,
       or ThirdParty propositions become verification requests for the main
       context to route through `verify-external-claims`; unresolved claims
       remain residuals.

    Done when every candidate carries all four verdicts with evidence.
25. Decide on reviewer evidence once in the main context: drop disproven
    candidates and retain verified caveats. Done when every candidate is dropped
    or accepted.
26. Keep oversized-file items labeled as `/reduce-file` follow-ups. Done when
    each such item carries that label.

### Phase 4: Route, Verify, and Land

27. Route every accepted candidate through `create-follow-up-plans`, passing
    oversized files with their required `/reduce-file <path>` instruction
    intact. Done when every accepted candidate is routed.
28. Carry the change as the side-workflow paragraph of
    [`change-workflow.md`](../../references/change-workflow.md)
    `## IMPORTANT: Change Workflow` states. Done when the applicable
    finalization outcome is known.

## Handoff

After successful verification and the applicable finalization outcome,
report:

- exact target, scope mode, file count, and applicable authorities;
- metric profile, target and corpus coverage, the target's and corpus's
  `verbosity` and `excessDecisions` values, scoped-hint total/emitted counts,
  and every metric residual, so successive runs over the same target show the
  trend;
- architecture and refactor-clean finding counts;
- created, updated, duplicate-mapped, rejected, and residual items, with every
  oversized file still shown as `run /reduce-file <path>`;
- each authored plan's final tier trigger, acceptance boundary, and dependency
  outcome from `create-follow-up-plans`;
- one area Debt Score: LOW for nearly all Quick Win/Small, MODERATE for
  mostly Small/Medium, HIGH for multiple Large or any Architectural, and
  CRITICAL for several Architectural items or a core-invariant threat;
- verification result, finalization outcome, and tracked Plan validation state.

The Debt Score is a run retrospective only; never put it in a Plan. Do not call
a written Plan claimed or scheduler-visible until finalization confirms its
tracked bytes landed.

## Rules

- The Phase-0 Snapshot is a single capture analyzing the complete corpus and the
  resolved target together; never substitute separate corpus and target runs.
- `hints` arrives already ordered, truncated, and counted per category, as
  `.agents/skills/code-quality-metrics/references/MetricContract.md`
  `## Output` defines.
- The forwarded hints are scoped evidence to inspect, never findings: they do
  not expand the original target, create Plans, alter the Debt Score, or replace
  source inspection.
- An accepted finding preserves its originating phase, symbols, evidence,
  invariant exposure, and unmet acceptance criterion.
- Analysis findings are pre-existing or out-of-scope debt, never permission to
  fix code in this workflow.
