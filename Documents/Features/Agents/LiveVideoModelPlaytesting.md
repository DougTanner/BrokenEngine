# Live Video-Stream Model Playtesting

Revisit When: Antigravity CLI (`agy`) or Codex CLI (`codex`) exposes a
real-time video-stream or live computer-use model that an agent session can
invoke programmatically (via subagent, CLI, or bridgeable headless session) to
watch a live game window and send real-time input, or when interactive
real-time playtesting is wanted for a player-controlled Broken Engine game
project.

## Context

Interactive playtesting with a real-time video-streaming ("live") model could
complement turn-based harness automation by watching rendered frames at
interactive rates and sending continuous player-equivalent input. A December
2026 baseline check showed that neither `agy` nor `codex` exposes such a
model programmatically today:

- **OpenAI / Codex CLI.** OpenAI's real-time desktop video agent (`Skydive`)
  and full-duplex video model (`GPT-Live-1.2`) exist only as desktop-app
  features with no public CLI or API endpoint. In that December 2026 check,
  local `codex-cli` exposed only turn-based reasoning models: `gpt-6.3-astra`
  listed `text,image,audio` rather than live video, `codex exec` accepted only
  static `-i`/`--image` files, and `realtime_frames_local` was an
  `under development` disabled feature flag. `.agents/scripts/Invoke-Codex.ps1`
  (the Codex bridge) runs headless text-only `codex exec` using the model and
  effort pairs owned by `$presets` and returns a single text output file.
- **Google / Antigravity CLI.** Google's real-time video-streaming models
  (`Gemini Live 1` and `Gemini Live Duplex 1`) are exposed through the Gemini
  Live WebSocket/WebRTC API and Google AI Studio screen-sharing, not as
  Antigravity CLI (`agy`) subagent models, which expose only turn-based
  reasoning models.
- **Engine and game baseline.** `BrokenEngineSandbox` is an engine tech demo
  with AI-driven fleets, no human player, and no win condition
  (`Projects/BrokenEngineSandbox/Source/AGENTS.md`). Agent launches
  (`--agent-port`) start minimized (`Engine/Source/Main.cpp`) — though the
  harness already exposes `window_state` (`{"minimized":false}`) to restore the
  window mid-session without activation
  (`.agents/skills/agent-harness/references/command-reference.md`) — and
  unconditionally suppress physical client input for the process lifetime
  (`PhysicalInputSuppressed()` in `Engine/Source/LaunchOptions.h`, except IME
  result characters; `Engine/Source/AGENTS.md`,
  `Engine/Source/Agent/AGENTS.md`), whereas a live video-stream agent needs a
  visible rendered window (or a frame-stream transport) and an interactive
  input path.

Because the prerequisite CLI/subagent capability does not exist yet and
`BrokenEngineSandbox` has no human-controlled gameplay loop, this investigation
is deferred until the trigger above fires.

## Design

When revisited, execute the investigation in five bounded steps before writing
any production integration:

1. **CLI, subagent, and bridge invocation surface.** Verify how Antigravity CLI
   (`agy`) and Codex CLI (`codex`) expose live video-stream sessions: session
   lifecycle, continuous frame streaming, interactive turn or stream timeouts,
   and quota/billing budgets. Decide whether extending
   `.agents/scripts/Invoke-Codex.ps1` (the Codex bridge) or creating a
   dedicated opt-in runner is cleaner, without altering existing text-review
   presets.
2. **Video feed transport.** Compare capturing a visible rendered client window
   against streaming rendered frames directly from the client or harness.
   Require a transport that delivers usable frame rates without hijacking the
   user's physical desktop, active foreground focus, or cursor.
3. **Input transport.** Compare OS-level mouse and keyboard input against
   low-latency synthetic input over `AgentCommandServer` and `AgentInput`.
   Account for `AgentCommandServer`'s single-in-flight command serialization,
   `AgentInput`'s frame-stepped synthetic script model, and the distinction in
   `--agent-port` behavior: the client launches minimized
   (`Engine/Source/Main.cpp`) but can already be restored mid-session without
   activation via `window_state` (`{"minimized":false}`;
   `.agents/skills/agent-harness/references/command-reference.md`), whereas
   physical-input suppression (`PhysicalInputSuppressed()` in
   `Engine/Source/LaunchOptions.h`, except IME result characters) is
   process-lifetime unconditional with no override today
   (`Engine/Source/AGENTS.md`, `Engine/Source/Input/AGENTS.md`,
   `Engine/Source/Agent/AGENTS.md`).
