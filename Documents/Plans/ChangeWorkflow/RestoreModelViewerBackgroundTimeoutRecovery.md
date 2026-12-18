<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T23:33:31.777Z","dependsOn":[],"tier":2} -->
# Restore Completed-Background Recovery in ModelViewer Capture Reference

## Context

In `.agents/skills/agent-harness/references/model-viewer.md:58-61` (under
`## Capture`), the host timeout and background-execution recovery bullet
currently reads:

- On host timeout, re-invoke in the foreground with a new stamped app-data path
  (reusing the old one fails as `internal.error`).
- If backgrounded by the host, wait in-turn without stopping it (stopping leaks
  the viewer); polled still-running calls (such as Codex `exec_command`) stay
  in-turn.

That wording omitted the completed-background-call exception that previously
lived at baseline commit `21e35c705852328ea3d0bb5c7a97993c30cbca78`
(`.agents/skills/agent-harness/references/model-viewer.md:48-55`): if the host
moved the call to the background and that task has already exited, the agent
must use its exit code and JSON and must not re-invoke (only waiting in-turn
when the backgrounded task is still running). Without that exception, the
unconditional host-timeout retry wording can cause an agent to re-invoke a
capture that already completed in the background and discard its result.

Originating gap: accepted Medium separable deferral (`COH001`) from Round 5
coherence review during Review and resolve correctness context wrap-up.

## Design

Recommended design (author's recommendation; the claiming session may revise
it):

1. Update `.agents/skills/agent-harness/references/model-viewer.md:58-61` to
   explicitly distinguish all four host outcomes concisely:
   - True host timeout without a completed background result: re-invoke in the
     foreground with a new stamped app-data path (reusing the old one fails as
     `internal.error`).
   - Host moved the call to the background and it already exited: use its exit
     code and JSON without re-invoking.
   - Host moved the call to the background and it is still running: wait
     in-turn for it to exit and use its result without stopping it (stopping
     leaks the viewer).
   - Host hands a still-running call back to be polled (such as Codex
     `exec_command`): keep polling in-turn.
   Rationale: prevents duplicate ModelViewer captures and discarded results
   when a host-backgrounded invocation completes before the agent inspects it,
   while keeping the bullet compact and faithful to the original contract.

Exposure:

- **Affinity / C++ / shaders / build**: none; Markdown instruction prose only.
- **Determinism / CRC / serialization / `.pack` / `kiVersion` / wire / replay /
  threading / allocation**: none.
- **Verification**: verify by diff reading plus `Invoke-StaticChecks.ps1`
  (`markdown-links`, `file-hygiene`, `line-length`, `model-names`),
  `/coherence-review`, and `/progressive-disclosure-review`.

## Critical files

- `.agents/skills/agent-harness/references/model-viewer.md` — `## Capture` host
  timeout and background recovery bullet (lines 58-61)

## In scope

- Restoring the completed-background-call exception (use the exited
  backgrounded task's exit code and JSON without re-invoking) in
  `.agents/skills/agent-harness/references/model-viewer.md:58-61` while keeping
  the timeout retry, still-running background wait (never stop), and polled
  in-turn call rules intact.

## Out of scope

- Editing other sections of
  `.agents/skills/agent-harness/references/model-viewer.md` (including the
  opening paragraph on lines 3-9),
  `.agents/skills/agent-harness/references/worker.md`, or
  `.agents/skills/agent-harness/scripts/Invoke-ModelViewerCapture.ps1`.
- Changing script timeout values, app-data uniqueness checks, or exit codes in
  `Invoke-ModelViewerCapture.ps1`.

## Risk triggers and invariants

- **Change Workflow Tier 2 trigger:** Modifies an agent instruction file under
  `.agents/` covered by root `AGENTS.md` `Instruction changes` in a way that
  changes agent behavior (restoring the exited-background-task branch that
  prevents re-invocation) and adds net text
  (`.agents/references/risk-tiers.md`).
- **Recovery contract invariants:** Every host timeout/background outcome must
  be unambiguous: (1) exited host-backgrounded call reuses its exit code and
  JSON with no re-invocation; (2) still-running host-backgrounded call waits
  in-turn and is never stopped; (3) polled still-running call keeps polling
  in-turn; (4) true host timeout re-invokes in the foreground with a fresh
  stamped app-data path.
- **Prose and link hygiene:** Rewrap only the edited bullet at ~80 columns and
  preserve valid relative Markdown links and progressive disclosure.

## Acceptance criteria

1. `.agents/skills/agent-harness/references/model-viewer.md:58-61` explicitly
   directs agents to use the exit code and JSON of an exited host-backgrounded
   call without re-invoking, while preserving the still-running background wait
   (never stopping), polled in-turn call rule, and fresh-path foreground retry
   on true host timeout.
2. `Invoke-StaticChecks.ps1`, `/coherence-review`, and
   `/progressive-disclosure-review` pass with zero findings on the changed
   region.

## Notes

- No `dependsOn` edge is needed; this edit touches only
  `.agents/skills/agent-harness/references/model-viewer.md:58-61` and is
  independent of opening-paragraph trimming in the same file.
