# Coordinator for /sweep (.agents/skills/sweep/SKILL.md). Refuses codex/ session branches in every mode.
# Every Codex run uses the one -Model at reasoning effort high; agents hand off through files under Temp/Sweep/,
# and Status.txt carries the run's state. -Spec must point to a file under Documents/Investigations/ or
# a private project's Projects/<Name>/Documents/Investigations/.
# -ListModels prints the list-visible Codex model slugs, marking the highest gpt-<version>-sol (recommended).
# -Spec <path> -List prints the sweep specification's batches and unit counts in run order: the ## Sweep Batches
# entries first in their listed order, then the remaining top-level batches by name.
# -Spec <path> -Model <slug> -Batch <name> runs one batch (resumable); -Unit <stem> runs one unit only.
# -Throttle <n> sets how many units of a -Batch run execute in parallel (default 8).
# -Spec <path> -Model <slug> -Close runs the stage close: Cleanup, Ordering, and the deferred-fixes ledger.
# -Spec <path> -StaticChecks runs the static checks in-process against the session baseline and classifies every
# failing row as repairable (owned solely by the sweep) or blocking (pre-sweep, unowned, incomplete/truncated,
# pathless, or non-pass/fail status). Exits 0 on pass, 1 when all fail rows are repairable, and 2 on any blocking
# row, non-pass/fail overall status, or setup/baseline refusal.
# -Spec <path> -ReviewRound, once Status.txt reads CLOSE-DONE, writes the sweep's closed review round, the form the
# .agents/scripts/Get-ChangeWorkflowSteps.ps1 header defines, and prints "round <n> closed: done". A first freeze
# needs HEAD to be the sweep baseline and records it. A recovered freeze, when the chain's last round is a sweep round,
# needs HEAD to descend from the sweep baseline, records the session's merge base with the primary tip once the sweep
# baseline is its ancestor, and runs the static checks against that merge base first.
param(
	[string] $Spec,
	[string] $Model,
	[string] $Batch,
	[string] $Unit,
	[switch] $List,
	[switch] $ListModels,
	[switch] $Close,
	[switch] $StaticChecks,
	[switch] $ReviewRound,
	[int] $Throttle = 8
)

