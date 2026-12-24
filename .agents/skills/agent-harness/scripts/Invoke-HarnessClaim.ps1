# Read the game data directory from the project's build records, require the project executables,
# provision the checkout, resolve AgentHarness, take the caller's -Owner token or mint one, and claim
# the harness lock. Provisioning runs once and only the wait repeats. While a server of any game project
# in the checkout, started without --agent-port, is running no claim is made: that server holds the
# per-Windows-session single-instance mutex every game's server shares, so no harness server can start
# beside it. A claim that succeeds while such a server has appeared meanwhile is released with this
# invocation's own owner token and the wait goes on. A lock already held under this
# invocation's own owner token, taken by an earlier invocation with the same -Owner whose result was
# lost, counts as a claim that succeeds. The session label the claim records
# carries the PID and start time of this invocation's agent CLI ancestor when one is found, and is the
# plain -Session value otherwise. A holder under another owner token is waited out, never stolen from:
# once its heartbeat is stale the wait ends with claim.foreign-owner after its recorded agent CLI
# process ended or when that process is this invocation's own agent CLI for this worktree and not
# labeled normal-launch, with claim.own-session-stranded for any other stale holder under this
# invocation's own agent CLI, and with claim.owner-unverifiable when its label records no such
# process — except when -TakeoverOwner equals the stale holder's owner token, in which case those two
# outcomes end with claim.foreign-owner instead. Nothing touches the holder's processes, heartbeat, or
# claim.
# The whole wait is bounded by $WaitBudgetSeconds, which then ends with claim.wait-timeout for the
# caller to re-invoke. An ended wait reports the holder record the last claim attempt itself printed,
# or no holder when the wait ended on such a server.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $RepositoryRoot,
	[Parameter(Mandatory)][string] $Session,
	# Re-invoking after an invocation of this -Session lost its result: end with claim.lost-uncertain
	# while a claim of this -Session for this worktree still runs.
	[switch] $LostClaim,
	# The owner token to claim under, a canonical lowercase GUID the caller created; minted here when
	# omitted. A caller passing the same -Owner on every re-invocation of a claim recovers a lost result.
	[string] $Owner = '',
	# A stale holder's owner token that the user authorized taking over; when it matches a stale
	# claim.owner-unverifiable or claim.own-session-stranded holder (another worktree, unqualified
	# worktree, or normal-launch), the script ends with claim.foreign-owner instead.
	[string] $TakeoverOwner = '',
	# The game project. Its build records hold the GameDataDirectory each build passed to MSBuild,
	# which the claim reads instead of taking a data directory from the caller.
	[Parameter(Mandatory)][string] $Project,
	[string] $Key = 'default',
	[string] $Configuration = 'Debug',
	# The caller declares that this session's scenario launches only the server, which narrows the
	# existence check below to the server executable. It is never inferred from the command document.
	[switch] $ServerOnly
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$MaximumMessageLength = 256
$MaximumOutputCharacters = 2048
$PollMilliseconds = 5000
# A holder's heartbeat older than this is stale; only a stale holder's recorded owner process is
# tested for liveness.
$StaleHeartbeatSeconds = 300
# The whole claim wait, on a foreign holder or on a server of any game project started without --agent-port,
# is timed from after provisioning and stays under Claude Code's default 600000 ms tool cap. It outlasts
# $StaleHeartbeatSeconds, so a holder whose owner process ended and that stops heartbeating is still
# reported within one invocation unless waiting on such a server used up the budget.
$WaitBudgetSeconds = 480

$result = [ordered]@{
	schemaVersion = 'broken-engine-harness-claim/v1'
	status = 'error'
	code = 'internal.error'
	message = 'Harness claim did not run.'
	repositoryRoot = $RepositoryRoot
	session = $Session
	key = $Key
	gameDataDirectory = $null
	project = $null
	owner = $null
	agentHarness = $null
	claim = $null
	currentOwner = $null
	packVersion = $null
	provision = $null
}

function Limit-Text([string] $Value, [int] $Maximum) {
	$normalized = ([string]$Value).Trim()
	if ($normalized.Length -le $Maximum) { return $normalized }
	return $normalized.Substring(0, $Maximum - 3) + '...'
}

function Limit-TrailingText([string] $Value, [int] $Maximum) {
	$normalized = ([string]$Value).Trim()
	if ($normalized.Length -le $Maximum) { return $normalized }
	return '...' + $normalized.Substring($normalized.Length - ($Maximum - 3))
}

