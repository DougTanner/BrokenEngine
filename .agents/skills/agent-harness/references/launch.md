# Agent Harness Launch

The launch recipe every game project shares. Its project values come from the
selected project's hub, `Projects/<Project>/Documents/AgentHarness.md`:
`<Project>`, `<server process-name prefix>`, `<server game name>`, and
`<client game name>` from its `## Launch values` table, and the `<hub ...>`
output directory and executable names from its
`## Machine-readable launch configuration`. The project's own
`Projects/<Project>/Documents/AgentHarness/launch.md` holds its game-specific
launch notes and launch caveats.

## Launch

Run `Invoke-HarnessLaunch.ps1` synchronously in the foreground with the maximum
available execution timeout on a working host (or via granted per-command
approval), or via the Antigravity CLI daemon route below. Synchronous and
desktop launches prove survival after the launch shell exits with a post-exit
owned ping and exact process identity check before proceeding. When that ping
or identity check fails, run worker step 33's one `Check`, classify and retry
on its result as step 33 directs before any release, and release under worker
step 39. Only on a host without daemon support whose shell calls are known to
end the processes they start, give the user the desktop block below with actual
values, as a fresh attempt. Run from the adopted worktree root and double
apostrophes in PowerShell single-quoted literals.

A launch call, a relaunch under worker steps 25-26 included, can refuse with
`launch.<role>-running` or `launch.client-running`, starting nothing;
`Invoke-HarnessLaunch.ps1` owns what each refusal checks.

On a refusal launch nothing more and release with the call below, never the
release block further down, which quits both ports, capturing into `## Release`
with worker step 5's capture pattern. For each role that started, add
`-<Role>Pid` and `-<Role>StartTimeUtc` (`Server`, `Client`) from its latest
launch result:

```powershell
pwsh -NoProfile -NonInteractive -File .agents/skills/agent-harness/scripts/Invoke-HarnessRelease.ps1 -AgentHarness '<absolute AgentHarness path>' -Owner '<owner token>' -OwnedRolesOnly
```

Classify its result under worker step 41. Then add one `Residuals` row naming
the shared mutex and kind of holder the refusal's `message` states, never its
`role` (the `-Role` argument). Keep every settled criterion result and finding,
mark every other criterion `BLOCKED` citing that row, add no `HARNESS-F`
finding for the refusal, and take `Status` from [`../SKILL.md`](../SKILL.md)
`## Handoff`.

Run one owned client/server pair and require the server to report exactly one
connected client. A foreign join invalidates an isolated comparison.

A criterion requiring simultaneous clients is `BLOCKED` under this policy;
another app-data directory cannot enable it. Verify lock exclusion through
startup-code inspection and required client/server builds. Do not launch a
second client to test refusal: the harness treats a registered process exit
as a failure and has no expected-refusal path.

Next create the directories and fix this run's AppData root and process-check
state path (timestamped fresh per run):

```powershell
$ROOT = '<absolute adopted worktree>'
$TempDir = Join-Path $ROOT 'Temp'
New-Item -ItemType Directory -Force -Path $TempDir | Out-Null
$RunStamp = [datetime]::UtcNow.ToString('yyyyMMdd-HHmmss-fff')
$AppDataRoot = Join-Path $TempDir "AppData-$RunStamp"
New-Item -ItemType Directory -Force -Path $AppDataRoot | Out-Null
$LaunchPaths = [ordered]@{
	appDataRoot = $AppDataRoot
	processCheckStatePath = Join-Path $TempDir "harness-process-check-$RunStamp.json"
	serverLog = Join-Path $TempDir 'server-agent.log'
	clientLog = Join-Path $TempDir 'client-agent.log'
}
$LaunchPaths | ConvertTo-Json -Compress
```

Retain that record outside shell state, use its `processCheckStatePath` for
every process-check action and wait helper, and mint fresh paths per run.

Run this call for `server`, then after its ping succeeds for `client`,
capturing into `## Launch` (worker step 5) with the claim's `gameDataDirectory`
(or permitted copy), recorded paths, role log/game name, and worker step 21
switches. First server launches (including server-only) append
`-WaitForClientExit`; relaunches omit it:

```powershell
pwsh -NoProfile -NonInteractive -File .agents/skills/agent-harness/scripts/Invoke-HarnessLaunch.ps1 -RepositoryRoot '<absolute adopted worktree>' -Role '<role>' -GameDataDirectory '<normalized Data path>' -AgentHarness '<absolute AgentHarness path>' -Owner '<owner token>' -ProcessCheckStatePath '<absolute process-check state path>' -AppDataDirectory '<absolute app-data root>' -LogFile '<absolute role log path>' -GameName '<role game name>'
```

