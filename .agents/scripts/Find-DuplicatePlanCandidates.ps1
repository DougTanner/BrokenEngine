# Lists the live Plans for a duplicate check, marking as likely candidates those whose `## Critical files` or
# `## In scope` sections name a path the Plan names. The caller judges them (.agents/references/duplicate-plan-check.md);
# a listed item or a shared path is never itself a duplicate verdict. Read-only: it writes no file, ref, or index entry.
#
# Path mode (authoring) takes the Plan's paths, if any, in -Path, and lists every live Plan except -CompletingPlan, if
# given. Landing mode (/finalize-changes) takes -CandidateCommit and -PrimaryCommit, uses the candidate's sole parent as
# Baseline, and checks each engine Plan (.md other than AGENTS.md under Documents/Plans) the candidate adds, with the
# paths its sections name at the candidate, skipping every row at its own path: a Plan primary also added there blocks
# landing as a path overlap.
#
# Input values and every backticked span without whitespace in those sections are trimmed, '\' becomes '/', and a
# trailing ':<line>' or ':<line>-<line>' list is stripped; sharedPaths is the exact intersection of the two sets.
# The live Plans are the session checkout's (Get-AgentLivePlanPaths), minus engine Plans PrimaryCommit deleted since
# Baseline, with engine Plans PrimaryCommit added or modified since Baseline read at PrimaryCommit, their paths united
# with any checkout copy's. Private-project primaries are not read. In path mode an omitted -Baseline or -PrimaryCommit
# takes the session context's Baseline or PrimaryTip, resolved once.
#
# Stdout is one compressed JSON object: status (pass | error), message, primaryCommit (the resolved PrimaryCommit, the
# revision a primary item is read at; a worktree item is read in the checkout), and in path mode items, one
# { plan, source (worktree | primary), sharedPaths } row per live Plan, sharedPaths empty when it shares no path,
# ordinal by plan with sharedPaths ordinal. Landing mode returns addedPlans instead: one { plan, items } row per added
# Plan, ordinal by plan, its items (possibly empty) in that shape and order, only rows sharing a path.
# Exit 0 on pass, 1 on error.
[CmdletBinding(DefaultParameterSetName = 'Path')]
param(
	[Parameter(ParameterSetName = 'Path')][string[]] $Path,
	[Parameter(ParameterSetName = 'Path')][string] $Baseline,
	[Parameter(ParameterSetName = 'Path')][string] $CompletingPlan,
	[Parameter(Mandatory, ParameterSetName = 'Landing')][string] $CandidateCommit,
	[Parameter(ParameterSetName = 'Path')][Parameter(Mandatory, ParameterSetName = 'Landing')][string] $PrimaryCommit
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1') -Force -DisableNameChecking
Import-Module (Join-Path $PSScriptRoot 'AgentWorktreeSession.psm1') -Force -DisableNameChecking

$landing = $PSCmdlet.ParameterSetName -ceq 'Landing'
$result = [ordered]@{
	status = 'error'
	message = 'The duplicate candidate search did not run.'
	primaryCommit = $null
}
$result[$(if ($landing) { 'addedPlans' } else { 'items' })] = @()

function Complete-Candidates([int] $ExitCode, [string] $Status, [string] $Message) {
	$result.status = $Status
	$result.message = $Message
	[Console]::Out.Write(($result | ConvertTo-Json -Depth 8 -Compress))
	exit $ExitCode
}

function ConvertTo-CandidatePath([string] $Value) {
	return [regex]::Replace($Value.Trim().Replace('\', '/'), ':\d+(?:-\d+)?(?:,\s*\d+(?:-\d+)?)*$', '')
}

# The normalized backticked spans without whitespace inside the text's `## Critical files` and `## In scope` sections.
function Get-PlanSectionPaths([string] $Text) {
	$paths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	$sections = [regex]::Matches($Text.Replace("`r`n", "`n"), '(?ms)^## (?:Critical files|In scope)[ \t]*\n(?<body>.*?)(?=^## |\z)')
	foreach ($section in $sections) {
		foreach ($span in [regex]::Matches($section.Groups['body'].Value, '`([^`]+)`')) {
			$value = $span.Groups[1].Value
			if ($value -match '\s') { continue }
			$normalized = ConvertTo-CandidatePath $value
			if ($normalized.Length -ne 0) { [void] $paths.Add($normalized) }
		}
	}
	return , $paths
}

function Invoke-CandidateGit([string] $Root, [string[]] $Arguments) {
	$run = Invoke-AgentProcess 'git' (@('-C', $Root) + $Arguments) $Root
	if ($run.ExitCode -ne 0) { throw "git $($Arguments -join ' ') failed with exit $($run.ExitCode): $($run.Stderr.Trim())" }
	return $run.Stdout
}

# The rows of live Plans, ordinal by plan, with their paths in $InputPaths; landing ($OwnPlan set) keeps only rows
# sharing a path and skips $OwnPlan.
function Get-CandidateItems($Plans, $InputPaths, [string] $OwnPlan) {
	[string[]] $planNames = @($Plans.Keys)
	[Array]::Sort($planNames, [StringComparer]::Ordinal)
	$items = [Collections.Generic.List[object]]::new()
	foreach ($plan in $planNames) {
		[string[]] $shared = @($Plans[$plan].paths | Where-Object { $InputPaths.Contains($_) })
		if ($OwnPlan.Length -ne 0 -and ($plan -ceq $OwnPlan -or $shared.Count -eq 0)) { continue }
		[Array]::Sort($shared, [StringComparer]::Ordinal)
		$items.Add([ordered] @{ plan = $plan; source = $Plans[$plan].source; sharedPaths = $shared })
	}
	return , [object[]]@($items)
}

try {
	$inputPaths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	foreach ($value in $Path) {
		if ($null -eq $value) { continue }
		$normalized = ConvertTo-CandidatePath $value
		if ($normalized.Length -ne 0) { [void] $inputPaths.Add($normalized) }
	}

	$root = Get-AgentCanonicalPath (Invoke-CandidateGit (Get-Location).ProviderPath @('rev-parse', '--show-toplevel')).Trim()
	if ($landing) {
		$candidate = (Invoke-CandidateGit $root @('rev-parse', '--verify', '--quiet', "$CandidateCommit^{commit}")).Trim()
		$Baseline = "$candidate^"
	}
	elseif ([string]::IsNullOrWhiteSpace($Baseline) -or [string]::IsNullOrWhiteSpace($PrimaryCommit)) {
		$context = Get-AgentWorktreeSessionContext $root
		if ([string]::IsNullOrWhiteSpace($Baseline)) { $Baseline = $context.Baseline }
		if ([string]::IsNullOrWhiteSpace($PrimaryCommit)) { $PrimaryCommit = $context.PrimaryTip }
	}
	$baselineCommit = (Invoke-CandidateGit $root @('rev-parse', '--verify', '--quiet', "$Baseline^{commit}")).Trim()
	$result.primaryCommit = (Invoke-CandidateGit $root @('rev-parse', '--verify', '--quiet', "$PrimaryCommit^{commit}")).Trim()

	if ($landing) {
		[string[]] $added = @((Invoke-CandidateGit $root @('-c', 'core.quotepath=false', 'diff', '--no-renames', '--name-only', '-z', '--diff-filter=A', $baselineCommit, $candidate, '--', 'Documents/Plans')) -split "`0" |
			Where-Object { $_.EndsWith('.md', [StringComparison]::Ordinal) -and [IO.Path]::GetFileName($_) -cne 'AGENTS.md' })
		if ($added.Count -eq 0) { Complete-Candidates 0 'pass' '0 added Plan(s).' }
	}

	# Each live Plan's source and named paths, keyed by repository-relative path.
	$plans = [Collections.Generic.Dictionary[string, object]]::new([StringComparer]::Ordinal)
	foreach ($plan in @(Get-AgentLivePlanPaths $root)) {
		$plans[$plan] = [pscustomobject] @{
			source = 'worktree'
			paths = Get-PlanSectionPaths ([IO.File]::ReadAllText((Join-Path $root $plan)))
		}
	}

	$fields = @((Invoke-CandidateGit $root @('-c', 'core.quotepath=false', 'diff', '--no-renames', '--name-status', '-z', $baselineCommit, $result.primaryCommit, '--', 'Documents/Plans')) -split "`0")
	for ($index = 0; $index + 1 -lt $fields.Count; $index += 2) {
		$state = $fields[$index]
		$plan = $fields[$index + 1]
		if (-not $plan.EndsWith('.md', [StringComparison]::Ordinal) -or [IO.Path]::GetFileName($plan) -ceq 'AGENTS.md') { continue }
		if ($state -ceq 'D') {
			[void] $plans.Remove($plan)
		}
		elseif ($state -ceq 'A' -or $state -ceq 'M') {
			$paths = Get-PlanSectionPaths (Invoke-CandidateGit $root @('show', "$($result.primaryCommit):$plan"))
			if ($plans.ContainsKey($plan)) { $paths.UnionWith($plans[$plan].paths) }
			$plans[$plan] = [pscustomobject] @{ source = 'primary'; paths = $paths }
		}
	}

	if (-not $landing) {
		[void] $plans.Remove((ConvertTo-CandidatePath $CompletingPlan))
		$result.items = Get-CandidateItems $plans $inputPaths ''
		$sharing = @($result.items | Where-Object { $_.sharedPaths.Count -ne 0 }).Count
		Complete-Candidates 0 'pass' "$($result.items.Count) live Plan(s), $sharing sharing a named path as likely candidates to judge."
	}

	[Array]::Sort($added, [StringComparer]::Ordinal)
	$addedPlans = [Collections.Generic.List[object]]::new()
	foreach ($plan in $added) {
		$planPaths = Get-PlanSectionPaths (Invoke-CandidateGit $root @('show', "${candidate}:$plan"))
		$addedPlans.Add([ordered] @{ plan = $plan; items = Get-CandidateItems $plans $planPaths $plan })
	}
	$result.addedPlans = [object[]]@($addedPlans)
	Complete-Candidates 0 'pass' "$($addedPlans.Count) added Plan(s); each listed item is only a likely candidate to judge."
}
catch {
	Complete-Candidates 1 'error' $_.Exception.Message
}
