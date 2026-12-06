# Read the game data directory from the project's build records, require the project executables,
# provision the checkout, resolve AgentHarness, mint an owner token, and claim the harness lock.
# Provisioning runs once and only the wait repeats. While a project server started without
# --agent-port is running no claim is made: that server holds the machine-wide single-instance
# mutex, so no harness server can start beside it. A claim that succeeds while such a server has
# appeared meanwhile is released with this invocation's own owner token and the wait goes on. The
# session label the claim records carries the PID and start time of this invocation's agent CLI
# ancestor when one is found, and is the plain -Session value otherwise. A holder is waited out, never
# stolen from: once its heartbeat is stale the wait ends with claim.foreign-owner only after its
# recorded agent CLI process ended, with claim.own-session-stranded when that process is this
# invocation's own agent CLI, and with claim.owner-unverifiable when its label records no such process.
# Nothing touches the holder's processes, heartbeat, or claim, apart from the -LostClaim release below.
# The whole wait is bounded by $WaitBudgetSeconds, which then ends with claim.wait-timeout for the
# caller to re-invoke. An ended wait reports the holder record the last claim attempt itself printed,
# or no holder when the wait ended on such a server.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $RepositoryRoot,
	[Parameter(Mandatory)][string] $Session,
	# Re-invoking after an invocation of this -Session lost its result: before waiting, end with
	# claim.lost-uncertain while a claim of this -Session for this worktree still runs, or while the lock
	# is held under this worktree and -Session by an owner other than -LostOwner and -LastHolder. A holder
	# whose owner is -LostOwner, the top-level owner the lost invocation printed, is released first; a
	# holder whose owner is -LastHolder, the holder an earlier claim result of the caller reported, held
	# the lock before the lost invocation and is waited on.
	[switch] $LostClaim,
	[string] $LostOwner = '',
	[string] $LastHolder = '',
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
# The whole claim wait, on a foreign holder or on a project server started without --agent-port,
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
function Get-NonAgentGameServers([string] $ServerBaseName) {
	return @(Get-CimInstance Win32_Process -Filter "Name LIKE '$ServerBaseName%'" |
		Where-Object { [string]$_.CommandLine -notmatch '--agent-port' })
}

# The expected pack version comes from this worktree's own DataFile.h — the source the executables were
# built from — so this proves source-vs-data pairing, not binary-vs-data. Nothing writes
# sizeof(ChunkHeader) literally, so it is rebuilt from the layout the header explicitly pins: the union
# offset assert plus the largest literal sizeof assert among the union's member types. Every anchor is
# required; a header this cannot parse blocks loudly rather than inventing a version the on-disk data
# would then be judged against.
function Get-ExpectedPackVersion([string] $HeaderPath) {
	$expected = [pscustomobject]@{ Version = $null; Detail = $null }
	if (-not (Test-Path -LiteralPath $HeaderPath -PathType Leaf)) {
		$expected.Detail = "'$HeaderPath' is missing."
		return $expected
	}
	# A read failure leaves the text empty so it reports the same unparsable-header detail as a parse failure.
	$text = [string](Get-Content -LiteralPath $HeaderPath -Raw -ErrorAction SilentlyContinue)
	$lines = @($text -split "\r?\n")

	$versionMatch = [regex]::Match($text, '(?m)^\s*static constexpr int64_t kiVersion\s*=\s*(\d+)\s*\+\s*sizeof\(ChunkHeader\);')
	if (-not $versionMatch.Success) {
		$expected.Detail = 'DataHeader::kiVersion is not the expected "<base> + sizeof(ChunkHeader)" form.'
		return $expected
	}
	$unionMatch = [regex]::Match($text, '(?s)struct ChunkHeader\s*\{.*?union\s*\{(.*?)\}\s*;')
	if (-not $unionMatch.Success) {
		$expected.Detail = 'The ChunkHeader union block could not be read.'
		return $expected
	}
	$memberMatches = @([regex]::Matches($unionMatch.Groups[1].Value, '(?m)^\s*(\w+)\s+(\w+)\s*;\s*$'))
	if ($memberMatches.Count -eq 0) {
		$expected.Detail = 'The ChunkHeader union declares no readable members.'
		return $expected
	}
	$firstMember = $memberMatches[0].Groups[2].Value
	$offsetMatch = [regex]::Match($text, "BT_OFFSETOF\(ChunkHeader,\s*$firstMember\)\s*==\s*(\d+)")
	if (-not $offsetMatch.Success) {
		$expected.Detail = "No static_assert pins the offset of ChunkHeader::$firstMember."
		return $expected
	}
	$unionOffset = [int64]$offsetMatch.Groups[1].Value

	$largestMember = [int64]-1
	foreach ($memberMatch in $memberMatches) {
		$type = $memberMatch.Groups[1].Value
		$assertIndex = -1
		for ($index = 0; $index -lt $lines.Count; $index++) {
			if ($lines[$index] -cmatch "static_assert\(sizeof\($type\)\s*==\s*([^,]+),") { $assertIndex = $index; break }
		}
		if ($assertIndex -lt 0) {
			$expected.Detail = "No static_assert pins sizeof($type)."
			return $expected
		}
		$size = $Matches[1].Trim()
		if ($size -cmatch '^\d+$') {
			if ([int64]$size -gt $largestMember) { $largestMember = [int64]$size }
			continue
		}
		# A member pinned against another type instead of a byte literal is usable only because the header
		# states it is not the largest member; without that statement the union footprint is unknown.
		$annotation = ($lines[[Math]::Max(0, $assertIndex - 2)..$assertIndex]) -join ' '
		if ($annotation -cnotmatch 'non-largest union member') {
			$expected.Detail = "sizeof($type) is not a byte literal and is not documented as a non-largest union member."
			return $expected
		}
	}
	if ($largestMember -lt 0) {
		$expected.Detail = 'No ChunkHeader union member pins its size as a byte literal.'
		return $expected
	}
	# Both anchors being 8-byte multiples is what lets the union footprint be added without modelling
	# trailing padding; anything else is a layout this derivation cannot reproduce.
	if (($unionOffset % 8) -ne 0 -or ($largestMember % 8) -ne 0) {
		$expected.Detail = "ChunkHeader union offset $unionOffset and largest member $largestMember are not both 8-byte multiples."
		return $expected
	}
	$expected.Version = [int64]$versionMatch.Groups[1].Value + $unionOffset + $largestMember
	return $expected
}

