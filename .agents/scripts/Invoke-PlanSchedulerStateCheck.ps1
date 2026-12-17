# Compact scheduler health and landing Executable Plan check: runs WorktreeCli `plan validate`
# (adding `--lint-only` when `-LandingInventoryPath` is supplied) and reports only the decision
# fields plus `unblockedPlans`. The full plan inventory never reaches the caller, so a session
# context stays small no matter how many Plans exist; run this instead of a raw `plan validate`.
[CmdletBinding()]
param(
	[string] $RepositoryRoot,
	[string] $WorktreeCliExecutable,
	[string] $LandingInventoryPath
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Complete-SchedulerState([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message, $Validation = $null, [string[]] $UnblockedPlans = @()) {
	$result = [ordered]@{
		schemaVersion = 'broken-engine-plan-scheduler-state/v3'
		status = $Status
		code = $Code
		message = $Message
		exitCode = $ExitCode
		planCount = 0
		diagnostics = @()
		notices = @()
		healedClaims = @()
		unblockedPlans = @($UnblockedPlans)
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

function Test-ExecutablePlanPath([string] $Path, [Collections.Generic.HashSet[string]] $PrivateProjects) {
	if ([string]::IsNullOrWhiteSpace($Path)) { return $false }
	if ($Path -cmatch '^Documents/Plans/[^/]+/([^/]+\.md)$') {
		return $Matches[1] -cne 'AGENTS.md'
	}
	if ($Path -cmatch '^Projects/([^/]+)/Documents/Plans/[^/]+/([^/]+\.md)$') {
		return $Matches[2] -cne 'AGENTS.md' -and $PrivateProjects.Contains($Matches[1])
	}
	return $false
}

if ([string]::IsNullOrWhiteSpace($RepositoryRoot)) {
	$topLevel = @(& git rev-parse --show-toplevel 2>$null)
	if ($LASTEXITCODE -ne 0 -or $topLevel.Count -eq 0 -or [string]::IsNullOrWhiteSpace([string]$topLevel[0])) { Complete-SchedulerState 1 'error' 'git.no-repository' 'The current directory is not inside a Git repository and no -RepositoryRoot was supplied.' }
	$RepositoryRoot = ([string]$topLevel[0]).Trim()
}
$RepositoryRoot = [IO.Path]::GetFullPath($RepositoryRoot)

$hasLandingInventory = $PSBoundParameters.ContainsKey('LandingInventoryPath')
$deletedPlans = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
$addedOrRenamedInPlans = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)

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
	$landingProps = Get-PropertyNames $inventory.landing
	if (-not ($landingProps -ccontains 'reviewed') -or $null -eq $inventory.landing.reviewed -or -not ($inventory.landing.reviewed -is [object[]])) {
		Complete-SchedulerState 1 'error' 'landing-inventory.invalid' "Landing inventory is missing a 'landing.reviewed' array."
	}

	$privateProjects = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	if ($invProps -ccontains 'privateProjects' -and $null -ne $inventory.privateProjects -and $inventory.privateProjects -is [pscustomobject]) {
		foreach ($prop in $inventory.privateProjects.PSObject.Properties) {
			[void]$privateProjects.Add($prop.Name)
		}
	}

	foreach ($row in $inventory.landing.reviewed) {
		if ($null -eq $row -or -not ($row -is [pscustomobject])) { continue }
		$rowProps = Get-PropertyNames $row
		$rowStatus = if ($rowProps -ccontains 'status' -and $null -ne $row.status) { [string]$row.status } else { '' }
		$rowPath = if ($rowProps -ccontains 'path' -and $null -ne $row.path) { [string]$row.path } else { '' }
		$rowOldPath = if ($rowProps -ccontains 'oldPath' -and $null -ne $row.oldPath) { [string]$row.oldPath } else { '' }
		if ($rowStatus -ceq 'D') {
			if (Test-ExecutablePlanPath $rowPath $privateProjects) { [void]$deletedPlans.Add($rowPath) }
		}
		elseif ($rowStatus -ceq 'A') {
			if (Test-ExecutablePlanPath $rowPath $privateProjects) { [void]$addedOrRenamedInPlans.Add($rowPath) }
		}
		elseif ($rowStatus -cmatch '^R') {
			if (Test-ExecutablePlanPath $rowPath $privateProjects) { [void]$addedOrRenamedInPlans.Add($rowPath) }
			if ($rowOldPath -cne $rowPath -and (Test-ExecutablePlanPath $rowOldPath $privateProjects)) { [void]$deletedPlans.Add($rowOldPath) }
		}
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

$unblockedPlans = [Collections.Generic.List[string]]::new()
if ($hasLandingInventory -and $deletedPlans.Count -gt 0) {
	$staleDependencies = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	if ($properties -ccontains 'notices' -and $null -ne $validation.notices) {
		foreach ($notice in @($validation.notices)) {
			if ($null -eq $notice -or -not ($notice -is [pscustomobject])) { continue }
			$noticeProps = Get-PropertyNames $notice
			if ($noticeProps -ccontains 'code' -and [string]$notice.code -ceq 'stale-dependency' -and $noticeProps -ccontains 'dependency' -and $null -ne $notice.dependency) {
				[void]$staleDependencies.Add([string]$notice.dependency)
			}
		}
	}
	if ($properties -ccontains 'plans' -and $null -ne $validation.plans) {
		foreach ($plan in @($validation.plans)) {
			if ($null -eq $plan -or -not ($plan -is [pscustomobject])) { continue }
			$planProps = Get-PropertyNames $plan
			if (-not ($planProps -ccontains 'path') -or $null -eq $plan.path) { continue }
			$planPath = [string]$plan.path
			if ($addedOrRenamedInPlans.Contains($planPath)) { continue }
			if (-not ($planProps -ccontains 'dependsOn') -or $null -eq $plan.dependsOn) { continue }
			$dependsOn = @($plan.dependsOn)
			if ($dependsOn.Count -eq 0) { continue }
			$hasDeletedDep = $false
			$allStale = $true
			foreach ($dep in $dependsOn) {
				$depPath = [string]$dep
				if ($deletedPlans.Contains($depPath)) { $hasDeletedDep = $true }
				if (-not $staleDependencies.Contains($depPath)) { $allStale = $false; break }
			}
			if ($hasDeletedDep -and $allStale) {
				$unblockedPlans.Add("$planPath — Tier $($plan.tier)")
			}
		}
	}
}

Complete-SchedulerState $exitCode $status $code $message $validation $unblockedPlans.ToArray()
