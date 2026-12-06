<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T20:38:26.878Z","dependsOn":[],"tier":2} -->
# Fix: harness launch and ModelViewer mutex refusals misreport the blocker, settled results, and the log

## Context

`.agents/skills/agent-harness/scripts/Invoke-HarnessLaunch.ps1` refuses a role
launch, starting nothing, when a game's single-instance mutex exists
(`Test-AgentNamedMutexExists` in `.agents/scripts/AgentScriptCommon.psm1`):
`launch.<role>-running` for the role's own game name, and, on the first server
launch only (`-ClientGameName` supplied), `launch.client-running` for the
client game or ModelViewer mutex. `Invoke-ModelViewerCapture.ps1` refuses with
`capture.mutex-held` for the ModelViewer mutex. Four reporting and validation
gaps, each found by code review:

1. Empty `-ClientGameName` on a client. Parameter validation throws
   `-ClientGameName applies to the server role only.` only when
   `$Role -cne 'server' -and $ClientGameName`, so an explicit empty string on
   a client role passes (a read-only probe returned bound `True`, guard
   `False`). The value is unused for clients, so this is harmless today, but
   the launch contract is that a client supplying the parameter is an
   `internal.error`.
2. Wrong role in the refusal report. `.agents/skills/agent-harness/references/launch.md`
   `## Launch` returns `BLOCKED` with one `Residuals` row "naming the refused
   role and game name". A first server launch that returns
   `launch.client-running` still carries `role` `server` in its result (the
   result's `role` is the `-Role` argument), while its `message` names the
   client or ModelViewer mutex, so a runner reading `role` names the server.
3. Settled results overwritten on a refused relaunch. The same paragraph marks
   every criterion `BLOCKED`. A relaunch under worker steps 25-26 can be
   refused after an earlier criterion already recorded `FAIL`; marking it
   `BLOCKED` drops that observed failure, and `.agents/skills/agent-harness/SKILL.md`
   `## Handoff` makes any `FAIL` the run's `Status` `NEEDS_ACTION`. Pre-existing:
   at baseline `d2d7902ff23735ca1cbc7a22a6ad7bc5f5322f2f`, launch.md likewise
   marked every criterion `BLOCKED` on a relaunch's `launch.server-running`.
4. Refused capture log claim. `.agents/skills/agent-harness/references/model-viewer.md`
   `## Capture` has the runner search the result's `logFile` for
   `DEBUG_BREAK at`, stating "this run opened that log". On
   `capture.mutex-held` the script has already set `logFile` (before the mutex
   probe) but returns before starting the viewer, so no log was opened by
   this run.

Originating gap: Change Workflow Review and resolve correctness, round 4
coherence, skill-validation, and adversarial reviews of the harness-claim
live-owner change, deferred at its wrap-up. Gaps 1, 2, and 4 sit in code and
prose that change added, outside its accepted fixes; gap 3 is pre-existing.

## Design

The author recommends:

1. Gap 1: in `Invoke-HarnessLaunch.ps1`'s parameter validation, test whether
   `-ClientGameName` was bound (`$PSBoundParameters.ContainsKey`) on a client
   role rather than its value.
2. Gap 2: launch.md's refusal paragraph takes the blocking role from the
   refusal `code` (`launch.client-running` is the client, `launch.<role>-running`
   that role) and the game or mutex name from the `message`, not from the
   result's `role`.
3. Gap 3: the same paragraph keeps every criterion result and finding already
   settled, marks `BLOCKED` only the criteria the refusal prevents, and takes
   `Status` from SKILL.md `## Handoff`, so a pre-launch refusal with nothing
   settled still returns `BLOCKED`.
4. Gap 4: model-viewer.md's log bullet searches `logFile` only when the
   viewer started (non-null `pid`), as worker step 42 conditions its log
   search on this run having opened the log.

## Critical files

- `.agents/skills/agent-harness/scripts/Invoke-HarnessLaunch.ps1`
- `.agents/skills/agent-harness/references/launch.md`
- `.agents/skills/agent-harness/references/model-viewer.md`

## In scope

- `Invoke-HarnessLaunch.ps1`: the `-ClientGameName` role check in parameter
  validation.
- launch.md `## Launch`: the paragraph after the refusal release call.
- model-viewer.md `## Capture`: the `DEBUG_BREAK at` log-search bullet.

## Out of scope

- The mutex probes, their timing, and every refusal and result code.
- `Invoke-ModelViewerCapture.ps1` and `Invoke-HarnessRelease.ps1`.
- worker.md, including step 42.

## Risk tier and invariants

Tier 2, trigger: one subsystem's tool behavior (harness launch validation and
refusal reporting); no determinism, wire, serialization, threading, or
trust-boundary surface.

Invariants: a refusal starts nothing and adds no `HARNESS-F` finding; a
pre-launch refusal still returns `BLOCKED`; an observed `FAIL` is never
replaced by `BLOCKED`.

## Acceptance criteria

- `Invoke-HarnessLaunch.ps1 -Role client -ClientGameName ''` fails with
  `internal.error`.
- A first server launch refused with `launch.client-running` is reported with
  a `Residuals` row naming the client role and the blocking game or mutex.
- A refused relaunch after a criterion recorded `FAIL` keeps that `FAIL` and
  returns `NEEDS_ACTION`.
- model-viewer.md directs no log search for a `capture.mutex-held` result.
- Live verification setup: the supplied evidence records none (found by code
  review and a read-only parameter-binding probe).
