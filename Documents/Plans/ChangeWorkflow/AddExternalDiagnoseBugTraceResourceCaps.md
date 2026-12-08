<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:37:49.301Z","dependsOn":[],"tier":2} -->
# Add Trace-Capture Size Cap and Single-Reader Rules to /external-diagnose-bug

## Context

`.agents/skills/external-diagnose-bug/references/worker.md:158-162` (`## Rules`)
currently contains only two rules (signal-source timeout ownership and no unit
tests) and no host resource-safety guardrails for ad-hoc trace captures or
whole-trace analysis tools. Two severe host-exhaustion incidents occurred in the
same diagnosis session (2026-11-29,
`claude/381b336f-dbaa-4d7e-bf92-dcd8f41b18e1`):

1. **Uncapped trace capture filled the system drive**: an elevated Windows
   Performance Recorder (WPR) file-mode capture script ran without a size cap,
   wrote ~183 GB in nine minutes, and drove the system disk to 0 bytes free,
   requiring manual temp cleanup and two extra dispatches to rebuild the capture
   with a cap.
2. **Concurrent whole-trace readers exhausted host RAM**: the diagnosis worker
   launched five concurrent `xperf` passes over one 8 GB trace, consuming ~37 GB
   of private memory on a 32 GB host and freezing the user's machine until the
   user intervened and main redispatched with a one-reader-at-a-time rule.

## Design

The author recommends adding one concise resource-safety bullet to
`.agents/skills/external-diagnose-bug/references/worker.md` `## Rules`
(`:158-162`) stating that:

1. Every ad-hoc trace capture (such as WPR, `xperf`, or ETW) must check free
   disk space first and enforce a bounded capture size or memory ring buffer so
   it cannot exhaust disk space.
2. Heavy whole-trace readers (such as `xperf` or ETL parsers) must run
   sequentially, one process at a time, rather than in parallel over large
   traces.

Rationale: placing one tight rule in `worker.md` `## Rules` protects the user's
host from disk and RAM exhaustion during ad-hoc diagnostics without bloating
`SKILL.md` or duplicating rules owned by specialized profiling skills
(`/analyze-gpu-stall`, `/analyze-diagsession`).

## Critical files

- `.agents/skills/external-diagnose-bug/references/worker.md`

## In scope

- Adding the trace-capture size cap and single-reader serialization rule to
  `## Rules` in `.agents/skills/external-diagnose-bug/references/worker.md`.

## Out of scope

- Modifying `/analyze-gpu-stall`, `/analyze-diagsession`, or
  `external-diagnose-bug/SKILL.md`.
- Adding new wrapper scripts or changing C++ code.

## Risk tier and invariants

- **Tier 2** (instruction change under `.agents/skills/external-diagnose-bug/`
  that changes diagnosis worker behavior).
- Preserves progressive disclosure (worker-only rule stays in
  `references/worker.md`, not `SKILL.md`) and 80-column Markdown wrapping.

## Acceptance criteria

- `.agents/skills/external-diagnose-bug/references/worker.md` `## Rules`
  requires bounded size or memory ring buffers (with a free-disk-space check)
  for ad-hoc trace captures and sequential, one-at-a-time execution for heavy
  whole-trace readers.
- The static-checks runner, invoked per `.agents/references/change-workflow.md`
  (Run targeted pre-review checks), passes every triggered row (including
  `validate-skill` and `line-length`).

## Notes

- Keep the rule concise and action-oriented per root `AGENTS.md`
  `Instruction changes`.
