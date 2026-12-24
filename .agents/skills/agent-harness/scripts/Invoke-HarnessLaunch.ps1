# Launch one harness role: baseline its crash-report candidates, refuse Shared data that differs from
# this worktree's build record, start the game with the harness argument set, register and check the
# process, and wait for its port to answer ping.
# The baseline runs before the data comparison, so a refused launch or relaunch leaves the role
# baselined and unregistered, never holding a stale registration for release's entry check. The data
# is compared once, before the start; a change between that comparison and the game loading its data
# is assumed never to happen, so nothing after the start compares again.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $RepositoryRoot,
	[Parameter(Mandatory)][ValidateSet('server', 'client', 'client-b')][string] $Role,
	# The claim result's gameDataDirectory, or the derived Temp copy of it that agent-harness worker.md
	# step 5 permits.
	[Parameter(Mandatory)][string] $GameDataDirectory,
	[Parameter(Mandatory)][string] $AgentHarness,
	[Parameter(Mandatory)][string] $Owner,
	[Parameter(Mandatory)][string] $ProcessCheckStatePath,
	[Parameter(Mandatory)][string] $AppDataDirectory,
	[Parameter(Mandatory)][string] $LogFile,
	# The role's crash-report game name.
	[Parameter(Mandatory)][string] $GameName,
	# The first server launch only, never a relaunch. While the mutex every game's client and ModelViewer
	# share exists, a client or viewer is open, so the server first waits a bounded time for it to exit,
	# then refuses with launch.client-running instead of starting beside it.
	[switch] $WaitForClientExit,
	[string] $Configuration = 'Debug',
	# Client roles only: omit --windowed 1600x900.
	[switch] $NativeResolution,
	# Client roles only: add --renderdoc.
	[switch] $RenderDoc,
	# Omit --loopback-only for a cross-machine launch.
	[switch] $CrossMachine,
	# Keep the launch shell open until the started role exits (for kill-on-close Job Object hosts).
	[switch] $KeepAlive,
	# Allow launching into an existing <AppDataDirectory>\<GameName> directory (relaunch or persisted-state scenarios).
	[switch] $ReuseAppData,
	# Optional fully qualified path where the completion JSON is written atomically before any wait.
	[string] $ReceiptPath = ''
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
# ValidateSet binds any casing, while the role comparisons below and the process check's role
# matching are case-sensitive.
$Role = $Role.ToLowerInvariant()

$MaximumMessageLength = 256
$PingTimeoutSeconds = 120
$ExitSidecarWaitSeconds = 2
$ExitSidecarPollMilliseconds = 100
$ExitSchemaVersion = 'broken-engine-harness-process-exit/v1'
$RolePorts = @{ 'server' = 27100; 'client' = 27101; 'client-b' = 27102 }
$process = $null
$script:ReceiptFilePath = $null
$script:RegisterSucceeded = $false

$result = [ordered]@{
	schemaVersion = 'broken-engine-harness-launch/v1'
	status = 'error'
	code = 'internal.error'
	message = 'Harness launch did not run.'
	role = $Role
	port = $RolePorts[$Role]
	project = $null
	gameDataDirectory = $GameDataDirectory
	pid = $null
	startTimeUtc = $null
	tick = $null
	processCheck = $null
	ping = $null
}

function Limit-Text([string] $Value, [int] $Maximum) {
	$normalized = ([string]$Value).Trim()
	if ($normalized.Length -le $Maximum) { return $normalized }
	return $normalized.Substring(0, $Maximum - 3) + '...'
}

function ConvertTo-TimestampText($Value) {
	if ($null -eq $Value) { return $null }
	if ($Value -is [datetime]) { return ([datetime]$Value).ToUniversalTime().ToString('o', [cultureinfo]::InvariantCulture) }
	return [string]$Value
}

function Wait-ExitSidecar([string] $StatePath, [string] $RoleName, [int] $ProcessId, [string] $StartTimeUtc) {
	$sidecarPath = Join-Path (Split-Path -Parent $StatePath) "$RoleName-$ProcessId-exit.json"
	$deadline = [datetime]::UtcNow.AddSeconds($ExitSidecarWaitSeconds)
	while ($true) {
		try {
			if (Test-Path -LiteralPath $sidecarPath -PathType Leaf) {
				$sidecar = Get-Content -LiteralPath $sidecarPath -Raw | ConvertFrom-Json -Depth 32
				if ($null -ne $sidecar) {
					$hasFields = $true
					foreach ($name in @('schemaVersion', 'processId', 'startTimeUtc', 'bound', 'exitCode')) {
						if ($null -eq $sidecar.PSObject.Properties[$name]) { $hasFields = $false; break }
					}
					if ($hasFields -and
						[string]$sidecar.schemaVersion -ceq $ExitSchemaVersion -and
						$null -ne $sidecar.processId -and [int]$sidecar.processId -eq $ProcessId -and
						(ConvertTo-TimestampText $sidecar.startTimeUtc) -ceq $StartTimeUtc) {
						if ($null -ne $sidecar.exitCode -or -not [bool]$sidecar.bound) { return }
					}
				}
			}
		}
		catch {
			# Retry until deadline if the sidecar is absent or unreadable.
		}
		if ([datetime]::UtcNow -ge $deadline) { return }
		Start-Sleep -Milliseconds $ExitSidecarPollMilliseconds
	}
}

