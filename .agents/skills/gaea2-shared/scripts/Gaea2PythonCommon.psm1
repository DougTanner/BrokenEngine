# Shared Python interpreter discovery and child-process dispatch for the gaea2
# wrappers. Keeps module top-level free of .NET method and constructor calls so
# Import-Module succeeds under PowerShell ConstrainedLanguage mode.
Set-StrictMode -Version Latest

$script:MaximumOutputCharacters = 8192
$script:RepositoryRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..\..\..')).Path
$sharedScripts = Join-Path $PSScriptRoot '..\..\..\scripts'
if (-not (Test-Path -LiteralPath (Join-Path $sharedScripts 'Detect-Python.ps1'))) {
	$sharedScripts = Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'
}
$script:ProbeScript = Join-Path $sharedScripts 'Detect-Python.ps1'

function Get-Gaea2CappedText([string] $Text, [System.Collections.IDictionary] $Envelope) {
	if ([string]::IsNullOrEmpty($Text)) { return $Text }
	if ($Text.Length -le $script:MaximumOutputCharacters) { return $Text }
	$Envelope.truncated = $true
	return $Text.Substring(0, $script:MaximumOutputCharacters)
}

function Test-Gaea2StructuredJson([string] $Text) {
	try {
		$parsed = ConvertFrom-Json -InputObject $Text -Depth 32 -NoEnumerate
	}
	catch {
		return $false
	}
	return $null -ne $parsed -and
		$parsed -is [pscustomobject] -and
		$null -ne $parsed.PSObject.Properties['schemaVersion'] -and
		$parsed.schemaVersion -is [string] -and
		$parsed.schemaVersion -cmatch '^broken-engine-gaea2-'
}

