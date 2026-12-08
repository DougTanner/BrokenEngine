# Standalone CLI entrypoint for /gaea3-load: resolves the .terrain input path,
# probes Gaea 3 version/Nodes.json drift in-process, converts the .terrain file
# to editable Markdown and a lossless passthrough sidecar under Temp/, and emits
# one broken-engine-gaea3-load/v2 JSON envelope on stdout.
[CmdletBinding()]
param(
	[string] $InputPath = '',
	[switch] $AllowOverwrite
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\..'))
# Keep the emitted JSON envelope lossless for non-ASCII paths and Mermaid arrows.
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

$result = [ordered]@{
	schemaVersion = 'broken-engine-gaea3-load/v2'
	status = 'error'
	code = 'internal.error'
	message = 'Terrain load did not run.'
	inputPath = $null
	markdownPath = $null
	passthroughPath = $null
	versionDrift = $null
	warnings = @()
}

function Complete-Gaea3Load([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message) {
	$result.status = $Status
	$result.code = $Code
	$result.message = $Message
	[Console]::Out.Write(($result | ConvertTo-Json -Depth 32 -Compress))
	exit $ExitCode
}

try {
	Import-Module -Name (Join-Path $PSScriptRoot 'Gaea3Common.psm1') -Force
	if ([string]::IsNullOrWhiteSpace($InputPath) -or [IO.Path]::GetExtension($InputPath) -ine '.terrain') {
		Complete-Gaea3Load 2 'blocked' 'input.needs-user' 'Ask the user for the .terrain file to load: the supplied path is empty or does not end in .terrain.'
	}

	$resolved = $InputPath
	if (-not [IO.Path]::IsPathRooted($resolved)) {
		$resolved = Join-Path $script:RepositoryRoot $resolved
	}
	$resolved = [IO.Path]::GetFullPath($resolved)
	$result.inputPath = $resolved
	if (-not (Test-Path -LiteralPath $resolved -PathType Leaf)) {
		Complete-Gaea3Load 1 'error' 'input.not-found' "Terrain file not found: '$resolved'."
	}

	# Match stem handling where leading dots stay part of the basename, so
	# '.terrain' yields '.terrain' rather than an empty string.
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
			Complete-Gaea3Load 2 'blocked' 'output.exists' "Output already exists: $listed. Pass -AllowOverwrite to replace the Temp/ pair."
		}
	}

	# Version drift is informational and never gates the load.
	$result.versionDrift = Get-Gaea3VersionDrift

	try {
		$warnings = Export-Gaea3TerrainView `
			-InputPath $resolved `
			-MarkdownPath $result.markdownPath `
			-PassthroughPath $result.passthroughPath
		$result.warnings = @($warnings)
	}
	catch {
		Complete-Gaea3Load 1 'error' 'load.failed' $_.Exception.Message
	}

	Complete-Gaea3Load 0 'pass' 'ok' "Loaded '$resolved' into '$($result.markdownPath)'."
}
catch {
	Complete-Gaea3Load 1 'error' 'internal.error' $_.Exception.Message
}
