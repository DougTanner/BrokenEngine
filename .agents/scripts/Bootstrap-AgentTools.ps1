[CmdletBinding()]
param(
	[Parameter(Mandatory = $true)]
	[string] $RepositoryRoot,
	[int] $WaitSeconds = 500,
	[switch] $SharedDataOnly
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1') -Force
Import-Module (Join-Path $PSScriptRoot 'WorktreeCliSessionExclusion.psm1') -Force

if (-not [System.IO.Path]::IsPathRooted($RepositoryRoot)) { throw 'RepositoryRoot must be absolute.' }
$root = Get-AgentCanonicalPath $RepositoryRoot
$topLevel = Get-AgentCanonicalPath (@(Invoke-AgentGit @('-C', $root, 'rev-parse', '--show-toplevel'))[0].Trim())
if (-not $topLevel.Equals($root, [StringComparison]::OrdinalIgnoreCase)) { throw "RepositoryRoot is not the repository root: '$root'." }
$gitDirectory = Get-Item -LiteralPath (Join-Path $root '.git') -Force -ErrorAction Stop
if (-not $gitDirectory.PSIsContainer -or ($gitDirectory.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "RepositoryRoot is not the primary checkout: '$root'." }
$commonDir = Get-AgentCanonicalPath (@(Invoke-AgentGit @('-C', $root, 'rev-parse', '--path-format=absolute', '--git-common-dir'))[0].Trim())
if (-not $commonDir.Equals((Get-AgentCanonicalPath $gitDirectory.FullName), [StringComparison]::OrdinalIgnoreCase)) { throw "RepositoryRoot is not the primary checkout: '$root'." }

$worktreeCliOutput = Join-Path $root 'Tools\WorktreeCli\Platforms\VisualStudio2026\Output'
$agentHarnessOutput = Join-Path $root 'Tools\AgentHarness\Platforms\VisualStudio2026\Output'
$thirdPartyOutput = Join-Path $root 'ThirdParty\Prebuilts\Platforms\VisualStudio2026\Output'
foreach ($output in @($worktreeCliOutput, $agentHarnessOutput, $thirdPartyOutput)) {
	$outputItem = Get-Item -LiteralPath $output -Force -ErrorAction SilentlyContinue
	if ($null -ne $outputItem -and (-not $outputItem.PSIsContainer -or ($outputItem.Attributes -band [IO.FileAttributes]::ReparsePoint))) { throw "Primary shared Output must be an ordinary directory: '$output'." }
}
$worktreeCli = Join-Path $worktreeCliOutput 'WorktreeCli.exe'
$agentHarness = Join-Path $agentHarnessOutput 'AgentHarness.exe'
$stampPath = Join-Path $worktreeCliOutput 'AgentToolsSourceStamp.txt'
$capabilityScript = Join-Path $PSScriptRoot 'Invoke-AgentToolsCapabilitiesCheck.ps1'
function Get-AgentToolsSourceStamp {
	# The stamp records built-source provenance only; a rev-parse failure must never block the
	# build, so on failure the stamp is simply left unwritten.
	try { return (@(Invoke-AgentGit @('-C', $root, 'rev-parse', 'HEAD:Tools/WorktreeCli', 'HEAD:Tools/AgentHarness', 'HEAD:Tools/ToolCommon', 'HEAD:Common/Sha256Hasher.h', 'HEAD:Common/ProcessPriority.h', 'HEAD:Common/DebugDefines.h')) -join "`n") }
	catch { return $null }
}

# A transient operation claim excludes AgentTools promotion from swapping the shared WorktreeCli and
# AgentHarness executables while this bootstrap consumes them, on both the dirty-skip and build
# paths. Registered before the dirty check because that path already runs the canonical executables;
# released in the finally covering both paths.
$claimOwner = [guid]::NewGuid().ToString()
Register-WorktreeCliSession -RepositoryRoot $root -Owner $claimOwner -Label 'agenttools bootstrap' -Worktree $root -WaitSeconds $WaitSeconds | Out-Null
try {
	# Never compile uncertified working-tree bytes into the shared binaries: if the primary has
	# uncommitted changes under Tools/ or ThirdParty/, to Common/Sha256Hasher.h or Common/ProcessPriority.h
	# (AgentTools include them by path), to Common/DebugDefines.h (AgentTools and ThirdParty force-include it),
	# or to Common/ErrorUtils.h (the ThirdParty wrapper sources include it), skip all builds and start on the
	# existing binaries.
	$dirty = @(Invoke-AgentGit @('-C', $root, 'status', '--porcelain', '--untracked-files=all', '--', 'Tools', 'ThirdParty', 'Common/Sha256Hasher.h', 'Common/ProcessPriority.h', 'Common/DebugDefines.h', 'Common/ErrorUtils.h'))
	if ($dirty.Count -ne 0) {
		Write-Warning "Primary has uncommitted changes under Tools/ or ThirdParty/, or to Common/Sha256Hasher.h, Common/ProcessPriority.h, Common/DebugDefines.h, or Common/ErrorUtils.h, so shared AgentTools and ThirdParty binaries were NOT rebuilt: $($dirty -join '; ')."
		if (-not (Test-Path -LiteralPath $worktreeCli -PathType Leaf) -or -not (Test-Path -LiteralPath $agentHarness -PathType Leaf)) {
			throw "Primary AgentTools executables are missing and uncommitted changes under Tools/ or ThirdParty/, or to Common/Sha256Hasher.h, Common/ProcessPriority.h, Common/DebugDefines.h, or Common/ErrorUtils.h, block a rebuild. Commit or stash those changes, then retry."
		}
		& $capabilityScript -WorktreeCliExecutable $worktreeCli -AgentHarnessExecutable $agentHarness | Out-Null
		Write-Host ''
		Write-Host "Skipped AgentTools bootstrap builds (dirty primary); using existing binaries at '$worktreeCli' and '$agentHarness'."
		return
	}

	$msBuild = 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe'
	if (-not (Test-Path -LiteralPath $msBuild -PathType Leaf)) {
		$vsWhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
		if (-not (Test-Path -LiteralPath $vsWhere -PathType Leaf)) { throw "Visual Studio locator is missing: '$vsWhere'." }
		$installPaths = @(& $vsWhere -latest -version '[18.0,19.0)' -products * -requires Microsoft.Component.MSBuild -property installationPath)
		if ($LASTEXITCODE -ne 0 -or $installPaths.Count -ne 1 -or [string]::IsNullOrWhiteSpace($installPaths[0])) { throw 'Unable to locate a Visual Studio installation containing MSBuild.' }
		$msBuild = Join-Path $installPaths[0].Trim() 'MSBuild\Current\Bin\MSBuild.exe'
		if (-not (Test-Path -LiteralPath $msBuild -PathType Leaf)) { throw "MSBuild is missing: '$msBuild'." }
	}

	$worktreeCliSolution = Join-Path $root 'Tools\WorktreeCli\Platforms\VisualStudio2026\WorktreeCli.sln'
	$agentHarnessSolution = Join-Path $root 'Tools\AgentHarness\Platforms\VisualStudio2026\AgentHarness.sln'
	$thirdPartySolution = Join-Path $root 'ThirdParty\Prebuilts\Platforms\VisualStudio2026\ThirdParty.sln'
	foreach ($solution in @($worktreeCliSolution, $agentHarnessSolution, $thirdPartySolution)) {
		if (-not (Test-Path -LiteralPath $solution -PathType Leaf)) { throw "Bootstrap solution is missing: '$solution'." }
	}
	# DataPacker and ModelViewer are intentionally kept out of the hard-fail existence check above: their
	# prebuilds are best-effort, so a missing solution warns and skips rather than failing the bootstrap run.
	# Each tree list holds every tracked tree its target's build reads, in stamp order; Build-WorktreeTarget.ps1 keeps
	# the same lists.
	$dataPackerSolution = Join-Path $root 'DataPacker\Platforms\VisualStudio2026\DataPacker.sln'
	$dataPackerOutput = Join-Path $root 'DataPacker\Platforms\VisualStudio2026\Output'
	$dataPackerExe = Join-Path $dataPackerOutput 'DataPacker.exe'
	$dataPackerStampPath = Join-Path $dataPackerOutput 'DataPackerPrebuildStamp.txt'
	$dataPackerTrees = @('DataPacker', 'Common', 'ThirdParty')
	$modelViewerSolution = Join-Path $root 'Projects\ModelViewer\Platforms\VisualStudio2026\ModelViewer.sln'
	$modelViewerOutput = Join-Path $root 'Projects\ModelViewer\Platforms\VisualStudio2026\Output'
	$modelViewerExe = Join-Path $modelViewerOutput 'ModelViewer.exe'
	$modelViewerStampPath = Join-Path $modelViewerOutput 'ModelViewerPrebuildStamp.txt'
	$modelViewerTrees = @('Projects/ModelViewer', 'Common', 'Engine', 'ThirdParty', 'DataPacker', 'Projects/BrokenEngineSandbox/Data')

	$commonBuildArguments = @('/p:Platform=x64', '/p:EnableClangTidyCodeAnalysis=false', '/p:RunCodeAnalysis=false', '/verbosity:minimal')
	function Invoke-BootstrapBuild([string] $Solution, [string] $Configuration, [string] $Executable, [string[]] $ExtraArguments = @()) {
		# Blank line so each build's MSBuild output reads as its own block in the bootstrap run's transcript.
		Write-Host ''
		# A link in place fails while another session runs $Executable, so the original is renamed aside
		# (running processes keep it) and a copy takes its name. The copy keeps the original
		# LastWriteTimeUtc, so unchanged sources still skip the link.
		$aside = $null
		if ($Executable) {
			# Best-effort: an aside still running in another session cannot be deleted yet.
			$leaf = Split-Path -Leaf $Executable
			try { Get-ChildItem -LiteralPath (Split-Path -Parent $Executable) -Filter "$leaf.bootstrap-*" -File -Force | ForEach-Object { try { [IO.File]::Delete($_.FullName) } catch { } } } catch { }
			if (Test-Path -LiteralPath $Executable -PathType Leaf) {
				$aside = "$Executable.bootstrap-$([DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ'))-$PID"
				[IO.File]::Copy($Executable, "$aside.staging")
				[IO.File]::Move($Executable, $aside)
			}
		}
		try {
			if ($null -ne $aside) { [IO.File]::Move("$aside.staging", $Executable) }
			$exitCode = Invoke-WorktreeCliTrackedProcess -Executable $msBuild -ArgumentList (@($Solution, "/p:Configuration=$Configuration") + $commonBuildArguments + $ExtraArguments) -WorkingDirectory $root
		}
		finally {
			if ($null -ne $aside -and -not (Test-Path -LiteralPath $Executable)) { [IO.File]::Move($aside, $Executable) }
		}
		if ($exitCode -ne 0) { throw "AgentTools bootstrap build failed for '$Solution' with exit code $exitCode. If another live worktree session is holding these executables, wrap up active worktree sessions and retry." }
	}

	function Get-PrebuildSnapshot([string[]] $Trees) {
		return [pscustomobject] @{
			Trees = @(Invoke-AgentGit (@('-C', $root, 'rev-parse') + @($Trees | ForEach-Object { "HEAD:$_" })))
			Dirty = @(Invoke-AgentGit (@('-C', $root, 'status', '--porcelain', '--untracked-files=all', '--') + $Trees))
		}
	}

	# Best-effort Release prebuild so a new session worktree seeds its Output\<Name>.exe by verified copy
	# (Build-WorktreeTarget.ps1) instead of compiling from scratch. It runs inside the bootstrap mutex so
	# the exe and its stamp stay atomic against peer bootstraps. Unlike the hard-fail AgentTools builds it
	# only warns on failure: the worktree-local fallback reproduces any real failure. The mutex excludes
	# peer bootstraps but not a landing or user VS build, so the stamp (the tree hashes, then the exe
	# SHA-256 and length) is written only when the pre-snapshot, taken before the ThirdParty lib build so
	# it covers every input the target consumes, and the post-build snapshot hold identical tree hashes
	# and a clean state. Returns $true only when it wrote the stamp; a null pre-snapshot was already
	# warned about and skips silently.
	function Invoke-StampedPrebuild([string] $Name, [object] $PreSnapshot, [string] $Solution, [string] $Executable, [string] $StampPath, [string[]] $Trees, [string[]] $ExtraArguments = @()) {
		if ($null -eq $PreSnapshot) { return $false }
		$treeNames = ($Trees | ForEach-Object { "$_/" }) -join ', '
		try {
			if ($PreSnapshot.Dirty.Count -ne 0) {
				Write-Warning "Primary has uncommitted changes under $($treeNames), so the $Name Release prebuild was skipped: $($PreSnapshot.Dirty -join '; ')."
				return $false
			}
			Invoke-BootstrapBuild $Solution 'Release' $Executable $ExtraArguments
			if (-not (Test-Path -LiteralPath $Executable -PathType Leaf)) { throw "$Name executable is missing after the prebuild: '$Executable'." }
			$bytes = [IO.File]::ReadAllBytes($Executable)
			$hash = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($bytes)).ToLowerInvariant()
			$postSnapshot = Get-PrebuildSnapshot $Trees
			if (($PreSnapshot.Trees -join "`n") -cne ($postSnapshot.Trees -join "`n") -or $postSnapshot.Dirty.Count -ne 0) {
				Write-Warning "Primary $treeNames changed during the $Name prebuild, so the stamp was not written; new worktrees will build $Name locally."
				return $false
			}
			[IO.File]::WriteAllText($StampPath, (($PreSnapshot.Trees + $hash + $bytes.Length) -join "`n") + "`n")
			return $true
		}
		catch {
			Write-Warning "$Name Release prebuild failed, so new worktrees will build $Name locally: $($_.Exception.Message)"
			return $false
		}
	}

	function Select-BootstrapWatchedDataInputChanges([string] $Root, [string] $Project, [string[]] $Paths) {
		if ($null -eq $Paths -or $Paths.Count -eq 0) { return [string[]]@() }
		$kept = [Collections.Generic.SortedSet[string]]::new([StringComparer]::Ordinal)
		$dataPackerCandidates = [Collections.Generic.SortedSet[string]]::new([StringComparer]::Ordinal)
		$projectDataPrefix = "Projects/$Project/Data"
		foreach ($rawPath in $Paths) {
			if ([string]::IsNullOrWhiteSpace($rawPath)) { continue }
			$normalized = $rawPath.Trim().Replace('\', '/')
			if (-not (Test-AgentDataInputPath $normalized $Project)) { continue }
			if ($normalized -ceq 'Common/DataFile.h') {
				[void] $kept.Add($normalized)
				continue
			}
			if ($normalized -ceq 'Engine/Data' -or $normalized.StartsWith('Engine/Data/', [StringComparison]::Ordinal) -or
				$normalized -ceq $projectDataPrefix -or $normalized.StartsWith("$projectDataPrefix/", [StringComparison]::Ordinal)) {
				# Every untracked or gitignored file under Engine/Data or Projects/<Name>/Data can be packed
				# (ExportRaw packs all Raw/ files regardless of .gitignore), so drop only non-Raw *.terrain.lock.
				$segments = $normalized.Split('/')
				$hasRawSegment = @($segments | Select-Object -SkipLast 1 | Where-Object { $_.Equals('Raw', [StringComparison]::OrdinalIgnoreCase) }).Count -gt 0
				if ($segments[-1].EndsWith('.terrain.lock', [StringComparison]::OrdinalIgnoreCase) -and -not $hasRawSegment) { continue }
				[void] $kept.Add($normalized)
				continue
			}
			if ($normalized -ceq 'DataPacker' -or $normalized.StartsWith('DataPacker/', [StringComparison]::Ordinal)) {
				[void] $dataPackerCandidates.Add($normalized)
			}
		}
		if ($dataPackerCandidates.Count -gt 0) {
			$queries = [Collections.Generic.List[string]]::new()
			$nonExistentBare = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
			foreach ($candidate in $dataPackerCandidates) {
				$queries.Add($candidate)
				$diskPath = Join-Path $Root ($candidate.Replace('/', '\'))
				if (-not $candidate.EndsWith('/', [StringComparison]::Ordinal) -and
					-not [IO.File]::Exists($diskPath) -and -not [IO.Directory]::Exists($diskPath)) {
					# A deleted bare directory has no disk entry for git check-ignore to stat, so probe with a
					# trailing '/' as well so directory-only .gitignore rules such as Build/ match it.
					[void] $nonExistentBare.Add($candidate)
					$queries.Add("$candidate/")
				}
			}
			$ignored = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
			for ($offset = 0; $offset -lt $queries.Count; $offset += 100) {
				$count = [Math]::Min(100, $queries.Count - $offset)
				$chunk = [string[]] $queries.GetRange($offset, $count).ToArray()
				$run = Invoke-AgentProcess 'git' (@('-c', 'core.quotepath=false', '-C', $Root, 'check-ignore', '--') + $chunk) $Root
				if ($run.ExitCode -eq 0) {
					foreach ($line in ($run.Stdout -split "`n")) {
						$ignoredPath = $line.TrimEnd("`r", "`n").Replace('\', '/')
						if ($ignoredPath.Length -gt 0) { [void] $ignored.Add($ignoredPath) }
					}
				}
				elseif ($run.ExitCode -ne 1) {
					throw "git check-ignore failed with exit $($run.ExitCode): $($run.Stderr.Trim())"
				}
			}
			foreach ($candidate in $dataPackerCandidates) {
				if ($ignored.Contains($candidate)) { continue }
				if ($nonExistentBare.Contains($candidate) -and $ignored.Contains("$candidate/")) { continue }
				[void] $kept.Add($candidate)
			}
		}
		return [string[]]@($kept)
	}

	function Get-BootstrapDataInputChanges([string] $Root, [string] $Base, [string] $Project) {
		$paths = [Collections.Generic.SortedSet[string]]::new([StringComparer]::Ordinal)
		foreach ($path in @(Get-AgentDataInputChanges $Root $Base $Project)) {
			if (-not [string]::IsNullOrEmpty($path)) { [void] $paths.Add($path) }
		}
		$ignoredRun = Invoke-AgentProcess 'git' @('-c', 'core.quotepath=false', '-C', $Root, 'ls-files', '--others', '--ignored', '--exclude-standard', '--', 'Engine/Data', "Projects/$Project/Data") $Root
		if ($ignoredRun.ExitCode -ne 0) {
			throw "git ls-files --others --ignored failed with exit $($ignoredRun.ExitCode): $($ignoredRun.Stderr.Trim())"
		}
		$ignoredCandidates = [Collections.Generic.List[string]]::new()
		foreach ($line in ($ignoredRun.Stdout -split "`n")) {
			$candidate = $line.Trim().Replace('\', '/')
			if ($candidate.Length -gt 0) { $ignoredCandidates.Add($candidate) }
		}
		if ($ignoredCandidates.Count -gt 0) {
			foreach ($path in @(Select-BootstrapWatchedDataInputChanges $Root $Project ([string[]] $ignoredCandidates.ToArray()))) {
				[void] $paths.Add($path)
			}
		}
		return [string[]]@($paths)
	}

	function Test-BootstrapPreExportGate([string] $Root, [string] $GameProject, [object] $DataPackerPreSnapshot, [string[]] $DataPackerTrees, [object] $Watcher) {
		try {
			$stampCommit = ([string](Invoke-AgentGit @('-C', $Root, 'rev-parse', 'HEAD'))).Trim()
			if ([string]::IsNullOrWhiteSpace($stampCommit)) {
				return [pscustomobject] @{
					Passed = $false
					StampCommit = $null
					Reason = "Could not read primary HEAD before refreshing $GameProject, so its Shared data refresh was skipped and any existing valid stamp was kept."
				}
			}
			if ($null -eq $DataPackerPreSnapshot -or $null -eq $DataPackerPreSnapshot.Trees) {
				return [pscustomobject] @{
					Passed = $false
					StampCommit = $stampCommit
					Reason = "DataPacker prebuild tree snapshot was unavailable before refreshing $GameProject at commit $stampCommit, so its Shared data refresh was skipped and any existing valid stamp was kept."
				}
			}
			$commitTrees = @(Invoke-AgentGit (@('-C', $Root, 'rev-parse') + @($DataPackerTrees | ForEach-Object { "${stampCommit}:$_" })))
			if (($commitTrees -join "`n") -cne ($DataPackerPreSnapshot.Trees -join "`n")) {
				return [pscustomobject] @{
					Passed = $false
					StampCommit = $stampCommit
					Reason = "Primary HEAD commit $stampCommit no longer matches the DataPacker prebuild trees for $GameProject, so its Shared data refresh was skipped and any existing valid stamp was kept."
				}
			}
			[string[]] $dirtyInputs = @(Get-BootstrapDataInputChanges $Root $stampCommit $GameProject)
			if ($dirtyInputs.Count -ne 0) {
				return [pscustomobject] @{
					Passed = $false
					StampCommit = $stampCommit
					Reason = "Primary has uncommitted data inputs for $GameProject relative to commit $stampCommit, so its Shared data refresh was skipped and any existing valid stamp was kept: $($dirtyInputs -join '; ')."
				}
			}
			$prePeek = $Watcher.PeekSnapshot()
			if ($null -ne $prePeek.Error) {
				return [pscustomobject] @{
					Passed = $false
					StampCommit = $stampCommit
					Reason = "Primary data-input watcher reported an error before refreshing $GameProject at commit $stampCommit, so its Shared data refresh was skipped and any existing valid stamp was kept: $($prePeek.Error)"
				}
			}
			if ($prePeek.Paths.Count -gt 0) {
				[string[]] $preWatched = @(Select-BootstrapWatchedDataInputChanges $Root $GameProject $prePeek.Paths)
				if ($preWatched.Count -gt 0) {
					return [pscustomobject] @{
						Passed = $false
						StampCommit = $stampCommit
						Reason = "Primary data inputs changed during pre-export checks for $GameProject at commit $stampCommit, so its Shared data refresh was skipped and any existing valid stamp was kept: $($preWatched -join '; ')."
					}
				}
			}
			return [pscustomobject] @{ Passed = $true; StampCommit = $stampCommit; Reason = $null }
		}
		catch {
			return [pscustomobject] @{
				Passed = $false
				StampCommit = $null
				Reason = "Could not complete pre-export checks for $GameProject, so its Shared data refresh was skipped and any existing valid stamp was kept: $($_.Exception.Message)"
			}
		}
	}

	function Clear-BootstrapDataPackerCache(
		[string] $GameProject,
		[int] $WaitSeconds = 500,
		[string] $CacheDirectory = $null
	) {
		if ([string]::IsNullOrWhiteSpace($CacheDirectory)) {
			$localAppData = [Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData)
			if ([string]::IsNullOrWhiteSpace($localAppData)) {
				Write-Warning "Windows LocalApplicationData known folder is unavailable, so DataPacker cache invalidation for $GameProject was skipped; the Shared data stamp remains unwritten."
				return
			}
			$CacheDirectory = Join-Path $localAppData "BrokenEngine\DataPackerCache\$GameProject"
		}
		if (-not [IO.Directory]::Exists($CacheDirectory)) { return }
		$canonicalCache = Get-AgentCanonicalPath $CacheDirectory
		$gaeaDirectory = Get-AgentCanonicalPath (Join-Path $canonicalCache 'Gaea')
		$gaeaPrefix = "$gaeaDirectory\"
		$cubemapIblDirectory = Get-AgentCanonicalPath (Join-Path $canonicalCache 'CubemapIbl')
		$cubemapIblPrefix = "$cubemapIblDirectory\"

		# Strict lock order: caller already holds AgentToolsBootstrap before acquiring DataPacker's
		# per-Windows-session BrokenEngineDataPacker mutex.
		$mutex = [Threading.Mutex]::new($false, 'BrokenEngineDataPacker')
		$held = $false
		try {
			$waitMilliseconds = [Math]::Max(0, [Math]::Min([int]::MaxValue, [int64]$WaitSeconds * 1000L))
			try { $held = $mutex.WaitOne([int]$waitMilliseconds) } catch [Threading.AbandonedMutexException] { $held = $true }
			if (-not $held) {
				Write-Warning "Timed out after $WaitSeconds seconds waiting for the BrokenEngineDataPacker mutex to invalidate cache '$canonicalCache' for $GameProject; the Shared data stamp remains unwritten."
				return
			}
			if (-not [IO.Directory]::Exists($canonicalCache)) { return }
			if (([IO.File]::GetAttributes($canonicalCache) -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
				Write-Warning "DataPacker cache directory '$canonicalCache' for $GameProject is a reparse point, so cache invalidation was skipped; the Shared data stamp remains unwritten."
				return
			}
			$fingerprintCache = Join-Path $canonicalCache 'InputFingerprints.cache'
			if ([IO.File]::Exists($fingerprintCache)) {
				try {
					if (([IO.File]::GetAttributes($fingerprintCache) -band [IO.FileAttributes]::ReparsePoint) -eq 0) {
						[IO.File]::Delete($fingerprintCache)
					}
				}
				catch { Write-Warning "Could not delete DataPacker fingerprint cache '$fingerprintCache': $($_.Exception.Message)" }
			}
			$stack = [Collections.Generic.Stack[string]]::new()
			$stack.Push($canonicalCache)
			while ($stack.Count -gt 0) {
				$dir = $stack.Pop()
				$inCubemapIbl = $dir.Equals($cubemapIblDirectory, [StringComparison]::OrdinalIgnoreCase) -or
					$dir.StartsWith($cubemapIblPrefix, [StringComparison]::OrdinalIgnoreCase)
				try {
					foreach ($file in [IO.Directory]::EnumerateFiles($dir)) {
						if ($file.EndsWith('.chunk', [StringComparison]::OrdinalIgnoreCase)) {
							try {
								if (([IO.File]::GetAttributes($file) -band [IO.FileAttributes]::ReparsePoint) -ne 0) { continue }
								[IO.File]::Delete($file)
							}
							catch { Write-Warning "Could not delete DataPacker cache entry '$file': $($_.Exception.Message)" }
						}
						elseif ($file.EndsWith('.meta', [StringComparison]::OrdinalIgnoreCase)) {
							try {
								if (([IO.File]::GetAttributes($file) -band [IO.FileAttributes]::ReparsePoint) -ne 0) { continue }
								if ($inCubemapIbl) {
									# Convert IBL sidecars to .meta.dirty before removing .meta (matching
									# ExportCubemapIbl::BeginOutputUpdate) so ReconcileIblOutputs retains
									# orphan-removal ownership while IsOutputCurrent forces regeneration.
									$dirtyMarker = "$file.dirty"
									if ([IO.Directory]::Exists($dirtyMarker)) {
										Write-Warning "Could not mark DataPacker IBL metadata '$file' dirty because '$dirtyMarker' is a directory."
										continue
									}
									if ([IO.File]::Exists($dirtyMarker)) {
										if (([IO.File]::GetAttributes($dirtyMarker) -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
											Write-Warning "Could not mark DataPacker IBL metadata '$file' dirty because '$dirtyMarker' is a reparse point."
											continue
										}
									}
									else {
										[IO.File]::Open($dirtyMarker, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None).Dispose()
									}
								}
								[IO.File]::Delete($file)
							}
							catch { Write-Warning "Could not invalidate DataPacker cache metadata '$file': $($_.Exception.Message)" }
						}
					}
					foreach ($subDir in [IO.Directory]::EnumerateDirectories($dir)) {
						try {
							$canonicalSubDir = Get-AgentCanonicalPath $subDir
							if ($canonicalSubDir.Equals($gaeaDirectory, [StringComparison]::OrdinalIgnoreCase) -or
								$canonicalSubDir.StartsWith($gaeaPrefix, [StringComparison]::OrdinalIgnoreCase)) {
								continue
							}
							if (([IO.File]::GetAttributes($canonicalSubDir) -band [IO.FileAttributes]::ReparsePoint) -ne 0) { continue }
							$stack.Push($canonicalSubDir)
						}
						catch { Write-Warning "Could not inspect DataPacker cache subdirectory '$subDir': $($_.Exception.Message)" }
					}
				}
				catch { Write-Warning "Could not scan DataPacker cache directory '$dir': $($_.Exception.Message)" }
			}
		}
		catch {
			Write-Warning "Could not invalidate DataPacker cache '$canonicalCache' for $GameProject; the Shared data stamp remains unwritten: $($_.Exception.Message)"
		}
		finally {
			if ($held) { $mutex.ReleaseMutex() }
			$mutex.Dispose()
		}
	}

	function Invoke-BootstrapPostExportGate(
		[string] $Root,
		[string] $GameProject,
		[string] $StampCommit,
		[string] $ExportPublishIdentity,
		[string] $PriorPublishIdentity,
		[string] $DataStampPath,
		[object] $Watcher,
		[int] $WaitSeconds = 500,
		[string] $CacheDirectory = $null
	) {
		try {
			$publishedIdentity = (Get-AgentSharedDataStamp $Root $GameProject).CurrentPublishIdentity
			[string[]] $dataInputChanges = @(Get-BootstrapDataInputChanges $Root $StampCommit $GameProject)
			$watcherSnapshot = $Watcher.GetSnapshot()
			[string[]] $watchedInputChanges = @()
			if ($null -eq $watcherSnapshot.Error -and $watcherSnapshot.Paths.Count -gt 0) {
				$watchedInputChanges = @(Select-BootstrapWatchedDataInputChanges $Root $GameProject $watcherSnapshot.Paths)
			}
			$publishIdentityMatched = ($null -ne $publishedIdentity) -and ($publishedIdentity -ceq $ExportPublishIdentity -or $publishedIdentity -ceq $PriorPublishIdentity)
			if (-not $publishIdentityMatched) {
				Clear-BootstrapDataPackerCache -GameProject $GameProject -WaitSeconds $WaitSeconds -CacheDirectory $CacheDirectory
				Write-Warning ("The primary Shared data publish identity '$(Get-AgentSharedDataPublishPath $Root $GameProject)' is absent, unreadable, or names neither this refresh's export nor the identity before it, " +
					'so this refresh could not verify the published data as its own export, the Shared data stamp was not written, and worktree game builds resolve Local until a clean refresh.')
				return $false
			}
			if ($null -ne $watcherSnapshot.Error) {
				Clear-BootstrapDataPackerCache -GameProject $GameProject -WaitSeconds $WaitSeconds -CacheDirectory $CacheDirectory
				Write-Warning "Primary data-input watcher reported an error or overflow during the $GameProject data refresh, so the Shared data stamp was not written and worktree game builds resolve Local until a clean refresh: $($watcherSnapshot.Error)"
				return $false
			}
			if ($dataInputChanges.Count -ne 0) {
				Clear-BootstrapDataPackerCache -GameProject $GameProject -WaitSeconds $WaitSeconds -CacheDirectory $CacheDirectory
				Write-Warning ("Primary data inputs differ from commit $StampCommit after the data refresh, so the Shared data stamp was not written and worktree game builds resolve Local until a clean refresh: $($dataInputChanges -join '; '). " +
					'When the export itself rewrote tracked data inputs (island BC textures, scene .PreExport markers), commit them in the primary and warm the DataPacker cache with a non-bootstrap build before retrying the refresh.')
				return $false
			}
			if ($watchedInputChanges.Count -gt 0) {
				Clear-BootstrapDataPackerCache -GameProject $GameProject -WaitSeconds $WaitSeconds -CacheDirectory $CacheDirectory
				Write-Warning ("Primary data inputs were modified during the $GameProject data refresh (even if reverted to identical bytes), so the Shared data stamp was not written and worktree game builds resolve Local until a clean refresh: $($watchedInputChanges -join '; '). " +
					'Because failed refreshes clear non-Gaea DataPacker cache entries, run a non-bootstrap DataPacker build to warm the cache before retrying the refresh.')
				return $false
			}
			[IO.File]::WriteAllText($DataStampPath, "$StampCommit`n$publishedIdentity`n")
			return $true
		}
		catch {
			Write-Warning "Could not check the primary publish identity and data inputs after the data refresh, so the Shared data stamp was not written and worktree game builds resolve Local until a clean refresh: $($_.Exception.Message)"
			Clear-BootstrapDataPackerCache -GameProject $GameProject -WaitSeconds $WaitSeconds -CacheDirectory $CacheDirectory
			return $false
		}
	}

	# PC-global mutex scoped like the session ledger mutex (Global\ + SID + repo hash) so concurrent
	# always-rebuild bootstraps and primary SharedDataStamp.txt access serialize. The distinct
	# AgentToolsBootstrap suffix keeps ledger transitions unblocked.
	Invoke-AgentBootstrapLock -PrimaryCheckout $root -WaitSeconds $WaitSeconds -Action {

		# -SharedDataOnly refreshes Shared data mid-session, so it skips the shared AgentTools and ThirdParty
		# builds, which only worktree creation, /reset-worktree, or explicit primary maintenance runs in place.
		if (-not $SharedDataOnly) {
			Invoke-BootstrapBuild $worktreeCliSolution 'Release' $worktreeCli
			Invoke-BootstrapBuild $agentHarnessSolution 'Release' $agentHarness
			& $capabilityScript -WorktreeCliExecutable $worktreeCli -AgentHarnessExecutable $agentHarness | Out-Null
			$builtStamp = Get-AgentToolsSourceStamp
			if ($null -ne $builtStamp) { [IO.File]::WriteAllText($stampPath, $builtStamp + "`n") }
		}
		# Snapshot each prebuild's inputs before the ThirdParty Release lib it links is (re)built just below
		# (skipped under -SharedDataOnly, where the DataPacker stamp's ThirdParty tree must match instead), so
		# the post-build re-check in Invoke-StampedPrebuild covers a landing or user VS build that advances
		# any consumed input in between, including one landing between the lib build and the later
		# ModelViewer prebuild. -SharedDataOnly runs no ModelViewer prebuild. Best-effort like the prebuilds:
		# a snapshot failure disables that prebuild.
		$dataPackerPreSnapshot = $null
		try { $dataPackerPreSnapshot = Get-PrebuildSnapshot $dataPackerTrees }
		catch { Write-Warning "Could not snapshot DataPacker prebuild inputs, so the prebuild was skipped: $($_.Exception.Message)" }
		$modelViewerPreSnapshot = $null
		if (-not $SharedDataOnly) {
			try { $modelViewerPreSnapshot = Get-PrebuildSnapshot $modelViewerTrees }
			catch { Write-Warning "Could not snapshot ModelViewer prebuild inputs, so the prebuild was skipped: $($_.Exception.Message)" }
		}
		if ($SharedDataOnly -and $null -ne $dataPackerPreSnapshot) {
			# The prebuild links the existing ThirdParty Release lib, built from the existing stamp's ThirdParty tree (third line) and
			# its Common tree's force-included DebugDefines.h and included ErrorUtils.h, so a new stamp must not record a
			# different tree or header.
			$stampLines = $null
			try { $stampLines = @([IO.File]::ReadAllLines($dataPackerStampPath)); $commonHeaderBlobs = @(Invoke-AgentGit @('-C', $root, 'rev-parse', "$($stampLines[1]):DebugDefines.h", 'HEAD:Common/DebugDefines.h', "$($stampLines[1]):ErrorUtils.h", 'HEAD:Common/ErrorUtils.h')) } catch { $stampLines = $null }
			if ($null -eq $stampLines -or $stampLines[2] -cne $dataPackerPreSnapshot.Trees[2] -or $commonHeaderBlobs[0] -cne $commonHeaderBlobs[1] -or $commonHeaderBlobs[2] -cne $commonHeaderBlobs[3]) {
				Write-Warning "Primary ThirdParty, Common/DebugDefines.h, or Common/ErrorUtils.h changed since the last DataPacker prebuild, or its stamp '$dataPackerStampPath' is missing or unreadable, so the DataPacker prebuild and the primary data refresh were skipped. Worktree creation, /reset-worktree, or explicit primary maintenance (a full Bootstrap-AgentTools.ps1 run without -SharedDataOnly) is needed to rebuild ThirdParty and refresh the data."
				$dataPackerPreSnapshot = $null
			}
		}
		if (-not $SharedDataOnly) { foreach ($configuration in @('Debug', 'Profile', 'Release')) { Invoke-BootstrapBuild $thirdPartySolution $configuration } }
		foreach ($configuration in @('Debug', 'Profile', 'Release')) {
			$library = Join-Path $thirdPartyOutput "ThirdParty.$configuration.lib"
			if (-not (Test-Path -LiteralPath $library -PathType Leaf) -or (Get-Item -LiteralPath $library).Length -eq 0) { throw "Required primary ThirdParty library is missing or empty after bootstrap: '$library'." }
		}
		# The DataPacker prebuild links the primary ThirdParty Release lib, built just above, or under
		# -SharedDataOnly matched to the existing stamp's ThirdParty tree. The pre-mutex Tools/, ThirdParty/,
		# Common/Sha256Hasher.h, Common/ProcessPriority.h, Common/DebugDefines.h, and Common/ErrorUtils.h dirty early-return (lines 52-61)
		# plus the routine's scoped gate keep the normal path clean.
		$dataPackerPrebuiltClean = Invoke-StampedPrebuild 'DataPacker' $dataPackerPreSnapshot $dataPackerSolution $dataPackerExe $dataPackerStampPath $dataPackerTrees
		# Refresh the primary's generated data that Shared-mode worktrees consume. Gated on the prebuild's
		# clean-snapshot stamp so the data is only ever produced by an exe just built and hash-verified from
		# committed sources. Deliberately outside the best-effort prebuild routine: a run failure must
		# abort the bootstrap run rather than be swallowed by its warn-only catch. This can block for a long
		# time - on DataPacker's own per-Windows-session "BrokenEngineDataPacker" mutex or on a rare full island bake -
		# while this bootstrap mutex is held, timing out peer bootstrap runs; that cost is accepted. A peer
		# whose own $WaitSeconds bootstrap-mutex deadline expires during that refresh fails with the existing
		# mutex-timeout error, which is the expected outcome there rather than a defect.
		$refreshedDataDirectories = [Collections.Generic.List[string]]::new()
		$stampedDataProjects = [Collections.Generic.List[string]]::new()
		$gameProjects = @()
		if ($dataPackerPrebuiltClean) {
			# Only game projects whose client project is committed at HEAD are refreshed, so a project still
			# uncommitted in the primary can never fail the bootstrap run.
			$discoveredProjects = @(Get-AgentGameProjects $root)
			$committedProjectFiles = @(Invoke-AgentGit (@('-C', $root, 'ls-tree', '--name-only', 'HEAD', '--') + @($discoveredProjects | ForEach-Object { "Projects/$_/Platforms/VisualStudio2026/$_.vcxproj" })))
			$gameProjects = @($discoveredProjects | Where-Object { "Projects/$_/Platforms/VisualStudio2026/$_.vcxproj" -cin $committedProjectFiles })
		}
		if ($gameProjects.Count -gt 0 -and -not ('BrokenEngine.DataInputWatcher' -as [type])) {
			Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

namespace BrokenEngine {
	public sealed class DataInputWatcherSnapshot {
		public string[] Paths { get; }
		public string Error { get; }
		public DataInputWatcherSnapshot(string[] paths, string error) {
			Paths = paths;
			Error = error;
		}
	}

	public sealed class DataInputWatcher : IDisposable {
		private const uint FILE_LIST_DIRECTORY = 0x00000001;
		private const uint FILE_SHARE_READ = 0x00000001;
		private const uint FILE_SHARE_WRITE = 0x00000002;
		private const uint FILE_SHARE_DELETE = 0x00000004;
		private const uint OPEN_EXISTING = 3;
		private const uint FILE_FLAG_BACKUP_SEMANTICS = 0x02000000;
		private const uint FILE_FLAG_OVERLAPPED = 0x40000000;
		private const uint FILE_NOTIFY_CHANGE_FILE_NAME = 0x00000001;
		private const uint FILE_NOTIFY_CHANGE_DIR_NAME = 0x00000002;
		private const uint FILE_NOTIFY_CHANGE_SIZE = 0x00000008;
		private const uint FILE_NOTIFY_CHANGE_LAST_WRITE = 0x00000010;
		private const uint ContentNotifyFilter = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE;
		private const uint AncestorNotifyFilter = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME;
		private const uint FILE_ACTION_ADDED = 1;
		private const uint FILE_ACTION_REMOVED = 2;
		private const uint FILE_ACTION_MODIFIED = 3;
		private const uint FILE_ACTION_RENAMED_OLD_NAME = 4;
		private const uint FILE_ACTION_RENAMED_NEW_NAME = 5;
		private const uint WAIT_OBJECT_0 = 0;
		private const uint WAIT_FAILED = 0xFFFFFFFF;
		private const uint INFINITE = 0xFFFFFFFF;
		private const uint STATUS_PENDING = 0x00000103;
		private const uint CleanupWaitMilliseconds = 5000;
		private const int PendingPollIntervalMilliseconds = 50;
		private const int ERROR_INVALID_HANDLE = 6;
		private const int ERROR_OPERATION_ABORTED = 995;
		private const int ERROR_IO_PENDING = 997;
		private const int ERROR_NOT_FOUND = 1168;
		private const int BufferSize = 65536;
		private const int MaxDrainIterations = 64;
		private static readonly IntPtr InvalidHandleValue = new IntPtr(-1);

		[StructLayout(LayoutKind.Sequential)]
		private struct OVERLAPPED {
			public IntPtr Internal;
			public IntPtr InternalHigh;
			public uint Offset;
			public uint OffsetHigh;
			public IntPtr hEvent;
		}

		[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
		private static extern IntPtr CreateFileW(string lpFileName, uint dwDesiredAccess, uint dwShareMode, IntPtr lpSecurityAttributes, uint dwCreationDisposition, uint dwFlagsAndAttributes, IntPtr hTemplateFile);

		[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
		private static extern IntPtr CreateEventW(IntPtr lpEventAttributes, [MarshalAs(UnmanagedType.Bool)] bool bManualReset, [MarshalAs(UnmanagedType.Bool)] bool bInitialState, string lpName);

		[DllImport("kernel32.dll", SetLastError = true)]
		[return: MarshalAs(UnmanagedType.Bool)]
		private static extern bool SetEvent(IntPtr hEvent);

		[DllImport("kernel32.dll", SetLastError = true)]
		[return: MarshalAs(UnmanagedType.Bool)]
		private static extern bool ResetEvent(IntPtr hEvent);

		[DllImport("kernel32.dll", SetLastError = true)]
		[return: MarshalAs(UnmanagedType.Bool)]
		private static extern bool ReadDirectoryChangesW(IntPtr hDirectory, IntPtr lpBuffer, uint nBufferLength, [MarshalAs(UnmanagedType.Bool)] bool bWatchSubtree, uint dwNotifyFilter, IntPtr lpBytesReturned, IntPtr lpOverlapped, IntPtr lpCompletionRoutine);

		[DllImport("kernel32.dll", SetLastError = true)]
		private static extern uint WaitForMultipleObjects(uint nCount, [In] IntPtr[] lpHandles, [MarshalAs(UnmanagedType.Bool)] bool bWaitAll, uint dwMilliseconds);

		[DllImport("kernel32.dll", SetLastError = true)]
		[return: MarshalAs(UnmanagedType.Bool)]
		private static extern bool GetOverlappedResult(IntPtr hFile, IntPtr lpOverlapped, out uint lpNumberOfBytesTransferred, [MarshalAs(UnmanagedType.Bool)] bool bWait);

		[DllImport("kernel32.dll", SetLastError = true)]
		[return: MarshalAs(UnmanagedType.Bool)]
		private static extern bool CancelIoEx(IntPtr hFile, IntPtr lpOverlapped);

		[DllImport("kernel32.dll", SetLastError = true)]
		[return: MarshalAs(UnmanagedType.Bool)]
		private static extern bool CloseHandle(IntPtr hObject);

		[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
		private static extern uint GetShortPathNameW(string lpszLongPath, [Out] StringBuilder lpszShortPath, uint cchBuffer);

		private static string TryGetShortLeafName(string fullPath) {
			if (string.IsNullOrEmpty(fullPath)) return null;
			uint capacity = 32768;
			StringBuilder buffer = new StringBuilder((int)capacity);
			uint result = GetShortPathNameW(fullPath, buffer, capacity);
			if (result == 0) return null;
			if (result >= capacity) {
				capacity = result + 1;
				buffer = new StringBuilder((int)capacity);
				result = GetShortPathNameW(fullPath, buffer, capacity);
				if (result == 0 || result >= capacity) return null;
			}
			string shortPath = buffer.ToString(0, (int)result).TrimEnd('\\', '/');
			if (shortPath.Length == 0) return null;
			return Path.GetFileName(shortPath);
		}

		private sealed class RootState {
			public string FullPath;
			public string Prefix;
			public bool WatchSubtree;
			public bool CommonDataFileOnly;
			public string CommonDataFileShortName;
			public uint NotifyFilter;
			public Dictionary<string, string> WatchedChildren;
			public IntPtr DirHandle = InvalidHandleValue;
			public IntPtr IoEvent = IntPtr.Zero;
			public IntPtr Buffer = IntPtr.Zero;
			public IntPtr Overlapped = IntPtr.Zero;
			public bool Pending;
		}

		private readonly object _sync = new object();
		private readonly object _disposeSync = new object();
		private readonly HashSet<string> _paths = new HashSet<string>(StringComparer.Ordinal);
		private readonly RootState[] _roots;
		private IntPtr _stopEvent = IntPtr.Zero;
		private Thread _workerThread;
		private string _error;
		private bool _disposed;

		public DataInputWatcher(string repositoryRoot, string gameProject) {
			if (string.IsNullOrEmpty(repositoryRoot)) throw new ArgumentException("repositoryRoot is required.", nameof(repositoryRoot));
			if (string.IsNullOrEmpty(gameProject)) throw new ArgumentException("gameProject is required.", nameof(gameProject));

			string projectDataPrefix = "Projects/" + gameProject + "/Data";
			// Arm non-recursive ancestor watches top-down before opening watched content roots so
			// renaming or replacing any watched root or ancestor directory is caught and fails closed
			// without blocking primary Git operations or false-firing on unrelated siblings.
			_roots = new[] {
				new RootState {
					FullPath = repositoryRoot,
					Prefix = "<repo>",
					WatchSubtree = false,
					NotifyFilter = AncestorNotifyFilter,
					WatchedChildren = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) {
						{ "Engine", "Engine/Data" },
						{ "Projects", projectDataPrefix },
						{ "DataPacker", "DataPacker" },
						{ "Common", "Common/DataFile.h" }
					}
				},
				new RootState {
					FullPath = Path.Combine(repositoryRoot, "Engine"),
					Prefix = "Engine",
					WatchSubtree = false,
					NotifyFilter = AncestorNotifyFilter,
					WatchedChildren = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) {
						{ "Data", "Engine/Data" }
					}
				},
				new RootState {
					FullPath = Path.Combine(repositoryRoot, "Projects"),
					Prefix = "Projects",
					WatchSubtree = false,
					NotifyFilter = AncestorNotifyFilter,
					WatchedChildren = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) {
						{ gameProject, projectDataPrefix }
					}
				},
				new RootState {
					FullPath = Path.Combine(repositoryRoot, "Projects", gameProject),
					Prefix = "Projects/" + gameProject,
					WatchSubtree = false,
					NotifyFilter = AncestorNotifyFilter,
					WatchedChildren = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) {
						{ "Data", projectDataPrefix }
					}
				},
				new RootState { FullPath = Path.Combine(repositoryRoot, "Engine", "Data"), Prefix = "Engine/Data", WatchSubtree = true, NotifyFilter = ContentNotifyFilter },
				new RootState { FullPath = Path.Combine(repositoryRoot, "Projects", gameProject, "Data"), Prefix = projectDataPrefix, WatchSubtree = true, NotifyFilter = ContentNotifyFilter },
				new RootState { FullPath = Path.Combine(repositoryRoot, "DataPacker"), Prefix = "DataPacker", WatchSubtree = true, NotifyFilter = ContentNotifyFilter },
				new RootState { FullPath = Path.Combine(repositoryRoot, "Common"), Prefix = "Common", WatchSubtree = false, CommonDataFileOnly = true, NotifyFilter = ContentNotifyFilter }
			};

			// Register NTFS 8.3 short aliases for watched child directories and Common/DataFile.h at arm
			// time so short-name renames or edits cannot bypass watched-root or DataFile.h matching.
			foreach (RootState root in _roots) {
				if (root.WatchedChildren != null) {
					List<KeyValuePair<string, string>> entries = new List<KeyValuePair<string, string>>(root.WatchedChildren);
					foreach (KeyValuePair<string, string> entry in entries) {
						string shortLeaf = TryGetShortLeafName(Path.Combine(root.FullPath, entry.Key));
						if (!string.IsNullOrEmpty(shortLeaf) && !root.WatchedChildren.ContainsKey(shortLeaf)) {
							root.WatchedChildren[shortLeaf] = entry.Value;
						}
					}
				}
				else if (root.CommonDataFileOnly) {
					string shortLeaf = TryGetShortLeafName(Path.Combine(root.FullPath, "DataFile.h"));
					if (!string.IsNullOrEmpty(shortLeaf) && !string.Equals(shortLeaf, "DataFile.h", StringComparison.OrdinalIgnoreCase)) {
						root.CommonDataFileShortName = shortLeaf;
					}
				}
			}

			try {
				_stopEvent = CreateEventW(IntPtr.Zero, true, false, null);
				if (_stopEvent == IntPtr.Zero) throw new Win32Exception(Marshal.GetLastWin32Error(), "CreateEventW failed for DataInputWatcher stop event.");

				int overlappedSize = Marshal.SizeOf(typeof(OVERLAPPED));
				foreach (RootState root in _roots) {
					root.DirHandle = CreateFileW(root.FullPath, FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, IntPtr.Zero, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, IntPtr.Zero);
					if (root.DirHandle == InvalidHandleValue || root.DirHandle == IntPtr.Zero) {
						root.DirHandle = InvalidHandleValue;
						throw new Win32Exception(Marshal.GetLastWin32Error(), "CreateFileW failed for '" + root.FullPath + "'.");
					}
					root.IoEvent = CreateEventW(IntPtr.Zero, true, false, null);
					if (root.IoEvent == IntPtr.Zero) {
						throw new Win32Exception(Marshal.GetLastWin32Error(), "CreateEventW failed for '" + root.Prefix + "'.");
					}
					root.Buffer = Marshal.AllocHGlobal(BufferSize);
					root.Overlapped = Marshal.AllocHGlobal(overlappedSize);
					if (!ArmRoot(root, out int armError)) {
						throw new Win32Exception(armError, "ReadDirectoryChangesW failed to arm '" + root.Prefix + "'.");
					}
				}

				_workerThread = new Thread(WorkerMain) {
					IsBackground = true,
					Name = "BrokenEngine.DataInputWatcher"
				};
				_workerThread.Start();
			}
			catch {
				FreeNativeResources();
				throw;
			}
		}

		private static bool ArmRoot(RootState root, out int win32Error) {
			win32Error = 0;
			if (!ResetEvent(root.IoEvent)) {
				win32Error = Marshal.GetLastWin32Error();
				return false;
			}
			OVERLAPPED overlapped = new OVERLAPPED { hEvent = root.IoEvent };
			Marshal.StructureToPtr(overlapped, root.Overlapped, false);
			if (ReadDirectoryChangesW(root.DirHandle, root.Buffer, (uint)BufferSize, root.WatchSubtree, root.NotifyFilter, IntPtr.Zero, root.Overlapped, IntPtr.Zero)) {
				root.Pending = true;
				return true;
			}
			int err = Marshal.GetLastWin32Error();
			if (err == ERROR_IO_PENDING) {
				root.Pending = true;
				return true;
			}
			win32Error = err;
			return false;
		}

		private void LatchError(string message) {
			lock (_sync) {
				if (_error == null) {
					_error = message;
				}
			}
		}

		private void RecordChange(RootState root, uint action, string relativeName) {
			if (action < FILE_ACTION_ADDED || action > FILE_ACTION_RENAMED_NEW_NAME) return;
			if (string.IsNullOrEmpty(relativeName)) return;

			if (root.WatchedChildren != null) {
				if (action == FILE_ACTION_MODIFIED) return;
				string childName = relativeName.Trim('\\', '/');
				string watchedTarget;
				if (root.WatchedChildren.TryGetValue(childName, out watchedTarget)) {
					LatchError("Watched root or ancestor '" + watchedTarget + "' was added, removed, or renamed (action=" + action + ").");
				}
				return;
			}

			string fullPath = Path.Combine(root.FullPath, relativeName);
			if (root.CommonDataFileOnly) {
				bool isDataFile = string.Equals(relativeName, "DataFile.h", StringComparison.OrdinalIgnoreCase) ||
					(!string.IsNullOrEmpty(root.CommonDataFileShortName) && string.Equals(relativeName, root.CommonDataFileShortName, StringComparison.OrdinalIgnoreCase));
				if (!isDataFile) return;
				if (action == FILE_ACTION_MODIFIED && Directory.Exists(fullPath)) return;
				lock (_sync) {
					_paths.Add("Common/DataFile.h");
				}
				return;
			}

			// Skip parent-directory LastWriteTime ripples from excluded child edits while keeping
			// directory additions, removals, and renames.
			if (action == FILE_ACTION_MODIFIED && Directory.Exists(fullPath)) return;

			string normalizedRel = relativeName.Replace('\\', '/').Trim('/');
			if (normalizedRel.Length == 0) return;
			lock (_sync) {
				_paths.Add(root.Prefix + "/" + normalizedRel);
			}
		}

		private void ParseNotifyBuffer(RootState root, uint bytesTransferred) {
			int limit = (int)bytesTransferred;
			int offset = 0;
			while (true) {
				if (offset < 0 || offset + 12 > limit) {
					LatchError("Malformed FILE_NOTIFY_INFORMATION header on '" + root.Prefix + "'.");
					return;
				}
				uint nextOffset = unchecked((uint)Marshal.ReadInt32(root.Buffer, offset));
				uint action = unchecked((uint)Marshal.ReadInt32(root.Buffer, offset + 4));
				uint nameBytes = unchecked((uint)Marshal.ReadInt32(root.Buffer, offset + 8));
				if ((nameBytes & 1u) != 0 || (long)offset + 12L + (long)nameBytes > (long)limit) {
					LatchError("Malformed FILE_NOTIFY_INFORMATION filename bounds on '" + root.Prefix + "'.");
					return;
				}
				string relativeName = nameBytes > 0 ? Marshal.PtrToStringUni(IntPtr.Add(root.Buffer, offset + 12), (int)(nameBytes / 2)) : string.Empty;
				RecordChange(root, action, relativeName);
				if (nextOffset == 0) return;
				if (nextOffset < 12u || (long)offset + (long)nextOffset > (long)limit) {
					LatchError("Malformed FILE_NOTIFY_INFORMATION NextEntryOffset on '" + root.Prefix + "'.");
					return;
				}
				offset += (int)nextOffset;
			}
		}

		private void HandleCompletion(RootState root) {
			uint bytesTransferred;
			bool ok = GetOverlappedResult(root.DirHandle, root.Overlapped, out bytesTransferred, true);
			int err = ok ? 0 : Marshal.GetLastWin32Error();
			ResetEvent(root.IoEvent);
			root.Pending = false;
			if (!ok) {
				LatchError("GetOverlappedResult failed on '" + root.Prefix + "': win32=" + err + ".");
				return;
			}
			if (bytesTransferred == 0) {
				LatchError("Directory change buffer overflow on '" + root.Prefix + "' (bytesTransferred=0).");
				return;
			}
			ParseNotifyBuffer(root, bytesTransferred);
			if (!ArmRoot(root, out int armError)) {
				LatchError("ReadDirectoryChangesW failed to re-arm '" + root.Prefix + "': win32=" + armError + ".");
			}
		}

		private static bool WaitForIoEvent(ref IntPtr ioEvent, uint timeoutMs) {
			if (ioEvent == IntPtr.Zero) return false;
			IntPtr[] handles = new[] { ioEvent };
			uint waitResult = WaitForMultipleObjects(1, handles, false, timeoutMs);
			if (waitResult == WAIT_OBJECT_0) return true;
			if (waitResult == WAIT_FAILED && Marshal.GetLastWin32Error() == ERROR_INVALID_HANDLE) {
				// Handle is already invalid; clear the caller's handle slot immediately so no
				// retry or cleanup path can wait on or close a recycled handle value.
				ioEvent = IntPtr.Zero;
			}
			return false;
		}

		private static void EnsureRootIoCompleted(RootState root) {
			if (!root.Pending) return;
			bool closedHandleHere = false;
			if (root.DirHandle != InvalidHandleValue && root.DirHandle != IntPtr.Zero && root.Overlapped != IntPtr.Zero) {
				bool cancelOk = CancelIoEx(root.DirHandle, root.Overlapped);
				int cancelErr = cancelOk ? 0 : Marshal.GetLastWin32Error();
				if (!cancelOk && cancelErr != ERROR_NOT_FOUND) {
					cancelOk = CancelIoEx(root.DirHandle, IntPtr.Zero);
					cancelErr = cancelOk ? 0 : Marshal.GetLastWin32Error();
				}
				if (cancelOk || cancelErr == ERROR_NOT_FOUND) {
					uint ignoredBytes;
					bool ok = GetOverlappedResult(root.DirHandle, root.Overlapped, out ignoredBytes, true);
					int err = ok ? 0 : Marshal.GetLastWin32Error();
					if (ok || err == ERROR_OPERATION_ABORTED || WaitForIoEvent(ref root.IoEvent, 0)) {
						if (root.IoEvent != IntPtr.Zero) ResetEvent(root.IoEvent);
						root.Pending = false;
						return;
					}
				}
				// Fallback: closing the directory handle triggers IRP_MJ_CLEANUP so the kernel completes
				// any pending ReadDirectoryChangesW request and signals root.IoEvent.
				CloseHandle(root.DirHandle);
				root.DirHandle = InvalidHandleValue;
				closedHandleHere = true;
			}
			if (WaitForIoEvent(ref root.IoEvent, closedHandleHere ? CleanupWaitMilliseconds : 0u)) {
				ResetEvent(root.IoEvent);
				root.Pending = false;
			}
		}

		private void DrainAllRoots() {
			foreach (RootState root in _roots) {
				for (int iteration = 0; iteration < MaxDrainIterations; iteration++) {
					if (!root.Pending) break;
					bool cancelOk = CancelIoEx(root.DirHandle, root.Overlapped);
					int cancelErr = cancelOk ? 0 : Marshal.GetLastWin32Error();
					if (!cancelOk && cancelErr != ERROR_NOT_FOUND) {
						LatchError("CancelIoEx failed during drain on '" + root.Prefix + "': win32=" + cancelErr + ".");
						EnsureRootIoCompleted(root);
						break;
					}
					uint bytesTransferred;
					bool ok = GetOverlappedResult(root.DirHandle, root.Overlapped, out bytesTransferred, true);
					int err = ok ? 0 : Marshal.GetLastWin32Error();
					if (!ok && err != ERROR_OPERATION_ABORTED && !WaitForIoEvent(ref root.IoEvent, 0)) {
						LatchError("GetOverlappedResult failed during drain on '" + root.Prefix + "': win32=" + err + ".");
						EnsureRootIoCompleted(root);
						break;
					}
					ResetEvent(root.IoEvent);
					root.Pending = false;
					if (!ok) {
						if (err == ERROR_OPERATION_ABORTED) break;
						LatchError("GetOverlappedResult failed during drain on '" + root.Prefix + "': win32=" + err + ".");
						break;
					}
					if (bytesTransferred == 0) {
						LatchError("Directory change buffer overflow during drain on '" + root.Prefix + "' (bytesTransferred=0).");
						break;
					}
					ParseNotifyBuffer(root, bytesTransferred);
					if (iteration == MaxDrainIterations - 1) {
						LatchError("Directory change drain reached the " + MaxDrainIterations + "-iteration sustained-flood cap on '" + root.Prefix + "'.");
						break;
					}
					if (!ArmRoot(root, out int armError)) {
						LatchError("ReadDirectoryChangesW failed during drain on '" + root.Prefix + "': win32=" + armError + ".");
						break;
					}
				}
			}
		}

		private void WorkerMain() {
			IntPtr[] waitHandles = new IntPtr[_roots.Length + 1];
			waitHandles[0] = _stopEvent;
			for (int i = 0; i < _roots.Length; i++) {
				waitHandles[i + 1] = _roots[i].IoEvent;
			}
			try {
				while (true) {
					uint wait = WaitForMultipleObjects((uint)waitHandles.Length, waitHandles, false, INFINITE);
					if (wait == WAIT_OBJECT_0) break;
					if (wait > WAIT_OBJECT_0 && wait <= WAIT_OBJECT_0 + (uint)_roots.Length) {
						HandleCompletion(_roots[wait - (WAIT_OBJECT_0 + 1)]);
					}
					else {
						LatchError("WaitForMultipleObjects failed: result=0x" + wait.ToString("X") + " win32=" + Marshal.GetLastWin32Error() + ".");
						break;
					}
				}
			}
			catch (Exception ex) {
				LatchError("DataInputWatcher worker exception: " + ex.Message);
			}
			finally {
				DrainAllRoots();
			}
		}

		private DataInputWatcherSnapshot BuildSnapshot() {
			lock (_sync) {
				string[] paths = new string[_paths.Count];
				_paths.CopyTo(paths);
				Array.Sort(paths, StringComparer.Ordinal);
				return new DataInputWatcherSnapshot(paths, _error);
			}
		}

		private void StopWorker() {
			if (_stopEvent != IntPtr.Zero) {
				SetEvent(_stopEvent);
			}
			if (_workerThread != null) {
				_workerThread.Join();
			}
		}

		private static bool HasOverlappedIoCompleted(IntPtr overlapped) {
			if (overlapped == IntPtr.Zero) return true;
			Thread.MemoryBarrier();
			return unchecked((uint)Marshal.ReadInt32(overlapped)) != STATUS_PENDING;
		}

		private static void FreePendingResources(IntPtr buffer, IntPtr overlapped, IntPtr ioEvent) {
			if (buffer != IntPtr.Zero) Marshal.FreeHGlobal(buffer);
			if (overlapped != IntPtr.Zero) Marshal.FreeHGlobal(overlapped);
			if (ioEvent != IntPtr.Zero) CloseHandle(ioEvent);
		}

		private static void WaitForPendingCompletion(ref IntPtr ioEvent, IntPtr overlapped) {
			int consecutiveWaitFailures = 0;

			while (true) {
				if (ioEvent != IntPtr.Zero) {
					if (WaitForIoEvent(ref ioEvent, INFINITE)) {
						return;
					}
					if (ioEvent != IntPtr.Zero && consecutiveWaitFailures < 1) {
						consecutiveWaitFailures++;
						Thread.Sleep(PendingPollIntervalMilliseconds);
						continue;
					}
				}

				if (HasOverlappedIoCompleted(overlapped)) {
					// Wait briefly after observing Internal != STATUS_PENDING so the kernel finishes
					// updating OVERLAPPED before freeing native memory.
					Thread.Sleep(PendingPollIntervalMilliseconds);
					return;
				}
				Thread.Sleep(PendingPollIntervalMilliseconds);
			}
		}

		private static void WaitAndFreePendingResources(IntPtr ioEvent, IntPtr buffer, IntPtr overlapped) {
			WaitForPendingCompletion(ref ioEvent, overlapped);
			FreePendingResources(buffer, overlapped, ioEvent);
		}

		private static bool TryStartPendingCompletionCleanup(IntPtr ioEvent, IntPtr buffer, IntPtr overlapped) {
			try {
				Thread cleanupThread = new Thread(() => WaitAndFreePendingResources(ioEvent, buffer, overlapped)) {
					IsBackground = true,
					Name = "BrokenEngine.DataInputWatcher.PendingCleanup"
				};
				cleanupThread.Start();
				return true;
			}
			catch {
			}

			try {
				if (ThreadPool.QueueUserWorkItem(_ => WaitAndFreePendingResources(ioEvent, buffer, overlapped))) {
					return true;
				}
			}
			catch {
			}

			return false;
		}

		private void FreeNativeResources() {
			foreach (RootState root in _roots) {
				if (root.Pending) {
					EnsureRootIoCompleted(root);
				}
				if (root.DirHandle != InvalidHandleValue && root.DirHandle != IntPtr.Zero) {
					CloseHandle(root.DirHandle);
					root.DirHandle = InvalidHandleValue;
				}
				if (root.Pending) {
					// Never free OVERLAPPED, notify buffer, or IoEvent while overlapped I/O completion
					// is still unconfirmed. Prefer background handoff, and if both Thread and ThreadPool
					// dispatch fail, wait synchronously until kernel completion is confirmed.
					IntPtr pendingEvent = root.IoEvent;
					IntPtr pendingBuffer = root.Buffer;
					IntPtr pendingOverlapped = root.Overlapped;
					if (TryStartPendingCompletionCleanup(pendingEvent, pendingBuffer, pendingOverlapped)) {
						root.IoEvent = IntPtr.Zero;
						root.Buffer = IntPtr.Zero;
						root.Overlapped = IntPtr.Zero;
						root.Pending = false;
						continue;
					}

					WaitForPendingCompletion(ref root.IoEvent, root.Overlapped);
					IntPtr completedEvent = root.IoEvent;
					root.IoEvent = IntPtr.Zero;
					root.Buffer = IntPtr.Zero;
					root.Overlapped = IntPtr.Zero;
					root.Pending = false;
					FreePendingResources(pendingBuffer, pendingOverlapped, completedEvent);
					continue;
				}
				if (root.IoEvent != IntPtr.Zero) {
					CloseHandle(root.IoEvent);
					root.IoEvent = IntPtr.Zero;
				}
				if (root.Buffer != IntPtr.Zero) {
					Marshal.FreeHGlobal(root.Buffer);
					root.Buffer = IntPtr.Zero;
				}
				if (root.Overlapped != IntPtr.Zero) {
					Marshal.FreeHGlobal(root.Overlapped);
					root.Overlapped = IntPtr.Zero;
				}
			}
			if (_stopEvent != IntPtr.Zero) {
				CloseHandle(_stopEvent);
				_stopEvent = IntPtr.Zero;
			}
		}

		public DataInputWatcherSnapshot PeekSnapshot() {
			return BuildSnapshot();
		}

		public DataInputWatcherSnapshot GetSnapshot() {
			StopWorker();
			return BuildSnapshot();
		}

		public void Dispose() {
			lock (_disposeSync) {
				if (_disposed) return;
				StopWorker();
				FreeNativeResources();
				_disposed = true;
			}
		}
	}
}
'@
		}
		foreach ($gameProject in $gameProjects) {
			$gameDataDirectory = Join-Path $root "Projects\$gameProject\Platforms\VisualStudio2026\Output\Data"
			$dataStampPath = Get-AgentSharedDataStampPath $root $gameProject
			$watcher = $null
			try { $watcher = [BrokenEngine.DataInputWatcher]::new($root, $gameProject) }
			catch {
				Write-Warning "Could not start the primary data-input watcher for $gameProject, so its Shared data refresh was skipped and any existing valid stamp was kept: $($_.Exception.Message)"
				continue
			}
			try {
				# The watcher is already armed before reading HEAD and checking inputs; pre-export checks
				# inspect already-reported accumulated events via PeekSnapshot before stamp deletion, and
				# the post-export drain catches any queued or later events before stamping.
				$preGate = Test-BootstrapPreExportGate -Root $root -GameProject $gameProject -DataPackerPreSnapshot $dataPackerPreSnapshot -DataPackerTrees $dataPackerTrees -Watcher $watcher
				if (-not $preGate.Passed) {
					Write-Warning $preGate.Reason
					continue
				}
				$stampCommit = $preGate.StampCommit
				# The data stamp holds a primary commit whose data inputs match this export and the publish identity
				# the export left; a worktree game build uses this Shared data only when that identity is still the
				# current one and its data inputs equal that commit's. The old stamp is deleted before the
				# export, and a failed delete aborts here, so data exported from inputs the stamp does not describe is
				# never vouched for. It sits beside Data, not inside it, to keep the Data inventory.
				if (Test-Path -LiteralPath $dataStampPath -PathType Leaf) {
					[IO.File]::Delete($dataStampPath)
				}
				# The child records exportPublishIdentity as its publish identity if it changes any output, so after
				# the export the current identity is that token, or the prior one when nothing changed; any other
				# means the identity changed apart from this export. An unreadable prior identity reads as
				# none, so only this export's token can then verify it.
				$priorPublishIdentity = $null
				try { $priorPublishIdentity = (Get-AgentSharedDataStamp $root $gameProject).CurrentPublishIdentity }
				catch { $priorPublishIdentity = $null }
				$exportPublishIdentity = [Convert]::ToHexString([Security.Cryptography.RandomNumberGenerator]::GetBytes(16)).ToLowerInvariant()
				$hadNoninteractive = Test-Path Env:BT_DATAPACKER_NONINTERACTIVE
				$previousNoninteractive = [Environment]::GetEnvironmentVariable('BT_DATAPACKER_NONINTERACTIVE', 'Process')
				$hadPublishIdentity = Test-Path Env:BT_DATAPACKER_PUBLISH_IDENTITY
				$previousPublishIdentity = [Environment]::GetEnvironmentVariable('BT_DATAPACKER_PUBLISH_IDENTITY', 'Process')
				try {
					# The child inherits this process's environment block, so the restore below keeps the flags
					# out of the agent CLI this bootstrap's caller launches afterwards.
					$env:BT_DATAPACKER_NONINTERACTIVE = '1'
					$env:BT_DATAPACKER_PUBLISH_IDENTITY = $exportPublishIdentity
					$dataPackerExitCode = Invoke-WorktreeCliTrackedProcess -Executable $dataPackerExe -ArgumentList @((Join-Path $root 'Engine\Data'), (Join-Path $root "Projects\$gameProject\Data"), $gameDataDirectory) -WorkingDirectory $root
				}
				finally {
					if ($hadNoninteractive) { $env:BT_DATAPACKER_NONINTERACTIVE = $previousNoninteractive }
					else { Remove-Item Env:BT_DATAPACKER_NONINTERACTIVE -ErrorAction SilentlyContinue }
					if ($hadPublishIdentity) { $env:BT_DATAPACKER_PUBLISH_IDENTITY = $previousPublishIdentity }
					else { Remove-Item Env:BT_DATAPACKER_PUBLISH_IDENTITY -ErrorAction SilentlyContinue }
				}
				if ($dataPackerExitCode -ne 0) { throw "The primary DataPacker run failed with exit code $dataPackerExitCode, so '$gameDataDirectory' may be incomplete. Fix the offending asset in the primary checkout outside an agent session (or run DataPacker there directly), then retry." }
				$refreshedDataDirectories.Add($gameDataDirectory)
				if (Invoke-BootstrapPostExportGate -Root $root -GameProject $gameProject -StampCommit $stampCommit -ExportPublishIdentity $exportPublishIdentity -PriorPublishIdentity $priorPublishIdentity -DataStampPath $dataStampPath -Watcher $watcher -WaitSeconds $WaitSeconds) {
					$stampedDataProjects.Add($gameProject)
				}
			}
			finally {
				$watcher.Dispose()
			}
		}
		# ModelViewer compiles the generated BrokenEngineSandbox data headers and embeds the data path, so it
		# is prebuilt only against data this run exported and stamped, with the four data properties a Shared
		# worktree build passes (derived as Resolve-CompileContext.ps1 derives them). Every path that leaves
		# that data stamp unwritten has already warned.
		if (-not $SharedDataOnly -and 'BrokenEngineSandbox' -cin $stampedDataProjects) {
			$modelViewerDataDirectory = Get-AgentCanonicalPath (Join-Path $root 'Projects\BrokenEngineSandbox\Platforms\VisualStudio2026\Output\Data')
			$modelViewerDataProperties = @(
				'/p:DataBuildMode=Shared',
				'/p:RunDataPacker=false',
				"/p:GameDataDirectory=$modelViewerDataDirectory",
				"/p:GeneratedDataIncludeRoot=$(Get-AgentCanonicalPath ([IO.Path]::GetDirectoryName($modelViewerDataDirectory)))"
			)
			[void] (Invoke-StampedPrebuild 'ModelViewer' $modelViewerPreSnapshot $modelViewerSolution $modelViewerExe $modelViewerStampPath $modelViewerTrees $modelViewerDataProperties)
		}
		Write-Host ''
		if (-not $SharedDataOnly) { Write-Host "Built primary AgentTools and ThirdParty at '$worktreeCliOutput', '$agentHarnessOutput', and '$thirdPartyOutput'." }
		foreach ($refreshedDataDirectory in $refreshedDataDirectories) { Write-Host "Refreshed primary data at '$refreshedDataDirectory'." }
	}
}
finally {
	Unregister-WorktreeCliSession -RepositoryRoot $root -Owner $claimOwner
}