$ErrorActionPreference = 'Stop'
trap {
	if ($StaticChecks)
	{
		[Console]::Error.WriteLine($_.Exception.Message)
		exit 2
	}
	throw $_
}
Remove-Item Env:OPENAI_API_KEY -ErrorAction SilentlyContinue
$rootRaw = git rev-parse --show-toplevel
if ($LASTEXITCODE -ne 0) { throw "Failed to determine git repository root (git rev-parse --show-toplevel exited $LASTEXITCODE)" }
$root = [IO.Path]::GetFullPath(($rootRaw.Trim() -replace '/', '\'))
$branch = git -C $root rev-parse --abbrev-ref HEAD
if ($LASTEXITCODE -ne 0) { throw "Failed to determine current git branch in '$root' (git rev-parse --abbrev-ref HEAD exited $LASTEXITCODE)" }
if ($branch -like 'codex/*') { throw "/sweep cannot run from Codex session branch '$branch'; run from a non-Codex host session (Claude Code or Antigravity CLI)" }
$sweep = Join-Path $root 'Temp\Sweep'
$status = Join-Path $sweep 'Status.txt'
$baselineFile = Join-Path $sweep 'Baseline.txt'
$skillRel = '.agents/skills/sweep'

if ($ListModels)
{
	Import-Module (Join-Path $root '.agents\scripts\AgentScriptCommon.psm1') -Force
	$codexApp = Get-Command codex -CommandType Application | Select-Object -First 1
	$run = Invoke-AgentProcess $codexApp.Source @('debug', 'models') $root
	if ($run.ExitCode -ne 0) { throw "codex debug models exited $($run.ExitCode)" }
	$slugs = @(($run.Stdout | ConvertFrom-Json).models | Where-Object { $_.visibility -ceq 'list' } | ForEach-Object { $_.slug })
	$recommended = $null
	$recommendedVersion = $null
	foreach ($slug in $slugs)
	{
		$family = Get-AgentModelFamily $slug
		if (($null -ne $family) -and ($family.Family -ceq 'sol') -and (($null -eq $recommendedVersion) -or ((Compare-AgentModelVersion $family.Version $recommendedVersion) -gt 0)))
		{
			$recommended = $slug
			$recommendedVersion = $family.Version
		}
	}
	foreach ($slug in $slugs) { if ($slug -ceq $recommended) { "$slug (recommended)" } else { $slug } }
	return
}

if (-not $Spec) { throw '-Spec is required except with -ListModels' }
Import-Module (Join-Path $root '.agents\scripts\AgentScriptCommon.psm1') -Force
$specFull = [IO.Path]::GetFullPath($Spec, $root)
$privateRepos = @(Get-AgentPrivateProjectRepositories $root)
$specOwnerRepo = $null
$engineInvRoot = [IO.Path]::GetFullPath((Join-Path $root 'Documents\Investigations')) + [IO.Path]::DirectorySeparatorChar
$inAllowedRoot = ($specFull.Length -gt $engineInvRoot.Length) -and $specFull.StartsWith($engineInvRoot, [StringComparison]::OrdinalIgnoreCase)
if (-not $inAllowedRoot)
{
	foreach ($repo in $privateRepos)
	{
		$repoInvRoot = [IO.Path]::GetFullPath((Join-Path $repo.Root 'Documents\Investigations')) + [IO.Path]::DirectorySeparatorChar
		if (($specFull.Length -gt $repoInvRoot.Length) -and $specFull.StartsWith($repoInvRoot, [StringComparison]::OrdinalIgnoreCase))
		{
			$inAllowedRoot = $true
			$specOwnerRepo = $repo
			break
		}
	}
}
if (-not $inAllowedRoot) { throw "-Spec must be under Documents/Investigations/ or a private project's Documents/Investigations/: '$Spec'" }
if (-not (Test-Path -LiteralPath $specFull -PathType Leaf)) { throw "-Spec file not found: '$Spec'" }
$specRel = [IO.Path]::GetRelativePath($root, $specFull) -replace '\\', '/'
$specText = Get-Content -Raw -LiteralPath $specFull
$sweepSection = [regex]::Match($specText, '(?ms)^## Sweep[ \t]*\r?\n(.*?)(?=^## |\z)')
if (-not $sweepSection.Success) { throw "$specRel has no ## Sweep section" }

# The backticked values of one `- <Name>:` bullet of the specification's ## Sweep section.
function Get-SweepValues([string] $Name)
{
	$bullet = [regex]::Match($sweepSection.Groups[1].Value, "(?ms)^- ${Name}:(.*?)(?=^- |\z)")
	return @([regex]::Matches($bullet.Groups[1].Value, '`([^`]+)`') | ForEach-Object { $_.Groups[1].Value })
}

$typeName = @(Get-SweepValues 'Type')
if ($typeName.Count -ne 1) { throw "$specRel ## Sweep must name exactly one Type" }
$typeRel = "$skillRel/references/types/$($typeName[0]).md"
if (-not (Test-Path -LiteralPath (Join-Path $root $typeRel))) { throw "sweep type '$($typeName[0])' has no file $typeRel" }
$targets = @(Get-SweepValues 'Targets')
if ($targets.Count -eq 0) { throw "$specRel ## Sweep names no Targets" }
$ownBatchDirs = @(Get-SweepValues 'Batches')
$promptDir = Join-Path $root "$skillRel\references\prompts"

$fileSet = [Collections.Generic.SortedSet[string]]::new([StringComparer]::Ordinal)
$engineRun = Invoke-AgentProcess 'git' (@('-C', $root, 'ls-files', '-z', '--') + $targets) $root
if ($engineRun.ExitCode -ne 0) { throw "Failed to enumerate sweep targets in '$root' (git ls-files exited $($engineRun.ExitCode)): $($engineRun.Stderr.Trim())" }
foreach ($f in ($engineRun.Stdout -split "`0"))
{
	if ($f) { [void]$fileSet.Add($f) }
}
if ($privateRepos.Count -gt 0)
{
	$indexInfo = [Text.StringBuilder]::new()
	foreach ($repo in $privateRepos)
	{
		$repoListRun = Invoke-AgentProcess 'git' @('-C', $repo.Root, 'ls-files', '-z') $repo.Root
		if ($repoListRun.ExitCode -ne 0) { throw "Failed to enumerate tracked files in private project '$($repo.Name)' (git ls-files exited $($repoListRun.ExitCode)): $($repoListRun.Stderr.Trim())" }
		foreach ($f in ($repoListRun.Stdout -split "`0"))
		{
			if ($f) { [void]$indexInfo.Append("100644 e69de29bb2d1d6434b8b29ae775ad8c2e48c5391`t$($repo.Prefix)$f`0") }
		}
	}
	if ($indexInfo.Length -gt 0)
	{
		$utf8NoBom = [Text.UTF8Encoding]::new($false)
		$tempIndex = Join-Path ([IO.Path]::GetTempPath()) ('BrokenEngineSweepIndex-' + [guid]::NewGuid().ToString('N') + '.index')
		try
		{
			$updateStart = [Diagnostics.ProcessStartInfo]::new()
			$updateStart.FileName = 'git'
			$updateStart.WorkingDirectory = $root
			$updateStart.UseShellExecute = $false
			$updateStart.RedirectStandardInput = $true
			$updateStart.RedirectStandardOutput = $true
			$updateStart.RedirectStandardError = $true
			$updateStart.StandardOutputEncoding = $utf8NoBom
			$updateStart.StandardErrorEncoding = $utf8NoBom
			$updateStart.Environment['GIT_INDEX_FILE'] = $tempIndex
			$updateStart.Environment['GIT_OPTIONAL_LOCKS'] = '0'
			foreach ($arg in @('-C', $root, 'update-index', '-z', '--index-info')) { [void]$updateStart.ArgumentList.Add($arg) }
			$updateProc = [Diagnostics.Process]::new()
			$updateProc.StartInfo = $updateStart
			try
			{
				if (-not $updateProc.Start()) { throw 'Could not start git update-index for virtual sweep index' }
				$updateOutTask = $updateProc.StandardOutput.ReadToEndAsync()
				$updateErrTask = $updateProc.StandardError.ReadToEndAsync()
				$payloadBytes = $utf8NoBom.GetBytes($indexInfo.ToString())
				$updateProc.StandardInput.BaseStream.Write($payloadBytes, 0, $payloadBytes.Length)
				$updateProc.StandardInput.BaseStream.Flush()
				$updateProc.StandardInput.Close()
				$updateProc.WaitForExit()
				[void]$updateOutTask.GetAwaiter().GetResult()
				$updateErr = $updateErrTask.GetAwaiter().GetResult()
				if ($updateProc.ExitCode -ne 0) { throw "Failed to build virtual sweep index (git update-index exited $($updateProc.ExitCode)): $($updateErr.Trim())" }
			}
			finally { $updateProc.Dispose() }

			$listStart = [Diagnostics.ProcessStartInfo]::new()
			$listStart.FileName = 'git'
			$listStart.WorkingDirectory = $root
			$listStart.UseShellExecute = $false
			$listStart.RedirectStandardOutput = $true
			$listStart.RedirectStandardError = $true
			$listStart.StandardOutputEncoding = $utf8NoBom
			$listStart.StandardErrorEncoding = $utf8NoBom
			$listStart.Environment['GIT_INDEX_FILE'] = $tempIndex
			$listStart.Environment['GIT_OPTIONAL_LOCKS'] = '0'
			foreach ($arg in (@('-C', $root, 'ls-files', '-z', '--') + $targets)) { [void]$listStart.ArgumentList.Add($arg) }
			$listProc = [Diagnostics.Process]::new()
			$listProc.StartInfo = $listStart
			try
			{
				if (-not $listProc.Start()) { throw 'Could not start git ls-files for virtual sweep index' }
				$listOutTask = $listProc.StandardOutput.ReadToEndAsync()
				$listErrTask = $listProc.StandardError.ReadToEndAsync()
				$listProc.WaitForExit()
				$listOut = $listOutTask.GetAwaiter().GetResult()
				$listErr = $listErrTask.GetAwaiter().GetResult()
				if ($listProc.ExitCode -ne 0) { throw "Failed to enumerate private project sweep targets (git ls-files exited $($listProc.ExitCode)): $($listErr.Trim())" }
				foreach ($f in ($listOut -split "`0"))
				{
					if ($f) { [void]$fileSet.Add($f) }
				}
			}
			finally { $listProc.Dispose() }
		}
		finally { Remove-Item -LiteralPath $tempIndex -Force -ErrorAction SilentlyContinue }
	}
}
$participatingPrivateNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
if ($null -ne $specOwnerRepo) { [void]$participatingPrivateNames.Add($specOwnerRepo.Name) }
foreach ($repo in $privateRepos)
{
	foreach ($f in $fileSet)
	{
		if ($f.StartsWith($repo.Prefix, [StringComparison]::Ordinal))
		{
			[void]$participatingPrivateNames.Add($repo.Name)
			break
		}
	}
}
$files = @($fileSet)
$blocked = @($files | Where-Object { $_.StartsWith('.agents/') })
if ($blocked.Count -gt 0) { throw "Codex workspace-write cannot edit .agents/; remove these targets: $($blocked -join ', ')" }
$units = $files | Group-Object { $_ -replace '\.(h|cpp)$', '' } | ForEach-Object {
	$stem = $_.Name
	$dir = $ownBatchDirs | Where-Object { $stem.StartsWith("$_/") } | Select-Object -First 1
	if (-not $dir) { $dir = $stem.Split('/')[0] }
	$stemHash12 = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([Text.Encoding]::UTF8.GetBytes($stem))).ToLowerInvariant().Substring(0, 12)
	[pscustomobject] @{ Stem = $stem; Id = (($stem -replace '[^A-Za-z0-9.-]', '_') + '_' + $stemHash12); Files = @($_.Group); Batch = ($dir -replace '/', '_') }
}

# Reads Temp/Sweep/Baseline.txt (line 1: baseline SHA, line 2: owning spec path, optional Private: <Name> <SHA> lines)
# and verifies HEAD (engine and participating private clones), unless -SkipHead, and ownership.
function Read-SweepBaseline([switch] $SkipHead)
{
	$lines = @(Get-Content -LiteralPath $baselineFile)
	$baseline = if ($lines.Count -ge 1) { $lines[0].Trim() } else { '' }
	$recordedSpec = if ($lines.Count -ge 2) { $lines[1].Trim() } else { '' }
	if (-not $baseline) { throw 'Temp/Sweep/Baseline.txt is missing its baseline SHA on line 1' }
	if (-not $recordedSpec) { throw 'Temp/Sweep/Baseline.txt is missing its sweep spec path on line 2' }
	if (-not [string]::Equals($recordedSpec, $specRel, [StringComparison]::OrdinalIgnoreCase))
	{
		throw "Temp/Sweep/Baseline.txt belongs to '$recordedSpec', not '$specRel'"
	}
	$privateBaselines = @{}
	for ($i = 2; $i -lt $lines.Count; $i++)
	{
		$m = [regex]::Match($lines[$i].Trim(), '^Private:\s+(.+)\s+([0-9a-fA-F]{40})$')
		if ($m.Success) { $privateBaselines[$m.Groups[1].Value] = $m.Groups[2].Value }
	}
	if (-not $SkipHead)
	{
		Assert-SweepHead $baseline
		$repoByName = @{}
		foreach ($repo in $privateRepos) { $repoByName[$repo.Name] = $repo }
		foreach ($repoName in $privateBaselines.get_Keys())
		{
			if (-not $repoByName.ContainsKey($repoName))
			{
				throw "Temp/Sweep/Baseline.txt records private project '$repoName', which is not present; delete Temp/Sweep before starting a new sweep"
			}
			$repo = $repoByName[$repoName]
			$repoHeadRaw = git -C $repo.Root rev-parse --verify --quiet 'HEAD^{commit}'
			if ($LASTEXITCODE -ne 0 -or -not $repoHeadRaw)
			{
				throw "Failed to resolve HEAD in private project '$repoName' (git rev-parse exited $LASTEXITCODE)"
			}
			$repoHead = $repoHeadRaw.Trim()
			if ($privateBaselines[$repoName] -cne $repoHead)
			{
				throw "Temp/Sweep/Baseline.txt belongs to commit $($privateBaselines[$repoName]) in private project '$repoName' (HEAD is $repoHead); delete Temp/Sweep before starting a new sweep"
			}
		}
		foreach ($repo in $privateRepos)
		{
			$participates = $participatingPrivateNames.Contains($repo.Name)
			if ($participates -and -not $privateBaselines.ContainsKey($repo.Name))
			{
				throw "Temp/Sweep/Baseline.txt is missing a baseline for participating private project '$($repo.Name)'; delete Temp/Sweep before starting a new sweep"
			}
		}
	}
	return [pscustomobject]@{ Engine = $baseline; Private = $privateBaselines }
}

# Repo-relative deferred-fixes ledger path declared by the sweep type's ## Deferred fixes section.
function Get-SweepDeferredRelPath
{
	$specStem = [IO.Path]::GetFileNameWithoutExtension($specRel)
	$typeText = Get-Content -Raw -LiteralPath (Join-Path $root $typeRel)
	$deferredPath = [regex]::Match($typeText, '(?ms)^## Deferred fixes[ \t]*\r?\n.*?`([^`]+)`').Groups[1].Value.Replace('<Spec file stem>', $specStem)
	if (-not $deferredPath) { throw "$typeRel ## Deferred fixes names no record" }
	return ($deferredPath -replace '\\', '/') -replace '^\./', ''
}

# Dirty tracked or untracked entries from git status --porcelain=v1 -z --untracked-files=all, ignoring specified untracked directory prefixes or one exact untracked path.
function Get-SweepDirtyPaths([string] $RepoRoot, [string] $RepoLabel, [Collections.Generic.HashSet[string]] $IgnoreUntrackedPrefixes = $null, [string] $IgnoreUntrackedPath = '')
{
	$statusRun = Invoke-AgentProcess 'git' @('-C', $RepoRoot, 'status', '--porcelain=v1', '-z', '--untracked-files=all') $RepoRoot
	if ($statusRun.ExitCode -ne 0) { throw "Failed to check working tree status in $RepoLabel (git status exited $($statusRun.ExitCode)): $($statusRun.Stderr.Trim())" }
	$dirtyList = [Collections.Generic.List[string]]::new()
	$fields = @($statusRun.Stdout -split "`0")
	$index = 0
	while ($index -lt $fields.Count)
	{
		$record = $fields[$index]
		$index++
		if ($record.Length -lt 4) { continue }
		$state = $record.Substring(0, 2)
		$path = $record.Substring(3)
		if ($state.Contains('R') -or $state.Contains('C'))
		{
			if ($index -lt $fields.Count) { $index++ }
		}
		if ($state -ceq '??' -and $null -ne $IgnoreUntrackedPrefixes -and $IgnoreUntrackedPrefixes.Contains($path)) { continue }
		if ($state -ceq '??' -and $IgnoreUntrackedPath -and [string]::Equals($path, $IgnoreUntrackedPath, [StringComparison]::OrdinalIgnoreCase)) { continue }
		$dirtyList.Add("$state $path")
	}
	return $dirtyList
}

# Refuses unless HEAD is the sweep baseline, or with -Descendant descends from it.
function Assert-SweepHead([string] $Baseline, [switch] $Descendant)
{
	$headRaw = git -C $root rev-parse HEAD
	if ($LASTEXITCODE -ne 0) { throw "Failed to resolve HEAD in '$root' (git rev-parse HEAD exited $LASTEXITCODE)" }
	$head = $headRaw.Trim()
	$accepted = $Baseline -ceq $head
	if (-not $accepted -and $Descendant)
	{
		git -C $root merge-base --is-ancestor $Baseline $head
		$accepted = $LASTEXITCODE -eq 0
	}
	if (-not $accepted)
	{
		throw "Temp/Sweep/Baseline.txt belongs to commit $Baseline (HEAD is $head); delete Temp/Sweep before starting a new sweep"
	}
}

# Verifies every discovered private clone has a valid recorded sweep baseline matching (or with -AllowDescendant,
# an ancestor of) both HEAD and merge-base(HEAD, @{upstream}), and rejects stale Private: entries.
function Assert-SweepPrivateBaselines([pscustomobject] $BaselineInfo, [switch] $AllowDescendant)
{
	$discoveredPrivateNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	foreach ($repo in $privateRepos)
	{
		[void]$discoveredPrivateNames.Add($repo.Name)
		$repoHeadRaw = git -C $repo.Root rev-parse --verify --quiet 'HEAD^{commit}'
		if ($LASTEXITCODE -ne 0 -or -not $repoHeadRaw) { throw "The private project repository '$($repo.Name)' at '$($repo.Root)' has no initial commit (unborn HEAD)." }
		$repoHead = $repoHeadRaw.Trim()
		if (-not $BaselineInfo.Private.ContainsKey($repo.Name))
		{
			throw "Temp/Sweep/Baseline.txt is missing a baseline for private project '$($repo.Name)'; cannot validate an unbaselined private clone"
		}
		$recordedPrivateBaseline = $BaselineInfo.Private[$repo.Name]
		$repoMergeBaseRaw = git -C $repo.Root merge-base HEAD '@{upstream}'
		if ($LASTEXITCODE -ne 0 -or -not $repoMergeBaseRaw) { throw "Failed to find merge-base(HEAD, @{upstream}) in private project '$($repo.Name)' (git merge-base exited $LASTEXITCODE)" }
		$repoMergeBase = $repoMergeBaseRaw.Trim()
		if ($AllowDescendant)
		{
			git -C $repo.Root merge-base --is-ancestor $recordedPrivateBaseline $repoHead
			if ($LASTEXITCODE -ne 0) { throw "Temp/Sweep/Baseline.txt belongs to commit $recordedPrivateBaseline in private project '$($repo.Name)' (HEAD is $repoHead); delete Temp/Sweep before starting a new sweep" }
			git -C $repo.Root merge-base --is-ancestor $recordedPrivateBaseline $repoMergeBase
			if ($LASTEXITCODE -ne 0) { throw "private project '$($repo.Name)' sweep baseline $recordedPrivateBaseline is not an ancestor of merge-base(HEAD, @{upstream}) $repoMergeBase" }
		}
		else
		{
			if ($repoHead -cne $recordedPrivateBaseline) { throw "Temp/Sweep/Baseline.txt belongs to commit $recordedPrivateBaseline in private project '$($repo.Name)' (HEAD is $repoHead); delete Temp/Sweep before starting a new sweep" }
			if ($recordedPrivateBaseline -cne $repoMergeBase) { throw "private project '$($repo.Name)' sweep baseline $recordedPrivateBaseline does not match merge-base(HEAD, @{upstream}) $repoMergeBase; unreviewed commits ahead of upstream cannot receive sweep coverage" }
		}
	}
	foreach ($repoName in $BaselineInfo.Private.get_Keys())
	{
		if (-not $discoveredPrivateNames.Contains($repoName))
		{
			throw "Temp/Sweep/Baseline.txt records private project '$repoName', which is not present; delete Temp/Sweep before starting a new sweep"
		}
	}
}

function Get-SweepFieldValue([object] $Obj, [string] $Name)
{
	if ($null -eq $Obj) { return $null }
	if ($Obj -is [Collections.IDictionary])
	{
		if ($Obj.Contains($Name)) { return $Obj[$Name] }
		return $null
	}
	$prop = $Obj.PSObject.Properties[$Name]
	if ($null -ne $prop) { return $prop.Value }
	return $null
}

function Resolve-SweepStaticCheckClassification([pscustomobject] $Result, [Collections.Generic.HashSet[string]] $SweepOwnedPaths, [Collections.Generic.HashSet[string]] $PreSweepPaths)
{
	$lines = [Collections.Generic.List[string]]::new()
	$hasBlocking = $false
	$failRowCount = 0

	foreach ($row in @($Result.triggeredChecks))
	{
		if ($row.status -ceq 'pass') { continue }
		if ($row.status -cne 'fail')
		{
			$lines.Add("blocking $($row.name): status=$($row.status)")
			$hasBlocking = $true
			continue
		}
		$failRowCount++
		$reasons = [Collections.Generic.List[string]]::new()
		$reasonSet = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		$addReason = {
			param([string] $Reason)
			if ($reasonSet.Add($Reason)) { $reasons.Add($Reason) }
		}
		$extractedPaths = [Collections.Generic.List[string]]::new()
		$seenPaths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		$addPath = {
			param([object] $Raw, [ref] $ItemPathCount)
			if ($Raw -is [string] -and -not [string]::IsNullOrWhiteSpace($Raw))
			{
				$norm = ($Raw.Trim() -replace '\\', '/') -replace '^\./', ''
				if (-not [string]::IsNullOrEmpty($norm))
				{
					$ItemPathCount.Value++
					if ($seenPaths.Add($norm)) { $extractedPaths.Add($norm) }
				}
			}
		}

		if ($null -eq $row.detail)
		{
			& $addReason 'missing detail'
		}
		else
		{
			$omitted = Get-SweepFieldValue $row.detail 'violationOmittedCount'
			if ($null -ne $omitted -and ([int] $omitted) -gt 0)
			{
				& $addReason "omitted violations ($omitted)"
			}
			$rawFailures = Get-SweepFieldValue $row.detail 'failures'
			$failureList = @(if ($null -ne $rawFailures) { $rawFailures })
			if ($failureList.Count -eq 0)
			{
				& $addReason 'no failure list'
			}
			else
			{
				foreach ($failure in $failureList)
				{
					$itemPathCount = 0
					& $addPath (Get-SweepFieldValue $failure 'path') ([ref] $itemPathCount)
					& $addPath (Get-SweepFieldValue $failure 'pairPath') ([ref] $itemPathCount)
					if ((Get-SweepFieldValue $failure 'pairPathTruncated') -eq $true)
					{
						& $addReason 'truncated pairPath'
					}
					& $addPath (Get-SweepFieldValue $failure 'reference') ([ref] $itemPathCount)
					$mismatched = Get-SweepFieldValue $failure 'mismatched'
					if ($null -ne $mismatched)
					{
						foreach ($mPath in @($mismatched))
						{
							& $addPath $mPath ([ref] $itemPathCount)
						}
					}
					if ($itemPathCount -eq 0)
					{
						& $addReason 'failure names no path'
					}
				}
			}
		}

		$blockingItems = [Collections.Generic.List[string]]::new()
		foreach ($p in $extractedPaths)
		{
			if ($PreSweepPaths.Contains($p)) { $blockingItems.Add($p) }
			elseif (-not $SweepOwnedPaths.Contains($p)) { $blockingItems.Add($p) }
		}
		foreach ($r in $reasons) { $blockingItems.Add($r) }

		if ($blockingItems.Count -gt 0)
		{
			$lines.Add("blocking $($row.name): $($blockingItems -join ', ')")
			$hasBlocking = $true
		}
		else
		{
			$lines.Add("repairable $($row.name)")
		}
	}

	if ($failRowCount -eq 0)
	{
		$lines.Add('blocking overall: no fail rows found')
		$hasBlocking = $true
	}

	return [pscustomobject]@{
		Lines = $lines.ToArray()
		HasBlocking = $hasBlocking
		ExitCode = if ($hasBlocking) { 2 } else { 1 }
	}
}

if ($List)
{
	$order = @($ownBatchDirs -replace '/', '_')
	$units | Group-Object Batch | Sort-Object { $i = [array]::IndexOf($order, $_.Name); if ($i -lt 0) { $order.Count } else { $i } }, Name | ForEach-Object { '{0} {1}' -f $_.Name, $_.Count }
	return
}

if ($ReviewRound)
{
	if (-not (Test-Path -LiteralPath $baselineFile)) { throw 'no -Batch run has written Temp/Sweep/Baseline.txt' }
	$baselineInfo = Read-SweepBaseline -SkipHead
	$baseline = $baselineInfo.Engine
	$closeLine = if (Test-Path -LiteralPath $status) { Get-Content -LiteralPath $status -TotalCount 1 } else { '' }
	if ("$closeLine" -cnotmatch '^CLOSE-DONE ') { throw "Temp/Sweep/Status.txt does not read CLOSE-DONE; run -Close to completion first" }
	Import-Module (Join-Path $root '.agents\scripts\SessionChangeInventory.psm1') -Force
	Import-Module (Join-Path $root '.agents\scripts\ReviewRounds.psm1') -Force
	$chain = Get-ReviewRoundState -RepositoryRoot $root -ChainOnly
	if ($chain.Open) { throw "review round $($chain.Last.Number) is open; close it before the sweep's round" }
	$isRecoveredFreeze = $chain.Readable -and $chain.Last.Phase -ceq 'sweep'
	if ($isRecoveredFreeze)
	{
		# A recovered freeze records the merge base the landing gate evaluates at, not the sweep baseline, so the edits
		# the session inherited from primary since the sweep baseline stay out of the round's diff.
		Assert-SweepHead $baseline -Descendant
		Import-Module (Join-Path $root '.agents\scripts\AgentWorktreeSession.psm1') -Force
		$primaryTip = (Get-AgentWorktreeSessionContext $root).PrimaryTip
		$roundBaselineRaw = git -C $root merge-base HEAD $primaryTip
		if ($LASTEXITCODE -ne 0) { throw "Failed to find the merge base of HEAD and the primary tip $primaryTip (git merge-base exited $LASTEXITCODE)" }
		$roundBaseline = $roundBaselineRaw.Trim()
		git -C $root merge-base --is-ancestor $baseline $roundBaseline
		if ($LASTEXITCODE -ne 0) { throw "a recovered freeze needs the sweep baseline to be an ancestor of the session's merge base with primary; $baseline is not an ancestor of $roundBaseline" }
		$checks = & pwsh -NoProfile -NonInteractive -File (Join-Path $root '.agents\scripts\Invoke-StaticChecks.ps1') -RepositoryRoot $root -Baseline $roundBaseline -IncludeUntracked
		if ($LASTEXITCODE -ne 0) { throw "the static checks exited $LASTEXITCODE against $roundBaseline; fix what they report, then rerun -ReviewRound: $($checks -join "`n")" }
	}
	else
	{
		Assert-SweepHead $baseline
		$roundBaseline = $baseline
	}
	Assert-SweepPrivateBaselines $baselineInfo -AllowDescendant:$isRecoveredFreeze
	$deferredNorm = Get-SweepDeferredRelPath
	$validLedgers = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
	[void]$validLedgers.Add($deferredNorm)
	foreach ($repo in $privateRepos) { [void]$validLedgers.Add("$($repo.Prefix)$deferredNorm") }
	$ledgerMatch = [regex]::Match("$closeLine", '(?:^|\s)ledger=(.+)$')
	if (-not $ledgerMatch.Success)
	{
		throw "Temp/Sweep/Status.txt CLOSE-DONE line is missing its ledger= list; rerun -Close first"
	}
	$rawLedgers = @($ledgerMatch.Groups[1].Value.Trim() -split ',')
	$allowedUntracked = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
	foreach ($rawLedger in $rawLedgers)
	{
		$recordedLedger = ($rawLedger.Trim() -replace '\\', '/') -replace '^\./', ''
		if (-not $recordedLedger -or -not $validLedgers.Contains($recordedLedger))
		{
			throw "Temp/Sweep/Status.txt CLOSE-DONE ledger path '$recordedLedger' is not a valid deferred-fixes ledger for '$specRel'"
		}
		[void]$allowedUntracked.Add($recordedLedger)
	}
	[void]$allowedUntracked.Add($specRel)
	$unexpectedUntracked = [Collections.Generic.List[string]]::new()
	$engineUntrackedRun = Invoke-AgentProcess 'git' @('-C', $root, 'ls-files', '--others', '--exclude-standard', '-z') $root
	if ($engineUntrackedRun.ExitCode -ne 0) { throw "Failed to check untracked files in '$root' (git ls-files exited $($engineUntrackedRun.ExitCode)): $($engineUntrackedRun.Stderr.Trim())" }
	foreach ($uPath in ($engineUntrackedRun.Stdout -split "`0"))
	{
		if (-not $uPath) { continue }
		$inPrivateClone = $false
		foreach ($repo in $privateRepos)
		{
			if ($uPath -ceq $repo.Prefix -or $uPath.StartsWith($repo.Prefix, [StringComparison]::Ordinal))
			{
				$inPrivateClone = $true
				break
			}
		}
		if ($inPrivateClone) { continue }
		if ($allowedUntracked.Contains($uPath)) { continue }
		$unexpectedUntracked.Add($uPath)
	}
	foreach ($repo in $privateRepos)
	{
		$repoUntrackedRun = Invoke-AgentProcess 'git' @('-C', $repo.Root, 'ls-files', '--others', '--exclude-standard', '-z') $repo.Root
		if ($repoUntrackedRun.ExitCode -ne 0) { throw "Failed to check untracked files in private project '$($repo.Name)' (git ls-files exited $($repoUntrackedRun.ExitCode)): $($repoUntrackedRun.Stderr.Trim())" }
		foreach ($uPath in ($repoUntrackedRun.Stdout -split "`0"))
		{
			if (-not $uPath) { continue }
			$worktreeRelPath = "$($repo.Prefix)$uPath"
			if ($allowedUntracked.Contains($worktreeRelPath)) { continue }
			$unexpectedUntracked.Add($worktreeRelPath)
		}
	}
	if ($unexpectedUntracked.Count -gt 0)
	{
		throw "Cannot freeze sweep review round with untracked file(s) outside the recorded sweep ledger(s) and spec: $($unexpectedUntracked -join ', '); remove or commit them first"
	}
	# One read of the ref: the parent comes from it and the compare-and-swap from its Tip.
	$engineOld = $chain.Tip
	$parent = if ($chain.Readable) { $chain.Last.Close.Commit } else { (git -C $root rev-parse --verify 'HEAD^{commit}').Trim() }
	$privateSnapshots = @(New-ReviewRoundPrivateProjectSnapshots $root $chain.Number)
	$tree = New-ReviewRoundTree $root
	$snapshot = New-ReviewRoundCommit $root $tree $parent (Format-ReviewRoundSnapshotMessage $chain.Number $roundBaseline 'sweep' 'ordinary' 0 @() $privateSnapshots)
	$closeCommit = New-ReviewRoundCommit $root $tree $snapshot (Format-ReviewRoundCloseMessage $chain.Number @() 'done')
	foreach ($p in $privateSnapshots)
	{
		if (-not (Update-ReviewRoundRef $p.Root $p.Commit $p.Old)) { throw "the $($p.Name) clone's refs/worktree/review-rounds moved; rerun -ReviewRound" }
	}
	if (-not (Update-ReviewRoundRef $root $closeCommit $engineOld)) { throw 'refs/worktree/review-rounds moved; rerun -ReviewRound' }
	"round $($chain.Number) closed: done"
	return
}

if ($StaticChecks)
{
	if (-not (Test-Path -LiteralPath $baselineFile)) { throw 'no -Batch run has written Temp/Sweep/Baseline.txt' }
	$baselineInfo = Read-SweepBaseline -SkipHead
	$engineSweepBaseline = $baselineInfo.Engine
	Assert-SweepHead $engineSweepBaseline -Descendant
	Import-Module (Join-Path $root '.agents\scripts\AgentWorktreeSession.psm1') -Force
	$sessionBaseline = (Get-AgentWorktreeSessionContext $root).Baseline
	if ([string]::IsNullOrWhiteSpace($sessionBaseline)) { throw "Could not resolve session baseline for '$root'" }

	$effectiveEngineSweepBaseline = $null
	$hasEnginePreSweep = $false
	if ($engineSweepBaseline -ceq $sessionBaseline)
	{
		$effectiveEngineSweepBaseline = $engineSweepBaseline
		$hasEnginePreSweep = $false
	}
	else
	{
		git -C $root merge-base --is-ancestor $sessionBaseline $engineSweepBaseline
		if ($LASTEXITCODE -eq 0)
		{
			$effectiveEngineSweepBaseline = $engineSweepBaseline
			$hasEnginePreSweep = $true
		}
		else
		{
			git -C $root merge-base --is-ancestor $engineSweepBaseline $sessionBaseline
			if ($LASTEXITCODE -eq 0)
			{
				$effectiveEngineSweepBaseline = $sessionBaseline
				$hasEnginePreSweep = $false
			}
			else
			{
				throw "Cannot establish ancestry between session baseline $sessionBaseline and sweep baseline $engineSweepBaseline"
			}
		}
	}

	Assert-SweepPrivateBaselines $baselineInfo -AllowDescendant
	Import-Module (Join-Path $root '.agents\scripts\StaticChecks.psm1') -Force
	Import-Module (Join-Path $root '.agents\scripts\SessionChangeInventory.psm1') -Force

	$result = Invoke-StaticChecks -RepositoryRoot $root -Baseline $sessionBaseline -IncludeUntracked
	$utf8NoBom = [Text.UTF8Encoding]::new($false)
	$writeStdout = {
		param([string] $Text)
		$stream = [Console]::OpenStandardOutput()
		$bytes = $utf8NoBom.GetBytes($Text)
		$stream.Write($bytes, 0, $bytes.Length)
		$stream.Flush()
	}

	if ($result.status -ceq 'pass')
	{
		& $writeStdout (Format-StaticChecksOutput $result)
		exit 0
	}
	if ($result.status -cne 'fail')
	{
		& $writeStdout ("blocking overall: status=$($result.status) code=$($result.code)`n" + (Format-StaticChecksOutput $result))
		exit 2
	}

	$sweepInv = Get-SessionChangeInventory -RepositoryRoot $root -Baseline $effectiveEngineSweepBaseline -IncludeUntracked
	if ($null -eq $sweepInv -or $sweepInv.status -cne 'pass')
	{
		$reason = if ($null -ne $sweepInv) { "$($sweepInv.code): $($sweepInv.message)" } else { 'no result returned' }
		throw "Sweep-owned change inventory unavailable: $reason"
	}
	$sweepOwnedPaths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	foreach ($entry in $sweepInv.entries)
	{
		if (-not [string]::IsNullOrEmpty($entry.path)) { [void]$sweepOwnedPaths.Add($entry.path) }
		if (-not [string]::IsNullOrEmpty($entry.oldPath)) { [void]$sweepOwnedPaths.Add($entry.oldPath) }
	}

	$preSweepPaths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	if ($hasEnginePreSweep)
	{
		$preInv = Get-SessionChangeInventory -RepositoryRoot $root -Baseline $sessionBaseline -Head $effectiveEngineSweepBaseline
		if ($null -eq $preInv -or $preInv.status -cne 'pass')
		{
			$reason = if ($null -ne $preInv) { "$($preInv.code): $($preInv.message)" } else { 'no result returned' }
			throw "Pre-sweep change inventory unavailable: $reason"
		}
		foreach ($entry in $preInv.entries)
		{
			$inPrivate = $false
			foreach ($repo in $privateRepos)
			{
				if ((-not [string]::IsNullOrEmpty($entry.path) -and $entry.path.StartsWith($repo.Prefix, [StringComparison]::Ordinal)) -or
					(-not [string]::IsNullOrEmpty($entry.oldPath) -and $entry.oldPath.StartsWith($repo.Prefix, [StringComparison]::Ordinal)))
				{
					$inPrivate = $true
					break
				}
			}
			if ($inPrivate) { continue }
			if (-not [string]::IsNullOrEmpty($entry.path)) { [void]$preSweepPaths.Add($entry.path) }
			if (-not [string]::IsNullOrEmpty($entry.oldPath)) { [void]$preSweepPaths.Add($entry.oldPath) }
		}
	}

	$classification = Resolve-SweepStaticCheckClassification $result $sweepOwnedPaths $preSweepPaths
	$prefixText = ($classification.Lines -join "`n") + "`n"
	& $writeStdout ($prefixText + (Format-StaticChecksOutput $result))
	exit $classification.ExitCode
}

if (-not $Model) { throw '-Model is required with -Batch and -Close' }

# Fills the template's {{KEY}} placeholders and runs it on Codex, up to $MaxAttempts attempts; true when the run wrote $Out.
function Invoke-SweepCodex([string] $Template, [string] $Out, [string] $Sandbox, [hashtable] $Vars, [string] $Root, [string] $Model, [int] $MaxAttempts = 2)
{
	Import-Module (Join-Path $Root '.agents\scripts\AgentScriptCommon.psm1')
	$prompt = Get-Content -Raw $Template
	if ($Vars.Count -gt 0)
	{
		$pattern = '\{\{(' + (($Vars.Keys | ForEach-Object { [regex]::Escape($_) }) -join '|') + ')\}\}'
		$prompt = $prompt -creplace $pattern, { [string] $Vars[$_.Groups[1].Value] }
	}
	$codex = (Get-Command codex).Source
	$arguments = Get-AgentCodexExecArguments `
		-Sandbox $Sandbox `
		-Worktree $Root `
		-Model $Model `
		-Effort 'high' `
		-OutFile $Out
	for ($attempt = 1; $attempt -le $MaxAttempts; $attempt++)
	{
		$prompt | & $codex @arguments 2> "$Out.stderr.txt" | Out-Null
		if ($LASTEXITCODE -eq 0 -and (Test-Path $Out)) { return $true }
	}
	return $false
}

# The body of one ## section of a Codex output, or nothing when it is absent or none.
function Get-Section([string] $Path, [string] $Heading)
{
	$text = Get-Content -Raw $Path
	$m = [regex]::Match($text, "(?ms)^## $Heading\s*\r?\n(.*?)(?=^## |^FIX-DONE|^PROPAGATE-DONE)")
	$body = $m.Groups[1].Value.Trim()
	if ($body -and $body -notmatch '^(-\s*)?none$') { return $body }
}

# The final non-empty line (trailing whitespace trimmed) of a Codex output when it matches $Pattern, or $null.
function Get-SweepReceiptLine([string] $Path, [string] $Pattern)
{
	if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return $null }
	$last = Get-Content -LiteralPath $Path | ForEach-Object { $_.TrimEnd() } | Where-Object { $_ } | Select-Object -Last 1
	if ($last -and ($last -cmatch $Pattern)) { return $last }
	return $null
}

# The build fields main branches on, from the C++ files changed since the given commit: Client and Server for any
# change, DataPacker when one is under DataPacker/ or Common/ (DataPacker's Pch.h includes Common.h), WorktreeCli and
# AgentHarness when one is under Tools/ or is Common/Sha256Hasher.h or Common/ProcessPriority.h (ToolCommon includes
# them by path) or Common/DebugDefines.h (the tools force-include it), and the Profile build when one now mentions
# BT_PROFILE.
function Get-BuildFields([string] $EngineSince, [hashtable] $PrivateSince = @{})
{
	$cpp = [Collections.Generic.List[string]]::new()
	$profiledSet = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	$engineCpp = @(git -C $root diff --name-only $EngineSince -- '*.h' '*.cpp')
	if ($LASTEXITCODE -ne 0) { throw "Failed to diff C++ files in '$root' against $EngineSince (git diff exited $LASTEXITCODE)" }
	foreach ($path in $engineCpp) { if ($path) { $cpp.Add($path) } }
	if ($engineCpp.Count -gt 0)
	{
		# Greps every C++ file rather than passing the changed paths, which can exceed the command-line length limit.
		$engineProfiled = @(git -C $root grep -l 'BT_PROFILE' -- '*.h' '*.cpp')
		if ($LASTEXITCODE -gt 1) { throw "Failed to search BT_PROFILE in '$root' (git grep exited $LASTEXITCODE)" }
		foreach ($path in $engineProfiled) { if ($path) { [void]$profiledSet.Add($path) } }
	}
	foreach ($repo in $privateRepos)
	{
		if (-not $PrivateSince.ContainsKey($repo.Name)) { continue }
		$repoSince = $PrivateSince[$repo.Name]
		$repoCpp = @(git -C $repo.Root diff --name-only $repoSince -- '*.h' '*.cpp')
		if ($LASTEXITCODE -ne 0) { throw "Failed to diff C++ files in private project '$($repo.Name)' against $repoSince (git diff exited $LASTEXITCODE)" }
		if ($repoCpp.Count -eq 0) { continue }
		foreach ($path in $repoCpp) { if ($path) { $cpp.Add("$($repo.Prefix)$path") } }
		$repoProfiled = @(git -C $repo.Root grep -l 'BT_PROFILE' -- '*.h' '*.cpp')
		if ($LASTEXITCODE -gt 1) { throw "Failed to search BT_PROFILE in private project '$($repo.Name)' (git grep exited $LASTEXITCODE)" }
		foreach ($path in $repoProfiled) { if ($path) { [void]$profiledSet.Add("$($repo.Prefix)$path") } }
	}
	if ($cpp.Count -eq 0) { return 'cpp=no builds=none profile=no' }
	$builds = @('Client', 'Server')
	if ($cpp | Where-Object { $_ -match '^(DataPacker|Common)/' }) { $builds += 'DataPacker' }
	if ($cpp | Where-Object { $_.StartsWith('Tools/') -or $_ -eq 'Common/Sha256Hasher.h' -or $_ -eq 'Common/ProcessPriority.h' -or $_ -eq 'Common/DebugDefines.h' }) { $builds += 'WorktreeCli', 'AgentHarness' }
	$profileBuild = if ($cpp | Where-Object { $profiledSet.Contains($_) }) { 'yes' } else { 'no' }
	return "cpp=yes builds=$($builds -join ',') profile=$profileBuild"
}

function Read-SweepStartSnapshot([string] $Path)
{
	$lines = @(Get-Content -LiteralPath $Path)
	$engineSha = if ($lines.Count -ge 1) { $lines[0].Trim() } else { '' }
	$privateShas = @{}
	for ($i = 1; $i -lt $lines.Count; $i++)
	{
		$m = [regex]::Match($lines[$i].Trim(), '^Private:\s+(.+)\s+([0-9a-fA-F]{40})$')
		if ($m.Success) { $privateShas[$m.Groups[1].Value] = $m.Groups[2].Value }
	}
	return [pscustomobject]@{ Engine = $engineSha; Private = $privateShas }
}

if ($Close)
{
	# Every failure writes CLOSE-FAILED <run>, so main's wait on Status.txt always ends.
	New-Item -ItemType Directory -Force -Path $sweep | Out-Null
	$closeRun = 'Baseline'
	try
	{
		if (-not (Test-Path -LiteralPath $baselineFile)) { throw 'no -Batch run has written Temp/Sweep/Baseline.txt' }
		$baselineInfo = Read-SweepBaseline
		$baseline = $baselineInfo.Engine
		"RUNNING close $(Get-Date -Format s)" | Set-Content $status
		$repoBaselineLines = [Collections.Generic.List[string]]::new()
		$repoBaselineLines.Add("- ``.`` (engine): baseline ``$baseline``")
		foreach ($repo in $privateRepos)
		{
			if ($baselineInfo.Private.ContainsKey($repo.Name))
			{
				$repoRel = $repo.Prefix.TrimEnd('/')
				$repoBaselineLines.Add("- ``$repoRel`` ($($repo.Name)): baseline ``$($baselineInfo.Private[$repo.Name])``")
			}
		}
		$vars = @{ ROOT = $root; TYPE = $typeRel; SPEC = $specRel; REPOS = ($repoBaselineLines -join "`n") }

		$closeRun = 'Cleanup'
		$cleanupOut = Join-Path $sweep 'Cleanup.md'
		if (-not ((Test-Path $cleanupOut) -and (Select-String -Quiet -SimpleMatch 'CLEANUP-DONE' $cleanupOut)))
		{
			if (-not ((Invoke-SweepCodex (Join-Path $promptDir 'Cleanup.md') $cleanupOut 'workspace-write' $vars $root $Model) -and (Select-String -Quiet -SimpleMatch 'CLEANUP-DONE' $cleanupOut))) { throw 'no CLEANUP-DONE output' }
		}

		$closeRun = 'Ordering'
		$buildFields = Get-BuildFields $baseline $baselineInfo.Private
		$ordering = 0
		if ($buildFields.StartsWith('cpp=yes'))
		{
			$orderingOut = Join-Path $sweep 'Ordering.md'
			if (-not ((Test-Path $orderingOut) -and (Select-String -Quiet 'ORDERING-DONE findings=(\d+)' $orderingOut)))
			{
				if (-not ((Invoke-SweepCodex (Join-Path $promptDir 'Ordering.md') $orderingOut 'read-only' $vars $root $Model) -and (Select-String -Quiet 'ORDERING-DONE findings=(\d+)' $orderingOut))) { throw 'no ORDERING-DONE findings=<n> output' }
			}
			$ordering = [int] (Select-String 'ORDERING-DONE findings=(\d+)' $orderingOut).Matches[0].Groups[1].Value
		}

		$closeRun = 'Ledger'
		# Writes each owning repository's deferred findings into its own deferred-fixes record as one
		# ## <Spec file stem> section, replacing that section wholesale so a rerun never duplicates it
		# and private findings never enter the public engine tree.
		$specStem = [IO.Path]::GetFileNameWithoutExtension($specRel)
		$deferred = Get-SweepDeferredRelPath
		$ledgerPath = Join-Path $sweep 'Ledger.md'
		$ledgerText = if (Test-Path $ledgerPath) { (Get-Content -Raw $ledgerPath) -replace '\r\n', "`n" } else { '' }
		function Get-PathOwnerKey([string] $Path)
		{
			$norm = ($Path -replace '\\', '/') -replace '^\./', ''
			foreach ($repo in $privateRepos)
			{
				$repoDir = $repo.Prefix.TrimEnd('/')
				if ($norm -ceq $repoDir -or $norm.StartsWith($repo.Prefix, [StringComparison]::Ordinal)) { return $repo.Name }
			}
			return ''
		}
		function Resolve-LedgerOwnerKey([string] $OwnerKey)
		{
			if (-not $OwnerKey -and $null -ne $specOwnerRepo) { return $specOwnerRepo.Name }
			return $OwnerKey
		}
		function Get-DeclinedBulletPath([string] $Line)
		{
			$rawField = $null
			if ($Line -match '^-\s+[^|]+\|\s*`([^`]+)`') { $rawField = $Matches[1] }
			elseif ($Line -match '^-\s+[^|]+\|\s*([^|\r\n]+?)\s*(?:\||$)') { $rawField = $Matches[1] }
			elseif ($Line -match '^-\s+(?:[^`\s]+\s+)?`([^`]+)`') { $rawField = $Matches[1] }
			elseif ($Line -match '^-\s+(?:[A-Za-z0-9._-]+\s+)?([^\s|]+[/\\][^\s|]+)') { $rawField = $Matches[1] }
			if (-not $rawField) { return $null }
			$candidate = ($rawField.Trim() -replace ':\d+(?:[:-]\d+)?$', '')
			if (-not $candidate) { return $null }
			return $candidate
		}
		function Add-RoutedLedgerBullets([string] $Heading, [string] $Body)
		{
			$bulletGroups = [Collections.Generic.List[Collections.Generic.List[string]]]::new()
			foreach ($line in ($Body -split "`n"))
			{
				if ($line -match '^- ' -or $bulletGroups.Count -eq 0)
				{
					$group = [Collections.Generic.List[string]]::new()
					$bulletGroups.Add($group)
				}
				$bulletGroups[$bulletGroups.Count - 1].Add($line)
			}
			$bulletsByOwner = @{}
			foreach ($group in $bulletGroups)
			{
				$targetOwners = [Collections.Generic.List[string]]::new()
				if ($null -ne $specOwnerRepo)
				{
					$targetOwners.Add($specOwnerRepo.Name)
				}
				else
				{
					$involvedPrivate = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
					$firstLine = $group[0]
					$bulletText = $group -join "`n"
					$bulletPath = if ($firstLine -match '^- ') { Get-DeclinedBulletPath $firstLine } else { $null }
					if ($null -ne $bulletPath)
					{
						$pathOwner = Get-PathOwnerKey $bulletPath
						if ($pathOwner) { [void]$involvedPrivate.Add($pathOwner) }
					}
					foreach ($repo in $privateRepos)
					{
						if ($bulletText -imatch "(?<![A-Za-z0-9._-])$([regex]::Escape($repo.Name))(?![A-Za-z0-9._-])")
						{
							[void]$involvedPrivate.Add($repo.Name)
						}
					}
					if ($involvedPrivate.Count -gt 0)
					{
						foreach ($repo in $privateRepos)
						{
							if ($involvedPrivate.Contains($repo.Name)) { $targetOwners.Add($repo.Name) }
						}
					}
					else
					{
						$targetOwners.Add('')
					}
				}
				foreach ($ownerKey in $targetOwners)
				{
					if (-not $bulletsByOwner.ContainsKey($ownerKey)) { $bulletsByOwner[$ownerKey] = [Collections.Generic.List[string]]::new() }
					foreach ($groupLine in $group) { $bulletsByOwner[$ownerKey].Add($groupLine) }
				}
			}
			foreach ($ownerKey in $bulletsByOwner.get_Keys())
			{
				if (-not $entriesByOwner.ContainsKey($ownerKey)) { $entriesByOwner[$ownerKey] = [Collections.Generic.List[string]]::new() }
				$entriesByOwner[$ownerKey].Add("#### $Heading`n$(($bulletsByOwner[$ownerKey] -join "`n").TrimEnd())")
			}
		}
		$entriesByOwner = @{}
		foreach ($m in [regex]::Matches($ledgerText, '(?ms)^### ([^\n]+)\n(.*?)(?=^### |\z)'))
		{
			$heading = $m.Groups[1].Value.Trim()
			$body = $m.Groups[2].Value.TrimEnd()
			$propMatch = [regex]::Match($heading, '^(.+?)\s+propagation\s+\(declined\)$')
			if ($propMatch.Success)
			{
				Add-RoutedLedgerBullets $heading $body
				continue
			}
			$unitMatch = [regex]::Match($heading, '^(.+?)\s+\((out-of-bound|declined)\)$')
			$ownerKey = Resolve-LedgerOwnerKey $(if ($unitMatch.Success) { Get-PathOwnerKey $unitMatch.Groups[1].Value } else { '' })
			if ($ownerKey -ceq '')
			{
				Add-RoutedLedgerBullets $heading $body
			}
			else
			{
				if (-not $entriesByOwner.ContainsKey($ownerKey)) { $entriesByOwner[$ownerKey] = [Collections.Generic.List[string]]::new() }
				$entriesByOwner[$ownerKey].Add("#### $heading`n$body")
			}
		}
		if ($entriesByOwner.Count -eq 0)
		{
			$unitOwners = @($units | ForEach-Object { Get-PathOwnerKey $_.Stem } | Select-Object -Unique)
			$defaultOwner = Resolve-LedgerOwnerKey $(if ($unitOwners.Count -eq 1) { $unitOwners[0] } else { '' })
			$entriesByOwner[$defaultOwner] = [Collections.Generic.List[string]]::new()
		}
		$ownerOrder = [Collections.Generic.List[string]]::new()
		if ($entriesByOwner.ContainsKey('')) { $ownerOrder.Add('') }
		foreach ($repo in $privateRepos) { if ($entriesByOwner.ContainsKey($repo.Name)) { $ownerOrder.Add($repo.Name) } }
		$writtenLedgers = [Collections.Generic.List[string]]::new()
		foreach ($ownerKey in $ownerOrder)
		{
			$ownerEntries = @($entriesByOwner[$ownerKey])
			$outOfBound = @($ownerEntries | Where-Object { $_ -match '\A#### [^\n]*\(out-of-bound\)' })
			$declined = @($ownerEntries | Where-Object { $_ -notmatch '\A#### [^\n]*\(out-of-bound\)' })
			$section = "## $specStem`n`n### Out of the fix bound`n`n$(if ($outOfBound) { $outOfBound -join "`n`n" } else { 'none' })`n`n### Declined`n`n$(if ($declined) { $declined -join "`n`n" } else { 'none' })`n"
			$recordRoot = if ($ownerKey) { ($privateRepos | Where-Object { $_.Name -ceq $ownerKey } | Select-Object -First 1).Root } else { $root }
			$recordPath = Join-Path $recordRoot $deferred
			$recordDir = [IO.Path]::GetDirectoryName($recordPath)
			if ($recordDir) { New-Item -ItemType Directory -Force -Path $recordDir | Out-Null }
			$record = if (Test-Path -LiteralPath $recordPath) { (Get-Content -Raw -LiteralPath $recordPath) -replace '\r\n', "`n" } else { "# ${specStem}: deferred fixes`n" }
			$existing = [regex]::Match($record, "(?ms)^## $([regex]::Escape($specStem))[ \t]*\n.*?(?=^## |\z)")
			if ($existing.Success) { $record = $record.Remove($existing.Index, $existing.Length).Insert($existing.Index, "$section`n") }
			else { $record = $record.TrimEnd() + "`n`n$section" }
			[IO.File]::WriteAllText($recordPath, $record.TrimEnd() + "`n", [Text.UTF8Encoding]::new($false))
			$writtenLedgers.Add(([IO.Path]::GetRelativePath($root, $recordPath) -replace '\\', '/'))
		}

		$closeRun = 'Report'
		$unitLines = @{}
		if (Test-Path (Join-Path $sweep 'Progress.md'))
		{
			foreach ($m in (Select-String '^unit (\S+) (FIX-DONE.*)$' (Join-Path $sweep 'Progress.md'))) { $unitLines[$m.Matches[0].Groups[1].Value] = $m.Matches[0].Groups[2].Value }
		}
		$applied = 0
		foreach ($line in $unitLines.Values) { if ($line -match 'applied=(\d+)') { $applied += [int] $Matches[1] } }
		$deferredCount = [regex]::Matches($ledgerText, '(?m)^- ').Count
		"CLOSE-DONE units=$($unitLines.Count) applied=$applied deferred=$deferredCount ordering=$ordering $buildFields ledger=$($writtenLedgers -join ',')" | Set-Content $status
	}
	catch
	{
		"CLOSE-FAILED $closeRun $($_.Exception.Message)" | Set-Content $status
	}
	return
}

$batchUnits = @($units | Where-Object { $_.Batch -ceq $Batch -and (-not $Unit -or $_.Stem -ceq $Unit) })
if ($batchUnits.Count -eq 0) { throw "no units for batch '$Batch' unit '$Unit'" }
if (Test-Path -LiteralPath $baselineFile)
{
	$baselineInfo = Read-SweepBaseline
	New-Item -ItemType Directory -Force -Path (Join-Path $sweep 'units') | Out-Null
}
else
{
	$privatePrefixes = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	foreach ($repo in $privateRepos) { [void]$privatePrefixes.Add($repo.Prefix) }
	$engineIgnoreSpec = if ($null -eq $specOwnerRepo) { $specRel } else { '' }
	$dirty = @(Get-SweepDirtyPaths $root "'$root'" $privatePrefixes $engineIgnoreSpec)
	if ($dirty.Count -gt 0) { throw "Cannot start a new sweep with uncommitted or untracked changes: $($dirty -join '; '); commit, stash, or revert them first" }
	$headRaw = git -C $root rev-parse HEAD
	if ($LASTEXITCODE -ne 0) { throw "Failed to resolve HEAD in '$root' (git rev-parse HEAD exited $LASTEXITCODE)" }
	$headSha = $headRaw.Trim()
	$baselineLines = [Collections.Generic.List[string]]::new()
	$baselineLines.Add($headSha)
	$baselineLines.Add($specRel)
	$privateBaselines = @{}
	foreach ($repo in $privateRepos)
	{
		$repoIgnoreSpec = if ($null -ne $specOwnerRepo -and $repo.Name -ceq $specOwnerRepo.Name) { [IO.Path]::GetRelativePath($specOwnerRepo.Root, $specFull) -replace '\\', '/' } else { '' }
		$repoDirty = @(Get-SweepDirtyPaths $repo.Root "private project '$($repo.Name)'" $null $repoIgnoreSpec)
		if ($repoDirty.Count -gt 0) { throw "Cannot start a new sweep with uncommitted or untracked changes in private project '$($repo.Name)': $($repoDirty -join '; '); commit, stash, or revert them first" }
		$repoHeadRaw = git -C $repo.Root rev-parse --verify --quiet 'HEAD^{commit}'
		if ($LASTEXITCODE -eq 0 -and $repoHeadRaw)
		{
			$repoHeadSha = $repoHeadRaw.Trim()
			$ahead = @(git -C $repo.Root rev-list '@{upstream}..HEAD' 2>$null)
			if ($LASTEXITCODE -ne 0) { throw "Failed to check commits ahead of upstream in private project '$($repo.Name)' (git rev-list @{upstream}..HEAD exited $LASTEXITCODE)" }
			if ($ahead.Count -gt 0)
			{
				throw "Cannot start a new sweep while private project '$($repo.Name)' has $($ahead.Count) unlanded commit(s) ahead of @{upstream}; land or reset them first"
			}
			$baselineLines.Add("Private: $($repo.Name) $repoHeadSha")
			$privateBaselines[$repo.Name] = $repoHeadSha
		}
		else { throw "Private project repository '$($repo.Name)' at '$($repo.Root)' has no initial commit (unborn HEAD)" }
	}
	New-Item -ItemType Directory -Force -Path (Join-Path $sweep 'units') | Out-Null
	$baselineLines | Set-Content -LiteralPath $baselineFile
	$baselineInfo = [pscustomobject]@{ Engine = $headSha; Private = $privateBaselines }
}
# The batch-start snapshot: a commit of the tracked working tree before any unit runs, or HEAD when that tree is
# clean. git stash create stores nothing in refs/stash.
$startFile = Join-Path $sweep "$Batch.start.txt"
if (-not (Test-Path -LiteralPath $startFile))
{
	$start = git -C $root stash create; if (-not $start) { $start = git -C $root rev-parse HEAD }
	$startLines = [Collections.Generic.List[string]]::new()
	$startLines.Add($start.Trim())
	foreach ($repo in $privateRepos)
	{
		git -C $repo.Root rev-parse --verify --quiet 'HEAD^{commit}' *> $null
		if ($LASTEXITCODE -ne 0)
		{
			throw "Private project repository '$($repo.Name)' at '$($repo.Root)' has no initial commit (unborn HEAD)"
		}
		$repoStart = git -C $repo.Root stash create; if (-not $repoStart) { $repoStart = git -C $repo.Root rev-parse HEAD }
		$startLines.Add("Private: $($repo.Name) $($repoStart.Trim())")
	}
	$startLines | Set-Content -LiteralPath $startFile
}
"RUNNING $Batch $(Get-Date -Format s) units=$($batchUnits.Count)" | Set-Content $status

$unitDiffCmds = @{}
foreach ($u in $batchUnits)
{
	$uOwner = $null
	foreach ($repo in $privateRepos)
	{
		if ($u.Stem.StartsWith($repo.Prefix, [StringComparison]::Ordinal)) { $uOwner = $repo; break }
	}
	if ($null -ne $uOwner)
	{
		$uRepoRel = ($uOwner.Prefix.TrimEnd('/')) -replace "'", "''"
		$uBaseline = if ($baselineInfo.Private.ContainsKey($uOwner.Name)) { $baselineInfo.Private[$uOwner.Name] } else { 'HEAD' }
		$uRepoFiles = @($u.Files | ForEach-Object { "'$($_.Substring($uOwner.Prefix.Length) -replace "'", "''")'" }) -join ' '
		$unitDiffCmds[$u.Stem] = "git --literal-pathspecs -C '$uRepoRel' diff $uBaseline -- $uRepoFiles"
	}
	else
	{
		$uEngineFiles = @($u.Files | ForEach-Object { "'$($_ -replace "'", "''")'" }) -join ' '
		$unitDiffCmds[$u.Stem] = "git --literal-pathspecs diff $($baselineInfo.Engine) -- $uEngineFiles"
	}
}

$findReceiptPattern = '^FIND-DONE findings=(\d+)$'
$fixReceiptPattern = '^FIX-DONE applied=\d+ declined=\d+ crossfile=\d+ oob=\d+$'
$propagateReceiptPattern = '^PROPAGATE-DONE applied=\d+ declined=\d+$'
$invokeSweepCodex = ${function:Invoke-SweepCodex}.ToString()
$getSweepReceiptLine = ${function:Get-SweepReceiptLine}.ToString()
try
{
	$unitOutcome = $batchUnits | ForEach-Object -ThrottleLimit $Throttle -Parallel {
		$u = $_
		$root = $using:root
		$sweep = $using:sweep
		$promptDir = $using:promptDir
		$model = $using:Model
		$findReceiptPattern = $using:findReceiptPattern
		$fixReceiptPattern = $using:fixReceiptPattern
		${function:Invoke-SweepCodex} = $using:invokeSweepCodex
		${function:Get-SweepReceiptLine} = $using:getSweepReceiptLine
		$findOut = Join-Path $sweep "units\$($u.Id).findings.md"
		$fixOut = Join-Path $sweep "units\$($u.Id).fix.md"
		$fileList = ($u.Files | ForEach-Object { "- $_" }) -join "`n"
		$pathArgs = ($u.Files | ForEach-Object { "'$($_ -replace "'", "''")'" }) -join ','
		$diffCmd = ($using:unitDiffCmds)[$u.Stem]

		$vars = @{ ROOT = $root; FILES = $fileList; PATHARGS = $pathArgs; UNIT = $u.Stem; FINDINGS = "Temp/Sweep/units/$($u.Id).findings.md"; TYPE = $using:typeRel; SPEC = $using:specRel; DIFF_CMD = $diffCmd }
		$findReceipt = Get-SweepReceiptLine $findOut $findReceiptPattern
		if (-not $findReceipt)
		{
			$findOk = Invoke-SweepCodex (Join-Path $promptDir 'Find.md') $findOut 'read-only' $vars $root $model
			if ($findOk) { $findReceipt = Get-SweepReceiptLine $findOut $findReceiptPattern }
			if (-not $findReceipt) { Add-Content (Join-Path $sweep 'Failures.txt') "$($u.Stem) FIND failed"; $false; return }
		}
		$fixReceipt = Get-SweepReceiptLine $fixOut $fixReceiptPattern
		if ($fixReceipt) { $true; return }
		if ($findReceipt -match '=0+$')
		{
			$fixReceipt = 'FIX-DONE applied=0 declined=0 crossfile=0 oob=0'
			"# Fix: $($u.Stem)`n`n## Applied`nnone`n`n## Declined`nnone`n`n## Cross-file`nnone`n`n## Out-of-bound`nnone`n`n$fixReceipt" | Set-Content $fixOut
		}
		else
		{
			$fixOk = Invoke-SweepCodex (Join-Path $promptDir 'Fix.md') $fixOut 'workspace-write' $vars $root $model
			if ($fixOk) { $fixReceipt = Get-SweepReceiptLine $fixOut $fixReceiptPattern }
			if (-not $fixReceipt) { Add-Content (Join-Path $sweep 'Failures.txt') "$($u.Stem) FIX failed"; $false; return }
		}
		Add-Content (Join-Path $sweep 'Progress.md') "unit $($u.Stem) $fixReceipt"
		$true
	}
}
catch
{
	if (-not $Unit) { throw }
	$unitOutcome = $false
}

if ($Unit)
{
	if ($unitOutcome -is [bool] -and $unitOutcome) { "UNIT-DONE $Batch $Unit $(Get-Date -Format s)" | Set-Content $status; return }
	"UNIT-FAILED $Batch $Unit $(Get-Date -Format s)" | Set-Content $status
	exit 1
}

$outcomes = @($unitOutcome)
$workersOk = $outcomes.Count -eq $batchUnits.Count
foreach ($outcome in $outcomes) { if (-not ($outcome -is [bool] -and $outcome)) { $workersOk = $false; break } }

# Collect the batch's cross-file, out-of-bound and declined sections.
$crossFile = Join-Path $sweep "$Batch.crossfile.md"
$cross = @(); $ledger = @(); $missing = @()
foreach ($u in $batchUnits)
{
	$findOut = Join-Path $sweep "units\$($u.Id).findings.md"
	$fixOut = Join-Path $sweep "units\$($u.Id).fix.md"
	if (-not (Get-SweepReceiptLine $findOut $findReceiptPattern) -or -not (Get-SweepReceiptLine $fixOut $fixReceiptPattern)) { $missing += $u.Stem; continue }
	$c = Get-Section $fixOut 'Cross-file'
	if ($c) { $cross += "### $($u.Stem)`n$c`n" }
	$o = Get-Section $fixOut 'Out-of-bound'
	if ($o) { $ledger += "### $($u.Stem) (out-of-bound)`n$o`n" }
	$d = Get-Section $fixOut 'Declined'
	if ($d) { $ledger += "### $($u.Stem) (declined)`n$d`n" }
}
if ($missing.Count -gt 0 -or -not $workersOk)
{
	$missingText = if ($missing.Count -gt 0) { $missing -join ',' } else { 'worker-failed' }
	"INCOMPLETE $Batch $(Get-Date -Format s) missing=$missingText" | Set-Content $status
	return
}
# The cross-file file is written once per complete batch, so its absence means the ledger is not yet appended.
if (-not (Test-Path $crossFile)) { foreach ($l in $ledger) { Add-Content (Join-Path $sweep 'Ledger.md') $l } }

$propOut = Join-Path $sweep "$Batch.propagate.md"
if ($cross.Count -gt 0 -and -not (Get-SweepReceiptLine $propOut $propagateReceiptPattern))
{
	"# Cross-file findings: $Batch`n`n$($cross -join "`n")" | Set-Content $crossFile
	$propVars = @{ ROOT = $root; BATCH = $Batch; CROSSFILE = "Temp/Sweep/$Batch.crossfile.md"; TYPE = $typeRel; SPEC = $specRel }
	$propOk = Invoke-SweepCodex (Join-Path $promptDir 'Propagate.md') $propOut 'workspace-write' $propVars $root $Model -MaxAttempts 1
	if (-not $propOk -or -not (Get-SweepReceiptLine $propOut $propagateReceiptPattern)) { "PROPAGATE-FAILED $Batch $(Get-Date -Format s)" | Set-Content $status; return }
	$declined = Get-Section $propOut 'Declined'
	if ($declined) { Add-Content (Join-Path $sweep 'Ledger.md') "### $Batch propagation (declined)`n$declined`n" }
}
elseif ($cross.Count -eq 0 -and -not (Test-Path $crossFile)) { 'none' | Set-Content $crossFile }

$totals = @{ applied = 0; declined = 0; crossfile = 0; oob = 0 }
foreach ($u in $batchUnits)
{
	$line = Get-SweepReceiptLine (Join-Path $sweep "units\$($u.Id).fix.md") $fixReceiptPattern
	foreach ($k in @($totals.Keys)) { if ($line -match "$k=(\d+)") { $totals[$k] += [int] $Matches[1] } }
}
$summary = "units=$($batchUnits.Count) applied=$($totals.applied) declined=$($totals.declined) crossfile=$($totals.crossfile) oob=$($totals.oob)"
Add-Content (Join-Path $sweep 'Progress.md') "batch $Batch phase1+propagate $summary"
$startSnapshot = Read-SweepStartSnapshot $startFile
"BATCH-DONE $Batch $(Get-Date -Format s) $summary $(Get-BuildFields $startSnapshot.Engine $startSnapshot.Private)" | Set-Content $status
