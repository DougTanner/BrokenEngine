# Chain wrapper for /gaea2-load: resolves the .terrain input path, dispatches
# the Gaea version probe and the loader through Invoke-Gaea2Python.ps1, and
# returns the produced Markdown/passthrough paths plus the version-drift notice.
# The version probe is informational: its exit code becomes payload data and
# never this wrapper's exit code.
[CmdletBinding()]
param(
	[string] $InputPath = '',
	[switch] $AllowOverwrite
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:MaximumOutputCharacters = 8192
$script:RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\..'))
$script:PythonWrapper = Join-Path $PSScriptRoot 'Invoke-Gaea2Python.ps1'
$script:ExamplesDirectory = 'C:/Program Files/QuadSpinner/Gaea 2/Examples'
# Both the dispatched envelope and this one stay lossless: the console code page
# would otherwise best-fit their non-ASCII characters down to ASCII.
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

$result = [ordered]@{
	schemaVersion = 'broken-engine-gaea2-load/v2'
	status = 'error'
	code = 'internal.error'
	message = 'Terrain load did not run.'
	inputPath = $null
	interpreter = $null
	pythonVersion = $null
	probeLine = $null
	installCommand = $null
	markdownPath = $null
	passthroughPath = $null
	versionDrift = $null
	stdout = ''
	stderr = ''
	truncated = $false
}

function Complete-Gaea2Load([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message) {
	$result.status = $Status
	$result.code = $Code
	$result.message = $Message
	[Console]::Out.Write(($result | ConvertTo-Json -Depth 32 -Compress))
	exit $ExitCode
}

function Get-Gaea2CappedText([string] $Text) {
	if ([string]::IsNullOrEmpty($Text)) { return $Text }
	if ($Text.Length -le $script:MaximumOutputCharacters) { return $Text }
	$result.truncated = $true
	return $Text.Substring(0, $script:MaximumOutputCharacters)
}

function Invoke-Gaea2PythonScript([string] $PythonScript, [string[]] $ScriptArguments) {
	# Pass wrapper, script, and arguments through indexed environment variables
	# so long or quote-heavy paths stay off CreateProcessW's command line and
	# bypass PowerShell literal quoting and option-name parsing.
	$utf8 = [Text.UTF8Encoding]::new($false)
	$start = [Diagnostics.ProcessStartInfo]::new()
	$start.FileName = 'pwsh'
	$start.WorkingDirectory = $script:RepositoryRoot
	$start.UseShellExecute = $false
	$start.CreateNoWindow = $true
	$start.RedirectStandardOutput = $true
	$start.RedirectStandardError = $true
	$start.StandardOutputEncoding = $utf8
	$start.StandardErrorEncoding = $utf8
	foreach ($key in @($start.Environment.Keys)) {
		if ($key.StartsWith('GAEA2_PY_', [StringComparison]::OrdinalIgnoreCase)) {
			[void] $start.Environment.Remove($key)
		}
	}
	$argCount = if ($null -eq $ScriptArguments) { 0 } else { $ScriptArguments.Count }
	$start.Environment['GAEA2_PY_WRAPPER'] = $script:PythonWrapper
	$start.Environment['GAEA2_PY_SCRIPT'] = $PythonScript
	$start.Environment['GAEA2_PY_ARGC'] = [string] $argCount
	for ($i = 0; $i -lt $argCount; $i++) {
		$start.Environment["GAEA2_PY_ARG_$i"] = [string] $ScriptArguments[$i]
	}
	$dispatch = '$c = [int] $env:GAEA2_PY_ARGC; $a = [string[]]::new($c); for ($i = 0; $i -lt $c; $i++) { $a[$i] = [string] [Environment]::GetEnvironmentVariable(''GAEA2_PY_ARG_'' + $i) }; & $env:GAEA2_PY_WRAPPER -Script $env:GAEA2_PY_SCRIPT -Arguments $a'
	[void] $start.ArgumentList.Add('-NoProfile')
	[void] $start.ArgumentList.Add('-NonInteractive')
	[void] $start.ArgumentList.Add('-Command')
	[void] $start.ArgumentList.Add($dispatch)
	$process = [Diagnostics.Process]::new()
	try {
		$process.StartInfo = $start
		if (-not $process.Start()) { throw "Could not start 'pwsh'." }
		$stdoutTask = $process.StandardOutput.ReadToEndAsync()
		$stderrTask = $process.StandardError.ReadToEndAsync()
		$process.WaitForExit()
		$json = $stdoutTask.GetAwaiter().GetResult()
		[void] $stderrTask.GetAwaiter().GetResult()
	}
	finally {
		$process.Dispose()
	}
	if ([string]::IsNullOrWhiteSpace($json)) { throw "Invoke-Gaea2Python.ps1 returned no envelope for '$PythonScript'." }
	return $json | ConvertFrom-Json -Depth 32
}

try {
	if ([string]::IsNullOrWhiteSpace($InputPath) -or [IO.Path]::GetExtension($InputPath) -ine '.terrain') {
		Complete-Gaea2Load 2 'blocked' 'input.needs-user' 'Ask the user for the .terrain file to load: the supplied path is empty or does not end in .terrain.'
	}
	$resolved = $InputPath
	if ([string]::IsNullOrEmpty([IO.Path]::GetDirectoryName($resolved))) {
		$resolved = Join-Path $script:ExamplesDirectory $resolved
	}
	elseif (-not [IO.Path]::IsPathRooted($resolved)) {
		$resolved = Join-Path $script:RepositoryRoot $resolved
	}
	$resolved = [IO.Path]::GetFullPath($resolved)
	$result.inputPath = $resolved
	if (-not (Test-Path -LiteralPath $resolved -PathType Leaf)) {
		Complete-Gaea2Load 1 'error' 'input.not-found' "Terrain file not found: '$resolved'."
	}

	# Match Python's os.path.splitext(basename)[0]: leading dots are part of the
	# stem, so '.terrain' yields '.terrain' rather than .NET's empty string.
	$fileName = [IO.Path]::GetFileName($resolved)
	$dotIndex = $fileName.LastIndexOf('.')
	$firstNonDot = 0
	while ($firstNonDot -lt $fileName.Length -and $fileName[$firstNonDot] -eq '.') { $firstNonDot++ }
	$baseName = if ($dotIndex -gt $firstNonDot) { $fileName.Substring(0, $dotIndex) } else { $fileName }
	$outputDirectory = Join-Path $script:RepositoryRoot 'Temp'
	$result.markdownPath = Join-Path $outputDirectory "$baseName.md"
	$result.passthroughPath = Join-Path $outputDirectory "$baseName.passthrough.json"
	if (-not $AllowOverwrite) {
		$existing = @()
		if (Test-Path -LiteralPath $result.markdownPath) { $existing += $result.markdownPath }
		if (Test-Path -LiteralPath $result.passthroughPath) { $existing += $result.passthroughPath }
		if ($existing.Count -gt 0) {
			$listed = ($existing | ForEach-Object { "'$_'" }) -join ' and '
			Complete-Gaea2Load 2 'blocked' 'output.exists' "Output already exists: $listed. Pass -AllowOverwrite to replace the Temp/ pair."
		}
	}

	# Version drift is a notice, not a gate: only a failed dispatch (missing
	# interpreter, wrapper error) stops the load.
	$probe = Invoke-Gaea2PythonScript 'check_gaea_version.py' @()
	$result.interpreter = $probe.interpreter
	$result.pythonVersion = $probe.pythonVersion
	$result.probeLine = $probe.probeLine
	$result.installCommand = $probe.installCommand
	if ($probe.code -ceq 'python.missing' -or $probe.code -ceq 'python.stale') {
		Complete-Gaea2Load 2 'blocked' $probe.code $probe.message
	}
	if ($probe.status -cne 'pass' -and $probe.code -cne 'python.script-failed') {
		Complete-Gaea2Load 1 'error' $probe.code $probe.message
	}
	$driftState = switch ([int] $probe.exitCode) {
		0 { 'unchanged' }
		1 { 'changed' }
		2 { 'baseline-cached' }
		3 { 'undetected' }
		default { 'unknown' }
	}
	# A dispatched envelope that already cut its streams makes the notice below
	# incomplete for a reason this envelope cannot see.
	if ($probe.truncated) { $result.truncated = $true }
	$driftText = (($probe.stderr, $probe.stdout) -join "`n").Trim()
	$result.versionDrift = [ordered]@{
		exitCode = $probe.exitCode
		state = $driftState
		notice = Get-Gaea2CappedText $driftText
	}

	$load = Invoke-Gaea2PythonScript 'load_terrain.py' @($resolved)
	$result.stdout = Get-Gaea2CappedText $load.stdout
	$result.stderr = Get-Gaea2CappedText $load.stderr
	if ($load.truncated) { $result.truncated = $true }
	if ($load.code -ceq 'python.missing' -or $load.code -ceq 'python.stale') {
		$result.probeLine = $load.probeLine
		$result.installCommand = $load.installCommand
		Complete-Gaea2Load 2 'blocked' $load.code $load.message
	}
	if ($load.status -cne 'pass') {
		Complete-Gaea2Load 1 'error' 'load.failed' $load.message
	}

	if (-not (Test-Path -LiteralPath $result.markdownPath -PathType Leaf) -or -not (Test-Path -LiteralPath $result.passthroughPath -PathType Leaf)) {
		Complete-Gaea2Load 1 'error' 'load.output-missing' "The loader reported success but did not write '$($result.markdownPath)' and its sidecar."
	}
	Complete-Gaea2Load 0 'pass' 'ok' "Loaded '$resolved' into '$($result.markdownPath)'."
}
catch {
	Complete-Gaea2Load 1 'error' 'internal.error' $_.Exception.Message
}