function Invoke-Gaea2Native([string] $Executable, [string[]] $ProcessArguments) {
	$utf8 = [Text.UTF8Encoding]::new($false)
	$start = [Diagnostics.ProcessStartInfo]::new()
	$start.FileName = $Executable
	$start.WorkingDirectory = $script:RepositoryRoot
	$start.UseShellExecute = $false
	$start.CreateNoWindow = $true
	$start.RedirectStandardOutput = $true
	$start.RedirectStandardError = $true
	$start.StandardOutputEncoding = $utf8
	$start.StandardErrorEncoding = $utf8
	# Redirected Python stdio otherwise follows the console code page, which
	# replaces the non-ASCII characters its messages use.
	$start.Environment['PYTHONIOENCODING'] = 'utf-8'
	foreach ($argument in $ProcessArguments) { [void] $start.ArgumentList.Add($argument) }
	$process = [Diagnostics.Process]::new()
	try {
		$process.StartInfo = $start
		if (-not $process.Start()) { throw "Could not start '$Executable'." }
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

function Invoke-Gaea2PythonEnvelope {
	[CmdletBinding()]
	param(
		[string] $Script = '',
		[string[]] $Arguments = @(),
		[switch] $MirrorStderr
	)

	$ErrorActionPreference = 'Stop'
	$argList = [string[]]@()
	if ($null -ne $Arguments) { $argList = [string[]]@($Arguments) }
	$result = [ordered]@{
		schemaVersion = 'broken-engine-gaea2-python/v1'
		status = 'error'
		code = 'internal.error'
		message = 'Python dispatch did not run.'
		interpreter = $null
		pythonVersion = $null
		probeLine = $null
		installCommand = $null
		script = $null
		arguments = $argList
		workingDirectory = $script:RepositoryRoot
		exitCode = $null
		stdout = ''
		stderr = ''
		truncated = $false
	}

	try {
		if ([string]::IsNullOrWhiteSpace($Script)) {
			$result.status = 'error'
			$result.code = 'script.not-found'
			$result.message = 'No Python script name was supplied.'
			return $result
		}
		# A bare name is a sibling script; a relative path is repository-relative.
		# Neither resolves against the current directory.
		$scriptPath = $Script
		if (-not [IO.Path]::IsPathRooted($scriptPath)) {
			if ($scriptPath.Contains('/') -or $scriptPath.Contains('\')) {
				$scriptPath = Join-Path $script:RepositoryRoot $scriptPath
			}
			else {
				$scriptPath = Join-Path $PSScriptRoot $scriptPath
			}
		}
		$scriptPath = [IO.Path]::GetFullPath($scriptPath)
		$result.script = $scriptPath
		if (-not (Test-Path -LiteralPath $scriptPath -PathType Leaf)) {
			$result.status = 'error'
			$result.code = 'script.not-found'
			$result.message = "Python script not found: '$scriptPath'."
			return $result
		}
		if (-not (Test-Path -LiteralPath $script:ProbeScript -PathType Leaf)) {
			$result.status = 'error'
			$result.code = 'probe.not-found'
			$result.message = "Interpreter probe not found: '$($script:ProbeScript)'."
			return $result
		}

		# The probe runs in its own pwsh process so its exit codes and native-command
		# behavior stay independent of this module's strict-mode settings.
		$probe = Invoke-Gaea2Native 'pwsh' @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $script:ProbeScript)
		if ($MirrorStderr -and -not [string]::IsNullOrWhiteSpace($probe.Stderr)) { [Console]::Error.Write($probe.Stderr) }
		$probeLine = ($probe.Stdout -split "`r?`n" | Where-Object { $_.Trim() -cmatch '^(OK|MISSING|STALE)\b' } | Select-Object -First 1)
		if ($null -eq $probeLine) {
			$result.exitCode = $probe.ExitCode
			$result.stdout = Get-Gaea2CappedText $probe.Stdout $result
			$result.stderr = Get-Gaea2CappedText $probe.Stderr $result
			$result.status = 'error'
			$result.code = 'python.probe-failed'
			$result.message = "The interpreter probe returned no OK/MISSING/STALE line (exit $($probe.ExitCode))."
			return $result
		}
		$probeLine = $probeLine.Trim()
		$result.probeLine = $probeLine
		if ($probeLine -cmatch 'install with:\s*(?<command>.+)$') { $result.installCommand = $Matches['command'].Trim() }
		if ($probeLine -cmatch '^MISSING\b') {
			$result.status = 'blocked'
			$result.code = 'python.missing'
			$result.message = "No usable Python interpreter is installed: $probeLine"
			return $result
		}
		if ($probeLine -cmatch '^STALE\b') {
			$result.status = 'blocked'
			$result.code = 'python.stale'
			$result.message = "The installed Python interpreter is too old: $probeLine"
			return $result
		}
		if ($probeLine -cnotmatch '^OK\s+(?<interpreter>.+?)\s+Python\s+(?<version>\d+\.\d+)$') {
			$result.status = 'error'
			$result.code = 'python.probe-failed'
			$result.message = "Could not parse the interpreter probe line: $probeLine"
			return $result
		}
		$result.interpreter = $Matches['interpreter'].Trim()
		$result.pythonVersion = $Matches['version']

		$child = Invoke-Gaea2Native $result.interpreter (@($scriptPath) + $argList)
		if ($MirrorStderr -and -not [string]::IsNullOrWhiteSpace($child.Stderr)) { [Console]::Error.Write($child.Stderr) }
		$result.exitCode = $child.ExitCode
		if (-not [string]::IsNullOrEmpty($child.Stdout) -and $child.Stdout.Length -gt $script:MaximumOutputCharacters -and (Test-Gaea2StructuredJson $child.Stdout)) {
			$result.stdout = $child.Stdout
		}
		else {
			$result.stdout = Get-Gaea2CappedText $child.Stdout $result
		}
		$result.stderr = Get-Gaea2CappedText $child.Stderr $result
		if ($child.ExitCode -eq 0) {
			$result.status = 'pass'
			$result.code = 'ok'
			$result.message = "$([IO.Path]::GetFileName($scriptPath)) completed."
			return $result
		}
		$result.status = 'error'
		$result.code = 'python.script-failed'
		$result.message = "$([IO.Path]::GetFileName($scriptPath)) exited with $($child.ExitCode)."
		return $result
	}
	catch {
		$result.status = 'error'
		$result.code = 'internal.error'
		$result.message = $_.Exception.Message
		return $result
	}
}

Export-ModuleMember -Function Invoke-Gaea2PythonEnvelope