On Antigravity CLI, run a separate `run_command` call with `IsDaemon: true` and
`WaitMsBeforeAsync: 500` for each role in the order above, adding `-KeepAlive`
and `-ReceiptPath '<absolute fresh Temp receipt path>'` (use a new path under
`Temp/` for every launch and relaunch). Retain every launched and relaunched
daemon `TaskId` and receipt path outside shell state alongside the claim token
and `processCheckStatePath`. Wait for each receipt with:

```powershell
pwsh -NoProfile -NonInteractive -File .agents/skills/agent-harness/scripts/Wait-HarnessReceipt.ps1 -ReceiptPath '<absolute fresh Temp receipt path>'
```

On exit `0` (or after receipt recovery below), append the launch receipt JSON as
a fenced `json` block under `## Launch` in the envelope file and classify from
`receipt.status` and `receipt.code` while the daemon remains live; on any
non-zero exit or unusable waiter output, follow the reconciliation paragraph
below. For every retained daemon `TaskId`, once its role is verified absent —
whether the role never started, exited earlier (such as a crash or step-25 quit
omitted from release), or was stopped by `Invoke-HarnessRelease.ps1` — poll
`manage_task` `status` until the task exits naturally after
`Invoke-HarnessLaunch.ps1`'s `$ExitSidecarWaitSeconds` wait, and confirm its
exit code matches `Invoke-HarnessLaunch.ps1`'s exit-code contract for the launch
result. Never kill a live launch daemon before reconciling ownership and role
identity: stop a daemon task with `manage_task` `kill` and report it only when
its role is verified absent and the task remains live past that window; if
release reports a surviving role under worker step 41's
`release.process-survived` procedure, leave its daemon task live while retrying
or escalating with the claim held.

For desktop launch, keep the live claim and heartbeat, put that launch line
after the guard below in one `& { ... }` block with the live token and run
paths, redirect stdout to a fresh `Temp` receipt, and print `$LASTEXITCODE`. On
guard failure, keep its output and follow ownership rules before any next
command:

```powershell
$PSNativeCommandUseErrorActionPreference = $false
& '<absolute AgentHarness path>' lock heartbeat --key default --owner '<owner token>'
if ($LASTEXITCODE -ne 0) { throw "Harness ownership check failed (exit $LASTEXITCODE)." }
```

Any separate Register call uses the same durable context, original role and
state, PID, and start time.

Keep every launch result, including a failed Register or readiness wait. Use
the following release block for cleanup across calls under worker steps 39–42,
including desktop-launch abandonment or completion. Use both latest receipts,
including an earlier successful role, and the project hub's executable names
for their launch configurations without `.exe`. Use `0` and an empty timestamp
where a role never started. For `<absolute process-check state path or empty>`,
supply the original run path when the launch, Register, or Check receipts show
any role registered or leave registration uncertain, as with a failed Register
or unreadable state. Use an empty string only when the receipts establish that
no role registered, such as when no role started or only Baseline ran.

```powershell
& {
	$PSNativeCommandUseErrorActionPreference = $false
	$harness = '<absolute AgentHarness path>'
	$owner = '<owner token>'
	$state = '<absolute process-check state path or empty>'
	$roles = @(
		@{ argument = '-ServerPid'; name = '<server process name>'
			pid = <retained server PID or 0>; started = '<server startTimeUtc or empty>' }
		@{ argument = '-ClientPid'; name = '<client process name>'
			pid = <retained client PID or 0>; started = '<client startTimeUtc or empty>' }
	)
	$release = @('-AgentHarness', $harness, '-Owner', $owner)
	$held = @()
	try {
		foreach ($role in $roles) {
			if ($role.pid -eq 0) { continue }
			$process = Get-Process -Id $role.pid -ErrorAction SilentlyContinue
			if ($null -eq $process) { continue }
			$held += $process
			$name = $process.ProcessName
			if ($name -and $name -ne $role.name) { continue }
			try { $handle = $process.Handle; $started = $process.StartTime }
			catch { if ($process.HasExited) { continue }; throw }
			if ($process.HasExited) { continue }
			if ($null -ne $started -and $started.ToUniversalTime().ToString('o') -cne $role.started) { continue }
			if ($null -eq $handle -or $null -eq $started) { throw "Could not verify $($role.name) PID $($role.pid)." }
			$release += @($role.argument, $role.pid)
		}
		if ($state) { $release += @('-ProcessCheckStatePath', $state) }
		& $harness lock heartbeat --key default --owner $owner
		if ($LASTEXITCODE -ne 0) { throw "Harness ownership check failed (exit $LASTEXITCODE)." }
		pwsh -NoProfile -NonInteractive -File .agents/skills/agent-harness/scripts/Invoke-HarnessRelease.ps1 @release | Tee-Object -Variable out
		$exitCode = $LASTEXITCODE
		Add-Content -LiteralPath '<envelope path>' -Value (@('', '## Release') + @(@($out) | ForEach-Object { '', '```json', "$_", '```' }))
		"Release exit: $exitCode"
	} finally { $held | ForEach-Object { $_.Dispose() } }
}
```

