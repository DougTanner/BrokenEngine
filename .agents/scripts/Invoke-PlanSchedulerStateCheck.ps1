# Compact scheduler health and landing Executable Plan check: runs WorktreeCli `plan validate`
# (adding `--lint-only` when `-LandingInventoryPath` is supplied) and reports only the decision
# fields. The full plan inventory never reaches the caller, so a session context stays small no
# matter how many Plans exist; run this instead of a raw `plan validate`.
#
# With `-LandingInventoryPath` it first judges the inventoried commits, never the working files, by
# Get-FinalizePlanDependencyState (FinalizeWorkflowCommon.psm1). For each `dependsOn` name of a
# deleted or moved Plan, it drops or replaces that name in line 1 of the Plan in the session
# worktree or clone, and exits 2 with `plans.outdated-dependency` and the rows in `updatedPlans`.
# A run past that point lists there every such name the inventoried commits dropped or replaced, so
# a later worker needs no earlier result.
# `plans.worktree-dirty`, exit 2, means a repository to edit held another uncommitted change and
# nothing was written.
# `unblockedPlans` holds exactly the Plans that existed before the landing and whose `dependsOn`
# line it takes from at least one name to none.
[CmdletBinding()]
param(
	[string] $RepositoryRoot,
	[string] $WorktreeCliExecutable,
	[string] $LandingInventoryPath
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

Import-Module (Join-Path $PSScriptRoot 'FinalizeWorkflowCommon.psm1') -Force

function Complete-SchedulerState([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message, $Validation = $null, [string[]] $UnblockedPlans = @(), [object[]] $UpdatedPlans = @()) {
	$result = [ordered]@{
		schemaVersion = 'broken-engine-plan-scheduler-state/v4'
		status = $Status
		code = $Code
		message = $Message
		exitCode = $ExitCode
		planCount = 0
		diagnostics = @()
		notices = @()
		healedClaims = @()
		unblockedPlans = @($UnblockedPlans)
		updatedPlans = @($UpdatedPlans)
	}
	if ($null -ne $Validation) {
		$properties = Get-PropertyNames $Validation
		if ($properties -ccontains 'plans' -and $null -ne $Validation.plans) { $result.planCount = @($Validation.plans).Count }
		foreach ($name in @('diagnostics', 'notices', 'healedClaims')) {
			if ($properties -ccontains $name -and $null -ne $Validation.$name) { $result[$name] = @($Validation.$name) }
		}
	}
	$result | ConvertTo-Json -Compress -Depth 16
	exit $ExitCode
}

function Get-PropertyNames($Object) {
	return @($Object.PSObject.Properties | ForEach-Object { $_.Name })
}

function Test-JsonObject($Value) {
	return $null -ne $Value -and $Value.GetType() -eq [Management.Automation.PSCustomObject]
}

function Resolve-RepoRelativePath([string] $Root, [string] $Candidate) {
	if ([IO.Path]::IsPathRooted($Candidate)) { return [IO.Path]::GetFullPath($Candidate) }
	return [IO.Path]::GetFullPath((Join-Path $Root $Candidate))
}

# The landing's repositories as Get-FinalizePlanDependencyState records, over the ranges `landing.reviewed` reports.
function Get-LandingPlanRecords($Inventory) {
	$base = (Invoke-FinalizeGit $RepositoryRoot @('merge-base', $Inventory.baselineSha, $Inventory.headSha)).Trim()
	$head = $Inventory.headSha
	# Without an engine commit the live primary tip stands in, so a private-only landing sees a peer's deletion.
	if ($base -ceq $head) { $base = $head = $Inventory.baselineSha }
	[pscustomobject]@{ Prefix = ''; Repository = $RepositoryRoot; Base = $base; Head = $head }
	foreach ($project in $Inventory.privateProjects.PSObject.Properties) {
		[pscustomobject]@{ Prefix = "Projects/$($project.Name)/"; Repository = Join-Path $RepositoryRoot "Projects\$($project.Name)"; Base = $project.Value.baselineSha; Head = $project.Value.headSha }
	}
}

function Set-DependencyArray([string] $Text, $Match, [string] $Array) {
	return $Text.Substring(0, $Match.Groups[1].Index) + $Array + $Text.Substring($Match.Groups[1].Index + $Match.Groups[1].Length)
}

# Applies the Outdated rows to line 1 of the Plans in the session worktree and clones. Returns the uncommitted paths that
# stop it, in which case nothing is written. An edit left by an earlier run is not one of them: the file holds the
# computed array and, with the committed array put back, hashes to the committed blob.
function Update-OutdatedDependencies([object[]] $Records, [object[]] $Outdated) {
	$arrayPattern = [regex] '"dependsOn"\s*:\s*(\[(?:\s*"(?:[^"\\]|\\.)*"\s*,?)*\s*\])'
	$utf8 = [Text.UTF8Encoding]::new($false, $true)
	$writes = [ordered]@{}
	$foreignPaths = [Collections.Generic.List[string]]::new()
	$rowsByPlan = @($Outdated | Group-Object -Property plan -CaseSensitive)
	foreach ($record in $Records) {
		$groups = @($rowsByPlan | Where-Object { $(if ($_.Name -cmatch '^Projects/[^/]+/') { $Matches[0] } else { '' }) -ceq $record.Prefix })
		if ($groups.Count -eq 0) { continue }
		$dirty = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		foreach ($row in (Invoke-FinalizeGit $record.Repository @('status', '--porcelain', '-z', '--no-renames', '--untracked-files=all')).Split([char] 0, [StringSplitOptions]::RemoveEmptyEntries)) { [void]$dirty.Add($row.Substring(3)) }
		foreach ($group in $groups) {
			$path = $group.Name.Substring($record.Prefix.Length)
			$file = Join-Path $record.Repository $path
			$committedArray = $arrayPattern.Match((Invoke-FinalizeGit $record.Repository @('show', "$($record.Head):$path"))).Groups[1].Value
			$names = [Collections.Generic.SortedSet[string]]::new([string[]]@($committedArray | ConvertFrom-Json), [StringComparer]::Ordinal)
			foreach ($row in $group.Group) {
				[void]$names.Remove($row.dependency)
				if ($null -ne $row.movedTo) { [void]$names.Add($row.movedTo) }
			}
			$array = "[$(@($names | ForEach-Object { ConvertTo-Json $_ -Compress }) -join ',')]"
			if ($dirty.Contains($path) -and -not (Test-Path -LiteralPath $file -PathType Leaf)) { continue }
			$text = $utf8.GetString([IO.File]::ReadAllBytes($file))
			$match = $arrayPattern.Match($text)
			if (-not $dirty.Contains($path)) {
				if (-not $match.Success) { throw "'$($group.Name)' in the session worktree has no dependsOn array." }
				$writes[$file] = Set-DependencyArray $text $match $array
				continue
			}
			if ($match.Groups[1].Value -cne $array) { continue }
			$restoredFile = Join-Path ([IO.Path]::GetTempPath()) ('be-plan-restored-' + [guid]::NewGuid().ToString('N'))
			try {
				[IO.File]::WriteAllBytes($restoredFile, $utf8.GetBytes((Set-DependencyArray $text $match $committedArray)))
				$restoredBlob = (Invoke-FinalizeGit $record.Repository @('hash-object', "--path=$path", '--', $restoredFile)).Trim()
			}
			finally { [IO.File]::Delete($restoredFile) }
			if ($restoredBlob -ceq (Invoke-FinalizeGit $record.Repository @('rev-parse', "$($record.Head):$path")).Trim()) { [void]$dirty.Remove($path) }
		}
		foreach ($path in $dirty) { $foreignPaths.Add($record.Prefix + $path) }
	}
	if ($foreignPaths.Count -eq 0) {
		foreach ($write in $writes.GetEnumerator()) { [IO.File]::WriteAllBytes($write.Key, $utf8.GetBytes($write.Value)) }
	}
	return $foreignPaths.ToArray()
}

if ([string]::IsNullOrWhiteSpace($RepositoryRoot)) {
	$topLevel = @(& git rev-parse --show-toplevel 2>$null)
	if ($LASTEXITCODE -ne 0 -or $topLevel.Count -eq 0 -or [string]::IsNullOrWhiteSpace([string]$topLevel[0])) { Complete-SchedulerState 1 'error' 'git.no-repository' 'The current directory is not inside a Git repository and no -RepositoryRoot was supplied.' }
	$RepositoryRoot = ([string]$topLevel[0]).Trim()
}
$RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot)

$hasLandingInventory = $PSBoundParameters.ContainsKey('LandingInventoryPath')
$unblockedPlans = @()
$updatedPlans = @()

if ($hasLandingInventory) {
	if ([string]::IsNullOrWhiteSpace($LandingInventoryPath)) {
		Complete-SchedulerState 1 'error' 'landing-inventory.invalid' 'Landing inventory path must not be blank.'
	}
	$inventoryPath = $null
	$inventoryExists = $false
	$inventory = $null
	try {
		$inventoryPath = Resolve-RepoRelativePath $RepositoryRoot $LandingInventoryPath
		$inventoryExists = Test-Path -LiteralPath $inventoryPath -PathType Leaf
		if ($inventoryExists) {
			$inventory = [IO.File]::ReadAllText($inventoryPath) | ConvertFrom-Json -Depth 32 -NoEnumerate -ErrorAction Stop
		}
	}
	catch {
		Complete-SchedulerState 1 'error' 'landing-inventory.invalid' "Landing inventory could not be read or parsed: $($_.Exception.Message)"
	}
	if (-not $inventoryExists) {
		Complete-SchedulerState 1 'error' 'landing-inventory.invalid' "Landing inventory file is missing: '$inventoryPath'."
	}
	if (-not (Test-JsonObject $inventory)) {
		Complete-SchedulerState 1 'error' 'landing-inventory.invalid' 'Landing inventory JSON root must be an object.'
	}
	$invProps = Get-PropertyNames $inventory
	if (-not ($invProps -ccontains 'status') -or -not ($inventory.status -is [string]) -or $inventory.status -cne 'pass') {
		Complete-SchedulerState 1 'error' 'landing-inventory.invalid' "Landing inventory top-level status must be 'pass'."
	}
	if (-not ($invProps -ccontains 'truncated') -or -not ($inventory.truncated -is [bool]) -or $inventory.truncated -ne $false) {
		Complete-SchedulerState 1 'error' 'landing-inventory.invalid' 'Landing inventory top-level truncated must be false.'
	}
	if (-not ($invProps -ccontains 'landing') -or $null -eq $inventory.landing -or -not ($inventory.landing -is [pscustomobject])) {
		Complete-SchedulerState 1 'error' 'landing-inventory.invalid' "Landing inventory is missing the 'landing' object."
	}

	$outdated = @()
	$foreignPaths = @()
	try {
		$records = @(Get-LandingPlanRecords $inventory)
		$state = Get-FinalizePlanDependencyState $records
		$outdated = @($state.Outdated)
		$unblockedPlans = $state.Unblocked
		$updatedPlans = $state.Updated
		if ($outdated.Count -gt 0) { $foreignPaths = @(Update-OutdatedDependencies $records $outdated) }
	}
	catch {
		Complete-SchedulerState 1 'error' 'plans.dependency-check-failed' "Plan dependency check failed: $($_.Exception.Message)"
	}
	if ($foreignPaths.Count -gt 0) {
		Complete-SchedulerState 2 'blocked' 'plans.worktree-dirty' "Outdated Plan dependencies were found, but nothing was edited because these paths hold other uncommitted changes: $($foreignPaths -join ', ')."
	}
	if ($outdated.Count -gt 0) {
		Complete-SchedulerState 2 'blocked' 'plans.outdated-dependency' "The inventoried commits leave $($outdated.Count) dependsOn name(s) of deleted or moved Plans; the Plans in updatedPlans now hold the corrected line 1 in the session worktree and clones. Commit them and repeat the check." -UpdatedPlans $outdated
	}
}

$useDefaultWorktreeCli = [string]::IsNullOrWhiteSpace($WorktreeCliExecutable)
$bootstrapHint = 'Wrappers own AgentTools bootstrap (worktree creation or /reset-worktree); /compile does not provision it.'
$worktreeCli = $WorktreeCliExecutable
$worktreeCliExists = $false
try {
	$worktreeCli = if ($useDefaultWorktreeCli) {
		Join-Path $RepositoryRoot 'Tools\WorktreeCli\Platforms\VisualStudio2026\Output\WorktreeCli.exe'
	}
	else {
		Resolve-RepoRelativePath $RepositoryRoot $WorktreeCliExecutable
	}
	$worktreeCliExists = Test-Path -LiteralPath $worktreeCli -PathType Leaf
}
catch {
	$accessMessage = "The provisioned WorktreeCli could not be accessed: '$worktreeCli' ($($_.Exception.Message))"
	if ($useDefaultWorktreeCli) { $accessMessage = "$accessMessage. $bootstrapHint" }
	Complete-SchedulerState 2 'blocked' 'worktree-cli.missing' $accessMessage
}
if (-not $worktreeCliExists) {
	$missingMessage = "The provisioned WorktreeCli is missing: '$worktreeCli'."
	if ($useDefaultWorktreeCli) { $missingMessage = "$missingMessage $bootstrapHint" }
	Complete-SchedulerState 2 'blocked' 'worktree-cli.missing' $missingMessage
}

$commonLines = @(& git -C $RepositoryRoot rev-parse --path-format=absolute --git-common-dir 2>$null)
if ($LASTEXITCODE -ne 0 -or $commonLines.Count -eq 0 -or [string]::IsNullOrWhiteSpace([string]$commonLines[0])) { Complete-SchedulerState 1 'error' 'git.no-common-directory' "The Git common directory could not be resolved for '$RepositoryRoot'." }
$commonDirectory = ([string]$commonLines[0]).Trim()

$validateArgs = [Collections.Generic.List[string]]::new()
$validateArgs.Add('plan')
$validateArgs.Add('validate')
if ($hasLandingInventory) { $validateArgs.Add('--lint-only') }
$validateArgs.Add('--repo')
$validateArgs.Add($commonDirectory)
$validateArgs.Add('--worktree')
$validateArgs.Add($RepositoryRoot)

$stdout = & $worktreeCli @validateArgs
$exitCode = $LASTEXITCODE
$validation = $null
try { $validation = (@($stdout) -join "`n").Trim() | ConvertFrom-Json -Depth 32 -NoEnumerate -ErrorAction Stop }
catch { Complete-SchedulerState 1 'error' 'worktree-cli.invalid-json' "plan validate exited $exitCode without one JSON result." }
if (-not (Test-JsonObject $validation)) {
	Complete-SchedulerState 1 'error' 'worktree-cli.invalid-json' "plan validate exited $exitCode without one JSON object result."
}
$properties = Get-PropertyNames $validation
$status = if ($properties -ccontains 'status') { [string]$validation.status } else { 'error' }
$code = if ($properties -ccontains 'code') { [string]$validation.code } else { 'missing' }
$message = if ($properties -ccontains 'message') { [string]$validation.message } else { '' }

Complete-SchedulerState $exitCode $status $code $message $validation $unblockedPlans $updatedPlans
