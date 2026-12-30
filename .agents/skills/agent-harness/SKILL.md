---
name: agent-harness
description: >-
  Drive the Broken Engine client/server for automated verification. Use for the
  harness checks an execution card holds or an accepted review finding names,
  replay determinism included, user requests to launch, drive, query, or
  screenshot the game or ModelViewer, or GPU frame or RenderDoc capture analysis
  (visual/rendering verification uses visual-verification.md).
allowed-tools: [PowerShell]
---

# Agent Interaction Harness

## Purpose

Drive the local headless server and rendered client through loopback,
length-prefixed JSON, and capture ModelViewer screenshots without showing the
viewer.

## When to use

- An `/agent-harness` check, replay determinism included, that the execution
  card holds or an accepted review finding names as its remedy, each only as the
  harness rules of [`execution-card.md`](../../references/execution-card.md)
  `## Template` allow (visual/rendering verification uses
  [`visual-verification.md`](../../references/visual-verification.md)).
- The user asks to launch, drive, query, or screenshot the game or ModelViewer.
- A request for GPU frame capture or RenderDoc capture analysis.
- Any user request to launch the game for their own play or testing: always,
  with no further prompting, run the
  [`launch.md`](references/launch.md#normal-launch) `## Normal launch` recipe
  for the requested game project in place of the worker steps, apart from the
  worker steps it cites, leave both processes running for the user, and return
  `Criterion results: 0/0 passed` with the launch command and both PIDs as
  `Decisive checks` rows. Those PIDs show only what was running at launch:
  before a later step that needs those executables closed (a build, a harness
  run, landing), never assume they are still open or ask the user to close them
  first; run that step, and ask only when `/compile` reports one still live. A
  harness claim waits until no game client, server, or ModelViewer is open, and
  a ModelViewer capture until no client or ModelViewer is; when dispatching
  either, tell the user once that it starts when those close.
- After the dispatching session stops a harness worker before its handoff
  arrives: its next harness dispatch is a release-only recovery run; while
  another harness worker of this session is still running, send it only after
  that worker returns. The run returns `Criterion results: 0/0 passed` with the
  release result, or why nothing was recovered, as a `Decisive checks` row.
  Never probe the stopped worker's processes or read its `Temp/` scratch files
  from the dispatching session.

## Inputs

Require the latest `/compile` result for the game project the scenario targets,
which the brief names when that `/compile` built several; the claim reads that
project's data directory from the build's own record. That result must also
include the server executable, and the client executable unless the scenario
launches only the server, for the requested configuration; request that build by
stating the agent-harness scenario trigger in
[`/compile`](../compile/SKILL.md) `## Inputs`.
A ModelViewer scenario instead requires the latest `/compile` ModelViewer Debug
result and no game project build.
A release-only recovery (`## When to use`) needs no `/compile` result; its
brief names the stopped dispatch's game and configuration instead.
Every game-project scenario requests the `Debug` build. Request `Profile` or
`Release` only when an acceptance criterion needs that configuration's own
behavior. A CPU timing criterion needs `Profile` on every side it measures:
both sides of a comparison, and a single-condition measurement. A `Profile` or
`Release` scenario cannot use anything a command reference limits to
Debug or to `kbDebugInput` builds, or run a replay determinism check
([`replay.md`](references/replay.md)). The brief may state a wall-clock budget
for the run; a run whose brief states none has no budget.

A harness run dispatched on its own runs in the delegated execution context of
[`../../references/subagent-reporting.md`](../../references/subagent-reporting.md)
`## Delegated execution context` as one `runner`. Its brief supplies the
scenario as a numbered sequence of steps in execution order. Each step names
one action (launch, setup, command, UI input, query, screenshot, or wait) or,
by name only, one recipe this skill's references own (replay determinism check,
ModelViewer capture); the brief never restates a recipe. A step that observes
something names the evidence to record (query result fields, log selector,
screenshot path), and each such record comes back as one `Decisive checks`
row; where the step settles a criterion, it also names the criterion ID and the
expected observation. A step may branch: it states a condition on its own
recorded observation and, for each outcome, the number of the step to run next
or that the run ends. A brief may supply its step sequence by citing the
execution card's file path plus `## Execution card`; `runner` reads only the
card's `/agent-harness` checks that do not interleave file edits with builds
(excluding edit-interleaved checks routed to `implementer` per
[`/compile`](../compile/SKILL.md) `## Purpose`) and runs them — only those whose
criterion IDs the brief adds, when it adds any — in card order using each
check's non-numeric criterion ID and 4-part shape from
[`../../references/execution-card.md`](../../references/execution-card.md).
The launch for the user and a release-only recovery (`## When to use`) take no
step sequence.

