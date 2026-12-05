# Chain wrapper for /gaea2-save: resolves the Markdown input and the .terrain
# output under the documented defaults, runs validate_markdown.py as a pre-save
# gate (waivable for markdown.entries-reported via -AllowValidationEntries),
# dispatches save_terrain.py through Invoke-Gaea2Python.ps1, and returns the
# validation envelope, output path, and saver WARNING lines as structured data.
# It never interprets a warning and never edits a terrain file; offering the
# original path back is the skill's prose, so this wrapper only applies the
# default output path.
[CmdletBinding()]
param(
	[string] $InputPath = '',
	[string] $Output = '',
	[switch] $AllowValidationEntries,
	[switch] $AllowOverwrite
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:MaximumOutputCharacters = 8192
$script:MaximumWarnings = 64
$script:RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\..'))
$script:PythonWrapper = Join-Path $PSScriptRoot 'Invoke-Gaea2Python.ps1'
# Both the dispatched envelope and this one stay lossless: the console code page
# would otherwise best-fit their non-ASCII characters down to ASCII.
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

$result = [ordered]@{
	schemaVersion = 'broken-engine-gaea2-save/v2'
	status = 'error'
	code = 'internal.error'
	message = 'Terrain save did not run.'
	inputPath = $null
	outputPath = $null
	interpreter = $null
	pythonVersion = $null
	probeLine = $null
	installCommand = $null
	validation = $null
	warnings = @()
	stdout = ''
	stderr = ''
	truncated = $false
}

function Complete-Gaea2Save([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message) {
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

function Invoke-Gaea2ValidatorFull([string] $Interpreter, [string] $MarkdownPath) {
	$utf8 = [Text.UTF8Encoding]::new($false)
	$start = [Diagnostics.ProcessStartInfo]::new()
	$start.FileName = $Interpreter
	$start.WorkingDirectory = $script:RepositoryRoot
	$start.UseShellExecute = $false
	$start.CreateNoWindow = $true
	$start.RedirectStandardOutput = $true
	$start.RedirectStandardError = $true
	$start.StandardOutputEncoding = $utf8
	$start.StandardErrorEncoding = $utf8
	$start.Environment['PYTHONIOENCODING'] = 'utf-8'
	[void] $start.ArgumentList.Add((Join-Path $PSScriptRoot 'validate_markdown.py'))
	[void] $start.ArgumentList.Add($MarkdownPath)
	$process = [Diagnostics.Process]::new()
	try {
		$process.StartInfo = $start
		if (-not $process.Start()) { throw "Could not start '$Interpreter'." }
		$stdoutTask = $process.StandardOutput.ReadToEndAsync()
		$stderrTask = $process.StandardError.ReadToEndAsync()
		$process.WaitForExit()
		return [pscustomobject]@{
			Stdout = $stdoutTask.GetAwaiter().GetResult()
			Stderr = $stderrTask.GetAwaiter().GetResult()
		}
	}
	finally {
		$process.Dispose()
	}
}

function Get-Gaea2Warnings([string] $Text) {
	$entries = @()
	if ([string]::IsNullOrEmpty($Text)) { return $entries }
	foreach ($line in ($Text -split "`r?`n")) {
		$trimmed = $line.Trim()
		if ($trimmed -cmatch '^WARNING:\s*(?<detail>.*)$') {
			if ($entries.Count -ge $script:MaximumWarnings) {
				$result.truncated = $true
				break
			}
			$entries += $Matches['detail'].Trim()
		}
	}
	return $entries
}

try {
	if ([string]::IsNullOrWhiteSpace($InputPath)) {
		Complete-Gaea2Save 2 'blocked' 'input.needs-user' 'Ask the user which Markdown view to save: no input name or path was supplied.'
	}
	$resolved = $InputPath
	if ([string]::IsNullOrEmpty([IO.Path]::GetDirectoryName($resolved))) {
		if ([IO.Path]::GetExtension($resolved) -ine '.md') { $resolved = "$resolved.md" }
		$resolved = Join-Path $script:RepositoryRoot (Join-Path 'Temp' $resolved)
	}
	elseif (-not [IO.Path]::IsPathRooted($resolved)) {
		$resolved = Join-Path $script:RepositoryRoot $resolved
	}
	$resolved = [IO.Path]::GetFullPath($resolved)
	$result.inputPath = $resolved

	$outputPath = $Output
	if ([string]::IsNullOrWhiteSpace($outputPath)) {
		$outputPath = Join-Path ([IO.Path]::GetDirectoryName($resolved)) "$([IO.Path]::GetFileNameWithoutExtension($resolved)).terrain"
	}
	elseif (-not [IO.Path]::IsPathRooted($outputPath)) {
		$outputPath = Join-Path $script:RepositoryRoot $outputPath
	}
	$outputPath = [IO.Path]::GetFullPath($outputPath)
	$result.outputPath = $outputPath

	$val = Invoke-Gaea2PythonScript 'validate_markdown.py' @($resolved)
	$result.interpreter = $val.interpreter
	$result.pythonVersion = $val.pythonVersion
	$result.probeLine = $val.probeLine
	$result.installCommand = $val.installCommand
	if ($val.code -ceq 'python.missing' -or $val.code -ceq 'python.stale') {
		if ($val.truncated) { $result.truncated = $true }
		Complete-Gaea2Save 2 'blocked' $val.code $val.message
	}
	if ($val.status -cne 'pass' -and $val.code -cne 'python.script-failed') {
		if ($val.truncated) { $result.truncated = $true }
		$result.stdout = Get-Gaea2CappedText $val.stdout
		$result.stderr = Get-Gaea2CappedText $val.stderr
		Complete-Gaea2Save 1 'error' $val.code $val.message
	}

	$valStdout = [string] $val.stdout
	$valStderr = [string] $val.stderr
	$validationEnvelope = $null
	$validatorParseFailed = $false
	if (-not [string]::IsNullOrWhiteSpace($valStdout)) {
		try {
			$validationEnvelope = ConvertFrom-Json -InputObject $valStdout -Depth 32 -NoEnumerate
		}
		catch {
			$validationEnvelope = $null
			$validatorParseFailed = $true
		}
	}
	# Invoke-Gaea2Python.ps1 caps stdout at 8192 characters; a long escaped path
	# can push a valid validator envelope past that cap. Re-run the read-only
	# validator directly with the resolved interpreter to recover the full JSON.
	$retriedValidator = $false
	if ($validatorParseFailed -and $val.truncated -and -not [string]::IsNullOrWhiteSpace($val.interpreter)) {
		$retriedValidator = $true
		try {
			$retry = Invoke-Gaea2ValidatorFull $val.interpreter $resolved
			$valStdout = $retry.Stdout
			$valStderr = $retry.Stderr
			if (-not [string]::IsNullOrWhiteSpace($valStdout)) {
				$validationEnvelope = ConvertFrom-Json -InputObject $valStdout -Depth 32 -NoEnumerate
			}
		}
		catch {
			$validationEnvelope = $null
		}
	}
	$validEnvelope = $null -ne $validationEnvelope -and
		$validationEnvelope -is [pscustomobject] -and
		$null -ne $validationEnvelope.PSObject.Properties['schemaVersion'] -and
		$validationEnvelope.schemaVersion -is [string] -and
		$validationEnvelope.schemaVersion -ceq 'broken-engine-gaea2-markdown/v1' -and
		$null -ne $validationEnvelope.PSObject.Properties['status'] -and
		$validationEnvelope.status -is [string] -and
		$null -ne $validationEnvelope.PSObject.Properties['code'] -and
		$validationEnvelope.code -is [string] -and
		$null -ne $validationEnvelope.PSObject.Properties['message'] -and
		$validationEnvelope.message -is [string] -and
		$null -ne $validationEnvelope.PSObject.Properties['payload'] -and
		$validationEnvelope.payload -is [pscustomobject]
	if ($val.truncated -and -not ($retriedValidator -and $validEnvelope)) { $result.truncated = $true }
	if (-not $validEnvelope) {
		$result.stdout = Get-Gaea2CappedText $valStdout
		$result.stderr = Get-Gaea2CappedText $valStderr
		Complete-Gaea2Save 1 'error' 'validation.failed' "validate_markdown.py did not return a valid envelope ($($val.message))."
	}
	$result.validation = $validationEnvelope
	if ($validationEnvelope.status -ceq 'blocked') {
		$result.stderr = Get-Gaea2CappedText $valStderr
		Complete-Gaea2Save 2 'blocked' $validationEnvelope.code $validationEnvelope.message
	}
	elseif ($validationEnvelope.status -ceq 'error') {
		$result.stderr = Get-Gaea2CappedText $valStderr
		Complete-Gaea2Save 1 'error' $validationEnvelope.code $validationEnvelope.message
	}
	elseif ($validationEnvelope.status -ceq 'pass' -and $validationEnvelope.code -ceq 'markdown.entries-reported') {
		if (-not $AllowValidationEntries) {
			$result.stderr = Get-Gaea2CappedText $valStderr
			Complete-Gaea2Save 2 'blocked' 'markdown.entries-reported' $validationEnvelope.message
		}
	}
	elseif ($validationEnvelope.status -ceq 'pass' -and $validationEnvelope.code -ceq 'ok') {
		# Clean validation; proceed to save_terrain.py.
	}
	else {
		$result.stderr = Get-Gaea2CappedText $valStderr
		Complete-Gaea2Save 1 'error' 'validation.failed' "Unexpected validator result ($($validationEnvelope.status)/$($validationEnvelope.code)): $($validationEnvelope.message)"
	}

	if (-not $AllowOverwrite -and (Test-Path -LiteralPath $outputPath)) {
		Complete-Gaea2Save 2 'blocked' 'output.exists' "Output file already exists: '$outputPath'. Pass -AllowOverwrite to replace it or choose another -Output path."
	}

	$save = Invoke-Gaea2PythonScript 'save_terrain.py' @($resolved, '--output', $outputPath)
	$result.interpreter = $save.interpreter
	$result.pythonVersion = $save.pythonVersion
	if ($null -ne $save.probeLine) { $result.probeLine = $save.probeLine }
	$result.installCommand = $save.installCommand
	$result.stdout = Get-Gaea2CappedText $save.stdout
	$result.stderr = Get-Gaea2CappedText $save.stderr
	# The dispatched envelope may already have cut the saver's streams, so the
	# warnings below can be incomplete for a reason this envelope cannot see.
	if ($save.truncated) { $result.truncated = $true }
	$result.warnings = @(Get-Gaea2Warnings (($save.stderr, $save.stdout) -join "`n"))
	if ($save.code -ceq 'python.missing' -or $save.code -ceq 'python.stale') {
		Complete-Gaea2Save 2 'blocked' $save.code $save.message
	}
	if ($save.status -cne 'pass') {
		Complete-Gaea2Save 1 'error' 'save.failed' $save.message
	}
	if (-not (Test-Path -LiteralPath $outputPath -PathType Leaf)) {
		Complete-Gaea2Save 1 'error' 'save.output-missing' "The saver reported success but did not write '$outputPath'."
	}
	Complete-Gaea2Save 0 'pass' 'ok' "Saved '$resolved' to '$outputPath'."
}
catch {
	Complete-Gaea2Save 1 'error' 'internal.error' $_.Exception.Message
}
