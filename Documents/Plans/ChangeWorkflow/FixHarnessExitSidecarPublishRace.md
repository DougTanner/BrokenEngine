<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T23:57:51.839Z","dependsOn":[]} -->
# Fix Harness Exit-Sidecar Publish Race

## Context

During a post-quit harness check, `Invoke-AgentHarnessProcessCheck.ps1 -Action
Check` reported `check.unexpected-exit` with `exitCode: null` (`unknown`) and
`reportPath: null` after a launched client process exited cleanly (`Exit main
loop`, normal teardown, exit code `0`). Inspection of the run's evidence
directory showed the sidecar file `client-<pid>-exit.json` still held the
bind-time snapshot (`bound: true`, `exitCode: null`, `exitedUtc: null`), while
`client-<pid>-exit.json.tmp` sat beside it containing the completed exit record
(`bound: true`, `exitCode: 0`, and a non-null `exitedUtc`).

Observed code path and unconfirmed cause:

- `Write-ExitSidecar` in
  `.agents/skills/agent-harness/scripts/Invoke-AgentHarnessProcessCheck.ps1:255-262`
  writes JSON to `$Path.tmp` and calls `[IO.File]::Move($temporaryPath, $Path,
  $true)` once with no retry.
- Concurrent readers open `$sidecarPath` with `[IO.File]::ReadAllText(...)`:
  `Read-ExitSidecar` in
  `.agents/skills/agent-harness/scripts/Invoke-AgentHarnessProcessCheck.ps1:230-244`
  performs a single read per call, polled every `$PollIntervalMilliseconds` by
  `Get-RegisteredExitCode` (`Invoke-AgentHarnessProcessCheck.ps1:267-279`),
  while `Wait-ExitSidecar` in
  `.agents/skills/agent-harness/scripts/Invoke-HarnessLaunch.ps1:79-106` polls
  every `$ExitSidecarPollMilliseconds`.
- The `Watch` branch (`Invoke-AgentHarnessProcessCheck.ps1:425-473`) catches
  and discards all exceptions around the final `Write-ExitSidecar` call at line
  468 (lines 470-472) and exits `0`. Because the exception was discarded, the
  retained files prove that the final record was written to `.tmp` and never
  published, but do not yet confirm whether a concurrent reader handle on
  Windows `MoveFileExW` / `File.Move` replacement, an external transient
  handle, or another publish failure caused the exception.
- Once publication fails and strands `$Path.tmp` on disk,
  `Get-RegisteredExitCode` (`Invoke-AgentHarnessProcessCheck.ps1:267-279`)
  starts its own `$ExitCodeWaitSeconds` deadline independently of `Watch`,
  polls the stale sidecar until timeout, and returns `$null`. `Check`
  (lines 367-375) then clears the role's registration, so a late publish cannot
  be recovered by a subsequent `Check`.

## Design

This Plan uses an investigation portion (`Documents/Plans/AGENTS.md`
`## Plan files`):

1. Confirm the root cause first via `/external-diagnose-bug` before selecting
   the fix mechanism. Verify why `Write-ExitSidecar` fails to publish
   `$Path.tmp` to `$Path` during `Watch` teardown, including checking Windows
   `[IO.File]::Move(..., $true)` semantics when a concurrent reader holds the
   destination open (opening with `FileShare.Delete` alone may not allow
   `MoveFileExW` replacement of an open destination on Windows).
2. Make the smallest fix inside the `## In scope` exit-sidecar publication,
   reading, wait, and `Watch` region that eliminates the confirmed failure
   without losing publication or stranding `*-exit.json.tmp`. If diagnosis
   proves the fix requires changes outside `## In scope`, surface that finding
   for re-planning instead of widening scope.
3. Enforce the supported end-to-end timing bound measured from the child's
   actual exit time (captured independently of sidecar `exitedUtc`, which is
   assigned only after `Watch` wakes and reads the exit code) through `Watch`
   wakeup, `GetExitCodeProcess`, handle close, sidecar publication (including
   any recovery), and reader observation:
   - For a `Check` already waiting on publication (entering
     `Get-RegisteredExitCode` while the final record is still unpublished),
     polling every `$PollIntervalMilliseconds` must observe `exitCode: 0`
     strictly within `$ExitCodeWaitSeconds` from child exit before `Check`
     times out and clears the role's registration. A separate delayed `Check`
     that starts after publication has completed and after
     `$ExitCodeWaitSeconds` has elapsed since child exit reads `exitCode: 0`
     immediately.
   - For standalone `Wait-ExitSidecar` in `Invoke-HarnessLaunch.ps1` with no
     concurrent `Check`, polling every `$ExitSidecarPollMilliseconds` must not
     return before final publication and must complete strictly within
     `$ExitSidecarWaitSeconds` from child exit, leaving the matching final
     sidecar (`exitCode: 0`) with no leftover `*-exit.json.tmp`.
4. Add a focused PowerShell regression test (per root `AGENTS.md`, Change
   Workflow scripts have specified behavior and get tests) that reproduces the
   diagnosis-confirmed publication failure trigger — synchronizing the final
   publication attempt when that trigger is contention — so it fails on the
   unfixed implementation, covering three cases:
   - Waiting `Check`: capture the child's actual exit time independently (not
     from sidecar `exitedUtc`, which omits `Watch` wakeup), ensure `Check`
     enters its wait while the final record is still unpublished, and verify
     `findings[].exitCode` is `0` strictly within `$ExitCodeWaitSeconds`
     measured from that independently captured child exit time, with no
     leftover `*-exit.json.tmp`.
   - Separate delayed `Check`: start `Check` after publication has completed
     and after `$ExitCodeWaitSeconds` has elapsed since child exit, and verify
     it reads `exitCode: 0` immediately.
   - Unconditional launcher-only case (no concurrent `Check`, whether or not
     `Wait-ExitSidecar` is edited): reproduce the confirmed trigger, verify
     `Wait-ExitSidecar` does not return before final publication, completes
     strictly within `$ExitSidecarWaitSeconds` measured from the independently
     captured child exit time, and leaves the matching final sidecar
     (`exitCode: 0`) with no leftover `*-exit.json.tmp`.

