# Run the whole harness lifecycle release: refresh the lock's heartbeat, match each supplied PID and
# start time to a live process, quit a matched role while it is the sole listener on its port, wait for
# every matched role, kill one that survived, and release the lock only when each of them is gone.
# No other process is ever quit or stopped. The script does not release the lock when a role survives or
# when a live PID cannot be verified, which ends the script before anything is quit. Safe to call after
# a crashed run, and without a PID when no role started.
# With -ProcessCheckStatePath, one advisory crash check runs before the first quit and only reports.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $AgentHarness,
	[Parameter(Mandatory)][string] $Owner,
	[ValidateRange(0, 2147483647)][int] $ServerPid = 0,
	[ValidateRange(0, 2147483647)][int] $ClientPid = 0,
	# The launch receipt's startTimeUtc text, required with the PID of a role that may still be alive.
	[string] $ServerStartTimeUtc = '',
	[string] $ClientStartTimeUtc = '',
	[ValidateRange(1, 65535)][int] $ServerPort = 27100,
	[ValidateRange(1, 65535)][int] $ClientPort = 27101,
	[string] $Key = 'default',
	[string] $ProcessCheckStatePath = '',
	[ValidateRange(1, 600)][int] $TimeoutSeconds = 60
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$MaximumMessageLength = 256
$QuitTimeoutMilliseconds = 3000
$PollMilliseconds = 250
$StopConfirmMilliseconds = 2000

$result = [ordered]@{
	schemaVersion = 'broken-engine-harness-release/v1'
	status = 'error'
	code = 'internal.error'
	message = 'Harness release did not run.'
	owner = $Owner
	key = $Key
	agentHarness = $AgentHarness
	timeoutSeconds = $TimeoutSeconds
	crashFindings = @()
	processCheckNote = $null
	quits = @()
	processes = @()
	survivingPids = @()
	lockRelease = [ordered]@{ attempted = $false; exitCode = $null; detail = $null }
}

function Limit-Text([string] $Value, [int] $Maximum) {
	$normalized = ([string]$Value).Trim()
	if ($normalized.Length -le $Maximum) { return $normalized }
	return $normalized.Substring(0, $Maximum - 3) + '...'
}

