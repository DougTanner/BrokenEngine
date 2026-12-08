# Standalone read-only CLI entrypoint for Gaea 3 Markdown validation:
# checks a loaded Temp/<name>.md and its sibling gaea3-passthrough-v2 sidecar
# for graph defects and emits one compact UTF-8 broken-engine-gaea3-markdown/v1
# JSON envelope on stdout. Never creates or modifies files.
[CmdletBinding()]
param(
	[string] $InputPath = ''
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\..'))
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

try {
	Import-Module -Name (Join-Path $PSScriptRoot 'Gaea3Common.psm1') -Force
	$validation = Test-Gaea3MarkdownView -InputPath $InputPath -RepositoryRoot $script:RepositoryRoot
	[Console]::Out.Write($validation.Json)
	exit $validation.ExitCode
}
catch {
	$fallback = [ordered]@{
		schemaVersion = 'broken-engine-gaea3-markdown/v1'
		status = 'error'
		code = 'internal.error'
		message = "$($_.Exception.GetType().Name): $($_.Exception.Message)"
		payload = [ordered]@{
			markdownPath = $null
			passthroughPath = $null
			nodeCount = 0
			edgeCount = 0
			entryCount = 0
			entriesTruncated = $false
			entries = @()
		}
	}
	[Console]::Out.Write(($fallback | ConvertTo-Json -Depth 32 -Compress))
	exit 1
}
