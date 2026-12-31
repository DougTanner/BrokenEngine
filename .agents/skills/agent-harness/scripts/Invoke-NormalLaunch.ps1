# Claim the harness lock through Invoke-HarnessClaim.ps1, check the shared single-instance mutexes, start the
# Normal-launch server and client pair, and release the lock in finally. The lock record names this process as its
# holder, so a launch that is cut off leaves a lock whose holder has ended.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $RepositoryRoot,
	[Parameter(Mandatory)][string] $Project,
	[string] $Configuration = 'Debug',
	[string] $ClientLog = '',
	# Passed to the claim script, whose parameter of this name documents it.
	[string] $TakeoverOwner = ''
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$PSNativeCommandUseErrorActionPreference = $false

$claimExitCode = $null
$receipt = [ordered]@{
	claim = $null
	serverPid = $null
	serverStartTimeUtc = $null
	clientPid = $null
	clientStartTimeUtc = $null
	launchError = $null
	releaseExitCode = $null
	releaseOutput = $null
	releaseError = $null
	# True when an open program stopped the launch before either start and the lock was released.
	openProgramRetry = $false
}
$openProgram = $false

try {
	$sharedScripts = Join-Path $PSScriptRoot '..\..\..\scripts'
	if (-not (Test-Path -LiteralPath (Join-Path $sharedScripts 'AgentScriptCommon.psm1'))) {
		$sharedScripts = Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'
	}
	Import-Module (Join-Path $sharedScripts 'AgentScriptCommon.psm1') -Force -ErrorAction Stop
	Import-Module (Join-Path $sharedScripts 'WorktreeCliSessionExclusion.psm1') -Force -ErrorAction Stop

	$claimArguments = @(
		'-NoProfile', '-NonInteractive', '-File', (Join-Path $PSScriptRoot 'Invoke-HarnessClaim.ps1'),
		'-RepositoryRoot', $RepositoryRoot, '-Session', "normal-launch|$PID|$(Get-AgentProcessStartUtc $PID)", '-LostClaim',
		'-Project', $Project, '-Configuration', $Configuration)
	if ($TakeoverOwner) { $claimArguments += @('-TakeoverOwner', $TakeoverOwner) }
	# The tracked process sits in a kill-on-close job, so the claim script never outlives this process.
	$claimRun = Invoke-WorktreeCliTrackedProcess -Executable ([Environment]::ProcessPath) -ArgumentList $claimArguments -CaptureOutput
	$claimExitCode = $claimRun.ExitCode
	try { $receipt.claim = $claimRun.Stdout | ConvertFrom-Json -Depth 32 } catch { $receipt.claim = $null }
	if ($null -eq $receipt.claim) {
		throw "The harness claim exited $claimExitCode without a readable result: $($claimRun.Stderr)"
	}

	if ($claimExitCode -eq 0) {
		$launch = Get-AgentHarnessLaunchConfiguration $RepositoryRoot $receipt.claim.gameDataDirectory $Configuration
		# ModelViewer takes no harness lock, so it can have opened since the claim made the same tests.
		foreach ($role in @('server', 'client')) {
			$mutexName = Get-AgentInstanceMutexName $role
			if (Test-AgentNamedMutexExists $mutexName) {
				$openProgram = $true
				$holder = if ($role -ceq 'server') { 'a game server' } else { 'a game client or ModelViewer' }
				throw "The '$mutexName' single-instance mutex, shared by every game, exists: $holder is already running."
			}
		}
		$gameArguments = @('--loopback-only', '--data-directory', ('"' + $receipt.claim.gameDataDirectory + '"'))
		$server = Start-Process -FilePath (Join-Path $launch.OutputDirectory $launch.ServerExe) -ArgumentList $gameArguments -PassThru -ErrorAction Stop
		$receipt.serverPid = $server.Id
		$receipt.serverStartTimeUtc = $server.StartTime.ToUniversalTime().ToString('o')
		if ($ClientLog) {
			$gameArguments += @('--log-file', ('"' + $ClientLog + '"'))
		}
		$client = Start-Process -FilePath (Join-Path $launch.OutputDirectory $launch.ClientExe) -ArgumentList $gameArguments -PassThru -ErrorAction Stop
		$receipt.clientPid = $client.Id
		$receipt.clientStartTimeUtc = $client.StartTime.ToUniversalTime().ToString('o')
	}
}
catch {
	$receipt.launchError = $_.Exception.Message
}
finally {
	if ($claimExitCode -eq 0 -and $null -ne $receipt.claim) {
		try {
			$receipt.releaseOutput = @(& $receipt.claim.agentHarness lock release --key default --owner $receipt.claim.owner)
			$receipt.releaseExitCode = $LASTEXITCODE
		}
		catch {
			$receipt.releaseError = $_.Exception.Message
		}
	}
}

$receipt.openProgramRetry = $openProgram -and $receipt.releaseExitCode -eq 0
$receipt | ConvertTo-Json -Depth 32 -Compress
if ($null -ne $claimExitCode -and $claimExitCode -ne 0) { exit $claimExitCode }
if ($null -ne $receipt.serverPid -and $null -ne $receipt.clientPid -and $receipt.releaseExitCode -eq 0) { exit 0 }
exit 1