4. **Target game and evaluation.** Separate what live playtesting should
   evaluate on `BrokenEngineSandbox` (HUD, camera, map, and fleet-focus
   exploration) from a player-controlled Broken Engine game project (real
   gameplay loops, reaction latency, and non-deterministic client visual
   observation compared against deterministic server state).
5. **Safety, isolation, and cost controls.** Define window-scoped input
   containment, strict wall-clock and quota/credit caps, and opt-in invocation
   kept separate from standard Change Workflow verification.

## Critical files

- `.agents/scripts/Invoke-Codex.ps1` — Codex bridge headless `codex exec`
  launcher and its `$presets` model/effort table
- `.agents/references/codex-bridge.md` — Codex bridge invocation contract and
  host environment rules
- `.agents/skills/agent-harness/SKILL.md` — loopback client/server automation
  skill, launch lifecycle, and claim coordination
- `.agents/references/visual-verification.md` — human-in-the-loop visual
  sign-off workflow that live playtesting does not replace
- `Engine/Source/AGENTS.md` — startup options, single-instance mutex, window
  visibility, and minimized/suppressed-input rules for `--agent-port` launches
- `Engine/Source/Agent/AGENTS.md` — `AgentCommandServer` single-in-flight
  transport, `AgentInput` frame-stepped synthetic input, and harness
  non-unit-test rules
- `Projects/BrokenEngineSandbox/Source/AGENTS.md` — `BrokenEngineSandbox`
  scope as an AI-driven tech demo with no human player or win condition

## In scope

- Evaluating live video-stream model availability and programmatic invocation
  surfaces in Antigravity CLI (`agy`) and Codex CLI (`codex`)
- Comparing video feed transport (visible window capture vs direct frame
  stream) and input transport (window-scoped OS input vs `AgentCommandServer`
  and `AgentInput`)
- Running a bounded, opt-in prototype observation against `BrokenEngineSandbox`
  or a player-controlled Broken Engine game project
- Producing a written adopt-or-defer recommendation, or a decision-complete
  executable Plan under `Documents/Plans/` if adoption is chosen

## Out of scope

- Replacing deterministic `/agent-harness` verification (state queries, replay
  determinism, crash or startup checks)
- Replacing human visual sign-off under
  `.agents/references/visual-verification.md`
- Making live video-model playtesting a mandatory Change Workflow step or
  landing gate
- Adding backward-compatibility layers or legacy transport fallbacks
- Turning the agent harness into a scripted pass/fail unit-test runner
  (`Engine/Source/Agent/AGENTS.md`)

## Risk tier and invariants

Expected Change Workflow tier for a future implementation: Tier 2 (scoped
behavior) if confined to one subsystem (such as `.agents/` CLI/bridge tooling
alone or the engine harness alone), rising to Tier 3 if a change spans
independently owned subsystems (such as `.agents/` tooling and engine harness
transport together) or touches determinism/CRC, wire/protocol, serialization,
threading, or trust boundaries (`.agents/references/risk-tiers.md`).

Invariants any follow-up implementation must preserve:

- Simulation determinism and per-tick CRC stay untouched
  (`Documents/FloatingPointDeterminism.txt`); live playtesting observes client
  rendering and sends ordinary player-equivalent input only.
- Native single-instance mutex and `/agent-harness` lock/claim coordination
  stay respected (`Engine/Source/AGENTS.md`,
  `.agents/skills/agent-harness/SKILL.md`).
- The harness non-unit-test rule stays respected
  (`Engine/Source/Agent/AGENTS.md`): expose reusable interactive primitives
  rather than hardcoded pass/fail scenarios.
- No interference with the user's physical desktop, cursor, or other session
  worktrees.

## Acceptance criteria

- Verified live-model capability matrix for Antigravity CLI (`agy`) and Codex
  CLI (`codex`) covering model support, programmatic launch, streaming
  interface, latency, and quota cost.
- Selected video-feed and input-transport architecture with explicit window
  isolation, wall-clock timeout, and quota-cap controls.
- Recorded opt-in prototype observation against `BrokenEngineSandbox` or a
  player-controlled Broken Engine game project demonstrating live visual
  observation and interactive input without disturbing the user's desktop.
- Written adopt-or-defer decision, or a decision-complete executable Plan under
  `Documents/Plans/` if adoption is selected.

## Notes

- This document is a manual, deferred feature investigation under
  `Documents/Features/` (never scheduler-tracked). Its December 2026 baseline
  prevents future sessions from re-investigating already-settled
  non-availability before the revisit trigger fires.
- Project-specific gameplay goals for any player-controlled Broken Engine game
  project belong in that project's own documentation, not in this public
  repository.