For a desktop release redirect the script's stdout to its own fresh receipt.
Keep the release call even when both role arguments are omitted. If an
operation's result is missing, non-zero, or unusable, reconcile its receipt,
ownership, and role identities before any retry, fallback, or release. For a
daemon launch with a non-zero or unusable waiter result, check `manage_task`
`status` (and task stdout or the receipt path) for the launch JSON; if
recovered, continue with that launch result. If the daemon task is still running
with no launch JSON, keep both the daemon task and the claim live and report
`BLOCKED` with the retained `TaskId` and `manage_task` `status` output. If the
daemon task has already exited with no launch JSON, follow the ambiguous-result
reconciliation above.

Both processes share the absolute app-data root recorded as `appDataRoot`, so
saves, settings, caches, and replay artifacts land under this worktree instead
of the per-user AppData folder, each process in its own `game::kGameName` child.
Crash reports are always written under the `--app-data-directory` root when the
complete identity fits the fixed path buffer:
`<app-data-root>\<Game Name>\<Game-Name>-Crash-Report.txt`; otherwise the
existing `%APPDATA%` per-user location remains. A crash before the game
resolves those paths writes `Crash-Report.txt` to its working directory, which
the launch script sets to the app-data root: `<app-data-root>\Crash-Report.txt`.
That file is shared by every role launched on the root rather than tied to one,
so the process check can report it under more than one exited role.
A client Yes at the
save-to-desktop prompt, which appears only in a launch without `--agent-port`,
adds a Desktop copy; the server always adds one without asking, harness launches
included. These are the identities the process check
baselines, which is why its `-GameName` is the role's `<Game Name>`
(`<server game name>` or `<client game name>`) and its
`-ConfiguredAppDataRoot` is the same root this block launches with. A
`<Game-Name>-Crash-Report.txt` the check reports as newly written stays on disk
as evidence until the role's next launch with the same root renames it to
`<Game-Name>-Crash-Report-Pending.txt` beside it, and a reported
`<app-data-root>\Crash-Report.txt` stays there because no launch renames it;
never delete, move, or rewrite one. Each fresh client launch best-effort seeds
`pipeline.cache` and `BrdfLut.cache` from
`<RepositoryRoot>\Temp\AppData\<client game name>` (fallback
`%APPDATA%\<client game name>`) into `<AppDataDirectory>\<client game name>`;
wrapper-worktree setup pre-seeds `<worktree>\Temp\AppData\<client game name>`
so per-run roots stay warm. Stopped-server AppData recipes
([`replay.md`](replay.md)) use `<absolute app-data root>\<server game name>`,
not `%APPDATA%`.

Retain each role's launch result and `pid` (worker step 21). `reset` is
server-scoped and never clears client state under
`<absolute app-data root>\<client game name>` (project `launch.md`). Fresh
client state is the default via `AppData-$RunStamp` (enforced by
`Invoke-HarnessLaunch.ps1`); persisted-state runs reuse the recorded
`appDataRoot` (or `<absolute adopted worktree>\Temp\AppData`) with
`-ReuseAppData`.

After both generic deadline-limited `Wait-HarnessPing.ps1` readiness checks
succeed (server port `27100`, then client port `27101`), restore the minimized
agent-mode client and require a successful response confirming
`result.minimized:false` before relying on its auto-connect:

```powershell
$WindowStateResponse = '{"cmd":"window_state","params":{"minimized":false}}' |
	& '<absolute AgentHarness path>' --owner '<owner token>' --port 27101 -
if ($LASTEXITCODE -ne 0) { throw 'window_state restore failed.' }
$WindowStateResponse = $WindowStateResponse | ConvertFrom-Json
if ($WindowStateResponse.ok -ne $true -or $WindowStateResponse.result.minimized -isnot [bool] -or
	$WindowStateResponse.result.minimized) {
	throw 'window_state did not confirm result.minimized:false.'
}
```

Keep the client visible for the scenario. Once server discovery finds the local
server, the client enters gameplay by itself, so clicking `LOCAL SERVER` then
fails with `no widget matches label`. It needs `click "LOCAL SERVER"` only after
a return to the main menu from the Pause Menu, and only once discovery replaces
the disabled `SCANNING...` button with it. The server loads its exit autosave,
so use `reset` when the scenario needs fresh state.

For an approved island-footprint or island-render criterion only, run the
readiness helper after both processes launch as its own independent call. Retain
the absolute artifact path outside shell state when checking the result:

