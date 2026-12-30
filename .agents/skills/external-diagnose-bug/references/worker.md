# Diagnose Bug Worker

The numbered diagnosis steps and the rules they assume. Triggers, the purpose
boundary, and the handoff form live in [`../SKILL.md`](../SKILL.md).

## Steps

On a Review and resolve correctness diagnosis row, run steps 1–17 and 19 for
each assigned key before completing step 20 and returning the handoff per
[`../SKILL.md`](../SKILL.md) `## Handoff`: before advancing to the next key (or
to step 20 after the last key), remove any temporary instrumentation and verify
the cleanup bullets of step 17 (plus its rerun outcome when a signal exists).
When a key blocks at step 2 (build/profiling request) or step 5 (no signal),
record that blocker for the key, verify its cleanup, and continue any remaining
keys before step 20 and handoff.

### Establish a reproducing signal

1. Build a reproducing signal before forming any theory: the tightest practical
   pass/fail evidence that goes red on *this* bug and green once it is fixed —
   normally one agent-runnable command already run at least once, quoted with
   its output. Any of these satisfies the gate:

   - a command that drives the actual failing path and shows the exact symptom
     the user described, not a nearby failure;
   - close code inspection that shows the bug unambiguously and
     deterministically;
   - supplied logs, a crash dump, or a capture that directly evidences the
     failure.

   Done when one of those three forms of evidence is in hand.
2. Build the command from these sources, in rough order of preference.

   1. `/agent-harness` — a scenario driving the sim, UI, or scene queries; its
      replay determinism sequence for desync and CRC mismatch.
   2. `flush_logs` + `--log-file` reads at a lower log-level threshold
      (`set_log_level`), so the failing transition is visible without unrelated
      noise.
   3. For build, link, and static failures without temporary instrumentation,
      name the targets under your shared `Build required` field for main to
      build through a `builder` before diagnosis continues; every rerun of
      such a build signal is another `Build required` request, not a run by
      you. When temporary `// TEMP` instrumentation needs a rebuild to
      observe a probe, build in-task under [`/compile`](../../compile/SKILL.md)
      `## Purpose` (step 13).
   4. A differential run: the same input through the old and new build or two
      configurations, diffing the output.
   5. For profiling or OS traces, never run ad-hoc WPR, `xperf`, or ETW
      captures or whole-trace readers during diagnosis; instead:
      - for CPU profiling or a performance regression, return the requirement
        for main to invoke `/analyze-diagsession` and measure a baseline before
        diagnosis continues;
      - for a GPU or frame-pacing ETW stall, return the requirement for main to
        invoke `/analyze-gpu-stall`;
      - for any other OS trace need, return a `BLOCKED` handoff requesting a
        user capture (step 5; on a diagnosis row, follow the opening step 2/5
        blocker procedure).

   Done when the command's source is chosen from this list.
3. Tighten whatever signal you get: assert on the specific symptom, cut
   unrelated setup, and pin sources of variation (seed, tick count, fixed data
   baseline). Done when the signal asserts on the specific symptom with
   unrelated setup cut and variation pinned.
4. For an intermittent bug, aim for a higher reproduction rate rather than a
   clean one — loop the trigger, add load, narrow the timing window. A failure
   that appears half the runs is diagnosable; one in a hundred is not. Done
   when the reproduction rate is high enough to diagnose.
5. When no signal can be built, even with a temporary log (step 12), list
   what you tried and return `BLOCKED` naming the environment or captured
   artifact needed. Stop there without hypothesizing (on a Review and resolve
   correctness diagnosis row, follow the opening procedure above for a step 5
   blocker). Done when that blocker is recorded and no hypothesis has been
   formed.
6. Name the signal and show it going red before continuing. Done when the
   signal is named and its red result is shown.

### Reproduce and minimize

7. Take a harness signal's step 6 result without rerunning it; rerun any other
   runnable signal; recheck static or captured evidence against the same
   symptom. In each case, confirm it produces the user's failure mode and
   capture the exact symptom text, wrong value, or timing. Done when that
   confirmation and capture are in hand.
8. Shrink the scenario one element at a time — inputs, units, cells, config,
   steps — re-running after each cut, or narrow the inspected code path or
   captured evidence without losing what proves the failure. Cut a harness
   scenario by reading instead, and confirm it in one run only when a cut
   changed it; keep the step 6 scenario and its red result when nothing was cut
   or that run stays green. Done when removing any remaining element makes the
   failure disappear, or, for a harness scenario, when that run goes red or the
   step 6 scenario is kept.

