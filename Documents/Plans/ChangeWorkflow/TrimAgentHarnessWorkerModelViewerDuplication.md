<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T22:49:30.257Z","dependsOn":[],"tier":1} -->
# Trim ModelViewer Duplication in Agent Harness References

## Context

Two ModelViewer prose regions under `.agents/skills/agent-harness/references/`
duplicate mechanics already owned by their downstream reference or script:

1. In `.agents/skills/agent-harness/references/worker.md:42-48` (under
   `### Select the project`, step 3), the ModelViewer routing bullet routes a
   ModelViewer-only brief to `model-viewer.md` `## Capture` in place of steps
   3-46 (lines 42-44), directs a brief with both ModelViewer and game criteria
   to run that capture in addition to steps 3-46 strictly sequentially, and then
   repeats the underlying rationale: that the viewer binds `$AgentPort` in
   `../scripts/Invoke-ModelViewerCapture.ps1` with no harness lock, and shares
   the Sandbox client's native mutex so neither runs alongside the other (lines
   44-48). That rationale duplicates
   `.agents/skills/agent-harness/references/model-viewer.md:17-21`
   (`## Capture`), which already owns the no-harness-claim/lock policy, the
   `$AgentPort` binding, and the shared Sandbox client native mutex link to
   `Engine/Source/AGENTS.md#crash-reporting` requiring sequential execution.
   Originating gap: accepted Medium separable deferral (`PD001`) from Round 4
   progressive-disclosure review during Review and resolve correctness.
2. In `.agents/skills/agent-harness/references/model-viewer.md:3-9`, the
   opening paragraph repeats the full execution sequence of
   `../scripts/Invoke-ModelViewerCapture.ps1` (starting the Debug executable
   hidden in agent mode on `$AgentPort`, polling `status` until initial
   streaming finishes, optionally entering autonomous flight, capturing one or
   more PNGs over loopback JSON, and closing via `quit` with exact-PID
   fallback). That sequence is already owned by
   `.agents/skills/agent-harness/scripts/Invoke-ModelViewerCapture.ps1:1-4`.
   Originating gap: accepted Medium separable deferral (`PD002`) from Round 5
   progressive-disclosure review during Review and resolve correctness
   context wrap-up.

Under root `AGENTS.md` progressive disclosure, each fact lives once at its
owning layer and is referenced elsewhere.

## Design

Recommended design (author's recommendation; the claiming session may revise
it):

1. Trim `.agents/skills/agent-harness/references/worker.md:42-48` so the
   ModelViewer bullet retains only the existing link to `model-viewer.md`
   `## Capture` and the sequential scheduling instruction for briefs combining
   ModelViewer and game criteria, removing the duplicated `$AgentPort`,
   no-harness-lock, and native-mutex explanation on lines 45-48.
   Rationale: eliminates the progressive-disclosure duplication while keeping
   routing and sequential scheduling visible at step 3 and delegating the port,
   lock, and mutex rationale to `model-viewer.md:17-21`.
2. Trim `.agents/skills/agent-harness/references/model-viewer.md:3-9` so the
   opening paragraph retains only the scenario routing ("Read only for
   ModelViewer scenarios") and the script reference to
   `../scripts/Invoke-ModelViewerCapture.ps1` as owner of the launch, capture,
   and shutdown sequence, port, result codes, and timeouts, removing the
   repeated step-by-step sequence owned by `Invoke-ModelViewerCapture.ps1:1-4`.
   Rationale: eliminates the progressive-disclosure duplication while keeping
   scenario gating and script ownership intact.

Exposure:

- **Affinity / C++ / shaders / build**: none; Markdown instruction prose only.
- **Determinism / CRC / serialization / `.pack` / `kiVersion` / wire / replay /
  threading / allocation**: none.
- **Verification**: verify by diff reading plus `Invoke-StaticChecks.ps1`
  (`markdown-links`, `file-hygiene`, `line-length`, `model-names`) and
  `/progressive-disclosure-review`.

## Critical files

- `.agents/skills/agent-harness/references/worker.md` — `### Select the project`
  step 3 ModelViewer bullet (lines 42-48)
- `.agents/skills/agent-harness/references/model-viewer.md` — opening paragraph
  (lines 3-9; edited) and `## Capture` owning port, lock, and native-mutex
  policy (lines 17-21; read-only reference)
- `.agents/skills/agent-harness/scripts/Invoke-ModelViewerCapture.ps1` — header
  owning the launch, streaming wait, optional flight, capture, and shutdown
  sequence (lines 1-4; read-only reference)

## In scope

- Removing the duplicated port, harness-lock, and native-mutex explanation from
  the step 3 ModelViewer bullet in
  `.agents/skills/agent-harness/references/worker.md:42-48` while keeping the
  existing link to `model-viewer.md` `## Capture` and the sequential scheduling
  instruction.
- Removing the repeated launch, streaming wait, optional flight, capture, and
  shutdown sequence from the opening paragraph in
  `.agents/skills/agent-harness/references/model-viewer.md:3-9` while keeping
  the scenario routing and reference to
  `../scripts/Invoke-ModelViewerCapture.ps1`.

## Out of scope

- Editing any other section of
  `.agents/skills/agent-harness/references/model-viewer.md` (including host
  timeout and background recovery under `## Capture` lines 58-61),
  `.agents/skills/agent-harness/scripts/Invoke-ModelViewerCapture.ps1`, or any
  other `agent-harness` reference or script.
- Changing any agent behavior, scheduling rule, port, lock, or mutex policy.
- Rewriting unrelated steps in
  `.agents/skills/agent-harness/references/worker.md`.

## Risk triggers and invariants

- **Change Workflow Tier 1 trigger:** Mechanical documentation edit removing
  duplicated prose in two instruction reference files with net text removed and
  no change to agent behavior (`.agents/references/risk-tiers.md`).
- **Behavioral invariance:** Step 3 in `worker.md` must still route
  ModelViewer-only briefs to `model-viewer.md` `## Capture` in place of steps
  3-46 and still direct combined ModelViewer-and-game briefs to run that
  capture and steps 3-46 strictly sequentially; `model-viewer.md` lines 3-9
  must still gate reads to ModelViewer scenarios and point to
  `../scripts/Invoke-ModelViewerCapture.ps1`.
- **Prose and link hygiene:** Rewrap only the edited paragraphs at ~80 columns
  and preserve valid relative Markdown links.

## Acceptance criteria

1. `.agents/skills/agent-harness/references/worker.md:42-48` no longer repeats
   the `$AgentPort`, no-harness-lock, or shared native-mutex explanation owned
   by `.agents/skills/agent-harness/references/model-viewer.md:17-21`, while
   retaining the link to `model-viewer.md` `## Capture` and the instruction to
   run combined ModelViewer and game criteria strictly sequentially.
2. `.agents/skills/agent-harness/references/model-viewer.md:3-9` no longer
   repeats the launch, streaming wait, optional flight, capture, and shutdown
   sequence owned by
   `.agents/skills/agent-harness/scripts/Invoke-ModelViewerCapture.ps1:1-4`,
   while retaining the scenario routing and script reference.
3. `Invoke-StaticChecks.ps1` and `/progressive-disclosure-review` pass with
   zero findings on the changed regions.

## Notes

- No `dependsOn` edge is needed; the edits are self-contained inside
  `.agents/skills/agent-harness/references/worker.md` and
  `.agents/skills/agent-harness/references/model-viewer.md:3-9`.
