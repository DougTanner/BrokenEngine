# Agent Interaction Harness Worker

Harness steps and rules for the worker dispatched with
[`../SKILL.md`](../SKILL.md), which owns the purpose, the triggers, the inputs,
and the handoff this run returns.

## Steps

1. Use server port `27100`, client port `27101`, and the absolute adopted
   worktree. Done when this run's ports and adopted worktree path are fixed.

   - Apply the single-client isolation gate in `launch.md` `## Launch`.
   - A local server is a development instance, not an Azure production server.

2. Read the focused references only when applicable. Done when every reference
   this scenario makes applicable has been read:

   - Read the command reference (`command-reference.md`) for the engine-owned
     shared, client, and server command schemas and the `params`/`result`
     placement convention; the request/response envelope itself is defined in
     the Invoke commands steps below. The selected project's
     `Projects/<Project>/Documents/AgentHarness.md` hub routes every game
     command schema, launch value, verification scenario, and game caveat to a
     focused reference.
   - Read the private-LAN firewall reference (`private-lan-firewall.md`) only
     for an explicitly requested cross-machine or private-Wi-Fi scenario.
     Ordinary same-machine runs stay loopback-only and never inspect or change
     firewall state.
   - Read the RenderDoc capture reference (`renderdoc.md`) only for a GPU
     frame-capture or capture-analysis scenario; it owns the launch script's
     `-RenderDoc` switch, `renderdoc_capture`, and the headless `rdc_*`
     analysis scripts.

### Select the project

3. Target the game project the user, plan, or brief names; otherwise the only
   game the latest `/compile` result built. When it built several and none is
   named, stop before the claim and return the game choice as a `Residuals` row;
   never pick one by default. Done when the target project is named or the
   choice is returned.

   - A brief that targets only the ModelViewer runs
     [`model-viewer.md`](model-viewer.md) `## Capture` in place of steps 3-46,
     then returns the handoff. A brief with both ModelViewer and game criteria
     runs that capture in addition to steps 3-46, strictly sequentially.

4. Read the selected project's `Projects/<Project>/Documents/AgentHarness.md`
   hub before launching. Done when that hub has been read.

   - Its machine-readable launch configuration owns the executable names and
     output directory, its `## Launch values` own the other project values,
     `../scripts/Invoke-HarnessLaunch.ps1` owns the launch sequence and the game
     argument set, and `launch.md` owns each launch-script call.
   - The root hub routes project command schemas and verification scenarios to
     focused children.

### Provision and claim

5. Before the claim, in its own shell call, create
   `Temp/AgentHarnessEnvelopes/` if absent, create
   `Temp/AgentHarnessEnvelopes/harness-<UTC yyyyMMddTHHmmssfffZ>-<PID>.md`
   from that call's UTC time and `$PID`, and print that repo-relative path;
   retain it literally (never rediscover by wildcard, PID, or timestamp).
   Append each phase's raw JSON as fenced `json` blocks under unique `##`
   headings (`## Claim`, `## Launch`, `## Setup and Driver`, `## Release`;
   number repeats, e.g. `## Claim 2`). Claim from the worktree root using the
   standalone capture pattern below (which preserves non-zero exits `1`/`2`
   past `Add-Content`). Done when that call returns its JSON:

   ```powershell
   pwsh -NoProfile -NonInteractive -File .agents/skills/agent-harness/scripts/Invoke-HarnessClaim.ps1 -RepositoryRoot '<absolute adopted worktree>' -Session '<short task label>' -Project '<Project>' -Owner '<owner token>' | Tee-Object -Variable out; $exitCode = $LASTEXITCODE; Add-Content -LiteralPath '<envelope path>' -Value (@('', '## Claim') + @(@($out) | ForEach-Object { '', '```json', "$_", '```' })); exit $exitCode
   ```

   - Claim only once everything that needs no running game is done: the paths
     and values of steps 16, 17, and 20, step 37's setup recipe, any derived
     data copy, and step 36's driver scripts, which take the claim result's
     values as parameters.
   - It takes the game project from `-Project`, the project step 3 named, and
     the data directory from that project's build records, which `/compile`
     writes
     ([`runtime-data-mode.md`](../../compile/references/runtime-data-mode.md)
     `## Generated Data directory inventory`), so no data path is passed. It
     requires that project's server and client executables (reading their names
     and `Output` directory from the project's root
     `## Machine-readable launch configuration`, not from the human `launch.md`
     recipe) unless you pass `-ServerOnly` to declare a server-only session,
     which narrows that existence check to the server executable.
   - Declare `-ServerOnly` from what your scenario actually launches; it binds
     the whole claimed session, so a `-ServerOnly` session must not launch a
     client under that claim, and it is never inferred from the server command
     documents, which are not uniformly client-free.
   - It also compares a Shared data directory with this worktree's record of
     what each required executable's build compiled against, asks each required
     executable to verify the recorded data directory's `.manifest` files via
     `--verify-data`, provisions the checkout, requires the resolved
     `AgentHarness.exe`, and claims the lock under the `-Owner` token, printing
     one compact `broken-engine-harness-claim/v1` JSON object. Before each new
     claim, including a replay re-claim or a step-10 reclaim, create a new
     owner token with `[guid]::NewGuid().ToString()` and keep it as a literal
     value; pass it unchanged as `-Owner` on that claim and every re-invocation
     (each `-LostClaim` retry and `claim.wait-timeout` re-invoke), never a
     token from `currentOwner` or `message`, adding
     `-TakeoverOwner '<approved owner>'` on each when the brief names a
     user-approved holder `currentOwner.owner` to take over.
   - Its header comment owns what it waits on and when the wait ends, and
     step 7 routes each result. Never hand-write a poll loop, invent a sleep window, or add a wait
     parameter.
   - Run it synchronously in the foreground and remain in-turn until its exit
     code and JSON result are captured, giving the call the maximum available
     execution timeout, or at least 600000 ms on a host with no maximum, so the
     wait is not preempted. Never use `Start-Job`, a trailing `&`, a
     fire-and-forget watcher, or a host background-execution parameter such as
     `run_in_background`, and never end a delegated turn while the claim is
     running — a background task's completion notification cannot resume a
     worker whose turn has ended. The script's `$WaitBudgetSeconds` bounds its
     polling, not the whole invocation; Claude Code moves a call that reaches
     its host timeout to the background rather than killing it.
   - Lost-claim recovery after a host timeout: if the host moved the
     still-running call to the background and that task has already exited,
     use its exit code and JSON output as the claim result and do not
     re-invoke: an exit-0 claim returns holding the lock. If that task is still
     running, wait in-turn for it to exit and use its exit code and JSON as the
     claim result, never stopping it and never re-invoking it, each wait call
     bounded under the host tool cap
     ([`subagent-handoff.md`](../../../references/subagent-handoff.md)
     `## Handoffs`). A host that hands a still-running call back to be polled,
     as Codex's `exec_command` does, has not moved it to the background: keep
     polling it in-turn until it exits. Without such a receipt, re-invoke the
     identical command adding `-LostClaim`. A `claim.lost-uncertain` (exit
     `2`) ends the attempt, returning `BLOCKED` with one `Residuals` row
     naming its `message`. Route every other result per step 7.
   - The launch-script calls below pass the claim result's `gameDataDirectory`
     as their `-GameDataDirectory`. Only when the approved acceptance needs
     derived data, such as a deliberately corrupted pack, make a real byte copy
     before the claim of the `/p:GameDataDirectory` directory the `/compile`
     result reports, one that keeps every `.manifest` unchanged, never links to
     it, under `<absolute adopted worktree>\Temp` with the layout suffix kept,
     because the launch script derives the project from it, such as
     `<absolute adopted worktree>\Temp\<label>\Projects\<Name>\Platforms\VisualStudio2026\Output\Data`;
     the scenario derives the copy. Pass the copy only as the launch calls'
     `-GameDataDirectory`, and only when the claim result's `gameDataDirectory`
     is the directory it was made from; otherwise release (step 39) and return
     `BLOCKED` with one `Residuals` row naming both directories. Delete the
     copy's `Temp\<label>` directory when the run ends with nothing launched or
     once its last release (step 39) returns exit `0`; otherwise name its path
     under `Evidence`.
   - Add `-Configuration <name>` only for a build other than `Debug`.