function Complete-HarnessLaunch([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message) {
	$result.status = $Status
	$result.code = $Code
	$result.message = Limit-Text $Message $MaximumMessageLength
	$json = $result | ConvertTo-Json -Depth 32 -Compress
	if (-not [string]::IsNullOrWhiteSpace($script:ReceiptFilePath)) {
		$utf8 = [Text.UTF8Encoding]::new($false)
		$bytes = $utf8.GetBytes($json)
		try {
			$receiptDirectory = Split-Path -Parent $script:ReceiptFilePath
			if ($receiptDirectory) { [IO.Directory]::CreateDirectory($receiptDirectory) | Out-Null }
			$temporaryPath = "$($script:ReceiptFilePath).tmp"
			[IO.File]::WriteAllBytes($temporaryPath, $bytes)
			[IO.File]::Move($temporaryPath, $script:ReceiptFilePath, $true)
		}
		catch {
			$result.status = 'error'
			$result.code = 'launch.receipt-write-failed'
			$result.message = Limit-Text "Could not write launch receipt '$($script:ReceiptFilePath)': $($_.Exception.Message)" $MaximumMessageLength
			$ExitCode = 1
			$bytes = $utf8.GetBytes(($result | ConvertTo-Json -Depth 32 -Compress))
		}
		$stdout = [Console]::OpenStandardOutput()
		$stdout.Write($bytes, 0, $bytes.Length)
		$stdout.Flush()
	}
	else {
		[Console]::Out.Write($json)
		[Console]::Out.Flush()
	}
	if ($KeepAlive -and $null -ne $process) {
		try {
			$process.WaitForExit()
			if ($script:RegisterSucceeded) {
				Wait-ExitSidecar $script:StatePath $Role $process.Id $result.startTimeUtc
			}
		}
		finally {
			$process.Dispose()
		}
	}
	exit $ExitCode
}

# Each helper runs as its own process, so its exit code cannot end this run, and its one JSON object
# is parsed from its captured stdout; an unparsable object is null.
function Invoke-HarnessScript([string] $ScriptName, [string[]] $Arguments) {
	$powerShell = [Environment]::ProcessPath
	if ([string]::IsNullOrWhiteSpace($powerShell)) { $powerShell = 'pwsh' }
	$raw = @(& $powerShell -NoProfile -File (Join-Path $PSScriptRoot $ScriptName) @Arguments 2>&1)
	$exitCode = $LASTEXITCODE
	$stdout = [string]::Join([Environment]::NewLine, @($raw | Where-Object { $_ -isnot [System.Management.Automation.ErrorRecord] } | ForEach-Object { [string]$_ }))
	$payload = $null
	if (-not [string]::IsNullOrWhiteSpace($stdout)) {
		try { $payload = $stdout | ConvertFrom-Json -Depth 32 } catch { $payload = $null }
	}
	return [pscustomobject]@{ ExitCode = $exitCode; Payload = $payload }
}

function Get-PayloadField($Payload, [string] $Name) {
	if ($null -eq $Payload -or -not ($Payload.PSObject.Properties.Name -ccontains $Name)) { return $null }
	return $Payload.$Name
}

function Invoke-ProcessCheckAction([string] $Action, [string] $FailureCode, [string[]] $Arguments) {
	$check = Invoke-HarnessScript 'Invoke-AgentHarnessProcessCheck.ps1' (@('-Action', $Action, '-StatePath', $script:StatePath) + $Arguments)
	$result.processCheck = $check.Payload
	if ($check.ExitCode -eq 2 -and $Action -ceq 'Check' -and $null -ne $check.Payload) {
		Complete-HarnessLaunch 2 'blocked' 'check.unexpected-exit' (Get-PayloadField $check.Payload 'message')
	}
	if ($check.ExitCode -ne 0) {
		Complete-HarnessLaunch 1 'error' $FailureCode ("Process-check $Action for role '$Role' failed with exit $($check.ExitCode): " +
			"$(Get-PayloadField $check.Payload 'code') $(Get-PayloadField $check.Payload 'message')")
	}
}

# Throws when this launch no longer holds the harness lock, so it starts nothing.
function Update-HarnessLockHeartbeat {
	$heartbeat = Invoke-AgentProcess $AgentHarness @('lock', 'heartbeat', '--key', 'default', '--owner', $Owner) $root
	if ($heartbeat.ExitCode -ne 0) {
		throw "The harness lock heartbeat failed with exit $($heartbeat.ExitCode): $($heartbeat.Stdout) $($heartbeat.Stderr)"
	}
}

try {
	$sharedScripts = Join-Path $PSScriptRoot '..\..\..\scripts'
	if (-not (Test-Path -LiteralPath (Join-Path $sharedScripts 'AgentScriptCommon.psm1'))) {
		$sharedScripts = Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'
	}
	Import-Module (Join-Path $sharedScripts 'AgentScriptCommon.psm1') -Force

	if (-not [string]::IsNullOrEmpty($ReceiptPath)) {
		if (-not [IO.Path]::IsPathFullyQualified($ReceiptPath)) {
			Complete-HarnessLaunch 1 'error' 'launch.receipt-path-invalid' "ReceiptPath must be fully qualified: '$ReceiptPath'."
		}
		$script:ReceiptFilePath = Get-AgentCanonicalPath $ReceiptPath
	}

	if ([string]::IsNullOrWhiteSpace($Owner)) { throw 'Owner must not be empty.' }
	if ([string]::IsNullOrWhiteSpace($Configuration)) { throw 'Configuration must not be empty.' }
	if (-not [IO.Path]::IsPathFullyQualified($GameDataDirectory)) { throw "GameDataDirectory must be absolute: '$GameDataDirectory'." }
	if ($Role -ceq 'server' -and ($PSBoundParameters.ContainsKey('NativeResolution') -or $PSBoundParameters.ContainsKey('RenderDoc'))) { throw '-NativeResolution and -RenderDoc apply to client roles only.' }
	if ($Role -cne 'server' -and $PSBoundParameters.ContainsKey('WaitForClientExit')) { throw '-WaitForClientExit applies to the server role only.' }

	$root = Get-AgentCanonicalPath $RepositoryRoot
	if (-not (Test-Path -LiteralPath $root -PathType Container)) {
		Complete-HarnessLaunch 1 'error' 'launch.repository-missing' "RepositoryRoot is not a directory: '$root'."
	}
	$dataDirectory = Get-AgentCanonicalPath $GameDataDirectory
	$result.gameDataDirectory = $dataDirectory
	$appDataRoot = Get-AgentCanonicalPath $AppDataDirectory
	$logPath = Get-AgentCanonicalPath $LogFile
	$script:StatePath = Get-AgentCanonicalPath $ProcessCheckStatePath

	$launch = Get-AgentHarnessLaunchConfiguration $root $dataDirectory $Configuration
	$result.project = $launch.Project
	if ($null -ne $launch.Failure) { Complete-HarnessLaunch 1 'error' "launch.$($launch.Failure)" $launch.Message }

	Invoke-ProcessCheckAction 'Baseline' 'launch.baseline-failed' @('-Role', $Role, '-GameName', $GameName, '-ConfiguredAppDataRoot', $appDataRoot)

	# Every game's server shares one single-instance mutex per Windows session, and every game's client
	# and ModelViewer share another, so a role started while its mutex exists exits at once. The launch
	# therefore waits a bounded time for a holder from any game to exit before it refuses. A relaunch
	# reaches here only after this run's own PID for the role exited, which removed its mutex. The wait
	# comes before the data comparison, so data that changes meanwhile is still caught. The heartbeat on
	# both sides keeps this launch's own harness lock from going stale, for a refused launch too.
	$clientMutexName = Get-AgentInstanceMutexName 'client'
	$roleMutexName = if ($Role -ceq 'server') { Get-AgentInstanceMutexName 'server' } else { $clientMutexName }
	$mutexNames = @($roleMutexName)
	if ($WaitForClientExit) { $mutexNames += $clientMutexName }
	Update-HarnessLockHeartbeat
	$heldName = Wait-AgentNamedMutexAbsent $mutexNames
	Update-HarnessLockHeartbeat
	if ($null -ne $heldName) {
		$heldCode = if ($heldName -ceq $roleMutexName) { "launch.$Role-running" } else { 'launch.client-running' }
		$holder = if ($heldName -ceq $clientMutexName) { 'a game client or ModelViewer' } else { 'a game server' }
		Complete-HarnessLaunch 2 'blocked' $heldCode ("The '$heldName' single-instance mutex, shared by every game, did not become free " +
			"within the bounded wait: $holder is already running, so no harness $Role was started.")
	}

	$recordTarget = if ($Role -ceq 'server') { 'Server' } else { 'Client' }
	$dataChange = Compare-AgentSharedDataRecord $root $dataDirectory $launch.Project $recordTarget $Configuration
	if ($null -ne $dataChange) { Complete-HarnessLaunch 2 'blocked' $dataChange.Code $dataChange.Message }

	$roleAppData = Join-Path $appDataRoot $GameName
	$roleAppDataExists = Test-Path -LiteralPath $roleAppData
	if ($roleAppDataExists -and -not $ReuseAppData) {
		Complete-HarnessLaunch 1 'error' 'launch.appdata-exists' ("App-data directory '$roleAppData' already exists; " +
			"use a fresh -AppDataDirectory or pass -ReuseAppData for deliberate relaunch or persisted-state runs.")
	}
	[IO.Directory]::CreateDirectory($appDataRoot) | Out-Null

	$executable = Join-Path $launch.OutputDirectory $(if ($Role -ceq 'server') { $launch.ServerExe } else { $launch.ClientExe })
	# Start-Process joins ArgumentList items. An app-data filesystem root retains its trailing
	# backslash after canonicalization, so double it before the closing quote.
	$gameArguments = @(
		'--agent-port', "$($result.port)",
		'--data-directory', ('"' + $dataDirectory + '"'),
		'--app-data-directory', ('"' + ($appDataRoot -replace '(\\+)$', '$1$1') + '"'),
		'--log-file', ('"' + $logPath + '"'))
	if (-not $CrossMachine) { $gameArguments += '--loopback-only' }
	if ($Role -cne 'server' -and -not $NativeResolution) { $gameArguments += @('--windowed', '1600x900') }
	if ($RenderDoc) { $gameArguments += '--renderdoc' }
	if ($Role -cne 'server' -and -not $roleAppDataExists) {
		try {
			$cacheSources = @()
			foreach ($cacheName in @('pipeline.cache', 'BrdfLut.cache')) {
				$worktreeCache = Join-Path $root "Temp\AppData\$GameName\$cacheName"
				if (Test-Path -LiteralPath $worktreeCache -PathType Leaf) {
					$cacheSources += $worktreeCache
				}
				elseif (-not [string]::IsNullOrWhiteSpace($env:APPDATA)) {
					$userCache = Join-Path $env:APPDATA "$GameName\$cacheName"
					if (Test-Path -LiteralPath $userCache -PathType Leaf) { $cacheSources += $userCache }
				}
			}
			if ($cacheSources.Count -ne 0) {
				New-Item -ItemType Directory -Path $roleAppData -Force | Out-Null
				foreach ($cacheSource in $cacheSources) {
					Copy-Item -LiteralPath $cacheSource -Destination $roleAppData -Force
				}
			}
		}
		catch {
			# Best-effort speedup only; keep stdout clean for the single JSON object.
		}
	}
	try {
		$process = Start-Process -FilePath $executable -ArgumentList $gameArguments -WorkingDirectory $appDataRoot -WindowStyle Hidden -PassThru -ErrorAction Stop
	}
	catch {
		Complete-HarnessLaunch 1 'error' 'launch.start-failed' "Role '$Role' could not start '$executable': $($_.Exception.Message)"
	}
	$result.pid = $process.Id
	$result.startTimeUtc = $process.StartTime.ToUniversalTime().ToString('o')

	Invoke-ProcessCheckAction 'Register' 'launch.register-failed' @('-Role', $Role, '-ProcessId', "$($process.Id)", '-StartTimeUtc', $result.startTimeUtc)
	$script:RegisterSucceeded = $true
	# Checked before the readiness wait, so a process that died during startup is caught against its
	# true pre-launch baseline.
	Invoke-ProcessCheckAction 'Check' 'launch.check-failed' @()

	$ping = Invoke-HarnessScript 'Wait-HarnessPing.ps1' @(
		'-AgentHarness', $AgentHarness, '-Owner', $Owner, '-Port', "$($result.port)",
		'-TimeoutSeconds', "$PingTimeoutSeconds", '-ProcessCheckStatePath', $script:StatePath)
	$result.ping = $ping.Payload
	$result.tick = Get-PayloadField $ping.Payload 'tick'
	$pingCode = Get-PayloadField $ping.Payload 'code'
	$pingMessage = Get-PayloadField $ping.Payload 'message'
	if ($ping.ExitCode -eq 0) {
		Complete-HarnessLaunch 0 'pass' 'ok' "Role '$Role' launched as PID $($process.Id) and port $($result.port) answered ping with tick $($result.tick)."
	}
	if ($ping.ExitCode -eq 2 -and $null -ne $pingCode) { Complete-HarnessLaunch 2 'blocked' $pingCode $pingMessage }
	Complete-HarnessLaunch 1 'error' 'launch.ping-failed' "The readiness wait on port $($result.port) failed with exit $($ping.ExitCode): $pingCode $pingMessage"
}
catch {
	Complete-HarnessLaunch 1 'error' 'internal.error' $_.Exception.Message
}
