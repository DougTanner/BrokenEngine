# Detect-and-dispatch CLI wrapper for the gaea2 Python scripts. Delegates
# interpreter discovery and native execution to Gaea2PythonCommon.psm1 and
# emits one broken-engine-gaea2-python/v1 JSON envelope on stdout.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $Script,
	[string[]] $Arguments = @()
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

# The envelope stays lossless: the console code page would otherwise best-fit
# the non-ASCII characters of the Python messages down to ASCII.
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

try {
	Import-Module -Name (Join-Path $PSScriptRoot 'Gaea2PythonCommon.psm1') -Force
	$envelope = Invoke-Gaea2PythonEnvelope -Script $Script -Arguments $Arguments -MirrorStderr
	[Console]::Out.Write(($envelope | ConvertTo-Json -Depth 32 -Compress))
	if ($envelope.status -ceq 'pass') { exit 0 }
	if ($envelope.status -ceq 'blocked') { exit 2 }
	exit 1
}
catch {
	$fallback = [ordered]@{
		schemaVersion = 'broken-engine-gaea2-python/v1'
		status = 'error'
		code = 'internal.error'
		message = $_.Exception.Message
		interpreter = $null
		pythonVersion = $null
		probeLine = $null
		installCommand = $null
		script = $null
		arguments = @($Arguments)
		workingDirectory = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\..'))
		exitCode = $null
		stdout = ''
		stderr = ''
		truncated = $false
	}
	[Console]::Out.Write(($fallback | ConvertTo-Json -Depth 32 -Compress))
	exit 1
}