# Read-only and share-read: a running game or a running export may hold these manifests open, and the
# pairing check must observe them without disturbing that holder.
function Get-PackManifestVersions([string] $DataDirectory) {
	$manifests = [pscustomobject]@{ Entries = @(); Detail = $null }
	if (-not (Test-Path -LiteralPath $DataDirectory -PathType Container)) {
		$manifests.Detail = "'$DataDirectory' is not a directory."
		return $manifests
	}
	$files = @(Get-ChildItem -LiteralPath $DataDirectory -Filter '*.manifest' -File -ErrorAction SilentlyContinue | Sort-Object Name)
	if ($files.Count -eq 0) {
		$manifests.Detail = "'$DataDirectory' contains no .manifest files."
		return $manifests
	}
	$entries = @()
	foreach ($file in $files) {
		$header = [byte[]]::new(24)
		$read = 0
		try {
			$stream = [IO.File]::Open($file.FullName, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
			try {
				while ($read -lt $header.Length) {
					$copied = $stream.Read($header, $read, $header.Length - $read)
					if ($copied -le 0) { break }
					$read += $copied
				}
			}
			finally { $stream.Dispose() }
		}
		catch {
			$manifests.Detail = "'$($file.Name)' could not be read: $($_.Exception.Message)"
			return $manifests
		}
		if ($read -ne $header.Length) {
			$manifests.Detail = "'$($file.Name)' is shorter than its $($header.Length)-byte header."
			return $manifests
		}
		if ([BitConverter]::ToInt64($header, 0) -ne 0xDA7AF11EL) {
			$manifests.Detail = "'$($file.Name)' does not start with the pack manifest magic."
			return $manifests
		}
		$entries += [pscustomobject]@{ Name = $file.Name; Version = [BitConverter]::ToInt64($header, 8) }
	}
	$manifests.Entries = $entries
	return $manifests
}

try {
	if ([string]::IsNullOrWhiteSpace($Session)) { throw 'Session must not be empty.' }
	if ([string]::IsNullOrWhiteSpace($Key)) { throw 'Key must not be empty.' }
	if ([string]::IsNullOrWhiteSpace($Configuration)) { throw 'Configuration must not be empty.' }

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
	$serverBaseName = $launch.ServerBaseName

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
	# the runtime manifest trust boundary, exiting before the harness ping: reported as an unexpected
	# process exit when process checking is active, otherwise only as a ping timeout. Proving the
	# pairing here — before provisioning and before the lock — blocks with no owner token or claim left
	# behind, and the launch passes the game this same recorded data directory.
	$expectedVersion = Get-ExpectedPackVersion (Join-Path $root 'Common\DataFile.h')
	if ($null -eq $expectedVersion.Version) {
		Complete-HarnessClaim 1 'error' 'claim.pack-version-underivable' `
			"The expected pack version could not be derived from Common\DataFile.h: $($expectedVersion.Detail)"
	}
	$manifests = Get-PackManifestVersions $dataDirectory
	if ($null -ne $manifests.Detail) {
		Complete-HarnessClaim 1 'error' 'claim.game-data-unreadable' "Pack manifests could not be read: $($manifests.Detail)"
	}
	$mismatched = @($manifests.Entries | Where-Object { $_.Version -ne $expectedVersion.Version })
	if ($mismatched.Count -gt 0) {
		$result.packVersion = [ordered]@{
			expected = $expectedVersion.Version
			found = @($manifests.Entries.Version | Sort-Object -Unique)
			mismatchedManifests = @($mismatched | ForEach-Object { $_.Name })
			manifestCount = $manifests.Entries.Count
		}
		$mismatchedNames = @($mismatched | Select-Object -First 3 | ForEach-Object { $_.Name })
		Complete-HarnessClaim 2 'blocked' 'claim.pack-version-mismatch' ("Pack version mismatch: Common\DataFile.h expects " +
			"$($expectedVersion.Version) but $($mismatched.Count) of $($manifests.Entries.Count) manifest(s) in " +
			"'$dataDirectory' carry $((@($mismatched.Version | Sort-Object -Unique)) -join ', '), including $($mismatchedNames -join ', ').")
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

	$token = Invoke-NativeCapture $agentHarness @('lock', 'token')
	$owner = $token.Stdout.Trim()
	if ($token.ExitCode -ne 0 -or $owner -cnotmatch '^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$') {
		Complete-HarnessClaim 1 'error' 'claim.token-failed' "AgentHarness could not mint an owner token (exit $($token.ExitCode)): $($token.Stderr)"
	}
	$result.owner = $owner

	# The agent CLI process lives exactly as long as its session; the shell above it outlives the
	# session.
	Import-Module (Join-Path $sharedScripts 'AgentWorktreeSession.psm1') -Force
	$ownAgentCli = Get-AgentCliAncestor $PID @(Get-AgentWorktreeSupportedClients)
	if ($null -ne $ownAgentCli) { $result.session = "$Session|$ownAgentCli" }

	# Only output the lost invocation printed proves it acquired a lock held under this worktree and
	# label, so two runs sharing both never release each other's claim.
	if ($LostClaim) {
		$running = @(Get-AgentHarnessClaimProcesses $root | Where-Object { $_.Label -ceq $Session })
		if ($running.Count -gt 0) {
			Complete-HarnessClaim 2 'blocked' 'claim.lost-uncertain' ("A claim of session '$Session' for this worktree is still running " +
				"(PID $(($running | ForEach-Object { $_.ProcessId }) -join ', ')).")
		}
		$status = Invoke-NativeCapture $agentHarness @('lock', 'status', '--key', $Key)
		if ($status.ExitCode -eq 0) {
			$held = ConvertFrom-LockOutput $status.Stdout
			if ($null -eq $held) {
				Complete-HarnessClaim 1 'error' 'claim.metadata-unreadable' 'AgentHarness lock status did not print a readable lock record.'
			}
			$heldWorktree = [string](Get-LockField $held 'worktree')
			if ($heldWorktree -and [string]::Equals((Get-AgentCanonicalPath $heldWorktree), $root, [StringComparison]::OrdinalIgnoreCase) -and
				(Split-AgentHarnessSession ([string](Get-LockField $held 'session'))).label -ceq $Session -and
				$LastHolder -cne [string](Get-LockField $held 'owner')) {
				if ([string]::IsNullOrEmpty($LostOwner) -or $LostOwner -cne [string](Get-LockField $held 'owner')) {
					Set-HarnessClaimCurrentOwner $held
					Complete-HarnessClaim 2 'blocked' 'claim.lost-uncertain' ("Harness lock '$Key' is held by owner " +
						"$(Get-LockField $held 'owner') under this worktree and session '$Session', and -LostOwner does not name it.")
				}
				$release = Invoke-NativeCapture $agentHarness @('lock', 'release', '--key', $Key, '--owner', $LostOwner)
				if ($release.ExitCode -ne 0) {
					Complete-HarnessClaim 1 'error' 'claim.failed' ("AgentHarness lock release of the lost invocation's claim failed " +
						"with exit $($release.ExitCode): $($release.Stdout) $($release.Stderr)")
				}
			}
		}
		elseif ($status.ExitCode -ne 2) {
			Complete-HarnessClaim 1 'error' 'claim.failed' "AgentHarness lock status failed with exit $($status.ExitCode): $($status.Stderr)"
		}
	}

	# Only the wait repeats: provisioning, the harness path, and the owner token above stay valid for
	# the whole wait, and the same owner token reclaims after each refusal. Each pass first lists the
	# project servers started without --agent-port and makes no claim while one runs. A claim that
	# succeeds is followed by a second listing, and a server that appeared between the two makes the
	# script release its own claim and keep waiting. A refused holder is polled until its heartbeat is
	# $StaleHeartbeatSeconds old; only then is the agent CLI process its session label records tested.
	# While that process lives the wait goes on; once it ended the wait ends with claim.foreign-owner,
	# so the worker may take the holder over, and a label recording no process ends the wait with
	# claim.owner-unverifiable for the user to decide. A recorded process that is this invocation's own
	# agent CLI ends the wait with claim.own-session-stranded: a live run of this session keeps its
	# heartbeat fresh, so the claim was stranded and the user decides whether to take it over, instead of
	# a wait that would never end. The budget, checked after those tests so a
	# holder judged inside it still ends with its code, ends any other wait with claim.wait-timeout,
	# which the caller answers by re-invoking instead of giving up on the holder.
	$stopwatch = [Diagnostics.Stopwatch]::StartNew()
	$attempts = 0
	$budgetEnded = $false
	$ownerUnverifiable = $false
	$ownSessionStranded = $false
	$record = $null
	while ($true) {
		$gameServers = @(Get-NonAgentGameServers $serverBaseName)
		if ($gameServers.Count -gt 0) {
			$record = $null
			$remainingMilliseconds = $PollMilliseconds
		}
		else {
			$attempts++
			$claim = Invoke-NativeCapture $agentHarness @(
				'lock', 'claim', '--key', $Key, '--owner', $owner, '--session', $result.session, '--worktree', $root)
			$record = ConvertFrom-LockOutput $claim.Stdout
			if ($claim.ExitCode -eq 0) {
				$gameServers = @(Get-NonAgentGameServers $serverBaseName)
				if ($gameServers.Count -eq 0) {
					if ($null -eq $record) {
						Complete-HarnessClaim 1 'error' 'claim.metadata-unreadable' 'AgentHarness claimed the lock but did not print a readable lock record.'
					}
					$result.claim = $record
					Complete-HarnessClaim 0 'pass' 'ok' "Harness lock '$Key' claimed by owner $owner after $attempts attempt(s)."
				}
				$release = Invoke-NativeCapture $agentHarness @('lock', 'release', '--key', $Key, '--owner', $owner)
				if ($release.ExitCode -ne 0) {
					Complete-HarnessClaim 1 'error' 'claim.own-release-failed' ("AgentHarness lock release of this claim, after a project server started " +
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
						$ownSessionStranded = $true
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

	# Only the budget ends a pass that holds no refused record, so the wait was spent on a project
	# server and there is no holder to report.
	if ($null -eq $record) {
		Complete-HarnessClaim 2 'blocked' 'claim.wait-timeout' ("Harness lock '$Key' was not claimed while a project server started " +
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
	if ($ownerUnverifiable) {
		Complete-HarnessClaim 2 'blocked' 'claim.owner-unverifiable' ("Harness lock '$Key' is held by owner $(Get-LockField $record 'owner') " +
			"since $claimedAtText with a stale heartbeat, but its session '$(Get-LockField $record 'session')' records no owner process.")
	}
	if ($ownSessionStranded) {
		Complete-HarnessClaim 2 'blocked' 'claim.own-session-stranded' ("Harness lock '$Key' is held by owner $(Get-LockField $record 'owner') " +
			"since $claimedAtText with a stale heartbeat under this invocation's own agent CLI process, so a claim of this session was stranded.")
	}
	Complete-HarnessClaim 2 'blocked' 'claim.foreign-owner' ("Harness lock '$Key' is held by owner $(Get-LockField $record 'owner') " +
		"since $claimedAtText ($holdSeconds seconds); its owner process ended and its heartbeat is stale after waiting " +
		"$([Math]::Round($stopwatch.Elapsed.TotalSeconds, 3)) seconds over $attempts attempt(s).")
}
catch {
	Complete-HarnessClaim 1 'error' 'internal.error' $_.Exception.Message
}
