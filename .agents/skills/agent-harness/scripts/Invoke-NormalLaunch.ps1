# Verify harness lock ownership, check single-instance game mutexes, start the
# Normal-launch server and client pair, and release the lock in finally.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $AgentHarness,
	[Parameter(Mandatory)][string] $Owner,
	[Parameter(Mandatory)][string] $GameDataDirectory,
	[Parameter(Mandatory)][string] $ServerExecutable,
	[Parameter(Mandatory)][string] $ClientExecutable,
	[Parameter(Mandatory)][string] $ServerGameName,
	[Parameter(Mandatory)][string] $ClientGameName,
	[string] $ClientLog = ''
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$PSNativeCommandUseErrorActionPreference = $false

$gameArguments = @('--loopback-only', '--data-directory', ('"' + $GameDataDirectory + '"'))
$receipt = [ordered]@{
	ownershipExitCode = $null
	ownershipOutput = $null
	serverPid = $null
	serverStartTimeUtc = $null
	clientPid = $null
	clientStartTimeUtc = $null
	launchError = $null
	releaseExitCode = $null
	releaseOutput = $null
	releaseError = $null
}

try {
	$receipt.ownershipOutput = @(& $AgentHarness lock heartbeat --key default --owner $Owner)
	$receipt.ownershipExitCode = $LASTEXITCODE
	if ($receipt.ownershipExitCode -ne 0) {
		throw 'Harness ownership check failed.'
	}
	$sharedScripts = Join-Path $PSScriptRoot '..\..\..\scripts'
	if (-not (Test-Path -LiteralPath (Join-Path $sharedScripts 'AgentScriptCommon.psm1'))) {
		$sharedScripts = Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'
	}
	Import-Module (Join-Path $sharedScripts 'AgentScriptCommon.psm1') -Force -ErrorAction Stop
	foreach ($gameName in @($ServerGameName, $ClientGameName)) {
		if (Test-AgentNamedMutexExists $gameName) {
			throw "A '$gameName' process is already running."
		}
	}
	$server = Start-Process -FilePath $ServerExecutable -ArgumentList $gameArguments -PassThru -ErrorAction Stop
	$receipt.serverPid = $server.Id
	$receipt.serverStartTimeUtc = $server.StartTime.ToUniversalTime().ToString('o')
	if ($ClientLog) {
		$gameArguments += @('--log-file', ('"' + $ClientLog + '"'))
	}
	$client = Start-Process -FilePath $ClientExecutable -ArgumentList $gameArguments -PassThru -ErrorAction Stop
	$receipt.clientPid = $client.Id
	$receipt.clientStartTimeUtc = $client.StartTime.ToUniversalTime().ToString('o')
}
catch {
	$receipt.launchError = $_.Exception.Message
}
finally {
	if ($receipt.ownershipExitCode -eq 0) {
		try {
			$receipt.releaseOutput = @(& $AgentHarness lock release --key default --owner $Owner)
			$receipt.releaseExitCode = $LASTEXITCODE
		}
		catch {
			$receipt.releaseError = $_.Exception.Message
		}
	}
}

$receipt | ConvertTo-Json -Compress