```powershell
pwsh -NoProfile -NonInteractive -File .agents/skills/agent-harness/scripts/Wait-IslandSceneReady.ps1 -AgentHarness '<absolute AgentHarness path>' -Owner '<owner token>' -ClientPort 27101 -TimeoutSeconds 120 -ArtifactPath '<absolute artifact path>' -ProcessCheckStatePath '<absolute process-check state path>'
```

Require exit `0` from that call; on any other exit the readiness gate failed —
inspect `<absolute artifact path>` and report the criterion blocked, and treat
artifact `Code:ProcessUnexpectedExit` as a crashed client rather than a slow
one. Then require the artifact evidence itself:

```powershell
$IslandReadinessArtifact = '<absolute artifact path>'
$IslandReadiness = Get-Content -Raw -LiteralPath $IslandReadinessArtifact | ConvertFrom-Json -Depth 100
if ($IslandReadiness.SchemaVersion -cne 'broken-engine-island-scene-readiness/v1' -or
	$IslandReadiness.Status -cne 'success' -or $IslandReadiness.Code -cne 'ready' -or
	$IslandReadiness.Ready -isnot [bool] -or -not $IslandReadiness.Ready) {
	throw "Invalid island readiness evidence: '$IslandReadinessArtifact'."
}
```

This is a criterion-specific gate, not general launch readiness. It holds the
client visible and proves a ready client tick plus two stable complete footprint
samples.

### Log-file provenance

For live log-marker checks on a role's `--log-file`, pass a fresh nonexistent
`-LogFile` on `-ReuseAppData`. Before reading live markers or recording a
baseline offset, send `flush_logs` to that role and confirm its `--log-file` is
readable and has `Using explicit AppData directory` matching `appDataRoot`
(else `BLOCKED`). Post-exit checks (such as `DEBUG_BREAK at` after release or
early crash) read `--log-file` directly without `flush_logs` or this gate.

## Normal launch

For a user request to launch the game for their own play or testing, one command
takes the harness lock, starts the server and client with ordinary visible
windows, loopback and per-user settings, and releases the lock. The client's
fullscreen state follows
[`Engine/Source/AGENTS.md`](../../../../Engine/Source/AGENTS.md)
`## Startup and Main Loop`. Run directly on a working host, or via granted
desktop execution if needed for window lifetime. On Antigravity CLI
([why](../../../../Documents/Investigations/ChangeWorkflow/AntigravityWorkaroundCleanup.md)),
or when neither is available, give the user the block below to run from the
adopted worktree and collect a fresh `Temp` receipt and the exit code before any
next command.

```powershell
pwsh -NoProfile -NonInteractive -File .agents/skills/agent-harness/scripts/Invoke-NormalLaunch.ps1 -RepositoryRoot '<absolute adopted worktree>' -Project '<Project>'
```

For `/analyze-gpu-stall`, add `-Configuration Profile` for the slow-operation
warnings (`kbProfilingFrameSpike`) and
`-ClientLog '<absolute Profile client log path>'`.

Run it in the foreground under worker step 5's timeout and background-wait
rules. With no receipt, check in this order, because a launch that still waits
can start the game later: first that no process still runs
`Invoke-NormalLaunch.ps1` for this worktree, then that neither this worktree's
server nor its client runs. Run the command again only when all three are
absent; otherwise report that the first launch may still be waiting or may have
started the game.

A claim that did not pass started nothing; route the receipt's `claim.code`:

- `claim.wait-timeout`: run the same command again, with no limit.
- `claim.foreign-owner`: run worker steps 12-14 with the `claim` result, using
  step 1's fixed ports and step 13's executable set beneath the reported owner
  worktree. Then free the old lock with the `-OwnedRolesOnly` call in
  `## Launch`, without a PID, passing the result's `agentHarness` and
  `currentOwner.owner`, and run the launch command again. Report a `BLOCKED`
  takeover or a failed release to the user and launch nothing.
- `claim.owner-unverifiable` or `claim.own-session-stranded`: report the holder
  fields worker step 7 names to the user. On the user's direction to take that
  lock over, run the command again with `-TakeoverOwner '<currentOwner.owner>'`.
- `claim.lost-uncertain`, any other code, or a null `claim`: report it with
  `launchError` to the user.

After a claim that passed, run the command again when the receipt's
`openProgramRetry` is true; the claim then waits for the open game or
ModelViewer to close. Report any other non-zero exit with `launchError`, the
release fields, and any started PID, and do not run the command again.

Leave the windows for the user to close. The client auto-connects only when
the project's `kbAutoConnect` (`Projects/<Project>/Source/Pch.h`) is true for
the launched configuration; otherwise the user clicks `LOCAL SERVER` on the
main menu.
