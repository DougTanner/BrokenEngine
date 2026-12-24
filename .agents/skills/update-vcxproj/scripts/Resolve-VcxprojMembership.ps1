# Read-only membership resolver for /update-vcxproj: derives whole-file client/server
# affinity from a source file's bytes and the owning project/item/filter from its path.
# It opens no .vcxproj/.filters XML and writes nothing but stdout/stderr; every judgment
# call (authority conflicts, forced-include exceptions, XML edits) stays with the agent.
[CmdletBinding(PositionalBinding = $false)]
param(
	# Remaining arguments are collected so the documented 'pwsh -NoProfile -NonInteractive -File' invocation
	# can pass several space-separated paths; -File hands each token over as a separate string.
	# Not mandatory: a binding-time failure would emit raw PowerShell errors instead of the envelope.
	[Parameter(ValueFromRemainingArguments)][string[]] $FilePath,
	[string] $RepositoryRoot
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$sharedScripts = Join-Path $PSScriptRoot '..\..\..\scripts'
if (-not (Test-Path -LiteralPath (Join-Path $sharedScripts 'AgentScriptCommon.psm1'))) {
	$sharedScripts = Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'
}
Import-Module (Join-Path $sharedScripts 'AgentScriptCommon.psm1') -Force
Import-Module (Join-Path $sharedScripts 'SourceAffinity.psm1') -Force

$script:MaximumRecords = 16
$script:MaximumTextLength = 160
$script:MaximumMessageLength = 256
$script:MaximumOutputBytes = 8192

$script:ShaderStageExtensions = @('.vert', '.frag', '.comp', '.geom', '.tesc', '.tese', '.glsl')
$script:DocumentationExtensions = @('.md', '.txt')

$script:Records = [System.Collections.Generic.List[object]]::new()
$script:RequestedCount = 0

$result = [ordered]@{
	schemaVersion = 'broken-engine-vcxproj-membership/v1'
	status = 'error'
	code = 'internal.error'
	message = 'Membership resolution did not run.'
	repositoryRoot = ''
	files = [ordered]@{
		items = @()
		totalCount = 0
		omittedCount = 0
		truncated = $false
	}
}

function Complete-VcxprojMembership
{
	param([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message)

	if ($Message.Length -gt $script:MaximumMessageLength)
	{
		$Message = $Message.Substring(0, $script:MaximumMessageLength)
	}

	$items = [System.Collections.Generic.List[object]]::new($script:Records)
	# Counts both the requests past the record cap and, when a whole-run error stops the batch
	# early, the requests never processed, so totalCount always reconciles with items + omitted.
	$omitted = $script:RequestedCount - $script:Records.Count
	while ($true)
	{
		$result.status = $Status
		$result.code = $Code
		$result.message = $Message
		$result.files.items = @($items)
		$result.files.totalCount = $script:RequestedCount
		$result.files.omittedCount = $omitted
		$result.files.truncated = $omitted -gt 0
		$json = $result | ConvertTo-Json -Depth 8 -Compress
		if ([Text.Encoding]::UTF8.GetByteCount($json) -le $script:MaximumOutputBytes -or $items.Count -eq 0)
		{
			break
		}

		$items.RemoveAt($items.Count - 1)
		$omitted++
	}

	if ($Status -cne 'pass')
	{
		[Console]::Error.WriteLine("Resolve-VcxprojMembership: $Code — $Message")
	}
	[Console]::Out.Write($json)
	exit $ExitCode
}

function Get-ReportedText
{
	param([string] $Value)

	if ($Value.Length -le $script:MaximumTextLength)
	{
		return $Value
	}

	return $Value.Substring(0, $script:MaximumTextLength)
}

function Get-FilterPath
{
	param([string] $Root, [string] $RelativePath, [int] $TrimSegments)

	$segments = @($RelativePath -split '/')
	$directories = @($segments | Select-Object -Skip $TrimSegments)
	$directories = @($directories | Select-Object -First ([Math]::Max(0, $directories.Count - 1)))
	if ($directories.Count -eq 0)
	{
		return $Root
	}

	return ($Root + '\' + ($directories -join '\'))
}

function Get-AffinityProjects
{
	param([string] $Affinity)

	switch ($Affinity)
	{
		'client' { return @('client') }
		'server' { return @('server') }
		'shared' { return @('client', 'server') }
	}

	return @()
}

# Sole owner of deterministic path-to-project/item/filter rules in stated precedence:
# special cases first, generic extension rules last. Never guesses for an unmapped path.
function Resolve-PathMapping
{
	param([string] $RelativePath, [string] $Affinity)

	$unresolved = [ordered]@{
		mapping = 'unresolved'
		code = 'mapping.no-owning-row'
		projects = @()
		itemType = $null
		filter = $null
		detail = 'No ownership-table row covers this path; the agent decides membership.'
	}

	if ([string]::IsNullOrEmpty($RelativePath))
	{
		$unresolved.code = 'mapping.outside-repository'
		$unresolved.detail = 'The path lies outside the repository root, so no ownership row applies.'
		return $unresolved
	}

	$extension = [IO.Path]::GetExtension($RelativePath).ToLowerInvariant()
	if ($script:DocumentationExtensions -contains $extension)
	{
		return [ordered]@{
			mapping = 'non-member'
			code = 'mapping.deliberate-non-member'
			projects = @()
			itemType = $null
			filter = $null
			detail = 'Documentation is deliberately never a project item; this is not a blocker.'
		}
	}

	$isShaderStage = $script:ShaderStageExtensions -contains $extension
	if (-not $isShaderStage -and $extension -ne '.cpp' -and $extension -ne '.h')
	{
		$unresolved.code = 'mapping.unsupported-extension'
		$unresolved.detail = "Extension '$extension' is neither a project item type nor documentation."
		return $unresolved
	}

	$itemType = if ($isShaderStage) { 'None' } elseif ($extension -eq '.cpp') { 'ClCompile' } else { 'ClInclude' }

	$engineShaderTree = $RelativePath -imatch '^Engine/Data/Shaders/'
	$gameShaderTree = $RelativePath -imatch '^Projects/[^/]+/Data/Shaders/'
	$shaderFilterRoot = if ($engineShaderTree) { 'Engine\Data\Shaders' } else { 'Game\Data\Shaders' }
	$shaderTrimSegments = if ($engineShaderTree) { 3 } else { 4 }

	# Row 1 — GLSL stages/includes under an engine/game Data/Shaders tree.
	if ($isShaderStage -and ($engineShaderTree -or $gameShaderTree))
	{
		return [ordered]@{
			mapping = 'resolved'
			code = 'mapping.shader-stage'
			projects = @('client')
			itemType = 'None'
			filter = (Get-FilterPath $shaderFilterRoot $RelativePath $shaderTrimSegments)
			detail = 'Shader sources are None items in the game client project only.'
		}
	}

	# Row 2 — generated $(GameDataDirectory)\*.h headers (Local default Output\Data).
	if ($extension -eq '.h' -and $RelativePath -imatch '(^|/)Output/Data/')
	{
		return [ordered]@{
			mapping = 'conditional'
			code = 'mapping.generated-data-header-conditional'
			projects = @()
			itemType = 'ClInclude'
			filter = 'DataFiles'
			detail = 'Scoped game targets, but the client-only generated Shader.h is omitted from the server; ModelViewer membership is per-file scoped authority.'
		}
	}

	# Row 3 — .h under a shader tree: scoped game affinity if C++ consumed, otherwise client.
	if ($extension -eq '.h' -and ($engineShaderTree -or $gameShaderTree))
	{
		return [ordered]@{
			mapping = 'conditional'
			code = 'mapping.shader-tree-header-conditional'
			projects = @()
			itemType = $null
			filter = (Get-FilterPath $shaderFilterRoot $RelativePath $shaderTrimSegments)
			detail = 'C++ consumption decides ClInclude versus a client-only None item; ClInclude game and ModelViewer membership are per-file scoped authority.'
		}
	}

	if ($isShaderStage)
	{
		$unresolved.detail = 'A shader stage outside an engine/game Data/Shaders tree matches no row.'
		return $unresolved
	}

	# Rows 4-6 — tool source trees.
	foreach ($tool in @('ToolCommon', 'AgentHarness', 'WorktreeCli'))
	{
		if ($RelativePath -imatch "^Tools/$tool/")
		{
			$projects = if ($tool -ceq 'ToolCommon') { @('AgentHarness', 'WorktreeCli') } else { @($tool) }
			return [ordered]@{
				mapping = 'resolved'
				code = "mapping.tools-$($tool.ToLowerInvariant())"
				projects = $projects
				itemType = $itemType
				filter = (Get-FilterPath $tool $RelativePath 2)
				detail = 'Tool source membership lands through the AgentTools promotion route.'
			}
		}
	}

	# Row 7 — DataPacker source.
	if ($RelativePath -imatch '^DataPacker/Source/')
	{
		return [ordered]@{
			mapping = 'resolved'
			code = 'mapping.datapacker-source'
			projects = @('DataPacker')
			itemType = $itemType
			filter = (Get-FilterPath 'DataPacker' $RelativePath 2)
			detail = 'DataPacker owns its own source tree.'
		}
	}

	if ($RelativePath -imatch '^Projects/ModelViewer/Source/')
	{
		return [ordered]@{
			mapping = 'resolved'
			code = 'mapping.modelviewer-source'
			projects = @('ModelViewer')
			itemType = $itemType
			filter = 'Viewer'
			detail = 'ModelViewer owns its own source tree.'
		}
	}

	if ($RelativePath -imatch '^Tools/ServerMonitor/')
	{
		return [ordered]@{
			mapping = 'resolved'
			code = 'mapping.tools-servermonitor'
			projects = @('ServerMonitor')
			itemType = $itemType
			filter = (Get-FilterPath 'ServerMonitor' $RelativePath 2)
			detail = 'ServerMonitor owns its own source tree.'
		}
	}

	if ($RelativePath -imatch '^ThirdParty/Prebuilts/Source/(Engine|DataPacker)/')
	{
		$thirdPartyFilter = if ($Matches[1] -ieq 'Engine') { 'Engine' } else { 'DataPacker' }
		if ($RelativePath -imatch '^ThirdParty/Prebuilts/Source/(Engine|DataPacker)/[^/]+$')
		{
			return [ordered]@{
				mapping = 'resolved'
				code = 'mapping.thirdparty-source'
				projects = @('ThirdParty')
				itemType = $itemType
				filter = $thirdPartyFilter
				detail = 'ThirdParty owns direct source wrappers and adapters under Prebuilts/Source/{Engine,DataPacker}.'
			}
		}

		return [ordered]@{
			mapping = 'conditional'
			code = 'mapping.thirdparty-nested-conditional'
			projects = @()
			itemType = $itemType
			filter = $thirdPartyFilter
			detail = 'Nested ThirdParty Prebuilts source membership follows ThirdParty/Prebuilts/Platforms/VisualStudio2026/AGENTS.md scoped authority.'
		}
	}

	$affinityProjects = @(Get-AffinityProjects $Affinity)

	# Rows 8-9 — engine and game source, owned by structural affinity.
	$engineSource = $RelativePath -imatch '^Engine/Source/'
	$gameSource = $RelativePath -imatch '^Projects/[^/]+/Source/'
	if ($engineSource -or $gameSource)
	{
		$filterRoot = if ($engineSource) { 'Engine' } else { 'Game' }
		$trimSegments = if ($engineSource) { 2 } else { 3 }
		if ($affinityProjects.Count -eq 0)
		{
			return [ordered]@{
				mapping = 'unresolved'
				code = 'mapping.affinity-unprovable'
				projects = @()
				itemType = $itemType
				filter = (Get-FilterPath $filterRoot $RelativePath $trimSegments)
				detail = 'Affinity is unprovable, so the owning projects cannot be derived from it.'
			}
		}

		# ModelViewer compiles a hand-chosen client engine subset, so no rule decides its membership.
		if ($engineSource -and $affinityProjects -contains 'client')
		{
			return [ordered]@{
				mapping = 'conditional'
				code = 'mapping.engine-source-modelviewer-conditional'
				projects = $affinityProjects
				itemType = $itemType
				filter = (Get-FilterPath $filterRoot $RelativePath $trimSegments)
				detail = 'Game membership follows the affinity above; ModelViewer membership is per-file scoped authority.'
			}
		}

		return [ordered]@{
			mapping = 'resolved'
			code = if ($engineSource) { 'mapping.engine-source' } else { 'mapping.game-source' }
			projects = $affinityProjects
			itemType = $itemType
			filter = (Get-FilterPath $filterRoot $RelativePath $trimSegments)
			detail = 'Owning projects follow the whole-file affinity above.'
		}
	}

	# Row 10 — Common: game client/server by affinity; DataPacker, and ModelViewer for a client or
	# shared file, only by scoped authority.
	if ($RelativePath -imatch '^Common/')
	{
		if ($affinityProjects.Count -eq 0)
		{
			return [ordered]@{
				mapping = 'unresolved'
				code = 'mapping.affinity-unprovable'
				projects = @()
				itemType = $itemType
				filter = (Get-FilterPath 'Common' $RelativePath 1)
				detail = 'Affinity is unprovable, so the owning projects cannot be derived from it.'
			}
		}

		if ($affinityProjects -contains 'client')
		{
			return [ordered]@{
				mapping = 'conditional'
				code = 'mapping.common-datapacker-modelviewer-conditional'
				projects = $affinityProjects
				itemType = $itemType
				filter = (Get-FilterPath 'Common' $RelativePath 1)
				detail = 'Game membership is determined; DataPacker and ModelViewer membership are per-file scoped authority.'
			}
		}

		return [ordered]@{
			mapping = 'conditional'
			code = 'mapping.common-datapacker-conditional'
			projects = $affinityProjects
			itemType = $itemType
			filter = (Get-FilterPath 'Common' $RelativePath 1)
			detail = 'Game membership is determined; DataPacker membership is per-file scoped authority.'
		}
	}

	return $unresolved
}

try
{
	if ([string]::IsNullOrWhiteSpace($RepositoryRoot))
	{
		$RepositoryRoot = Join-Path $PSScriptRoot '..\..\..\..'
	}
	$rootFullPath = Get-AgentCanonicalPath $RepositoryRoot
	if (-not (Test-Path -LiteralPath $rootFullPath -PathType Container))
	{
		Complete-VcxprojMembership 1 'error' 'input.repository-root-missing' "Repository root is not a directory: '$rootFullPath'."
	}
	$result.repositoryRoot = $rootFullPath.Replace([IO.Path]::DirectorySeparatorChar, '/')
	$rootWithSeparator = $rootFullPath.TrimEnd([IO.Path]::DirectorySeparatorChar, [IO.Path]::AltDirectorySeparatorChar) + [IO.Path]::DirectorySeparatorChar

	if ($null -eq $FilePath -or $FilePath.Count -eq 0)
	{
		Complete-VcxprojMembership 1 'error' 'input.no-file-paths' 'No file path was supplied; pass at least one source path to resolve.'
	}

	$script:RequestedCount = $FilePath.Count
	$selected = @($FilePath | Select-Object -First $script:MaximumRecords)

	foreach ($requestedPath in $selected)
	{
		$absolutePath = if ([IO.Path]::IsPathRooted($requestedPath)) { $requestedPath } else { Join-Path $rootFullPath $requestedPath }
		$absolutePath = Get-AgentCanonicalPath $absolutePath

		$relativePath = $null
		if ($absolutePath.StartsWith($rootWithSeparator, [StringComparison]::OrdinalIgnoreCase))
		{
			$relativePath = $absolutePath.Substring($rootWithSeparator.Length).Replace([IO.Path]::DirectorySeparatorChar, '/')
		}
		$reportedPath = if ($null -ne $relativePath) { $relativePath } else { $absolutePath.Replace([IO.Path]::DirectorySeparatorChar, '/') }

		# Classified before anything is opened, so project XML is refused rather than read.
		$requestedExtension = [IO.Path]::GetExtension($absolutePath).ToLowerInvariant()
		if ($requestedExtension -eq '.vcxproj' -or $requestedExtension -eq '.filters')
		{
			$null = $script:Records.Add([ordered]@{
				path = (Get-ReportedText $reportedPath)
				affinity = 'unprovable'
				affinityCode = 'affinity.project-xml-input'
				affinityDetail = 'Project XML is never opened here, so no affinity is derived from it.'
				mapping = 'unresolved'
				mappingCode = 'mapping.project-xml-input'
				projects = @()
				itemType = $null
				filter = $null
				mappingDetail = 'Pass the source paths whose membership is in question, not the project/filters pair.'
			})
			continue
		}

		if (-not (Test-Path -LiteralPath $absolutePath -PathType Leaf))
		{
			Complete-VcxprojMembership 1 'error' 'input.file-unreadable' "Requested path is not a readable file: '$absolutePath'."
		}

		$text = ''
		try
		{
			$text = [IO.File]::ReadAllText($absolutePath)
		}
		catch
		{
			Complete-VcxprojMembership 1 'error' 'input.file-unreadable' "Could not read '$absolutePath': $($_.Exception.Message)"
		}

		$affinity = Resolve-FileAffinity $text
		$mapping = Resolve-PathMapping $relativePath $affinity.affinity
		$null = $script:Records.Add([ordered]@{
			path = (Get-ReportedText $reportedPath)
			affinity = $affinity.affinity
			affinityCode = $affinity.code
			affinityDetail = (Get-ReportedText $affinity.detail)
			mapping = $mapping.mapping
			mappingCode = $mapping.code
			projects = @($mapping.projects)
			itemType = $mapping.itemType
			filter = $mapping.filter
			mappingDetail = (Get-ReportedText $mapping.detail)
		})
	}

	Complete-VcxprojMembership 0 'pass' 'ok' 'Resolved affinity and ownership mapping for the requested files.'
}
catch
{
	Complete-VcxprojMembership 1 'error' 'internal.error' $_.Exception.Message
}
