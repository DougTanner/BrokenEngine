# Resolves the deterministic build context /compile needs before any build command runs:
# repository identities, the game project (the -Project name, else the only game project
# discovered), the changed-path set, and the data mode and its directories.
# Read-only: it launches no writing command and emits nothing but stdout JSON and stderr
# diagnostics.
#
# dataBuildMode is decided here from the primary's Shared data stamp and the thirdparty-candidate
# row, and no agent judgment remains: Shared when the stamp's publish identity is the current one,
# this worktree's data inputs equal those of the stamp's commits, and no thirdparty-candidate row
# fires, otherwise Local, including a missing, unresolvable, or stale stamp.
[CmdletBinding()]
param(
	[string] $RepositoryRoot,
	[string] $Baseline,
	[string] $PrimaryCheckout,
	[string] $Project,
	[ValidateSet('ThirdParty', 'DataPacker', 'Client', 'Server', 'ModelViewer', 'ServerMonitor', 'WorktreeCli', 'AgentHarness')][string] $Target
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$sharedScripts = Join-Path $PSScriptRoot '..\..\..\scripts'
if (-not (Test-Path -LiteralPath (Join-Path $sharedScripts 'AgentScriptCommon.psm1'))) {
	$sharedScripts = Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'
}
Import-Module (Join-Path $sharedScripts 'AgentScriptCommon.psm1') -Force
Import-Module (Join-Path $sharedScripts 'FinalizeWorkflowCommon.psm1') -Force
Import-Module (Join-Path $sharedScripts 'SourceAffinity.psm1') -Force

$script:MaximumReportedPaths = 2048
$script:MaximumOutputBytes = 262144
$script:MaximumReportedDataInputChanges = 20

$script:BlockedCode = $null
$script:Result = [ordered]@{
	schemaVersion = 'broken-engine-compile-context/v2'
	status = 'error'
	code = 'internal.error'
	message = 'Compile context resolution did not run.'
	repositoryRoot = $null
	isLinkedWorktree = $null
	primaryCheckout = $null
	baseline = $null
	project = $null
	projects = @()
	changedPaths = @()
	changedPathCount = 0
	changedPathsTruncated = $false
	dataBuildMode = $null
	dataBuildModeReason = $null
	sharedDataStamp = $null
	sharedDataPublishIdentity = $null
	dataInputChanges = @()
	dataInputChangeCount = 0
	gameDataDirectory = $null
	generatedDataIncludeRoot = $null
	recommendedTargets = @()
}

function Complete-CompileContext([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message) {
	$script:Result.status = $Status
	$script:Result.code = $Code
	$script:Result.message = $Message
	$json = $script:Result | ConvertTo-Json -Depth 8 -Compress
	if ([Text.Encoding]::UTF8.GetByteCount($json) -gt $script:MaximumOutputBytes) {
		# Never elide reported paths silently: drop the lists, flag them, and block.
		$script:Result.changedPaths = @()
		$script:Result.changedPathsTruncated = $true
		$script:Result.recommendedTargets = @()
		$script:Result.status = 'blocked'
		$script:Result.code = 'output.capacity-exceeded'
		$script:Result.message = "Compile context exceeds the $($script:MaximumOutputBytes)-byte output cap; the changed-path evidence cannot be reported completely."
		$json = $script:Result | ConvertTo-Json -Depth 8 -Compress
		$ExitCode = 2
	}
	[Console]::Out.Write($json)
	[Console]::Error.WriteLine("compile-context: $($script:Result.status) $($script:Result.code) - $($script:Result.message)")
	exit $ExitCode
}

function Stop-CompileContext([string] $Code, [string] $Message) {
	$script:BlockedCode = $Code
	throw $Message
}

function Invoke-ContextGit([string[]] $Arguments) {
	# $PSScriptRoot is a known-good working directory; every repository selection is an explicit -C argument.
	return Invoke-FinalizeNativeText 'git.exe' $Arguments $PSScriptRoot
}

function Get-ContextGitText([string[]] $Arguments, [string] $Code, [string] $Message) {
	$response = Invoke-ContextGit $Arguments
	if ($response.ExitCode -ne 0) { Stop-CompileContext $Code "$Message git exit $($response.ExitCode): $($response.Stderr.Trim())" }
	return $response.Stdout
}

function Get-ContextCanonicalDirectory([string] $Path, [string] $Code, [string] $Label) {
	if ([string]::IsNullOrWhiteSpace($Path)) { Stop-CompileContext $Code "$Label is empty." }
	$canonical = $null
	try { $canonical = Get-AgentCanonicalPath $Path.Trim() }
	catch { Stop-CompileContext $Code "$Label is not a usable path: '$Path'." }
	if (-not [IO.Path]::IsPathFullyQualified($canonical)) { Stop-CompileContext $Code "$Label must be an absolute path: '$canonical'." }
	$item = Get-Item -LiteralPath $canonical -Force -ErrorAction SilentlyContinue
	if ($null -eq $item -or -not $item.PSIsContainer) { Stop-CompileContext $Code "$Label must be an existing directory: '$canonical'." }
	return $canonical
}

function Get-ContextNormalizedPaths([string] $Text) {
	$paths = [Collections.Generic.List[string]]::new()
	foreach ($line in ($Text -split "`n")) {
		$value = $line.TrimEnd("`r").Trim()
		if ($value.Length -eq 0) { continue }
		$paths.Add($value.Replace('\', '/'))
	}
	return $paths
}

function Read-ContextVcxprojItems([string] $Root, [string] $VcxprojRelativePath) {
	$fullVcxprojPath = Join-Path $Root $VcxprojRelativePath
	if (-not (Test-Path -LiteralPath $fullVcxprojPath -PathType Leaf)) { return $null }
	$msbuildNs = 'http://schemas.microsoft.com/developer/msbuild/2003'
	$doc = [Xml.XmlDocument]::new()
	$readerSettings = [Xml.XmlReaderSettings]::new()
	$readerSettings.DtdProcessing = [Xml.DtdProcessing]::Prohibit
	$reader = $null
	try {
		$reader = [Xml.XmlReader]::Create($fullVcxprojPath, $readerSettings)
		$doc.Load($reader)
	}
	catch { return $null }
	finally {
		if ($null -ne $reader) { $reader.Dispose() }
	}
	if ($null -eq $doc.DocumentElement -or $doc.DocumentElement.NamespaceURI -cne $msbuildNs) { return $null }

	$allItems = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
	$clIncludes = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
	$vcxprojDir = [IO.Path]::GetDirectoryName($fullVcxprojPath)
	$canonicalRoot = Get-AgentCanonicalPath $Root
	$rootWithSep = if ($canonicalRoot.EndsWith('\') -or $canonicalRoot.EndsWith('/')) { $canonicalRoot } else { "$canonicalRoot\" }

	foreach ($group in $doc.DocumentElement.ChildNodes) {
		if ($group.NodeType -ne [Xml.XmlNodeType]::Element -or $group.NamespaceURI -cne $msbuildNs -or $group.LocalName -cne 'ItemGroup') { continue }
		foreach ($element in $group.ChildNodes) {
			if ($element.NodeType -ne [Xml.XmlNodeType]::Element -or $element.NamespaceURI -cne $msbuildNs -or -not $element.HasAttribute('Include')) { continue }
			if ($element.LocalName -cne 'ClCompile' -and $element.LocalName -cne 'ClInclude' -and $element.LocalName -cne 'None') { continue }
			$include = $element.GetAttribute('Include').Trim()
			if ([string]::IsNullOrEmpty($include) -or $include.Contains('$(')) { continue }
			$resolved = $null
			try { $resolved = Get-AgentCanonicalPath ([IO.Path]::Combine($vcxprojDir, $include)) }
			catch { continue }
			if (-not $resolved.StartsWith($rootWithSep, [StringComparison]::OrdinalIgnoreCase)) { continue }
			$repoRel = $resolved.Substring($rootWithSep.Length).Replace('\', '/')
			[void] $allItems.Add($repoRel)
			if ($element.LocalName -ceq 'ClInclude') { [void] $clIncludes.Add($repoRel) }
		}
	}
	return [pscustomobject]@{ allItems = $allItems; clIncludes = $clIncludes }
}

function Get-ContextHeaderAffinity([string] $Root, [string] $Path) {
	$fullPath = Join-Path $Root $Path
	if (-not (Test-Path -LiteralPath $fullPath -PathType Leaf)) { return $null }
	try {
		return (Resolve-FileAffinity (Get-AgentNormalizedText ([IO.File]::ReadAllBytes($fullPath)))).affinity
	}
	catch {
		return 'unprovable'
	}
}

function Get-ContextRecommendedTargets([string[]] $Paths, [string] $Project, [bool] $IsLinkedWorktree, [string] $Root) {
	# One row per target whose project membership, header affinity, or fallback roots cover a changed path; the
	# worker builds every row, and a `.md` path or a path under no target's roots adds none. ModelViewer compiles only
	# TestGame's shader layouts.
	$matchesAnyPrefix = {
		param([string] $Path, [string[]] $Prefixes)
		foreach ($prefix in $Prefixes) {
			if ($Path.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) { return $true }
		}
		return $false
	}
	$changedUnder = {
		param([string[]] $Prefixes)
		foreach ($path in $Paths) {
			if ($path.EndsWith('.md', [StringComparison]::OrdinalIgnoreCase)) { continue }
			if (& $matchesAnyPrefix $path $Prefixes) { return $true }
		}
		return $false
	}
	$targets = [Collections.Generic.List[object]]::new()
	# A linked worktree's consumer builds link the session ThirdParty candidate once a ThirdParty/
	# path, Common/DebugDefines.h (force-included), or Common/ErrorUtils.h (included by the ThirdParty wrapper sources)
	# changed, and Invoke-CompileBuild.ps1 reads this row as that trigger.
	if ($IsLinkedWorktree -and (& $changedUnder @('ThirdParty/', 'Common/DebugDefines.h', 'Common/ErrorUtils.h'))) {
		$targets.Add([pscustomobject][ordered]@{ project = 'ThirdParty'; configuration = $null; reason = 'thirdparty-candidate' })
	}
	if ([string]::IsNullOrEmpty($Project)) { return $targets.ToArray() }

	$clientServerPrefixes = @('Common/', 'Engine/', "Projects/$Project/Source/", "Projects/$Project/Data/Shaders/", "Projects/$Project/Platforms/")
	$viewerPrefixes = @('Projects/ModelViewer/', 'Common/', 'Engine/', 'Projects/TestGame/Data/Shaders/')
	$clientProj = Read-ContextVcxprojItems $Root "Projects/$Project/Platforms/VisualStudio2026/$Project.vcxproj"
	$serverProj = Read-ContextVcxprojItems $Root "Projects/$Project/Platforms/VisualStudio2026/${Project}Server.vcxproj"
	$viewerProj = Read-ContextVcxprojItems $Root 'Projects/ModelViewer/Platforms/VisualStudio2026/ModelViewer.vcxproj'

	$needClient = $false
	$needServer = $false
	$needViewer = ($Target -eq 'ModelViewer')

	foreach ($path in $Paths) {
		if ($path.EndsWith('.md', [StringComparison]::OrdinalIgnoreCase)) { continue }

		if ($null -eq $clientProj -and (& $matchesAnyPrefix $path $clientServerPrefixes)) { $needClient = $true }
		if ($null -eq $serverProj -and (& $matchesAnyPrefix $path $clientServerPrefixes)) { $needServer = $true }
		if ($null -eq $viewerProj -and (& $matchesAnyPrefix $path $viewerPrefixes)) { $needViewer = $true }

		$inClient = ($null -ne $clientProj) -and $clientProj.allItems.Contains($path)
		$inServer = ($null -ne $serverProj) -and $serverProj.allItems.Contains($path)
		$inViewer = ($null -ne $viewerProj) -and $viewerProj.allItems.Contains($path)
		if ($inClient -or $inServer -or $inViewer) {
			if ($inClient) { $needClient = $true }
			if ($inServer) { $needServer = $true }
			if ($inViewer) { $needViewer = $true }

			$isClientOrServerClInclude = (($null -ne $clientProj) -and $clientProj.clIncludes.Contains($path)) -or (($null -ne $serverProj) -and $serverProj.clIncludes.Contains($path))
			if ($path.EndsWith('.h', [StringComparison]::OrdinalIgnoreCase) -and $isClientOrServerClInclude) {
				$affinity = Get-ContextHeaderAffinity $Root $path
				if ($affinity -ceq 'client') { $needClient = $true }
				elseif ($affinity -ceq 'server') { $needServer = $true }
				elseif ($null -ne $affinity) {
					$needClient = $true
					$needServer = $true
				}
			}
		}
		else {
			if (& $matchesAnyPrefix $path $clientServerPrefixes) {
				$narrowed = $false
				if ($path.EndsWith('.h', [StringComparison]::OrdinalIgnoreCase) -and (
					$path.StartsWith('Engine/Source/', [StringComparison]::OrdinalIgnoreCase) -or
					$path.StartsWith("Projects/$Project/Source/", [StringComparison]::OrdinalIgnoreCase))) {
					$affinity = Get-ContextHeaderAffinity $Root $path
					if ($affinity -ceq 'client') {
						$needClient = $true
						$narrowed = $true
					}
					elseif ($affinity -ceq 'server') {
						$needServer = $true
						$narrowed = $true
					}
				}
				if (-not $narrowed) {
					$needClient = $true
					$needServer = $true
				}
			}
			if (& $matchesAnyPrefix $path $viewerPrefixes) { $needViewer = $true }
		}
	}

	if ($needClient) {
		$targets.Add([pscustomobject][ordered]@{ project = $Project; configuration = 'Debug'; reason = 'shared-code' })
	}
	if ($needServer) {
		$targets.Add([pscustomobject][ordered]@{ project = "$($Project)Server"; configuration = 'Debug'; reason = 'shared-code' })
	}
	if ($needViewer) {
		$targets.Add([pscustomobject][ordered]@{ project = 'ModelViewer'; configuration = 'Debug'; reason = 'viewer' })
	}
	if (& $changedUnder @('Common/', 'DataPacker/')) {
		$targets.Add([pscustomobject][ordered]@{ project = 'DataPacker'; configuration = 'Release'; reason = 'data-packer' })
	}
	if (& $changedUnder @('Common/ServerMonitorProtocol.h', 'Common/DebugDefines.h', 'Tools/ServerMonitor/')) {
		$targets.Add([pscustomobject][ordered]@{ project = 'ServerMonitor'; configuration = 'Release'; reason = 'server-monitor' })
	}
	return $targets.ToArray()
}

try {
	# Identity precedence per input: explicit parameter, then derived default.
	$rootInput = if ([string]::IsNullOrWhiteSpace($RepositoryRoot)) { $null } else { $RepositoryRoot.Trim() }
	if ($null -eq $rootInput) {
		$rootInput = (Get-ContextGitText @('-C', $PSScriptRoot, 'rev-parse', '--show-toplevel') 'repository-root.unresolved' 'Could not derive the repository root from this script location:').Trim()
	}
	$root = Get-ContextCanonicalDirectory $rootInput 'repository-root.unresolved' 'RepositoryRoot'
	$topLevel = Get-ContextCanonicalDirectory (Get-ContextGitText @('-C', $root, 'rev-parse', '--show-toplevel') 'repository-root.unresolved' "'$root' is not inside a Git working tree:").Trim() 'repository-root.unresolved' 'Repository top level'
	if (-not $topLevel.Equals($root, [StringComparison]::OrdinalIgnoreCase)) {
		Stop-CompileContext 'repository-root.mismatch' "RepositoryRoot '$root' is not its own Git top level '$topLevel'."
	}
	$script:Result.repositoryRoot = $root
	# The primary is identified by its .git being an ordinary directory, as Bootstrap-AgentTools.ps1 and
	# Provision-WorktreeThirdParty.ps1 do.
	$rootGit = Get-Item -LiteralPath (Join-Path $root '.git') -Force -ErrorAction SilentlyContinue
	$script:Result.isLinkedWorktree = $null -eq $rootGit -or -not $rootGit.PSIsContainer -or [bool]($rootGit.Attributes -band [IO.FileAttributes]::ReparsePoint)

	# With several game projects and none named, the project stays null and the caller picks from projects.
	$projects = @(Get-AgentGameProjects $root)
	$script:Result.projects = $projects
	if ($Target -eq 'ModelViewer') {
		if (-not [string]::IsNullOrWhiteSpace($Project) -and $Project.Trim() -cne 'TestGame') {
			Stop-CompileContext 'project.invalid-data-owner' 'ModelViewer uses TestGame data.'
		}
		$Project = 'TestGame'
	}
	if (-not [string]::IsNullOrWhiteSpace($Project)) {
		$projectInput = $Project.Trim()
		if ($projectInput -cnotin $projects) {
			Stop-CompileContext 'project.not-found' "Project '$projectInput' is not a game project under '$root'; discovered: $(if ($projects.Count -eq 0) { 'none' } else { $projects -join ', ' })."
		}
		$script:Result.project = $projectInput
	}
	elseif ($projects.Count -eq 1) { $script:Result.project = $projects[0] }

	$primaryInput = if ([string]::IsNullOrWhiteSpace($PrimaryCheckout)) { $null } else { $PrimaryCheckout.Trim() }
	if ($null -eq $primaryInput) {
		$commonDirectory = Get-ContextCanonicalDirectory (Get-ContextGitText @('-C', $root, 'rev-parse', '--path-format=absolute', '--git-common-dir') 'primary-checkout.unresolved' 'Could not resolve the Git common directory:').Trim() 'primary-checkout.unresolved' 'Git common directory'
		$primaryInput = [IO.Path]::GetDirectoryName($commonDirectory)
	}
	$primary = Get-ContextCanonicalDirectory $primaryInput 'primary-checkout.unresolved' 'PrimaryCheckout'
	$primaryGit = Get-Item -LiteralPath (Join-Path $primary '.git') -Force -ErrorAction SilentlyContinue
	if ($null -eq $primaryGit -or -not $primaryGit.PSIsContainer -or ($primaryGit.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
		Stop-CompileContext 'primary-checkout.invalid' "PrimaryCheckout must contain an ordinary '.git' directory: '$primary'."
	}
	$script:Result.primaryCheckout = $primary

	# An explicitly supplied baseline is authoritative and is never advanced. Without one, the session
	# context owns the answer, and may advance it to the session's real divergence point after a
	# mid-session rebase. Baseline resolution never fails closed: any module, session, or resolution
	# failure falls back to the HEAD default.
	$baselineInput = if ([string]::IsNullOrWhiteSpace($Baseline)) { $null } else { $Baseline.Trim() }
	if ($null -eq $baselineInput) {
		try {
			Import-Module (Join-Path $sharedScripts 'AgentWorktreeSession.psm1') -Force -DisableNameChecking
			$sessionContext = Get-AgentWorktreeSessionContext -Worktree $root
			if (-not [string]::IsNullOrWhiteSpace($sessionContext.SessionId) -and -not [string]::IsNullOrWhiteSpace($sessionContext.Baseline)) {
				$sessionResponse = Invoke-ContextGit @('-C', $root, 'rev-parse', '--verify', '--quiet', '--end-of-options', "$($sessionContext.Baseline)^{commit}")
				$sessionBaseline = $sessionResponse.Stdout.Trim()
				if ($sessionResponse.ExitCode -eq 0 -and $sessionBaseline -cmatch '^[0-9a-f]{40}$') { $baselineInput = $sessionBaseline }
			}
		}
		catch {
			[Console]::Error.WriteLine("compile-context: session baseline resolution failed; falling back to HEAD: $($_.Exception.Message)")
		}
		if ($null -eq $baselineInput) { $baselineInput = 'HEAD' }
	}
	$baselineResponse = Invoke-ContextGit @('-C', $root, 'rev-parse', '--verify', '--quiet', '--end-of-options', "$baselineInput^{commit}")
	$resolvedBaseline = $baselineResponse.Stdout.Trim()
	if ($baselineResponse.ExitCode -ne 0 -or $resolvedBaseline -cnotmatch '^[0-9a-f]{40}$') {
		Stop-CompileContext 'baseline.unresolved' "Baseline '$baselineInput' does not resolve to a commit in '$root'."
	}
	$script:Result.baseline = $resolvedBaseline

	# In each repository one baseline diff covers committed, staged, and unstaged tracked changes; ls-files adds
	# untracked files. The engine ignores a private project's nested repository, which is listed on its own from its
	# own baseline, because the engine baseline names no commit there: a linked worktree's merge base with the
	# upstream, and HEAD in the primary, whose landed commits can be ahead of the upstream. The private diff lists both
	# paths of a moved file, because only the old one may still be named by a project file.
	$scans = @(@{ Root = $root; Commit = $resolvedBaseline; Prefix = ''; DiffOptions = @() })
	if ($null -ne $script:Result.project) {
		$projectRepository = Get-AgentProjectRepository $root $script:Result.project
		if ($projectRepository.Prefix.Length -gt 0) {
			$projectBaseline = 'HEAD'
			if ($script:Result.isLinkedWorktree) {
				$mergeBaseResponse = Invoke-ContextGit @('-C', $projectRepository.Root, 'merge-base', 'HEAD', '@{upstream}')
				if ($mergeBaseResponse.ExitCode -eq 0) { $projectBaseline = $mergeBaseResponse.Stdout.Trim() }
			}
			$scans += @{ Root = $projectRepository.Root; Commit = $projectBaseline; Prefix = $projectRepository.Prefix; DiffOptions = @('--no-renames') }
		}
	}
	$changed = [Collections.Generic.SortedSet[string]]::new([StringComparer]::Ordinal)
	foreach ($scan in $scans) {
		$diffText = Get-ContextGitText (@('-c', 'core.quotepath=false', '-C', $scan.Root, 'diff', '--name-only') + $scan.DiffOptions + @($scan.Commit, '--')) 'changed-paths.unavailable' 'Could not list changed paths:'
		$untrackedText = Get-ContextGitText @('-c', 'core.quotepath=false', '-C', $scan.Root, 'ls-files', '--others', '--exclude-standard') 'changed-paths.unavailable' 'Could not list untracked files:'
		foreach ($path in (Get-ContextNormalizedPaths "$diffText`n$untrackedText")) { [void] $changed.Add("$($scan.Prefix)$path") }
	}

	$script:Result.changedPathCount = $changed.Count
	$script:Result.changedPathsTruncated = $changed.Count -gt $script:MaximumReportedPaths
	$script:Result.changedPaths = @(@($changed) | Select-Object -First $script:MaximumReportedPaths)
	$recommendedTargets = @(Get-ContextRecommendedTargets @($changed) $script:Result.project $script:Result.isLinkedWorktree $root)

	$needsDataMode = [string]::IsNullOrWhiteSpace($Target) -or $Target -in @('Client', 'Server', 'ModelViewer')
	if ($needsDataMode -and $null -ne $script:Result.project) {
		# The stamp vouches for the Shared data only as exported from its own commits and only while its
		# publish identity is the current one, so Shared needs both and this worktree's data inputs to equal
		# those commits', and a thirdparty-candidate row resolves Local so DataPacker exports with the session
		# ThirdParty candidate; every other case resolves Local.
		$status = $null
		try {
			$status = Resolve-AgentSharedDataStatus $root $primary $script:Result.project
		}
		catch {
			if ($null -ne $_.Exception -and $null -ne $_.Exception.Data) {
				if ($_.Exception.Data.Contains('SharedDataStamp')) { $script:Result.sharedDataStamp = $_.Exception.Data['SharedDataStamp'] }
				if ($_.Exception.Data.Contains('SharedDataPublishIdentity')) { $script:Result.sharedDataPublishIdentity = $_.Exception.Data['SharedDataPublishIdentity'] }
			}
			if ($_.Exception -is [TimeoutException]) {
				Stop-CompileContext 'shared-data.refresh-timeout' 'Timed out waiting for the AgentTools bootstrap mutex before reading SharedDataStamp.txt.'
			}
			throw
		}
		$script:Result.sharedDataStamp = $status.Commit
		$script:Result.sharedDataPublishIdentity = $status.PublishIdentity
		$script:Result.dataInputChangeCount = $status.DataInputChanges.Count
		$script:Result.dataInputChanges = @($status.DataInputChanges | Select-Object -First $script:MaximumReportedDataInputChanges)
		$reason = $status.Reason
		if ($reason -ceq 'stamp-match' -and @($recommendedTargets | Where-Object { $_.project -ceq 'ThirdParty' }).Count -gt 0) {
			$reason = 'thirdparty-candidate'
		}
		$script:Result.dataBuildModeReason = $reason
		$script:Result.dataBuildMode = if ($reason -ceq 'stamp-match') { 'Shared' } else { 'Local' }
		$dataOwner = if ($script:Result.dataBuildMode -ceq 'Local') { $root } else { $primary }
		$gameDataDirectory = Get-AgentCanonicalPath (Join-Path $dataOwner "Projects\$($script:Result.project)\Platforms\VisualStudio2026\Output\Data")
		$script:Result.gameDataDirectory = $gameDataDirectory
		$script:Result.generatedDataIncludeRoot = Get-AgentCanonicalPath ([IO.Path]::GetDirectoryName($gameDataDirectory))
	}

	if ($script:Result.changedPathsTruncated) {
		Complete-CompileContext 2 'blocked' 'changed-paths.capacity-exceeded' "The changed-path evidence exceeds the $($script:MaximumReportedPaths)-entry report cap and cannot be reported completely."
	}

	$script:Result.recommendedTargets = $recommendedTargets
	$modeText = if (-not $needsDataMode) { "not applicable for target $Target" } elseif ($null -eq $script:Result.dataBuildMode) { 'unresolved without a game project' } else { "$($script:Result.dataBuildMode) ($($script:Result.dataBuildModeReason))" }
	Complete-CompileContext 0 'pass' 'ok' "Compile context resolved; data mode $modeText."
}
catch {
	if ($null -ne $script:BlockedCode) { Complete-CompileContext 2 'blocked' $script:BlockedCode $_.Exception.Message }
	Complete-CompileContext 1 'error' 'internal.error' $_.Exception.Message
}