function Complete-HarnessRelease([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message) {
	$result.status = $Status
	$result.code = $Code
	$result.message = Limit-Text $Message $MaximumMessageLength
	[Console]::Out.Write(($result | ConvertTo-Json -Depth 32 -Compress))
	exit $ExitCode
}

function Invoke-NativeCapture([string] $FilePath, [string[]] $Arguments) {
	$raw = @(& $FilePath @Arguments 2>&1)
	$exitCode = $LASTEXITCODE
	$standard = @($raw | Where-Object { $_ -isnot [System.Management.Automation.ErrorRecord] })
	$failed = @($raw | Where-Object { $_ -is [System.Management.Automation.ErrorRecord] })
	return [pscustomobject]@{
		ExitCode = $exitCode
		Stdout = [string]::Join([Environment]::NewLine, @($standard | ForEach-Object { [string]$_ }))
		Stderr = [string]::Join([Environment]::NewLine, @($failed | ForEach-Object { [string]$_ }))
	}
}

# Ends the script after AgentHarness did not accept 'lock heartbeat' or 'lock release'.
function Complete-LockFailure([string] $Verb, $Call) {
	if ($Call.ExitCode -eq 2) {
		if ($Call.Stdout -cmatch '"held"\s*:\s*false') {
			Complete-HarnessRelease 1 'error' 'release.lock-absent' "lock $Verb found no harness lock '$Key'; coordination state was removed outside this script."
		}
		Complete-HarnessRelease 1 'error' 'release.lock-owner-mismatch' "lock $Verb rejected owner $Owner for harness lock '$Key'; the lock is held by another owner."
	}
	Complete-HarnessRelease 1 'error' 'release.lock-failed' "lock $Verb failed with exit $($Call.ExitCode): $($Call.Stderr)"
}

try {
	if ([string]::IsNullOrWhiteSpace($Owner)) { throw 'Owner must not be empty.' }
	if ([string]::IsNullOrWhiteSpace($Key)) { throw 'Key must not be empty.' }
	if (-not (Test-Path -LiteralPath $AgentHarness -PathType Leaf)) {
		Complete-HarnessRelease 1 'error' 'release.harness-missing' "AgentHarness executable is missing: '$AgentHarness'."
	}
	$harness = (Resolve-Path -LiteralPath $AgentHarness).Path
	$result.agentHarness = $harness

	$heartbeat = Invoke-NativeCapture $harness @('lock', 'heartbeat', '--key', $Key, '--owner', $Owner)
	if ($heartbeat.ExitCode -ne 0) { Complete-LockFailure 'heartbeat' $heartbeat }

	$roles = @(
		[pscustomobject]@{ Role = 'server'; Port = $ServerPort; ProcessId = $ServerPid; StartTimeUtc = $ServerStartTimeUtc
			Process = $null; State = 'already-absent'; StopAttempted = $false }
		[pscustomobject]@{ Role = 'client'; Port = $ClientPort; ProcessId = $ClientPid; StartTimeUtc = $ClientStartTimeUtc
			Process = $null; State = 'already-absent'; StopAttempted = $false })
	foreach ($role in $roles) {
		if ($role.ProcessId -eq 0) { continue }
		$process = Get-Process -Id $role.ProcessId -ErrorAction SilentlyContinue
		if ($null -eq $process) { continue }
		# The handle is opened before the start time is read, so the PID cannot be reused in between.
		# PowerShell returns $null for a property Windows does not let this shell read.
		$handle = $process.Handle
		$started = $process.StartTime
		if ($process.HasExited) { continue }
		$parsed = [datetime]::MinValue
		$comparable = $null -ne $started -and [datetime]::TryParseExact($role.StartTimeUtc, "yyyy-MM-dd'T'HH:mm:ss.fffffff'Z'",
			[cultureinfo]::InvariantCulture, [Globalization.DateTimeStyles]::None, [ref]$parsed)
		if ($comparable -and $started.ToUniversalTime().ToString('o') -cne $role.StartTimeUtc) { continue }
		if (-not $comparable -or $null -eq $handle) {
			Complete-HarnessRelease 1 'error' 'release.role-unverified' "Live $($role.Role) PID $($role.ProcessId) could not be verified by its start time and handle; nothing was quit and the claim stays held."
		}
		$role.Process = $process
		$role.State = 'alive'
	}

	# Quitting or killing a role destroys the live evidence a crash check reads, so the one check runs
	# before the first quit. It reports an exit only once, so it runs after the heartbeat and the role
	# verification, either of which can end the script. It is advisory: findings never change cleanup, its
	# ordering, or the exit code, and nothing here touches a crash report or its evidence directory.
	if (-not [string]::IsNullOrWhiteSpace($ProcessCheckStatePath)) {
		# Every checker failure is a note: this local catch keeps it out of the outer catch, which would
		# otherwise turn an advisory problem into an error exit. The checker runs in its own process so
		# that its own exit code cannot end this run.
		$findings = $null
		$note = 'process check produced no result.'
		try {
			$check = Invoke-NativeCapture 'pwsh' @(
				'-NoProfile', '-File', (Join-Path $PSScriptRoot 'Invoke-AgentHarnessProcessCheck.ps1'),
				'-Action', 'Check', '-StatePath', $ProcessCheckStatePath)
			$parsed = ConvertFrom-Json $check.Stdout
			# The checker adds 'findings' only when Check completed, so its absence is the checker's
			# own failure report and the note carries that report instead of a missing-property error.
			if ($parsed.PSObject.Properties['findings']) {
				$findings = $parsed.findings
			}
			else {
				$note = "process check reported no findings: exit $($check.ExitCode), status '$($parsed.status)', code '$($parsed.code)': $($parsed.message)"
			}
		}
		catch {
			$note = "process check could not be run: $($_.Exception.Message)"
		}
		if ($null -ne $findings) {
			$result.crashFindings = @($findings)
		}
		else {
			$result.processCheckNote = Limit-Text $note $MaximumMessageLength
		}
	}

	$quits = @()
	foreach ($role in $roles) {
		$listeners = @(Get-NetTCPConnection -State Listen -LocalPort $role.Port -ErrorAction SilentlyContinue |
			ForEach-Object { [int]$_.OwningProcess } | Sort-Object -Unique)
		if ($null -eq $role.Process -or $listeners.Count -ne 1 -or $listeners[0] -ne $role.ProcessId) {
			$quits += [ordered]@{ role = $role.Role; port = $role.Port; exitCode = $null; accepted = $false
				detail = "not quit: $($null -eq $role.Process ? 'no live process was matched to this role' : "PID $($role.ProcessId) is not the sole listener; listeners: $($listeners.Count -gt 0 ? $listeners -join ', ' : 'none')")." }
			continue
		}
		# A role that stops answering would otherwise consume the full default budget, so each quit is short.
		$quit = Invoke-NativeCapture $harness @(
			'--owner', $Owner, '--port', "$($role.Port)", '--timeout-ms', "$QuitTimeoutMilliseconds", '{"cmd":"quit"}')
		$quits += [ordered]@{
			role = $role.Role
			port = $role.Port
			exitCode = $quit.ExitCode
			accepted = ($quit.ExitCode -eq 0)
			detail = Limit-Text (($quit.Stdout, $quit.Stderr) -join ' ') $MaximumMessageLength
		}
	}
	$result.quits = $quits

	$stopwatch = [Diagnostics.Stopwatch]::StartNew()
	$deadlineMilliseconds = $TimeoutSeconds * 1000
	while (@($roles | Where-Object { $_.State -ceq 'alive' }).Count -gt 0 -and
		$stopwatch.ElapsedMilliseconds -lt $deadlineMilliseconds) {
		# Sleeping a full interval past the deadline would exceed the bounded wait the caller asked for.
		$remainingMilliseconds = $deadlineMilliseconds - [int]$stopwatch.ElapsedMilliseconds
		Start-Sleep -Milliseconds ([Math]::Min($PollMilliseconds, $remainingMilliseconds))
		foreach ($role in @($roles | Where-Object { $_.State -ceq 'alive' })) {
			if ($role.Process.HasExited) { $role.State = 'exited' }
		}
	}

	foreach ($role in @($roles | Where-Object { $_.State -ceq 'alive' })) {
		# The role was still running after the bounded wait, whether or not it was sent a quit.
		$role.StopAttempted = $true
		try { $role.Process.Kill() } catch { }
		$stopWatchdog = [Diagnostics.Stopwatch]::StartNew()
		while ($stopWatchdog.ElapsedMilliseconds -lt $StopConfirmMilliseconds) {
			if ($role.Process.HasExited) {
				$role.State = 'stopped'
				break
			}
			Start-Sleep -Milliseconds $PollMilliseconds
		}
	}

	$result.processes = @($roles | Where-Object { $_.ProcessId -gt 0 } | ForEach-Object {
		[ordered]@{ role = $_.Role; pid = $_.ProcessId; state = $_.State; stopAttempted = $_.StopAttempted }
	})
	$surviving = @($roles | Where-Object { $_.State -ceq 'alive' } | ForEach-Object { $_.ProcessId })
	$result.survivingPids = $surviving
	if ($surviving.Count -gt 0) {
		# Releasing ownership while a harness process is still running is never the automatic outcome:
		# this returns before the lock release call below.
		Complete-HarnessRelease 2 'blocked' 'release.process-survived' "Harness process(es) $($surviving -join ', ') still ran after the stop; this script did not release the lock."
	}

	$release = Invoke-NativeCapture $harness @('lock', 'release', '--key', $Key, '--owner', $Owner)
	$result.lockRelease.attempted = $true
	$result.lockRelease.exitCode = $release.ExitCode
	$result.lockRelease.detail = Limit-Text (($release.Stdout, $release.Stderr) -join ' ') $MaximumMessageLength
	if ($release.ExitCode -ne 0) { Complete-LockFailure 'release' $release }
	Complete-HarnessRelease 0 'pass' 'ok' "Harness lock '$Key' released by owner $Owner."
}
catch {
	Complete-HarnessRelease 1 'error' 'internal.error' $_.Exception.Message
}