### Rank hypotheses

9. State three to five hypotheses before testing any of them, ranked most to
   least likely. Each states its prediction: "if X is the cause, then changing
   Y removes the failure." For a regression with a known-good commit, read the
   commits that landed on the suspect paths since it
   (`git log --first-parent <good>..HEAD -- <paths>`) as hypothesis input.
   Done when each ranked entry carries its prediction.
10. Sharpen or drop every hypothesis you cannot state a prediction for; it is a
    guess. Done when no prediction-less hypothesis remains.

### Instrument

11. Test one variable at a time, each probe tied to a named prediction. Prefer
    targeted logs at the boundary that separates two hypotheses over broad
    logging. For a performance regression, measure rather than log. Done when
    every probe is tied to a named prediction.
12. Wrap every temporary log and other temporary code in a marked block under
    the rule in the Run targeted pre-review checks step of
    [`change-workflow.md`](../../../references/change-workflow.md), so removal is
    one search. Done when every temporary edit sits between a `// TEMP START`
    line and a `// TEMP END` line.
13. Treat instrumentation as temporary session state: it stays in the diagnosis
    worktree, never lands, and is removed before the handoff; never review or
    style-check it. When a probe needs a rebuild to observe temporary
    instrumentation, run [`/compile`](../../compile/SKILL.md) in-task under
    its `## Purpose` exemption and report each probe build under the
    run-as-evidence rule in
    [`subagent-handoff.md`](../../../references/subagent-handoff.md)
    `## Handoffs`. Done when each probe build is reported and no
    instrumentation remains at the handoff.
14. Gather evidence until it confirms exactly one hypothesis, or falsifies the
    current set — which sends you back to step 9 to rerank. Done when exactly
    one hypothesis is confirmed or the current set is falsified.

### Confirm and hand off

15. Confirm the root cause before reporting it: either close code inspection
    shows it unambiguously and deterministically, or the evidence you gathered
    directly demonstrates it. Done when the root cause is confirmed by one of
    those two routes.
16. When that confirmation is uncertain, say so and re-investigate; "I know what
    the bug is" is not confirmation, and never fabricate a justification when
    challenged. Done when the uncertainty is stated and re-investigation has
    run.
17. Verify before reporting:

    - every `// TEMP START` / `// TEMP END` block removed (search the
      markers), leaving `Changed files: none` (and
      `Instrumentation removed: yes` when any block was added);
    - every throwaway script and uncited scratch file deleted (preserving any
      `Temp/` file cited under `Evidence`);
    - whenever any target was built with temporary instrumentation, rebuild it
      cleanly in-task under [`/compile`](../../compile/SKILL.md) `## Purpose`
      after removing all `// TEMP` blocks and before rerunning the reproducer
      below;
    - whenever a reproducing signal exists (for either a standalone diagnosis or
      a keyed diagnosis row), it still goes red — rerun a harness signal only
      when a build changed since its last red run, rerun any other runnable
      signal, and recheck an inspection or capture. If that rerun no longer
      reproduces the failure, do not mark the cause or key proven; report the
      failed rerun, return `BLOCKED` on a standalone diagnosis, or mark the key
      `BLOCKED` on a diagnosis row and continue any remaining keys.

    Done when cleanup and any clean rebuild are verified and any reproducer
    check either stayed red or reported its failed rerun.
18. Fill `Proposed acceptance check` in [`../SKILL.md`](../SKILL.md)
    `## Handoff` when it applies. Done when filled or skipped.
19. When no check can exercise the real failure pattern at its call site, report
    that missing verification seam as a residual instead of proposing
    architecture work to create one. Done when that residual is reported.
20. For a Review and resolve correctness diagnosis-row dispatch only (skip on
    all other dispatches), assess the wrap-up options under
    [`change-workflow.md`](../../../references/change-workflow.md) Review and
    resolve correctness and fill `Wrap-up options` per
    [`../SKILL.md`](../SKILL.md) `## Handoff`. Done when that assessment is
    recorded or skipped as not applicable.
21. Return the handoff form in [`../SKILL.md`](../SKILL.md). Done when that
    handoff form is returned.

## Rules

- The signal-source skills own their own timeouts and run duration; do not
  invent a speed budget for them.
- Do not add unit tests.