## Handoff

Evaluate each criterion as `PASS`, `FAIL`, or `BLOCKED` from exact
command/query/scene/UI/screenshot/log evidence, and treat a setup limitation as
a blocked check. Give each observed criterion failure and process-check failure
a stable `HARNESS-F-###` ID and report it exactly once as a `Critical` row in
the shared `Findings` field. Process-check findings can come from launch, a
poll, a transport-failure check, or release entry; record the role, report path,
exception headline, exit code, and retained evidence path in that finding. Do
not repeat those values in criterion rows, `Evidence`, or `Residuals`. Criterion
rows cite the finding ID instead. `FAIL` the criterion that was live when a
process-check failure was observed. A criterion whose endpoint crashed before it
could be exercised is `BLOCKED` and may cite that same process finding; do not
silently retry it. A process finding observed outside any criterion, such as at
release entry, still fails the run. Do not diagnose or edit a failure in this
role; return reproducing commands and evidence to the main agent for the
`/resolve-findings` decision and affected-check retest.

Captures stay on disk. Retain the `screenshot` result `{path, width, height}` as
evidence; an exception row cites the `Decisive checks` row or report selector
that records the settling observation. Loading an image into context is a
deliberate act for a check that genuinely needs pixels, and the report names
which check and why.

If a required command, parameter, result field, query, or input primitive is
missing, return that criterion `BLOCKED`. Name the missing capability and the
narrowest harness extension that would expose it. The main agent decides
whether the authorized change includes that extension or whether user
authority/criterion revision is required; when the blocked criterion belongs to
a claimed Plan and the values it needs appear only in rendered pixels, that
decision follows the screenshot-only deferral rule in
[`../next-plan/references/claim-exceptions.md`](../next-plan/references/claim-exceptions.md)
`## Pixel-evidence deferral`, which defers the
Plan rather than waiving the criterion. Never fake state with pixel guessing,
log scraping, or seeding: seeding commands set preconditions only, and the
state a criterion observes must come from the code path under test. Never
create an out-of-scope runtime edit, waive the gate with a follow-up plan, or
silently skip the criterion.

Return the shared handoff form in
[`../../references/subagent-handoff.md`](../../references/subagent-handoff.md)
`## Handoffs`, extended with the rows below and nothing else. Raw JSON payloads,
owner IDs/heartbeat timestamps (outside `claim.owner-unverifiable` /
`claim.own-session-stranded` in `Residuals`), fixture parameters, and per-step
telemetry stay in `Temp/AgentHarnessEnvelopes/harness-<UTC>-<pid>.md`, not
inline:

- `Criterion results` — `<passed>/<total> passed` count line followed only by
  `FAIL` and `BLOCKED` exception rows citing their settling row or path plus
  selector without restating it (a criterion passes only when its runtime check
  passes):

  ```text
  Criterion results: <passed>/<total> passed
  <criterion ID> — FAIL | BLOCKED — <path-plus-selector | Decisive checks row | Residuals row | HARNESS-F-###>
  ```

- `Decisive checks` — concise claim status (`status`, `code`, `project`,
  `gameDataDirectory`, non-default `-Configuration`), concise release status
  (`status`, `code`, `processCheckNote`), brief-named observing step
  verdicts/values, expected `crash_report_harness_rig` and step-25 quit
  outcomes, attempt-cap rows, Normal launch command and PIDs, and release-only
  recovery outcomes.