## Critical files

- `.agents/skills/agent-harness/scripts/Invoke-AgentHarnessProcessCheck.ps1`
- `.agents/skills/agent-harness/scripts/Invoke-HarnessLaunch.ps1`

## In scope

- Root-cause investigation via `/external-diagnose-bug` of the failed
  exit-sidecar publication and stranded `*-exit.json.tmp` file.
- The exit-sidecar reading, publication, wait, and `Watch` path in
  `.agents/skills/agent-harness/scripts/Invoke-AgentHarnessProcessCheck.ps1`
  (`Read-ExitSidecar`, `Write-ExitSidecar`, `Get-RegisteredExitCode`, and the
  `Watch` branch) and `Wait-ExitSidecar` in
  `.agents/skills/agent-harness/scripts/Invoke-HarnessLaunch.ps1`.
- Adding a focused PowerShell regression test reproducing the
  diagnosis-confirmed trigger (synchronizing the final publication attempt when
  that trigger is contention), covering the waiting `Check` case, the separate
  delayed `Check` case, and an unconditional launcher-only `Wait-ExitSidecar`
  case with no concurrent `Check`.

## Out of scope

- Changing the `broken-engine-harness-process-exit/v1` JSON schema, sidecar
  naming, process-identity checks, or crash-report candidate logic.
- Any C++ engine, game, or `AgentHarness` binary changes.
- Changing `Invoke-HarnessRelease.ps1`, `Wait-HarnessPing.ps1`, or
  `Wait-IslandSceneReady.ps1` unless required by a direct sidecar-reader
  contract.

## Risk and Invariants

- Change Workflow tier: Tier 2 (scoped behavior change to harness PowerShell
  scripts; no determinism/CRC, wire, serialization, build/bootstrap
  coordination, or trust-boundary exposure).
- Invariants:
  - Readers never observe a partially written sidecar (atomic publish
    semantics are preserved).
  - Process identity matching (`processId` plus `startTimeUtc`) and
    `schemaVersion` validation remain unchanged.
  - Supported end-to-end timing bound measured from the child's actual exit
    time (independently of sidecar `exitedUtc`, which omits `Watch` wakeup)
    through `Watch` wakeup, `GetExitCodeProcess`, handle close, sidecar
    publication recovery, and reader polling:
    - A waiting `Check` entering `Get-RegisteredExitCode` while the final
      record is still unpublished (`$PollIntervalMilliseconds` polling)
      observes `exitCode: 0` strictly within `$ExitCodeWaitSeconds` from child
      exit before `Check` clears the registration, with no leftover
      `*-exit.json.tmp`. A separate delayed `Check` starting after publication
      has completed and after `$ExitCodeWaitSeconds` has elapsed since child
      exit reads `exitCode: 0` immediately.
    - A standalone `Wait-ExitSidecar` in `Invoke-HarnessLaunch.ps1` with no
      concurrent `Check` (`$ExitSidecarPollMilliseconds` polling) does not
      return before final publication, completes strictly within
      `$ExitSidecarWaitSeconds` from child exit, and leaves the matching final
      sidecar (`exitCode: 0`) with no leftover `*-exit.json.tmp`.

## Acceptance criteria

- `/external-diagnose-bug` confirms the root cause of the failed exit-sidecar
  publication before the fix is applied, and the recorded symptom (a cleanly
  exiting process stranding `*-exit.json.tmp` while `Check` reports
  `exitCode: null` / `unknown`) no longer reproduces.
- A repeatable PowerShell regression test reproduces the diagnosis-confirmed
  publication failure trigger — synchronizing the final publication attempt when
  that trigger is contention — and is verified to fail on the unfixed
  implementation:
  - Waiting `Check` case: captures the child's actual exit time independently
    (not from sidecar `exitedUtc`, which omits `Watch` wakeup), ensures `Check`
    enters its wait while the final record is still unpublished, and verifies
    `findings[].exitCode` is `0` strictly within `$ExitCodeWaitSeconds`
    measured from that independently captured child exit time, with no leftover
    `*-exit.json.tmp`.
  - Separate delayed `Check` case: starts `Check` after publication has
    completed and after `$ExitCodeWaitSeconds` has elapsed since child exit,
    and verifies it reads `exitCode: 0` immediately.
- Unconditionally (not gated on editing `Wait-ExitSidecar`), a launcher-only
  regression case with no concurrent `Check` reproduces the confirmed trigger,
  verifies `Wait-ExitSidecar` in `Invoke-HarnessLaunch.ps1` does not return
  before final publication, completes strictly within `$ExitSidecarWaitSeconds`
  measured from the independently captured child exit time, and leaves the
  matching final sidecar (`exitCode: 0`) with no leftover `*-exit.json.tmp`.
- `Invoke-StaticChecks.ps1` passes.

## Notes

- No C++ builds or live game client/server launches are required to verify the
  sidecar publish race; the focused PowerShell regression test and
  `Invoke-StaticChecks.ps1` settle the behavior.