6. Use only the provisioned primary AgentHarness output that claim resolved.
   Done when this run uses only that provisioned output under the session owner
   the claim settled.

7. Read the claim result and act on its exit code. Done when the claim is held
   with its values retained, or the reported block or failure is reported and
   the attempt ends or, for a result step 11 admits, routes to the takeover
   steps or, for `claim.wait-timeout`, step 5 is re-invoked.

   - Exit `0` (`status` `pass`) supplies `owner`, `agentHarness`, and `claim`;
     retain them outside shell state, substitute literal `<owner token>` and
     `<absolute AgentHarness path>` in later calls, report the concise claim
     status ([`../SKILL.md`](../SKILL.md) `## Handoff`) in `Decisive checks`,
     and cite `## Claim` in `Evidence`.
   - Every result — pass, blocked, or error — carries `gameDataDirectory`, the
     data directory read from the Server build record, `null` when the claim
     ends before reading it; carries `project`, the derived game project,
     `null` until derived; and carries a `packVersion` field that is `null`
     except on the `claim.pack-version-mismatch` block below.
   - Exit `2` (`status` `blocked`): a result step 11 admits continues into
     steps 12-15 with no reconfirmation; a `claim.wait-timeout` re-invokes
     step 5 with no limit; step 5 routes `claim.lost-uncertain`; any other code
     ends the attempt here. For every exit `2` the script never launches the
     game, so the Launch and ping-wait steps below are not performed and their
     absence is not a further failure to diagnose.
   - `claim.project-underivable` means the recorded data directory lacks the
     `Projects\<Name>\Platforms\VisualStudio2026\Output\Data` suffix: nothing
     was provisioned and no owner token or lock was taken, so route `/compile`
     of that project and re-enter.
   - `claim.executable-missing` means a required project executable is absent
     for the requested configuration: no provisioning ran and no lock was taken,
     so route `/compile` for the named executables and re-enter; when only the
     client executable is named and this session's scenario launches only the
     server, re-enter with `-ServerOnly` instead of building the client.
   - `shared-data.changed` means the Shared data directory's listing differs
     from this worktree's record for a required target: nothing was
     provisioned and no lock was taken, so route `/compile` for the named target
     and re-enter; it is not a user stop. Never refresh, rebase, switch data, or
     edit or delete a record to clear it.
   - `shared-data.record-missing` means no current-format record exists for
     that target and configuration, either none or only an old-format one:
     nothing was provisioned and no lock was taken, so route `/compile` for the
     named target and re-enter; it is not a user stop.
   - `claim.data-directory-mismatch` means the Server and Client records name
     different data directories: nothing was provisioned and no lock was taken,
     so route `/compile` of both targets in one data mode and re-enter; it is
     not a user stop.
   - `claim.pack-version-mismatch` means a required executable's
     `--verify-data --data-directory` preflight exited non-zero against the
     recorded data directory; nothing was provisioned and no lock was taken.
     - This preflight block catches up front a failure that would otherwise
       happen deep inside launch, at the runtime manifest check, exiting before
       the harness ping and surfacing as the Launch step's process-check result.
     - The payload's `packVersion` carries `executable`, `exitCode`, and
       `detail` (the executable's trimmed stderr/stdout), so rebuild or
       re-export to pair them rather than relaunching.
   - A `claim.foreign-owner` payload's `currentOwner` carries the last
     attempt's record; the takeover steps take the old owner token from
     `currentOwner.owner` and the harness path from `agentHarness`, and step 15
     maps the result's other fields.
   - User stops return `BLOCKED` with one `Residuals` row naming the code for
     the user: `claim.owner-unverifiable` and `claim.own-session-stranded`
     include `currentOwner`'s `owner`, `session`, `worktree`, and
     `heartbeatAt`; `claim.game-server-running` includes the PID(s) from
     `message`.
   - The script never steals and never touches a foreign owner's processes,
     heartbeat, or claim, whether it acquires the lock, blocks once the holder
     is stale, or ends its wait with `claim.wait-timeout`.
   - Exit `1` is a failure naming its step (`claim.repository-missing`,
     `claim.provisioner-missing`, `claim.launch-doc-unreadable`,
     `claim.provision-failed`, `claim.harness-missing`, `claim.token-failed`,
     `claim.metadata-unreadable`, `claim.failed`, `claim.own-release-failed`,
     or `internal.error`); stop and report it.
   - Never reconstruct provisioning, harness-path resolution, the pack version
     check, or the claim inline; step 5's `-Owner` token is the one value you
     create.

8. Hold one owner token per claim across relaunches. Done when every command
   while this run holds a claim uses the `owner` step 7 kept from that claim's
   result, or step 15's after a takeover: the token step 5 created for it.

   - Every socket command requires `--owner '<owner token>'`: after request
     acquisition, AgentHarness proves ownership before Winsock/connect,
     refreshes it when the 60-second interval becomes due while transport
     remains active, and refreshes it once more before response output.
   - Ownership loss stops local response handling with exit `1`; game work
     already dispatched cannot be retracted.

9. Read `lock status` after the claim and before the first launch-script call
   (step 21), read it again after the first launch or command, and require
   `heartbeatAt` to advance between them. Done when that comparison shows
   `heartbeatAt` advanced.

   - `lock status` prints ordinary pretty-printed JSON; the backslashes in its
     `worktree` field are standard JSON escaping of the Windows path, not nested
     or stringified JSON.

10. Release (step 39) before any phase that needs no running game, such as a
    build or a diagnosis, and reclaim (step 5) afterward only when a live step
    remains. Only for a wait inside the run that may exceed
    `$StaleHeartbeatSeconds` in `Invoke-HarnessClaim.ps1`, run
    `lock heartbeat --key default --owner '<owner token>'`. Done when no such
    phase holds the lock and that heartbeat covers every such wait.

### Ownership and takeover

11. Run steps 12-15 only for the holder of a fresh `claim.foreign-owner`
    result; never classify a holder by hand. Done when the claim result admits
    steps 12-15 or they do not run.

12. Record the old owner and resolve listeners on all three fixed ports with
    `Get-NetTCPConnection -State Listen`; a port with no listener simply has
    nothing to validate or quit. Done when the old owner and every live listener
    are recorded.

13. Build the expected server/client executable set beneath the reported owner
    worktree and validate every process to shut down. Done when every step-12
    listener is validated and every non-listening `--agent-port` process in
    that set is recorded, or the run returns `BLOCKED`.

    - Run `Import-Module ./.agents/scripts/AgentScriptCommon.psm1`, and require
      `[IO.Path]::IsPathFullyQualified($ownerWorktree)` before
      `Join-Path $ownerWorktree 'Projects'`. When that `Projects` directory
      exists, enumerate every project from `Get-AgentGameProjects` and every
      hub configuration (`Debug`, `Profile`, `Release`) via
      `Get-AgentHarnessLaunchConfiguration`, passing each project's
      `Projects\<Project>\Platforms\VisualStudio2026\Output\Data` path under
      `$ownerWorktree` and skipping any result whose `Failure` is non-null.
    - Resolve each step-12 `OwningProcess` via `Get-CimInstance Win32_Process`
      and require its `Get-AgentCanonicalPath`-normalized `ExecutablePath` to
      be in that set and its `CommandLine` to carry the matching
      `--agent-port`. If any listener's identity, command line, or worktree
      cannot be proved, return `BLOCKED` and do not stop it.
    - Also scan `Get-CimInstance Win32_Process` for non-listening processes
      whose canonicalized `ExecutablePath` is in that set and whose
      `CommandLine` carries `--agent-port` (started but not yet listening, or
      hung before listening).

14. Send `quit` to every validated listening port with
    `--owner '<old owner token>'`, then issue a bounded wait on those
    quit-signaled listening PIDs only (not on non-listening PIDs). Done when
    every validated PID is gone or ownership changed (`BLOCKED`).

    - Before stopping any remaining validated listening PID (`quit` could not
      connect or timed out) or any validated non-listening PID with
      `Stop-Process -Id`, confirm via `lock status --key default` that `owner`
      still equals `<old owner token>`; if it changed, stop nothing and return
      `BLOCKED`. Stop only exact validated PIDs, never by process-name search
      or broad kill.

15. Conditionally steal with the recorded owner, passing the claim result's
    top-level `owner` and `session`. Done when the steal call has returned
    lock metadata and its `owner` value is retained:

    ```powershell
    $StealResponse = & '<absolute AgentHarness path>' lock steal --key default --expect '<old owner token>' --owner '<claim result owner>' --session '<claim result session>' --worktree '<absolute adopted worktree>'
    if ($LASTEXITCODE -ne 0) { throw 'Harness ownership changed during takeover' }
    $StealResponse
    ```

    - Retain the returned lock metadata's `owner` value outside shell state as
      the new literal owner token for later calls.
    - Old-owner cleanup may refresh its heartbeat; that does not invalidate
      the takeover result established before cleanup. `--expect` still
      protects against an ownership change.

### Launch

16. Fix this launch's paths. Done when the app-data root, the log paths, and
    the process-check state path (step 20) are fixed for this launch.

    - The launch script reads the executable names from the hub (step 4) and
      owns the game argument set, so the run fixes only these paths.
    - Create log parents under `<absolute adopted worktree>\Temp`.
    - Do not change your shell's working directory or set a game process's
      working directory yourself; the launch script sets each game process's
      working directory to its `-AppDataDirectory` root. Its
      `-GameDataDirectory` is the only override selecting packed assets, and
      its `-AppDataDirectory` is the only override selecting where saves,
      settings, caches, and replays are written.

17. Take the launch-script calls from `launch.md` with the selected project's
    values. Done when this run's launch-script calls come from `launch.md` and
    that project's hub.

    - The selected project's hub owns the machine-readable executable paths and
      the `## Launch values`, while `launch.md` owns each launch-script call,
      connect notes, and fresh-state choices, and the project's own `launch.md`
      adds its game-specific launch notes.
    - A server-side reset command resets server state only, so a comparison
      requiring fresh client state must launch under an app-data directory that
      did not exist before that launch; use the `launch.md` recipe.
    - The launch script derives each role's agent port from the fixed ports
      above.

18. Hold window state deliberately. Done when window state and these optional
    arguments match what the criterion requires.

    - Agent-mode executables start minimized without activation. Capture
      commands temporarily restore the client without activation and re-minimize
      it.
    - A criterion that depends on render progression must hold a visible window
      for its duration — capture restores an iconic window only for the readback
      and re-minimizes it, so a capture taken mid-scenario silently returns the
      client to the non-rendering state. Use `window_state` to hold visibility
      across such a scenario.
    - Pass the launch script's client-only `-NativeResolution` switch, which
      omits `--windowed`, only when native-resolution UI sizing/readability is
      part of acceptance.
    - Pass its optional client-only `-RenderDoc` switch, which adds
      `--renderdoc`, only for GPU frame capture; it force-loads renderdoc.dll
      and drops the Vulkan validation layer, so keep it off ordinary runs (see
      the RenderDoc capture reference `renderdoc.md`).

19. Monitor every launch on every host through
    `../scripts/Invoke-AgentHarnessProcessCheck.ps1`. Done when launch and
    lifecycle monitoring use the run's process-check state.

    - The launch script runs `Baseline`, `Register`, and the immediate `Check`
      for every launch. Run an action directly only for step 33's
      transport-failure `Check`, including the one [`launch.md`](launch.md)
      `## Launch` directs, as its own shell call in the form shown below, and
      for step 25's post-quit `Check`, in the form step 25 shows, each using
      the state path retained in step 20:

      ```powershell
      pwsh -NoProfile -NonInteractive -File .agents/skills/agent-harness/scripts/Invoke-AgentHarnessProcessCheck.ps1 -Action Check -StatePath '<absolute process-check state path>'
      ```

    - Let the wait helpers run the checker with the `-ProcessCheckStatePath`
      you pass them. Follow step 39 for release-time identity checks.

20. Generate one absolute state path per run under
    `<absolute adopted worktree>\Temp` that no earlier run used. Done when that
    same path is passed to every action and wait helper of that run. Follow
    [`launch.md`](launch.md#launch) for release.

    - An unused path makes the run start with no state file, so it inherits no
      earlier run's registrations.

21. On every host, launch and relaunch each role through
    `../scripts/Invoke-HarnessLaunch.ps1`, one call per role in the form
    `launch.md` shows, server first. Never run `Start-Process` on a game
    executable. Done when every role this run launches has returned its launch
    result.

    - `-Role` is `server` or `client`. Add `-Configuration <name>` only for a
      build other than `Debug`, matching the claim, the client-only switches
      only as step 18 states, `-CrossMachine` only as `private-lan-firewall.md`
      states, and `-ReuseAppData` only for deliberate relaunches (step 26) or
      persisted-state runs.
    - Follow [`launch.md`](launch.md#launch) `## Launch` to capture the launch
      JSON under `## Launch` in the envelope file (cited in `Evidence`).
    - It prints one compact `broken-engine-harness-launch/v1` JSON object with
      `status`, `code`, `message`, `role`, `port`, `project`,
      `gameDataDirectory`, `pid`, `startTimeUtc`, `tick`, and the
      `processCheck` and `ping` payloads. Retain each role's latest result
      outside shell state; its `pid`, `null` when no process started, is the
      only PID lifecycle checks, quits, and release use for that role.
    - Exit `0` (code `ok`) means the role started, holds its registered
      identity, and its port answered ping.
    - `shared-data.changed` (exit `2`) means the Shared data directory's listing
      differs from this worktree's record for the role's target, and nothing
      started; end the attempt through release (step 39) with the `pid` of each
      role still running and route `/compile` for the named target, with no user
      stop.
    - `shared-data.record-missing` (exit `2`) means no current-format record
      exists for the role's target and configuration, and nothing started; end
      the attempt the same way and route `/compile` for the named target, with
      no user stop.
    - `launch.<role>-running` (exit `2`): follow its refusal route in
      [`launch.md`](launch.md) `## Launch`.
    - The passed-through `check.unexpected-exit` (exit `2`, from the immediate
      `Check`) keeps its step 22 meaning, and `process.unexpected-exit` and
      `ping.timeout` (exit `2`, from the readiness wait) keep their step 23
      meanings.
    - Exit `1` is a failure naming its step in `code`; stop and report it.
    - `Register` starts a background watcher on the registered PID so `Check`
      can report that process's exit code, and reports in its `message` and its
      `watcherBound` result field whether the watcher bound; no extra step is
      required from you either way.

22. Read each process-check result from its JSON object, including each launch
    result's `processCheck` payload, which holds the last action that launch
    ran. Done when every action of this run is classified from that object.

    - Every action prints one compact
      `broken-engine-harness-process-check/v1` JSON object with `status`,
      `code`, and `message`; `Check` adds `findings`, each naming its `role`,
      `reportPath`, `headline`, `exitCode`, and `evidencePath` (the retained
      evidence directory).
    - `exitCode` is the registered process's exit code, or `null` when the exit
      code was not captured, usually because the watcher never bound the
      process, such as after the launcher's handle was released. Step 33 owns
      the expected exit after `crash_report_harness_rig` and after a step 25
      quit; never prove it from a second launch.
    - Exit `0` means every registered role still holds its registered exact
      identity — the registered PID plus its registered start time, never a
      process-name search.
    - Exit `2` means a registered role exited — its message names each exited
      role's exit code, and a zero exit code alone never makes a disappearance
      intentional — and its findings carry any crash report written since that
      role's pre-launch baseline.
      The first `Check` after an exit, whether a launch, wait, release, step 25,
      or step 33 runs it, reports that exit once and clears the role's
      registration, so no later `Check` reports it again.
      - A report unchanged since that baseline, or moved to the pending file
        by the role's startup rename, is stale and is never announced as a new
        crash, and a role that exited without writing a report reports
        `reportPath` and `headline` as `null` rather than inventing evidence.
    - Exit `1` is a setup or state failure, except code
      `check.no-registered-roles` after every registered role has exited and
      been reported or been quit through step 25, which is expected, including
      at release's entry check, which reports it as `processCheckNote`.
    - Never delete, move, or rewrite a reported crash report or its retained
      evidence; report it by path.
    - The checker reports only through the command, poll, or check that is
      already active and never promises out-of-band notification while none is.

23. Each launch call waits for its port's readiness through
    `../scripts/Wait-HarnessPing.ps1` before returning, so the first real
    command follows a passing launch result and the server's wait precedes the
    client's; never run that helper yourself. Done when every launched port's
    readiness result has been read from its launch result's `ping` payload.

    - The helper polls until the port answers `ok:true`, tolerating the
      individual timeouts long client startup (terrain elevation and
      priority-texture waits) produces after connect already succeeded.
    - A passing wait reports the observed `tick`, which the launch result also
      carries; `tick` of `-1` means the listener is up but the game is not yet
      created (see the command reference `command-reference.md` for `ping`). A
      `ping.timeout` reports the attempt count and elapsed time, and blocks the
      first real command. A wait that failed to run is `launch.ping-failed`.
    - Never hand-write a ping loop or invent a sleep window in its place.
    - While the wait is still unsatisfied, the helper checks the registered
      roles before each retry and sleep, so a dead process ends the wait early
      instead of consuming the remaining timeout: exit `2` (`status` `blocked`)
      with code `process.unexpected-exit` and the check's `findings`, rather
      than `ping.timeout`.
    - A poll that succeeds returns without a further check, so an unexpected
      exit after it surfaces at the next lifecycle point instead — the next
      command's transport-failure check or release's entry check.
    - A checker that could not run at all is advisory: it is reported once as
      `processCheckWarning` and polling continues. Every existing exit-code
      meaning is unchanged.

24. Invoke `../scripts/Wait-IslandSceneReady.ps1` only after launch and only
    when an approved criterion depends on island footprints or rendered islands.
    Done when that criterion has a readiness artifact, or the criterion does not
    depend on islands and the helper is not run:

    ```powershell
    pwsh -NoProfile -NonInteractive -File .agents/skills/agent-harness/scripts/Wait-IslandSceneReady.ps1 -AgentHarness '<absolute AgentHarness path>' -Owner '<owner token>' -ClientPort 27101 -TimeoutSeconds 120 -ArtifactPath '<absolute artifact path>' -ProcessCheckStatePath '<absolute process-check state path>'
    ```

    - Supply the exact literal `-AgentHarness '<absolute AgentHarness path>'`,
      harness-lock `-Owner '<owner token>'`, client `-ClientPort`, bounded
      `-TimeoutSeconds`, absolute ignored
      `-ArtifactPath '<absolute artifact path>'`, and the optional
      `-ProcessCheckStatePath '<absolute process-check state path>'`.
    - The helper requires client `ping` with `tick >= 0`, restores the client
      with `window_state {minimized:false}`, and requires the complete
      `clientGridCoord` plus nonempty island footprints to be byte-stable across
      two consecutive normalized samples.
    - Exit `0` is usable only with a
      `broken-engine-island-scene-readiness/v1` artifact reporting
      `Status:success`, `Code:ready`, and `Ready:true`; missing, malformed, or
      failed evidence blocks the criterion.
    - Supply `-ProcessCheckStatePath` whenever the roles are registered, which
      the launch sequence above makes the ordinary case: each readiness
      iteration then checks them and returns early on an unexpected exit with
      exit `1` and an artifact reporting `Status:failure`,
      `Code:ProcessUnexpectedExit`, `Ready:false`, and the check's findings in
      `Findings`, instead of consuming the remaining timeout.
    - A checker that could not run at all is advisory `ProcessCheckWarning` in
      the artifact and the wait continues. Every existing exit-code meaning is
      unchanged.
    - `launch.md` owns the concrete argument values and the evidence check
      around this call.

25. To quit a role before a relaunch, or for a scenario step that must observe
    the quit, send `quit`, wait for the exact numeric `pid` from the role's
    latest launch result, and run the process check's `Check`; any other
    release needs no separate quit, because the release script quits both roles
    itself. Done when that PID is gone and that `Check` result is classified
    and reported through step 33.

    - Use this independent shell call with the role's port and retained PID:

      ```powershell
      '{"cmd":"quit"}' | & '<absolute AgentHarness path>' --owner '<owner token>' --port <role port> --timeout-ms 3000 -
      Wait-Process -Id <retained role PID> -Timeout 60
      if (Get-Process -Id <retained role PID> -ErrorAction SilentlyContinue) { throw 'Role did not exit.' }
      pwsh -NoProfile -NonInteractive -File .agents/skills/agent-harness/scripts/Invoke-AgentHarnessProcessCheck.ps1 -Action Check -StatePath '<absolute process-check state path>'
      ```

      `Wait-Process` reports a non-terminating error on timeout; the subsequent
      exact-PID check proves exit. If the PID survives, treat the run as failed
      and investigate or release it through step 39 before continuing.
    - A quit before a release continues at the release (step 39) and skips the
      step 26 relaunch.
    - A live executable locks its image.
    - Do not launch a duplicate to displace it — with `SO_REUSEADDR`, a
      duplicate on the same port binds alongside the live listener instead of
      failing fast, and connection routing between the two becomes
      nondeterministic.
    - The engine listener sets `SO_REUSEADDR` and briefly retries
      address-in-use binds, so relaunch immediately once the exact PID has
      exited and rely on the ping poll for readiness — never invent a sleep
      window.

26. Relaunch the role with its launch call (step 21) plus `-ReuseAppData` to
    baseline it, register the new process, and reuse `appDataRoot`. Done when
    the launch result returns and, if a server quit left a client on
    `ModalDialog`, the OK click below returns.

    - A server quit leaves a connected client on the `ModalDialog` window,
      where it neither discovers nor reconnects. After the server relaunch,
      send the client `click {"label":"OK","window":"ModalDialog"}`; OK closes
      the dialog, and the client, already on the main menu, then connects as
      [`launch.md`](launch.md) `## Launch` describes.

### Invoke commands

30. Prefer stdin JSON and always capture stdout even when exit is nonzero. Done
    when every command of this run is sent that way:

    ```powershell
    '{"cmd":"ping"}' | & '<absolute AgentHarness path>' --owner '<owner token>' --port 27100 -
    ```

31. For server-monitor verification, read the
    [server-monitor recipe](server-monitor.md#server-monitor-window-capture-and-click).
    Done when that recipe has been read, or the scenario needs no server-monitor
    verification.

32. Use `--timeout-ms N` for a deferred client command; default is
    `kiDefaultResponseTimeoutMilliseconds` and maximum is 600000. Done when each
    deferred command carries a timeout matched to it.

    - The CLI retries the loopback connect until this same deadline rather than
      making a single short attempt, so a probe against a dead port consumes the
      full budget — give a quick negative probe a small `--timeout-ms` (e.g.
      `1000`).
    - Exit `0` means parsed `ok:true`, exit `2` means parsed `ok:false`, and
      exit `1` means transport, usage, or OS failure.

33. After a transport failure, run the process check's `-Action Check` (Launch
    steps above) once before any retry and report its result through this same
    command; classify the result of step 25's post-quit `Check` the same way.
    Done when every transport failure has that check's result reported before
    any retry, and every step 25 post-quit `Check` has its result classified
    and reported.

    - That active command is the only channel the checker reports through, so a
      lost connection is diagnosed here rather than waited out.
    - After `crash_report_harness_rig`, a check exit of `2` whose finding for
      that command's role carries `exitCode` `0` and a non-null `reportPath` is
      the rig's expected result: report that finding as the rig's outcome,
      never as a process-check failure. Apart from that result and the step 25
      quit result below, any check exit of `2`, or any other finding in it,
      means the endpoint exited unexpectedly, including a handled exception
      that terminated with exit code `0` and wrote a crash report, so retry
      nothing and report the finding's role, report path, exception headline,
      exit code, and retained evidence path.
    - After a step 25 quit, a finding for the quit role with `exitCode` `0` and
      a null `reportPath` is the quit's expected result: report it as the
      quit's outcome, never as a process-check failure. A nonzero or `null`
      `exitCode`, a non-null `reportPath`, or any finding for another role is
      an unexpected exit, reported as above. That same `Check` also serves a
      quit that failed in transport, so it meets this step's Done condition
      for that failure.
    - A check exit of `0` leaves the transport failure an ordinary one and the
      retry proceeds, unless the failure may follow a fully sent request, such
      as stderr saying `command was sent`, `no response`, `incomplete response`,
      `response length out of range`, or `socket readiness wait failed`: then
      re-read the state first, because the command may have been applied.

34. Keep every request on the envelope. Done when every request matches that
    envelope.

    - Request envelope: `{"cmd":"<name>","params":{...},"id":<optional JSON>}`.
      Omit `params` only for parameterless commands. Unknown top-level fields
      fail. An absent `params` dispatches as `{}`; a present non-object
      `params`, `null` included, fails for every command with
      `params must be an object` before the command runs.
    - Responses are `{"id":<echo|null>,"ok":true,"result":{...}}` or
      `{"id":...,"ok":false,"error":"..."}`.
    - Parameters are an external trust boundary and invalid values must produce
      the error envelope.

35. The channel permits one request still in progress. Client deferred commands
    occupy it until completion; another AgentHarness call waits rather than
    bypassing it. Do not overlap calls. Done when no two calls overlap.

36. Write any multi-line PowerShell driver — anything with `function`
    definitions, loops, or more than a few statements — to a script file under
    `<absolute adopted worktree>\Temp` and run it with `pwsh -File`. Done when
    every such driver runs from its own script file.

    - Never compact such a driver into a semicolon-joined one-liner; compaction
      corrupts function definitions (observed: `function Snap([string]$p)`
      mangled into an unrecognized `Snap$d` token).

### Authoritative verification

37. Take the concrete setup recipe from the selected project's hub, including
    the commands that seed server state, confirm client connection, and address
    UI. Done when this run's setup recipe comes from that hub:

    - The hub (`Projects/<Project>/Documents/AgentHarness.md`) routes common
      verification.
    - It routes its endpoint commands; the engine-owned ones are in
      `command-reference.md`.
    - It routes its replay or cross-cell scenario material; the replay
      determinism acceptance every project shares is in
      [`replay.md`](replay.md).

38. Regardless of project, hold these verification-evidence principles. Done
    when each principle holds for every criterion this run verifies:

    - Verify with the narrowest observable combination of the project's scene,
      UI, screenshot, server-query, and log commands. Read supported numeric
      control values from `describe_ui` before using a capture. `describe_ui`,
      scene/server queries, and `flush_logs` + `--log-file` reads close a
      criterion more cheaply than pixels; reach for a capture only when the
      criterion is genuinely about what was rendered.
    - Stable counts such as omnis should agree exactly; allow bounded tick
      drift for collections whose entries are being added and removed rapidly.
    - Release through the lifecycle and release steps below.

### Lifecycle and release

39. As soon as the last command that needs the running game returns, and after
    every failed, crashed, or abandoned launch attempt, use the release block in
    [`launch.md`](launch.md#launch), with two exceptions: a
    `launch.<role>-running` refusal follows its own route there, and any release
    while no role has started under the current claim uses that route's
    `-OwnedRolesOnly` call with no PID, because the block could quit another
    session's game. Read logs, captures, and driver output after that release,
    except what a later command of the run depends on. Done when that call
    returns a release result or its failure is reported. Reconcile a missing or
    ambiguous result as `launch.md` directs before retrying.

40. For log review, keep each role's latest launch receipt with a non-null
    `pid`. Done when step 42 has a receipt for each role that started.

41. Classify and report the release result, including its `crashFindings` and
    any `processCheckNote`. Done when the handoff records the outcome.

    - Exit `0` (`status` `pass`) means every PID in `processes` is absent and
      the lock was released; `../scripts/Invoke-HarnessRelease.ps1` owns which
      roles `processes` lists. Report the concise release status
      ([`../SKILL.md`](../SKILL.md) `## Handoff`) in `Decisive checks`, and
      cite `## Release` in `Evidence` when an envelope was initialized (step 46
      recovery initializes none). A non-empty `crashFindings` means a
      registered role exited unexpectedly and fails the run.
    - Exit `2` (`status` `blocked`, code `release.process-survived`) means a
      supplied PID is still alive and the claim stays held. Decide whether to
      retry through step 39 or escalate to the user.
    - Exit `1` is a failure naming its step, including
      `release.lock-owner-mismatch` and `release.lock-absent`.

42. Use the receipts from step 40 to cover every role that started, including
    those that already exited or were omitted from release. Search for
    `DEBUG_BREAK at` in each role's current `--log-file` from step 16 if this
    run opened it. Done when each started role's log has been checked.

    - Report each log with a match as one `Evidence` row: log path with
      `DEBUG_BREAK at` selector, match count, first matched line, and preceding
      line (the `ASSERT` or Vulkan validation cause). When an approved
      criterion explicitly requires zero `DEBUG_BREAK` or `ASSERT` hits, a
      match fails it and sets `Findings` (`HARNESS-F-###`) and `Status`
      (`NEEDS_ACTION`) per [`../SKILL.md`](../SKILL.md) `## Handoff`;
      unrequested hits remain advisory and never change a criterion, `Status`,
      or a retry.

#### Release-only recovery

Only release-only recovery ([`../SKILL.md`](../SKILL.md) `## When to use`)
runs steps 43-46, after steps 1-2 in place of steps 3-42; every other run
skips them. Recovery frees only a lock whose canonicalized `worktree` matches
the adopted worktree, whose `session` label is not `normal-launch`, and whose
recorded agent CLI is absent, this run's own CLI, or ended — this session's
stopped worker at any heartbeat age, so step 11's takeover rule does not
apply. Any other holder is foreign and left untouched.

43. Stop orphaned claim scripts before reading the lock record. Done when each
    stopped PID is reported as one `Decisive checks` row, or none existed:

    ```powershell
    Import-Module ./.agents/scripts/AgentScriptCommon.psm1
    Import-Module ./.agents/scripts/AgentWorktreeSession.psm1
    $clients = @(Get-AgentWorktreeSupportedClients)
    $ownAgentCli = Get-AgentCliAncestor $PID $clients
    Stop-AgentHarnessOrphanClaimProcesses -RepositoryRoot '<adopted worktree>' -OwnAgentCli $ownAgentCli -ClientNames $clients
    ```

44. Read the lock record and resolve ownership. Done when `Owner` is retained
    for `'recover'`, or the run has ended on `'early-exit'` or `'error'`.

    - Take `<absolute AgentHarness path>` from
      [`Tools/AgentHarness/AGENTS.md`](../../../../Tools/AgentHarness/AGENTS.md)
      under the adopted worktree. If missing, end with `Status: PASS` and one
      `Decisive checks` row (nothing recovered).
    - Otherwise run `lock status` and classify the result:

      ```powershell
      Import-Module ./.agents/scripts/AgentScriptCommon.psm1
      Import-Module ./.agents/scripts/AgentWorktreeSession.psm1
      $ownAgentCli = Get-AgentCliAncestor $PID @(Get-AgentWorktreeSupportedClients)
      $out = (& '<absolute AgentHarness path>' lock status --key default) -join "`n"
      Resolve-AgentHarnessRecoveryHolder -RepositoryRoot '<adopted worktree>' -LockStatusExitCode $LASTEXITCODE -LockStatusStdout $out -OwnAgentCli $ownAgentCli
      ```

    - `'recover'`: retain `Owner` and continue to step 45.
    - `'early-exit'`: release nothing; end with `Status: PASS` and `Reason` in
      one `Decisive checks` row.
    - `'error'`: release nothing; end with `Status: BLOCKED` and `Reason` in
      `Residuals`.

45. Shut down the stopped worker's game processes. Done when every validated
    PID is gone, or step 13 or 14 has returned `BLOCKED`.

    - Run steps 12-14 with the lock record's `owner` and `worktree`, whatever
      its heartbeat age.

46. Run `../scripts/Invoke-HarnessRelease.ps1` with only `-AgentHarness` and
    `-Owner`, using the executable from step 44 and the record's `owner`.
    Classify the result per step 41. Done when the release result is reported
    as a `Decisive checks` row.

    - Step 45 already confirmed every validated PID gone, listening or not.
    - The stopped run's process-check state path lives only in its scratch
      files, and a recovery verifies no criterion.
    - This run started no process, so it has no log to search.
    - A non-zero exit returns `Status: BLOCKED` with its code named in
      `Residuals`.

### Process verification report

47. Run the scenario steps the brief supplies under
    [`../SKILL.md`](../SKILL.md) `## Inputs`, in their numbered order, inside
    the claim, readiness, retry, and release mechanics of the steps above. Done
    when every criterion the brief selects, or the last bullet below derives, is
    settled or `BLOCKED` and the handoff in [`../SKILL.md`](../SKILL.md) is
    returned.

    - The brief's steps fix the setup, action, and observation: never add,
      reorder, or substitute a scenario step. Step 37's hub recipe, step 38's
      evidence principles, and the capture and result-reading entries under
      `## Rules` govern only what a step leaves open.
    - Perform a `wait` step in a step-36 driver script, where the PreToolUse
      hook allows `Start-Sleep`, together with the commands next to it, except a
      launch, a quit, or a command past a branch. The driver prints the elapsed
      milliseconds, or the first and last value it polled:
      - wall-clock time: `Start-Sleep -Milliseconds <n>`;
      - rendered frames or a server tick: poll `publishedFrames` from
        `presentation_continuity_probe` or `tick` from `status` until it has
        advanced enough, or end the criterion `BLOCKED` at a time limit within
        the remaining run budget and the shell call's timeout. Send
        `pause_at_tick` first only when the step needs the server stopped at an
        exact tick ([`command-reference.md`](command-reference.md) entries).
    - Append raw setup payloads, fixture parameters, and per-step
      command/driver telemetry to `## Setup and Driver` in the envelope file
      (cited in `Evidence`); record only the brief-named settling verdict/value
      in each observing step's `Decisive checks` row.
    - At a branching step, take only the branch the brief states for the
      recorded observation. A criterion whose settling step is never reached
      because a stated branch ended the run or skipped it is `BLOCKED`, citing
      the `Decisive checks` row of the branch that was taken.
    - A step that cannot be performed as written makes the criterion it
      settles `BLOCKED` under the missing-capability rule in
      [`../SKILL.md`](../SKILL.md) `## Handoff`. Such a step that settles
      none, or a recorded observation that matches no outcome its branch
      states, makes every criterion not yet settled `BLOCKED` the same way.
    - A brief with no step sequence returns `BLOCKED` naming the missing
      sequence, except for the launch for the user and a release-only
      recovery.
    - A worker running this skill inside its own task has no such brief: it
      runs plan-provided runtime steps when present, otherwise derives the
      smallest live checks only for what root `AGENTS.md` Live verification
      allows a launch for, and steps 37-38 and those `## Rules` entries govern
      its whole check design.

## Rules

- Each fenced PowerShell block is an independent shell call unless it is
  explicitly labeled as temporary-script contents. Variables and functions are
  fence-local and do not survive into another shell-call block. A variable in a
  code fence is valid only when that fence assigns it, or when it is an
  automatic/environment variable.
- Retain claim, takeover, launch, and artifact outputs as literal values in
  agent context, then substitute quoted string/path placeholders or numeric PID
  placeholders into later calls.
- A temporary-script contents block is written under
  `<absolute adopted worktree>\Temp` and then run by a separate self-contained
  `pwsh -NoProfile -NonInteractive -File '<absolute adopted worktree>\Temp\<driver filename>.ps1'`
  shell call.
- Never build AgentHarness or write through shared Output links during routine
  harness work. The claim step itself verifies that the selected project's
  server and client executables exist — the server executable alone under
  `-ServerOnly` — so a missing required one blocks the claim instead of
  surfacing later.
- Never infer an identity, switch data mode, fall back to Shared data, or run
  DataPacker/Gaea/texture export.
- An owner mismatch is a hard stop. Never remove coordination state manually.
- The run holds the one client/server slot on the machine, so it is bounded: by
  the wall-clock budget the brief states, if any (`../SKILL.md` `## Inputs`),
  measured from the moment the claim succeeds (a quit-and-reclaim restarts it),
  and by at most three attempts per criterion where the process-check rules
  allow a retry at all. A criterion that has not settled within its attempts is
  `BLOCKED`, with each attempt's commands and observations recorded as
  `Decisive checks` rows. At the wall-clock budget, start no further command (a
  helper wait already in flight runs to its own deadline), mark every unsettled
  criterion `BLOCKED`, release through the lifecycle and release steps below,
  and return the handoff. Never repeat a scenario past its attempt cap or keep
  the slot to perfect a criterion; a partial handoff with the slot released
  beats a complete one that never arrives.
- Prefer a script over the image. Most visual criteria — frame non-black, region
  matches an expected color, two captures differ, pixel count past a threshold —
  are assertions a few lines of code settle more precisely than an eye on a
  downscaled JPEG. Write the driver under `<absolute adopted worktree>\Temp` and
  run it with `pwsh -File` as the Invoke commands steps require; its stdout is a
  few bytes of decisive text instead of megabytes of image.
- The same holds for a large driver result file: query it targeted first, and
  read the whole record only after a targeted read provably misses.
- Request only the resolution the check needs. `screenshot` downscales through
  `maxWidth` (default `ScreenshotRequest::iMaxWidth`) and `quality` (default
  `ScreenshotRequest::iQuality`), and those defaults are
  sized for UI readability. A "did terrain render at all" check does not need
  them; pass a `maxWidth` and `quality` matched to the assertion as part of
  designing the check.
- A before/after pixel baseline pins every time-varying client visual input an
  existing route reaches and records each pinned value with the recipe. Before
  the first baseline capture, write a save with `save` from a recorded setup
  and record its name and paused tick. After the client connects, the server
  `load`s that save with `pauseAfterLoad` true, confirmed by `status` reporting
  `paused:true` and `tick` equal to the recorded tick, otherwise the launch is
  redone. The load repeats per launch because pause resets when the previous
  capture's client disconnects ([`command-reference.md`](command-reference.md)
  `## Server commands` pause/timescale note). When the change under test bumps
  `Frame::kiVersion`, the baseline build's save fails to load in the
  after-change build (`load` entry), so the after-change build writes its own
  save from the same recorded setup, redone until `status` reports its paused
  `tick` equal to the recorded tick, and its launches load that save. After
  the per-launch load's confirming `status`, re-query client `describe_scene`
  until its `gameFlags` contains `kPaused`, redoing the launch only when a
  fixed wall-clock limit, recorded with the recipe like the sleep, runs out,
  then send `pin_graphics` once
  ([`command-reference.md`](command-reference.md) `pin_graphics` entry). A
  later tick advance needs no resend: the pin holds for the launch. Take the
  capture with `screenshot` `requirePinned` true. Have the driver run one fixed
  `Start-Sleep -Milliseconds <n>` between the reply to the recipe's last
  pinning command (the per-launch load's confirming `status`, any last tick
  advance's confirming `status`, or `pin_graphics`, whichever comes last) and
  the `screenshot`, recorded with the recipe and identical in every run, so the
  terrain and object shadow refreshes
  (`Engine/Source/Graphics/Render/AGENTS.md` `## Ordering and Publication`),
  the downstream EWNS lighting that foam albedo feeds
  (`Engine/Data/Shaders/Water/AGENTS.md` `## Retained Foam`), and temporal
  history catch up. Any other client render state accumulated since launch or
  by wall-clock time has no pinning route and depends on launch history, so the
  recipe takes two baseline captures; every capture, the after-change one
  included, replays the full recipe on its own fresh client launch; and a
  capture whose launch strayed from the recipe is redone. Before the first
  baseline capture, fix each asserted region's (hulls, wrecks, and the like)
  excluded-pixel allowance and record it with the recipe, like the sleep
  duration and the check's pixel threshold. Judge the after-change capture
  against the baselines at that threshold: a region whose count of pixels where
  the two baseline captures disagree is within its allowance is judged on its
  agreeing pixels, and the run reports the excluded count; a region over its
  allowance leaves its criterion unsettled, never `PASS`. An input whose
  pinning needs a new command or C++ is surfaced for re-planning, never worked
  around by sweeping values until the pixels match.

### Performance investigations

- GPU performance investigations run the client fullscreen at 4K. Restore the
  client, send `fullscreen {"on":true}`, and require the response to report
  `fullscreen:true`, `width:3840`, and `height:2160` before collecting
  measurements. Keep the window visible for the full measurement interval. If
  the active display cannot provide that framebuffer, report the GPU criterion
  `BLOCKED` instead of substituting a smaller or windowed mode.
- CPU performance investigations build and run the measured client or server
  with the `Profile` configuration/target. Debug and Release CPU timings are not
  acceptance evidence for a CPU performance investigation.
- The on-screen profile overlay and its `P` cycling exist only where
  `kbProfiling` is true (`Debug`, `Profile`); a `Release` client compiles both
  out, so `key {"key":"P"}` still answers `ok:true` while nothing renders and an
  overlay screenshot is empty. The claim default `Debug` already has
  `kbProfiling` true, so a criterion that observes the overlay must not pass
  `-Configuration Release` at the claim step.

### Durable caveats

The selected project's focused verification, replay, and endpoint references own
game-specific caveats (injection/pause/replay timing and queued-update
semantics); `command-reference.md` `## Durable caveats` owns the command caveats
every project shares, command source-file ownership included. These
engine-generic caveats hold for every project:

- Physical mouse, keyboard, wheel, and gamepad input is suppressed for an
  agent-mode client. Synthetic input is the sole game/ImGui source, except IME
  result characters (`Engine/Source/Input/AGENTS.md`
  `## Focus and Agent Input`); Alt+F4 and window Close still quit. Focus
  messages remain real; an agent client boots with audio suspended, and
  `audio_resume` resumes it without OS focus.
- Keep ownership warm during long soaks. Never leave a background heartbeat/poll
  process after the session.