- `Findings` — one `HARNESS-F-###` `Critical` row per observed criterion or
  process-check failure:

  ```text
  HARNESS-F-### Critical report-path:selector — observed criterion or process-check failure — evidence
  ```

- `Evidence` — one row per populated `##` section of
  `Temp/AgentHarnessEnvelopes/harness-<UTC>-<pid>.md`, screenshot
  `{path, width, height}` entries, `DEBUG_BREAK at` log-match rows, and any
  uncleaned derived data copy path.
- `Changed files` and `Build required` — `none`.
- `Residuals` — `none`, or only the inline exceptions below and in
  `references/worker.md`, `references/launch.md`, and
  `references/model-viewer.md`: missing capability/environment, exhausted run
  budget, multi-game choice, claim/release/recovery blocks or failures, launch
  refusals, live-daemon `BLOCKED`, capture blocks, and the routing, takeover,
  and data-mode residuals below.

A `shared-data.changed` or `shared-data.record-missing` residual from the claim
or a launch routes `/compile` for the named target, a
`claim.data-directory-mismatch` residual routes `/compile` of both the Server
and the Client target in one data mode, a ModelViewer
`capture.executable-missing` residual routes `/compile` ModelViewer Debug, and,
once its release returned exit `0`, a launch refusal naming an open game or
ModelViewer routes a new harness dispatch for the unsettled criteria, each with
no user stop. The `/compile` for a `shared-data.*` residual resolves the data
mode again
([`../compile/references/runtime-data-mode.md`](../compile/references/runtime-data-mode.md)
`## Mode selection`) and may resolve Local, whose data the Shared data
comparison does not check. A new harness dispatch, its claim and launch, is the
test of whether the refusal cleared. No comparison is made across data modes. A
change whose slices edit a data input of the game project the harness runs
builds Local (the `inputs-differ` outcome in `runtime-data-mode.md`
`## Mode selection`), so its pre-change baseline run is taken Local before the
first slice through that section's untracked temporary file. When a pre-change
baseline run's data mode still differs from the one in the `/p:DataBuildMode`
`Decisive checks` row of the build it is compared against (the build of the
change's slices, or the `/compile` for a `shared-data.*` residual), then before
the first slice that run is taken again in that build's mode through the same
section; after it, the comparison is not run and is reported as a residual
naming the data-mode mismatch. A `claim.owner-unverifiable` or
`claim.own-session-stranded` the worker ended `BLOCKED` is a user stop: main
tells the user which session holds the lock, from the worker's `Residuals`
row, and asks whether to take it over, never redispatching on its own; a yes
goes into the next brief as the `currentOwner.owner` token from that row
unchanged (never read afresh) for worker step 5's `-TakeoverOwner`.

Any `FAIL` or out-of-criterion process finding makes the shared `Status`
`NEEDS_ACTION`, including a run that also has blocked criteria. Otherwise, any
blocked prerequisite, capability, or environment, or an exhausted run budget
or attempt cap, makes it `BLOCKED`; when every criterion passes, it is
`PASS`.
A failed or blocked in-scope criterion remains incomplete until the
capability/environment is supplied, the run is repeated, or the user
explicitly revises acceptance.

When an inbound workflow requirement has a worker run this skill inside that
worker's own task, rather than as a separate dispatch, as evidence for that
task, the decisive field is the `Criterion results` count line, under the
run-as-evidence rule in
[`subagent-handoff.md`](../../references/subagent-handoff.md) `## Handoffs`.

## References

- [`references/worker.md`](references/worker.md) — private: read it only if you
  are the session executing this skill. The harness steps and rules the
  dispatched worker runs.
- [`references/model-viewer.md`](references/model-viewer.md) — private: read it
  only if you are the session executing this skill. The ModelViewer capture
  recipe a ModelViewer scenario runs.