function Complete-HarnessClaim([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message) {
	$result.status = $Status
	$result.code = $Code
	$result.message = Limit-Text $Message $MaximumMessageLength
	[Console]::Out.Write(($result | ConvertTo-Json -Depth 32 -Compress))
	exit $ExitCode
}

# Uses Process directly because PowerShell's '&' launches /SUBSYSTEM:WINDOWS executables
# asynchronously without waiting for exit or capturing redirected stderr.
function Invoke-NativeCapture([string] $FilePath, [string[]] $Arguments) {
	$utf8 = [Text.UTF8Encoding]::new($false)
	$startInfo = [System.Diagnostics.ProcessStartInfo]::new()
	$startInfo.FileName = $FilePath
	$startInfo.UseShellExecute = $false
	$startInfo.CreateNoWindow = $true
	$startInfo.RedirectStandardOutput = $true
	$startInfo.RedirectStandardError = $true
	$startInfo.StandardOutputEncoding = $utf8
	$startInfo.StandardErrorEncoding = $utf8
	foreach ($argument in $Arguments) {
		[void]$startInfo.ArgumentList.Add($argument)
	}
	$process = [System.Diagnostics.Process]::new()
	$process.StartInfo = $startInfo
	try {
		if (-not $process.Start()) {
			throw "Could not start '$FilePath'."
		}
		$stdoutTask = $process.StandardOutput.ReadToEndAsync()
		$stderrTask = $process.StandardError.ReadToEndAsync()
		$process.WaitForExit()
		return [pscustomobject]@{
			ExitCode = $process.ExitCode
			Stdout = $stdoutTask.GetAwaiter().GetResult()
			Stderr = $stderrTask.GetAwaiter().GetResult()
		}
	}
	finally {
		$process.Dispose()
	}
}

function ConvertFrom-LockOutput([string] $Text) {
	if ([string]::IsNullOrWhiteSpace($Text)) { return $null }
	try { return $Text | ConvertFrom-Json -Depth 32 } catch { return $null }
}

function Get-LockField($Record, [string] $Name) {
	if ($null -eq $Record -or -not ($Record.PSObject.Properties.Name -ccontains $Name)) { return $null }
	return $Record.$Name
}

# ConvertFrom-Json turns an ISO-8601 timestamp into [datetime], so both forms are normalized here.
function ConvertTo-LockUtc($Value) {
	if ($Value -is [datetime]) { return ([datetime]$Value).ToUniversalTime() }
	if ($Value -is [string]) {
		try {
			return [datetime]::Parse($Value, [cultureinfo]::InvariantCulture,
				[Globalization.DateTimeStyles]::AdjustToUniversal -bor [Globalization.DateTimeStyles]::AssumeUniversal)
		}
		catch { return $null }
	}
	return $null
}

function Set-HarnessClaimCurrentOwner($Record) {
	$claimedAt = Get-LockField $Record 'claimedAt'
	$claimedUtc = ConvertTo-LockUtc $claimedAt
	$holdSeconds = $null
	$claimedAtText = [string]$claimedAt
	if ($null -ne $claimedUtc) {
		$holdSeconds = [Math]::Round(([datetime]::UtcNow - $claimedUtc).TotalSeconds, 3)
		$claimedAtText = $claimedUtc.ToString('yyyy-MM-ddTHH:mm:ss.fffZ', [cultureinfo]::InvariantCulture)
	}
	$result.currentOwner = [ordered]@{
		owner = Get-LockField $Record 'owner'
		session = Get-LockField $Record 'session'
		worktree = Get-LockField $Record 'worktree'
		claimedAt = $claimedAtText
		heartbeatAt = Get-LockField $Record 'heartbeatAt'
		holdSeconds = $holdSeconds
		record = $Record
	}
}

# A null CommandLine casts to empty, so a server whose command line cannot be read counts as started
# without --agent-port.
function Get-NonAgentGameServers {
	$filter = @(Get-AgentGameProjects $root | ForEach-Object { "Name LIKE '${_}Server%'" }) -join ' OR '
	return @(Get-CimInstance Win32_Process -Filter $filter |
		Where-Object { [string]$_.CommandLine -notmatch '--agent-port' })
}

try {
	if ([string]::IsNullOrWhiteSpace($Session)) { throw 'Session must not be empty.' }
	if ([string]::IsNullOrWhiteSpace($Key)) { throw 'Key must not be empty.' }
	if ([string]::IsNullOrWhiteSpace($Configuration)) { throw 'Configuration must not be empty.' }
	if (-not [string]::IsNullOrWhiteSpace($Owner) -and $Owner -cnotmatch '^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$') {
		throw 'Owner must be a canonical lowercase GUID (8-4-4-4-12 lowercase hex digits).'
	}

	$sharedScripts = Join-Path $PSScriptRoot '..\..\..\scripts'
	if (-not (Test-Path -LiteralPath (Join-Path $sharedScripts 'AgentScriptCommon.psm1'))) {
		$sharedScripts = Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'
	}
	Import-Module (Join-Path $sharedScripts 'AgentScriptCommon.psm1') -Force
	$root = Get-AgentCanonicalPath $RepositoryRoot
	$result.repositoryRoot = $root
	if (-not (Test-Path -LiteralPath $root -PathType Container)) {
		Complete-HarnessClaim 1 'error' 'claim.repository-missing' "RepositoryRoot is not a directory: '$root'."
	}

	$provisioner = [IO.Path]::GetFullPath((Join-Path $sharedScripts 'Provision-WorktreeThirdParty.ps1'))
	if (-not (Test-Path -LiteralPath $provisioner -PathType Leaf)) {
		Complete-HarnessClaim 1 'error' 'claim.provisioner-missing' "Provisioning script is missing: '$provisioner'."
	}

	# The data directory is the one each build passed to MSBuild, so it is read from the build records
	# here, before provisioning and before the lock. Server and Client executables built against
	# different directories cannot share one launch.
	$recordTargets = @('Server')
	if (-not $ServerOnly) { $recordTargets += 'Client' }
	$dataDirectory = $null
	foreach ($recordTarget in $recordTargets) {
		$dataRecord = Get-AgentSharedDataRecord $root $Project $recordTarget $Configuration
		if ($null -eq $dataRecord) {
			Complete-HarnessClaim 2 'blocked' 'shared-data.record-missing' `
				"No current-format data record exists for $Project $recordTarget $Configuration; /compile of $recordTarget $Configuration writes it."
		}
		if ($null -eq $dataDirectory) {
			$dataDirectory = $dataRecord.GameDataDirectory
			$result.gameDataDirectory = $dataDirectory
		}
		elseif (-not [string]::Equals($dataDirectory, $dataRecord.GameDataDirectory, [StringComparison]::OrdinalIgnoreCase)) {
			Complete-HarnessClaim 2 'blocked' 'claim.data-directory-mismatch' ("The Server and Client $Configuration builds used different " +
				"data directories; /compile both in one data mode. Server: '$dataDirectory'; Client: '$($dataRecord.GameDataDirectory)'.")
		}
	}
	$launch = Get-AgentHarnessLaunchConfiguration $root $dataDirectory $Configuration
	$result.project = $launch.Project
	if ($launch.Failure -ceq 'project-underivable') { Complete-HarnessClaim 2 'blocked' 'claim.project-underivable' $launch.Message }
	if ($launch.Failure -ceq 'launch-doc-unreadable') { Complete-HarnessClaim 1 'error' 'claim.launch-doc-unreadable' $launch.Message }
	$project = $launch.Project

	# Missing executables block here, before provisioning and before the lock, so a build routes
	# through /compile and re-enters.
	$requiredExecutables = @($launch.ServerExe)
	if (-not $ServerOnly) { $requiredExecutables += $launch.ClientExe }
	$missingExecutables = @($requiredExecutables | Where-Object {
		-not (Test-Path -LiteralPath (Join-Path $launch.OutputDirectory $_) -PathType Leaf) })
	if ($missingExecutables.Count -gt 0) {
		Complete-HarnessClaim 2 'blocked' 'claim.executable-missing' `
			"Missing executables in '$($launch.OutputRelative)': $($missingExecutables -join ', ')."
	}

	# The Shared data directory belongs to the primary checkout, so a later refresh or export can
	# change it after this worktree's build. Refusing here, before provisioning and before the
	# bounded wait on a foreign lock holder, brings that stop to the caller at once.
	foreach ($recordTarget in $recordTargets) {
		$dataChange = Compare-AgentSharedDataRecord $root $dataDirectory $project $recordTarget $Configuration
		if ($null -ne $dataChange) { Complete-HarnessClaim 2 'blocked' $dataChange.Code $dataChange.Message }
	}

	# Executables expecting one pack version and data carrying another fail deep inside the launch, at
	# the runtime manifest trust boundary, exiting before the harness ping. Asking each built
	# executable to verify the recorded data directory here — before provisioning and before the lock —
	# blocks with no owner token or claim left behind, using the exact same manifest check as launch.
	foreach ($executable in $requiredExecutables) {
		$executablePath = Join-Path $launch.OutputDirectory $executable
		$verify = Invoke-NativeCapture $executablePath @('--verify-data', '--data-directory', $dataDirectory)
		if ($verify.ExitCode -ne 0) {
			$detailParts = @($verify.Stderr, $verify.Stdout |
				Where-Object { -not [string]::IsNullOrWhiteSpace($_) } |
				ForEach-Object { $_.Trim() })
			$detail = Limit-Text ($detailParts -join [Environment]::NewLine) $MaximumOutputCharacters
			$result.packVersion = [ordered]@{
				executable = $executable
				exitCode = $verify.ExitCode
				detail = $detail
			}
			$message = if ([string]::IsNullOrWhiteSpace($detail)) {
				"$executable --verify-data failed (exit $($verify.ExitCode)) for '$dataDirectory'."
			}
			else {
				"$executable --verify-data failed (exit $($verify.ExitCode)): $detail"
			}
			Complete-HarnessClaim 2 'blocked' 'claim.pack-version-mismatch' $message
		}
	}

	# The provisioner throws instead of exiting, so it runs as a child process whose exit code
	# reports the failure and whose progress output stays out of this script's stdout.
	$powerShell = [Environment]::ProcessPath
	if ([string]::IsNullOrWhiteSpace($powerShell)) { $powerShell = 'pwsh' }
	$provision = Invoke-NativeCapture $powerShell @(
		'-NoProfile', '-File', $provisioner, '-RepositoryRoot', $root)
	$provisionOutput = Limit-TrailingText (($provision.Stdout, $provision.Stderr) -join [Environment]::NewLine) $MaximumOutputCharacters
	$result.provision = [ordered]@{ exitCode = $provision.ExitCode; output = $provisionOutput }
	if ($provision.ExitCode -ne 0) {
		Complete-HarnessClaim 1 'error' 'claim.provision-failed' "Worktree provisioning failed with exit $($provision.ExitCode): $provisionOutput"
	}

	$agentHarness = Join-Path $root 'Tools\AgentHarness\Platforms\VisualStudio2026\Output\AgentHarness.exe'
	if (-not (Test-Path -LiteralPath $agentHarness -PathType Leaf)) {
		Complete-HarnessClaim 1 'error' 'claim.harness-missing' "AgentHarness executable is missing: '$agentHarness'."
	}
	$result.agentHarness = $agentHarness

	if ([string]::IsNullOrWhiteSpace($owner)) {
		$token = Invoke-NativeCapture $agentHarness @('lock', 'token')
		$owner = $token.Stdout.Trim()
		if ($token.ExitCode -ne 0 -or $owner -cnotmatch '^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$') {
			Complete-HarnessClaim 1 'error' 'claim.token-failed' "AgentHarness could not mint an owner token (exit $($token.ExitCode)): $($token.Stderr)"
		}
	}
	$result.owner = $owner

	# The agent CLI process lives exactly as long as its session; the shell above it outlives the
	# session.
	Import-Module (Join-Path $sharedScripts 'AgentWorktreeSession.psm1') -Force
	Import-Module (Join-Path $sharedScripts 'WorktreeCliSessionExclusion.psm1') -Force
	$ownAgentCli = Get-AgentCliAncestor $PID @(Get-AgentWorktreeSupportedClients)
	if ($null -ne $ownAgentCli) { $result.session = "$Session|$ownAgentCli" }

	if ($LostClaim) {
		$running = @(Get-AgentHarnessClaimProcesses $root | Where-Object { $_.Label -ceq $Session })
		if ($running.Count -gt 0) {
			Complete-HarnessClaim 2 'blocked' 'claim.lost-uncertain' ("A claim of session '$Session' for this worktree is still running " +
				"(PID $(($running | ForEach-Object { $_.ProcessId }) -join ', ')).")
		}
	}

	# Only the wait repeats: provisioning, the harness path, and the owner token above stay valid for
	# the whole wait, and the same owner token reclaims after each refusal. Each pass first lists the
	# servers of any game project started without --agent-port and makes no claim while one runs. A claim that
	# succeeds, or is refused by a holder under this invocation's own owner token, is followed by a
	# second listing, and a server that appeared between the two makes the script release its own claim
	# and keep waiting. A refused holder under another owner token is polled until its heartbeat is
	# $StaleHeartbeatSeconds old; only then is the agent CLI process its session label records tested.
	# While that process lives the wait goes on; once it ended the wait breaks for claim.foreign-owner.
	# A stale holder under this invocation's own agent CLI (a live run of this session keeps its heartbeat
	# fresh, so the claim was stranded instead of waiting forever) breaks for claim.foreign-owner when its
	# canonicalized worktree matches this worktree and its label is not normal-launch, and otherwise breaks
	# for claim.own-session-stranded; a label recording no process breaks for claim.owner-unverifiable —
	# or claim.foreign-owner for either stop when -TakeoverOwner matches the holder's owner token. The
	# budget, checked after those tests so a
	# holder judged inside it still ends with its code, ends any other wait with claim.wait-timeout,
	# which the caller answers by re-invoking instead of giving up on the holder.
	$stopwatch = [Diagnostics.Stopwatch]::StartNew()
	$attempts = 0
	$budgetEnded = $false
	$ownerUnverifiable = $false
	$ownSessionStranded = $false
	$ownSessionTakeover = $false
	$record = $null
	while ($true) {
		$gameServers = @(Get-NonAgentGameServers)
		if ($gameServers.Count -gt 0) {
			$record = $null
			$remainingMilliseconds = $PollMilliseconds
		}
		else {
			$attempts++
			$claim = Invoke-WorktreeCliTrackedProcess -Executable $agentHarness -ArgumentList @(
				'lock', 'claim', '--key', $Key, '--owner', $owner, '--session', $result.session, '--worktree', $root) -WorkingDirectory $root -CaptureOutput
			$record = ConvertFrom-LockOutput $claim.Stdout
			if ($claim.ExitCode -eq 0 -or ($claim.ExitCode -eq 2 -and [string](Get-LockField $record 'owner') -ceq $owner)) {
				$gameServers = @(Get-NonAgentGameServers)
				if ($gameServers.Count -eq 0) {
					if ($null -eq $record) {
						Complete-HarnessClaim 1 'error' 'claim.metadata-unreadable' 'AgentHarness claimed the lock but did not print a readable lock record.'
					}
					$result.claim = $record
					Complete-HarnessClaim 0 'pass' 'ok' "Harness lock '$Key' claimed by owner $owner after $attempts attempt(s)."
				}
				$release = Invoke-NativeCapture $agentHarness @('lock', 'release', '--key', $Key, '--owner', $owner)
				# Exit 2 (kiExitStateConflict) means the lock is already absent or owned by another token,
				# so this invocation no longer holds it and can resume waiting.
				if ($release.ExitCode -ne 0 -and $release.ExitCode -ne 2) {
					Complete-HarnessClaim 1 'error' 'claim.own-release-failed' ("AgentHarness lock release of this claim, after a server of any game project started " +
						"without --agent-port appeared, failed with exit $($release.ExitCode): $($release.Stdout) $($release.Stderr)")
				}
				$record = $null
				$remainingMilliseconds = $PollMilliseconds
			}
			else {
				if ($claim.ExitCode -ne 2) {
					Complete-HarnessClaim 1 'error' 'claim.failed' "AgentHarness lock claim failed with exit $($claim.ExitCode): $($claim.Stderr)"
				}
				# Sleeping a full interval past the holder's staleness point would overshoot the moment the
				# takeover steps become available.
				$heartbeatUtc = ConvertTo-LockUtc (Get-LockField $record 'heartbeatAt')
				$remainingMilliseconds = ($heartbeatUtc.AddSeconds($StaleHeartbeatSeconds) - [datetime]::UtcNow).TotalMilliseconds
				if ($remainingMilliseconds -le 0) {
					$holder = Split-AgentHarnessSession ([string](Get-LockField $record 'session'))
					if ($null -eq $holder.pid) {
						$ownerUnverifiable = $true
						break
					}
					if ("$($holder.pid)|$($holder.processStartUtc)" -ceq $ownAgentCli) {
						$recordWorktree = [string](Get-LockField $record 'worktree')
						$sameWorktree = [IO.Path]::IsPathFullyQualified($recordWorktree) -and
							[string]::Equals((Get-AgentCanonicalPath $recordWorktree), $root, [StringComparison]::OrdinalIgnoreCase)
						if ($sameWorktree -and $holder.label -ine 'normal-launch') {
							$ownSessionTakeover = $true
						}
						else {
							$ownSessionStranded = $true
						}
						break
					}
					if (-not (Test-AgentClaimProcessLive $holder)) { break }
					$remainingMilliseconds = $PollMilliseconds
				}
			}
		}
		if ($stopwatch.Elapsed.TotalSeconds -ge $WaitBudgetSeconds) {
			$budgetEnded = $true
			break
		}
		Start-Sleep -Milliseconds ([Math]::Min($PollMilliseconds, $remainingMilliseconds))
	}

	# Only the budget ends a pass that holds no refused record, so the wait was spent on a server
	# of any game project and there is no holder to report.
	if ($null -eq $record) {
		Complete-HarnessClaim 2 'blocked' 'claim.wait-timeout' ("Harness lock '$Key' was not claimed while a server of any game project started " +
			"without --agent-port ran (PID $(($gameServers | ForEach-Object { $_.ProcessId }) -join ', ')) after waiting " +
			"$([Math]::Round($stopwatch.Elapsed.TotalSeconds, 3)) seconds over $attempts attempt(s).")
	}

	# The wait ended with the lock still held, so the last attempt's record describes the holder.
	# lock claim prints the held record itself, so the holder needs no second lock status call.
	Set-HarnessClaimCurrentOwner $record
	$claimedAtText = $result.currentOwner.claimedAt
	$holdSeconds = $result.currentOwner.holdSeconds
	if ($budgetEnded) {
		Complete-HarnessClaim 2 'blocked' 'claim.wait-timeout' ("Harness lock '$Key' is held by owner $(Get-LockField $record 'owner') " +
			"since $claimedAtText ($holdSeconds seconds) and was still held after waiting " +
			"$([Math]::Round($stopwatch.Elapsed.TotalSeconds, 3)) seconds over $attempts attempt(s).")
	}
	if (($ownerUnverifiable -or $ownSessionStranded) -and -not [string]::IsNullOrWhiteSpace($TakeoverOwner) -and [string](Get-LockField $record 'owner') -ceq $TakeoverOwner) {
		$staleReason = if ($ownerUnverifiable) { 'unverifiable owner process' } else { 'stranded own-session claim' }
		Complete-HarnessClaim 2 'blocked' 'claim.foreign-owner' ("Harness lock '$Key' is held by owner $(Get-LockField $record 'owner') " +
			"since $claimedAtText with a stale heartbeat ($staleReason); user approved takeover via -TakeoverOwner.")
	}
	if ($ownerUnverifiable) {
		Complete-HarnessClaim 2 'blocked' 'claim.owner-unverifiable' ("Harness lock '$Key' is held by owner $(Get-LockField $record 'owner') " +
			"since $claimedAtText with a stale heartbeat, but its session '$(Get-LockField $record 'session')' records no owner process.")
	}
	if ($ownSessionStranded) {
		Complete-HarnessClaim 2 'blocked' 'claim.own-session-stranded' ("Harness lock '$Key' is held by owner $(Get-LockField $record 'owner') " +
			"since $claimedAtText with a stale heartbeat under this invocation's own agent CLI process, so a claim of this session was stranded.")
	}
	if ($ownSessionTakeover) {
		Complete-HarnessClaim 2 'blocked' 'claim.foreign-owner' ("Harness lock '$Key' is held by owner $(Get-LockField $record 'owner') " +
			"since $claimedAtText ($holdSeconds seconds) with a stale heartbeat under this invocation's own agent CLI for this worktree and is eligible for takeover.")
	}
	Complete-HarnessClaim 2 'blocked' 'claim.foreign-owner' ("Harness lock '$Key' is held by owner $(Get-LockField $record 'owner') " +
		"since $claimedAtText ($holdSeconds seconds); its owner process ended and its heartbeat is stale after waiting " +
		"$([Math]::Round($stopwatch.Elapsed.TotalSeconds, 3)) seconds over $attempts attempt(s).")
}
catch {
	Complete-HarnessClaim 1 'error' 'internal.error' $_.Exception.Message
}
