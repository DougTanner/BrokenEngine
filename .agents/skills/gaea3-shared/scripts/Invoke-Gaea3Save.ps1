# Standalone CLI entrypoint for /gaea3-save: resolves the Markdown input and
# .terrain output paths, runs Test-Gaea3MarkdownView in-process as a pre-save
# gate (waivable only for markdown.entries-reported via -AllowValidationEntries),
# enforces overwrite protection unless -AllowOverwrite is set, patches the
# gaea3-passthrough-v2 source_terrain clone in-place, writes atomically, and
# emits one compact UTF-8 broken-engine-gaea3-save/v2 JSON envelope on stdout.
[CmdletBinding()]
param(
	[string] $InputPath = '',
	[string] $Output = '',
	[switch] $AllowValidationEntries,
	[switch] $AllowOverwrite
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:MaximumWarnings = 64
$script:RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\..'))
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

$result = [ordered]@{
	schemaVersion = 'broken-engine-gaea3-save/v2'
	status = 'error'
	code = 'internal.error'
	message = 'Terrain save did not run.'
	inputPath = $null
	outputPath = $null
	nodeCount = 0
	edgeCount = 0
	noteCount = 0
	validation = $null
	warnings = @()
	truncated = $false
}

function Complete-Gaea3Save([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message) {
	$result.status = $Status
	$result.code = $Code
	$result.message = $Message
	[Console]::Out.Write(($result | ConvertTo-Json -Depth 32 -Compress))
	exit $ExitCode
}

try {
	Import-Module -Name (Join-Path $PSScriptRoot 'Gaea3Common.psm1') -Force
	if ([string]::IsNullOrWhiteSpace($InputPath)) {
		Complete-Gaea3Save 2 'blocked' 'input.needs-user' 'Ask the user which Markdown view to save: no input name or path was supplied.'
	}

	$resolved = Resolve-Gaea3MarkdownPath -InputPath $InputPath -RepositoryRoot $script:RepositoryRoot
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

	$val = Test-Gaea3MarkdownView -InputPath $resolved -RepositoryRoot $script:RepositoryRoot
	$envelope = $val.Envelope
	$result.validation = $envelope
	if ($envelope.payload.entriesTruncated) {
		$result.truncated = $true
	}

	if ($envelope.status -ceq 'blocked') {
		Complete-Gaea3Save 2 'blocked' $envelope.code $envelope.message
	}
	elseif ($envelope.status -ceq 'error') {
		Complete-Gaea3Save 1 'error' $envelope.code $envelope.message
	}
	elseif ($envelope.status -ceq 'pass' -and $envelope.code -ceq 'markdown.entries-reported') {
		if (-not $AllowValidationEntries) {
			Complete-Gaea3Save 2 'blocked' 'markdown.entries-reported' $envelope.message
		}
	}
	elseif ($envelope.status -ceq 'pass' -and $envelope.code -ceq 'ok') {
		# Clean validation; proceed to save.
	}
	else {
		Complete-Gaea3Save 1 'error' 'validation.failed' "Unexpected validator result ($($envelope.status)/$($envelope.code)): $($envelope.message)"
	}

	if (-not $AllowOverwrite -and (Test-Path -LiteralPath $outputPath)) {
		Complete-Gaea3Save 2 'blocked' 'output.exists' "Output file already exists: '$outputPath'. Pass -AllowOverwrite to replace it or choose another -Output path."
	}

	try {
		$saveInfo = Save-Gaea3TerrainView `
			-MarkdownPath $resolved `
			-PassthroughPath $envelope.payload.passthroughPath `
			-OutputPath $outputPath
	}
	catch {
		Complete-Gaea3Save 1 'error' 'save.failed' $_.Exception.Message
	}

	$allWarnings = @($saveInfo.Warnings)
	if ($allWarnings.Count -gt $script:MaximumWarnings) {
		$result.truncated = $true
		$result.warnings = @($allWarnings[0..($script:MaximumWarnings - 1)])
	}
	else {
		$result.warnings = $allWarnings
	}
	$result.nodeCount = $saveInfo.NodeCount
	$result.edgeCount = $saveInfo.EdgeCount
	$result.noteCount = $saveInfo.NoteCount

	if (-not (Test-Path -LiteralPath $outputPath -PathType Leaf)) {
		Complete-Gaea3Save 1 'error' 'save.output-missing' "The saver reported success but did not write '$outputPath'."
	}

	Complete-Gaea3Save 0 'pass' 'ok' "Saved '$resolved' to '$outputPath'."
}
catch {
	Complete-Gaea3Save 1 'error' 'internal.error' $_.Exception.Message
}
