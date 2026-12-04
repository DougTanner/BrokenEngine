# Regression test for Invoke-PlanSchedulerStateCheck.ps1: override executable selection,
# `--lint-only` routing, fail-closed landing inventory validation, `v2` output contract,
# and real WorktreeCli integration for `unblockedPlans` computation (single/multi-dep,
# stale edges, added/renamed-in/renamed-away Plans, registered vs unregistered private
# project Plans, invalid/cyclic dependency exclusion, non-Plan paths, selection order).
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:ScratchRoot = Join-Path ([IO.Path]::GetTempPath()) "InvokePlanSchedulerStateCheckTest_$([Guid]::NewGuid().ToString('N'))"
$script:Utf8 = [Text.UTF8Encoding]::new($false)
$script:RepositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$script:ScriptUnderTest = Join-Path $script:RepositoryRoot '.agents\scripts\Invoke-PlanSchedulerStateCheck.ps1'
$script:RealWorktreeCli = Join-Path $script:RepositoryRoot 'Tools\WorktreeCli\Platforms\VisualStudio2026\Output\WorktreeCli.exe'

function Assert-Equal($Actual, $Expected, [string] $Message) {
	if ($Actual -cne $Expected) {
		throw "Assertion failed: $Message (expected '$Expected', got '$Actual')"
	}
}

function Assert-True([bool] $Condition, [string] $Message) {
	if (-not $Condition) {
		throw "Assertion failed: $Message"
	}
}

function Assert-ArrayEqual([string[]] $Actual, [string[]] $Expected, [string] $Message) {
	$a = @($Actual)
	$e = @($Expected)
	if ($a.Count -ne $e.Count) {
		throw "Assertion failed: $Message (expected [$($e -join ', ')], got [$($a -join ', ')])"
	}
	for ($i = 0; $i -lt $a.Count; $i++) {
		if ($a[$i] -cne $e[$i]) {
			throw "Assertion failed: $Message at index $i (expected '$($e[$i])', got '$($a[$i])')"
		}
	}
}

function Write-ScratchFile([string] $Root, [string] $RelativePath, [string] $Text) {
	$full = Join-Path $Root $RelativePath
	[void][IO.Directory]::CreateDirectory((Split-Path $full))
	[IO.File]::WriteAllText($full, $Text, $script:Utf8)
}

function Invoke-GitIn([string] $Root, [string[]] $Arguments) {
	$out = & git -C $Root @Arguments 2>&1
	if ($LASTEXITCODE -ne 0) {
		throw "git -C '$Root' $($Arguments -join ' ') exited $LASTEXITCODE`: $($out -join "`n")"
	}
	return $out
}

function New-PlanText([string] $CreatedUtc, [string[]] $DependsOn, [string] $Title) {
	$depsJson = if ($DependsOn.Count -eq 0) { '[]' } else { '[' + (($DependsOn | ForEach-Object { '"' + $_ + '"' }) -join ',') + ']' }
	return "<!-- broken-engine-plan/v2 {`"createdUtc`":`"$CreatedUtc`",`"dependsOn`":$depsJson} -->`n# $Title`n"
}

function Write-InventoryFile([string] $RelativePath, [hashtable] $Payload) {
	$json = $Payload | ConvertTo-Json -Depth 16
	Write-ScratchFile $script:ScratchRoot $RelativePath $json
	return $RelativePath
}

function Invoke-Check([hashtable] $Parameters) {
	$argsList = [Collections.Generic.List[string]]::new()
	$argsList.Add('-NoProfile')
	$argsList.Add('-NonInteractive')
	$argsList.Add('-File')
	$argsList.Add($script:ScriptUnderTest)
	foreach ($key in $Parameters.Keys) {
		$argsList.Add("-$key")
		$argsList.Add([string]$Parameters[$key])
	}
	$output = @(& pwsh @argsList 2>&1)
	$exitCode = $LASTEXITCODE
	$stderrLines = @($output | Where-Object { $_ -is [Management.Automation.ErrorRecord] } | ForEach-Object { $_.ToString() })
	Assert-Equal $stderrLines.Count 0 "Unexpected stderr output: $($stderrLines -join ' | ')"
	$stdout = @($output | Where-Object { $_ -isnot [Management.Automation.ErrorRecord] })
	$text = ($stdout -join "`n").Trim()
	$parsed = $text | ConvertFrom-Json -Depth 32 -ErrorAction Stop
	return [pscustomobject]@{
		ExitCode = $exitCode
		Json = $parsed
	}
}

function Read-ShimCalls([string] $LogPath) {
	if (-not (Test-Path -LiteralPath $LogPath -PathType Leaf)) { return @() }
	$lines = @([IO.File]::ReadAllLines($LogPath) | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
	$calls = [Collections.Generic.List[object]]::new()
	foreach ($line in $lines) {
		$calls.Add(@($line | ConvertFrom-Json -ErrorAction Stop))
	}
	return $calls.ToArray()
}

try {
	Assert-True (Test-Path -LiteralPath $script:RealWorktreeCli -PathType Leaf) "Provisioned WorktreeCli must exist at '$script:RealWorktreeCli'."

	[void][IO.Directory]::CreateDirectory($script:ScratchRoot)
	[void](Invoke-GitIn $script:ScratchRoot @('init', '-b', 'main'))
	[void](Invoke-GitIn $script:ScratchRoot @('config', 'user.email', 'test@example.com'))
	[void](Invoke-GitIn $script:ScratchRoot @('config', 'user.name', 'Test User'))
	Write-ScratchFile $script:ScratchRoot '.gitignore' "Temp/`nProjects/`n"
	Write-ScratchFile $script:ScratchRoot 'README.md' "# Scratch Repo`n"
	[void](Invoke-GitIn $script:ScratchRoot @('add', '.gitignore', 'README.md'))
	[void](Invoke-GitIn $script:ScratchRoot @('commit', '-m', 'Initial commit'))

	# --- 1. Shim / override CLI verification ---
	$shimLog = Join-Path $script:ScratchRoot 'Temp\shim-calls.jsonl'
	$shimScript = Join-Path $script:ScratchRoot 'Temp\worktreecli-shim.ps1'
	$shimBody = @"
param([Parameter(ValueFromRemainingArguments = `$true)][string[]] `$CliArgs)
`$logPath = '$($shimLog.Replace("'", "''"))'
[void][IO.Directory]::CreateDirectory((Split-Path `$logPath))
[IO.File]::AppendAllText(`$logPath, ((ConvertTo-Json -Compress -InputObject @(`$CliArgs)) + "`n"), [Text.UTF8Encoding]::new(`$false))
@{
	operation = 'validate'
	status = 'valid'
	code = 'ok'
	message = 'plan metadata is valid'
	diagnostics = @()
	notices = @(
		@{ plan = 'Documents/Plans/Engine/Child.md'; code = 'stale-dependency'; dependency = 'Documents/Plans/Engine/Prereq.md' }
	)
	healedClaims = @()
	plans = @(
		@{ path = 'Documents/Plans/Engine/Child.md'; createdUtc = '2026-07-22T18:24:31.042Z'; dependsOn = @('Documents/Plans/Engine/Prereq.md') }
	)
} | ConvertTo-Json -Compress -Depth 16
exit 0
"@
	Write-ScratchFile $script:ScratchRoot 'Temp\worktreecli-shim.ps1' $shimBody

	# 1a. Default call without -LandingInventoryPath
	if (Test-Path -LiteralPath $shimLog) { Remove-Item -LiteralPath $shimLog -Force }
	$res = Invoke-Check @{ RepositoryRoot = $script:ScratchRoot; WorktreeCliExecutable = 'Temp\worktreecli-shim.ps1' }
	Assert-Equal $res.ExitCode 0 'Default shim run exit code'
	Assert-Equal $res.Json.schemaVersion 'broken-engine-plan-scheduler-state/v2' 'Default shim schemaVersion'
	foreach ($field in @('status', 'code', 'message', 'exitCode', 'planCount', 'diagnostics', 'notices', 'healedClaims', 'unblockedPlans')) {
		Assert-True ($res.Json.PSObject.Properties.Name -ccontains $field) "Default shim output must carry field '$field'"
	}
	Assert-Equal $res.Json.status 'valid' 'Default shim status'
	Assert-Equal $res.Json.planCount 1 'Default shim planCount'
	Assert-ArrayEqual @($res.Json.unblockedPlans) @() 'Default shim unblockedPlans must be empty'
	$calls = @(Read-ShimCalls $shimLog)
	Assert-Equal $calls.Count 1 'Default shim call count'
	Assert-True (-not (@($calls[0]) -ccontains '--lint-only')) 'Default shim call must omit --lint-only'

	# 1b. Call with -LandingInventoryPath
	if (Test-Path -LiteralPath $shimLog) { Remove-Item -LiteralPath $shimLog -Force }
	$invValid = Write-InventoryFile 'Temp\inv-shim-valid.json' @{
		status = 'pass'
		truncated = $false
		privateProjects = @{}
		landing = @{
			reviewed = @(
				@{ status = 'D'; path = 'Documents/Plans/Engine/Prereq.md'; oldPath = $null }
			)
		}
	}
	$res = Invoke-Check @{ RepositoryRoot = $script:ScratchRoot; WorktreeCliExecutable = $shimScript; LandingInventoryPath = $invValid }
	Assert-Equal $res.ExitCode 0 'Landing shim run exit code'
	Assert-Equal $res.Json.schemaVersion 'broken-engine-plan-scheduler-state/v2' 'Landing shim schemaVersion'
	Assert-ArrayEqual @($res.Json.unblockedPlans) @('Documents/Plans/Engine/Child.md') 'Landing shim unblockedPlans'
	$calls = @(Read-ShimCalls $shimLog)
	Assert-Equal $calls.Count 1 'Landing shim call count'
	Assert-True (@($calls[0]) -ccontains '--lint-only') 'Landing shim call must include --lint-only'

	# 1c. Invalid inventory cases must fail closed before CLI invocation (call count 0)
	Write-ScratchFile $script:ScratchRoot 'Temp\inv-malformed.json' '{ not valid json'
	Write-ScratchFile $script:ScratchRoot 'Temp\inv-root-array.json' '[{"status":"pass","truncated":false,"landing":{"reviewed":[]}}]'
	Write-ScratchFile $script:ScratchRoot 'Temp\inv-status-empty-array.json' '{"status":[],"truncated":false,"landing":{"reviewed":[]}}'
	Write-ScratchFile $script:ScratchRoot 'Temp\inv-status-pass-array.json' '{"status":["pass"],"truncated":false,"landing":{"reviewed":[]}}'
	$invCases = @(
		@{ Name = 'blank path'; Path = '' },
		@{ Name = 'missing file'; Path = 'Temp\inv-does-not-exist.json' },
		@{ Name = 'invalid path syntax'; Path = 'bad:path\inv.json' },
		@{ Name = 'unreadable system path'; Path = 'C:\System Volume Information\tracking.log' },
		@{ Name = 'malformed JSON'; Path = 'Temp\inv-malformed.json' },
		@{ Name = 'root one-object array'; Path = 'Temp\inv-root-array.json' },
		@{ Name = 'missing status'; Path = (Write-InventoryFile 'Temp\inv-no-status.json' @{ truncated = $false; landing = @{ reviewed = @() } }) },
		@{ Name = 'non-pass status'; Path = (Write-InventoryFile 'Temp\inv-blocked.json' @{ status = 'blocked'; truncated = $false; landing = @{ reviewed = @() } }) },
		@{ Name = 'boolean true status'; Path = (Write-InventoryFile 'Temp\inv-status-bool.json' @{ status = $true; truncated = $false; landing = @{ reviewed = @() } }) },
		@{ Name = 'non-string numeric status'; Path = (Write-InventoryFile 'Temp\inv-status-num.json' @{ status = 1; truncated = $false; landing = @{ reviewed = @() } }) },
		@{ Name = 'empty array status'; Path = 'Temp\inv-status-empty-array.json' },
		@{ Name = 'single-element pass array status'; Path = 'Temp\inv-status-pass-array.json' },
		@{ Name = 'truncated true'; Path = (Write-InventoryFile 'Temp\inv-truncated.json' @{ status = 'pass'; truncated = $true; landing = @{ reviewed = @() } }) },
		@{ Name = 'missing landing.reviewed'; Path = (Write-InventoryFile 'Temp\inv-no-reviewed.json' @{ status = 'pass'; truncated = $false; landing = @{} }) },
		@{ Name = 'non-array landing.reviewed'; Path = (Write-InventoryFile 'Temp\inv-bad-reviewed.json' @{ status = 'pass'; truncated = $false; landing = @{ reviewed = 'not-an-array' } }) }
	)
	foreach ($case in $invCases) {
		if (Test-Path -LiteralPath $shimLog) { Remove-Item -LiteralPath $shimLog -Force }
		$res = Invoke-Check @{ RepositoryRoot = $script:ScratchRoot; WorktreeCliExecutable = $shimScript; LandingInventoryPath = $case.Path }
		Assert-Equal $res.ExitCode 1 "Invalid inventory ($($case.Name)) exit code"
		Assert-Equal $res.Json.status 'error' "Invalid inventory ($($case.Name)) status"
		Assert-Equal $res.Json.code 'landing-inventory.invalid' "Invalid inventory ($($case.Name)) code"
		$calls = @(Read-ShimCalls $shimLog)
		Assert-Equal $calls.Count 0 "Invalid inventory ($($case.Name)) must not invoke CLI"
	}

	# 1d. Missing, invalid, or unreadable -WorktreeCliExecutable exits 2 (worktree-cli.missing)
	foreach ($exeCase in @(
		@{ Name = 'missing file'; Path = 'Temp\missing-worktreecli.exe' },
		@{ Name = 'invalid path syntax'; Path = 'bad:path\WorktreeCli.exe' },
		@{ Name = 'unreadable system path'; Path = 'C:\System Volume Information\tracking.log' }
	)) {
		$res = Invoke-Check @{ RepositoryRoot = $script:ScratchRoot; WorktreeCliExecutable = $exeCase.Path }
		Assert-Equal $res.ExitCode 2 "Missing/unreadable executable ($($exeCase.Name)) exit code"
		Assert-Equal $res.Json.status 'blocked' "Missing/unreadable executable ($($exeCase.Name)) status"
		Assert-Equal $res.Json.code 'worktree-cli.missing' "Missing/unreadable executable ($($exeCase.Name)) code"
	}

	# 1e. Non-object JSON from WorktreeCli stdout exits 1 (worktree-cli.invalid-json)
	$badJsonShim = Join-Path $script:ScratchRoot 'Temp\worktreecli-bad-json.ps1'
	foreach ($jsonCase in @(
		@{ Name = 'null literal'; Output = 'null' },
		@{ Name = 'empty array'; Output = '[]' },
		@{ Name = 'single-object array'; Output = '[{"status":"valid","code":"ok"}]' },
		@{ Name = 'string primitive'; Output = '"valid"' },
		@{ Name = 'numeric primitive'; Output = '123' }
	)) {
		Write-ScratchFile $script:ScratchRoot 'Temp\worktreecli-bad-json.ps1' "Write-Output '$($jsonCase.Output)'`nexit 0`n"
		$res = Invoke-Check @{ RepositoryRoot = $script:ScratchRoot; WorktreeCliExecutable = $badJsonShim }
		Assert-Equal $res.ExitCode 1 "Non-object CLI JSON ($($jsonCase.Name)) exit code"
		Assert-Equal $res.Json.status 'error' "Non-object CLI JSON ($($jsonCase.Name)) status"
		Assert-Equal $res.Json.code 'worktree-cli.invalid-json' "Non-object CLI JSON ($($jsonCase.Name)) code"
	}

	# 1f. Dual missing executable and missing inventory fails closed on inventory first (exit 1 / landing-inventory.invalid)
	$res = Invoke-Check @{ RepositoryRoot = $script:ScratchRoot; WorktreeCliExecutable = 'Temp\missing-worktreecli.exe'; LandingInventoryPath = 'Temp\inv-does-not-exist.json' }
	Assert-Equal $res.ExitCode 1 'Dual missing exit code'
	Assert-Equal $res.Json.status 'error' 'Dual missing status'
	Assert-Equal $res.Json.code 'landing-inventory.invalid' 'Dual missing code'

	# --- 2. Real WorktreeCli integration cases ---
	# Remaining valid prerequisite on disk
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/StillOnDisk.md' (New-PlanText '2026-07-01T00:00:00.000Z' @() 'Still On Disk')
	# Single-dep child unblocked by deleted PrereqA (newest)
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/SingleUnblocked.md' (New-PlanText '2026-07-20T00:00:00.000Z' @('Documents/Plans/Engine/PrereqA.md') 'Single Unblocked')
	# Multi-dep child still blocked by StillOnDisk
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/MultiStillBlocked.md' (New-PlanText '2026-07-19T00:00:00.000Z' @('Documents/Plans/Engine/PrereqA.md', 'Documents/Plans/Engine/StillOnDisk.md') 'Multi Still Blocked')
	# Multi-dep child with all prerequisites deleted (tied timestamp, sorts before MultiDeleted... by path)
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/MultiAllDeleted.md' (New-PlanText '2026-07-18T00:00:00.000Z' @('Documents/Plans/Engine/PrereqA.md', 'Documents/Plans/Engine/PrereqB.md') 'Multi All Deleted')
	# Multi-dep child with one newly deleted + one already-stale edge (tied timestamp, sorts after MultiAll... by path)
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/MultiDeletedPlusStale.md' (New-PlanText '2026-07-18T00:00:00.000Z' @('Documents/Plans/Engine/AlreadyStale.md', 'Documents/Plans/Engine/PrereqA.md') 'Multi Deleted Plus Stale')
	# Already-stale edge alone (not deleted in this landing)
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/StaleOnly.md' (New-PlanText '2026-07-17T00:00:00.000Z' @('Documents/Plans/Engine/AlreadyStale.md') 'Stale Only')
	# Newly added Plan referencing a deleted Plan (must be excluded)
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/NewlyAdded.md' (New-PlanText '2026-07-21T00:00:00.000Z' @('Documents/Plans/Engine/PrereqA.md') 'Newly Added')
	# Renamed-in Plan referencing a deleted Plan (must be excluded)
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/RenamedIn.md' (New-PlanText '2026-07-21T00:00:00.000Z' @('Documents/Plans/Engine/PrereqA.md') 'Renamed In')
	# Child of renamed-away Plan (oldPath = Documents/Plans/Engine/RenamedAwayOld.md)
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/ChildOfRenamedAway.md' (New-PlanText '2026-07-16T00:00:00.000Z' @('Documents/Plans/Engine/RenamedAwayOld.md') 'Child Of Renamed Away')
	# Child referencing non-Plan deleted files (must not be unblocked)
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/DependsOnSupportMd.md' (New-PlanText '2026-07-15T00:00:00.000Z' @('Documents/Plans/Engine/SomePlan/sub.md') 'Depends On Support Md')
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/DependsOnAreaAgents.md' (New-PlanText '2026-07-15T00:00:00.000Z' @('Documents/Plans/Engine/AGENTS.md') 'Depends On Area Agents')

	[void](Invoke-GitIn $script:ScratchRoot @('add', 'Documents/Plans'))
	[void](Invoke-GitIn $script:ScratchRoot @('commit', '-m', 'Add engine test plans'))

	# Nested private project repo under Projects/PrivateGame
	$privateRoot = Join-Path $script:ScratchRoot 'Projects\PrivateGame'
	[void][IO.Directory]::CreateDirectory($privateRoot)
	[void](Invoke-GitIn $privateRoot @('init', '-b', 'main'))
	[void](Invoke-GitIn $privateRoot @('config', 'user.email', 'test@example.com'))
	[void](Invoke-GitIn $privateRoot @('config', 'user.name', 'Test User'))
	Write-ScratchFile $privateRoot 'Documents/Plans/Game/PrivateChild.md' (New-PlanText '2026-07-15T12:00:00.000Z' @('Projects/PrivateGame/Documents/Plans/Game/PrivatePrereq.md') 'Private Child')
	[void](Invoke-GitIn $privateRoot @('add', 'Documents/Plans'))
	[void](Invoke-GitIn $privateRoot @('commit', '-m', 'Add private test plan'))

	# 2a. No deleted Plans in landing.reviewed -> unblockedPlans: []
	$invNone = Write-InventoryFile 'Temp\inv-no-deletes.json' @{
		status = 'pass'
		truncated = $false
		privateProjects = @{ PrivateGame = @{} }
		landing = @{
			reviewed = @(
				@{ status = 'M'; path = 'Documents/Plans/Engine/StillOnDisk.md'; oldPath = $null }
			)
		}
	}
	$res = Invoke-Check @{ RepositoryRoot = $script:ScratchRoot; WorktreeCliExecutable = $script:RealWorktreeCli; LandingInventoryPath = $invNone }
	Assert-Equal $res.ExitCode 0 'No-deletes real run exit code'
	Assert-Equal $res.Json.status 'valid' 'No-deletes real run status'
	Assert-ArrayEqual @($res.Json.unblockedPlans) @() 'No-deletes unblockedPlans'

	# 2b. Combined real scenario with registered PrivateGame
	$invCombined = Write-InventoryFile 'Temp\inv-combined.json' @{
		status = 'pass'
		truncated = $false
		privateProjects = @{ PrivateGame = @{} }
		landing = @{
			reviewed = @(
				@{ status = 'D'; path = 'Documents/Plans/Engine/PrereqA.md'; oldPath = $null },
				@{ status = 'D'; path = 'Documents/Plans/Engine/PrereqB.md'; oldPath = $null },
				@{ status = 'A'; path = 'Documents/Plans/Engine/NewlyAdded.md'; oldPath = $null },
				@{ status = 'R100'; path = 'Documents/Plans/Engine/RenamedIn.md'; oldPath = 'Documents/Plans/Engine/RenamedAwayOld.md' },
				@{ status = 'D'; path = 'Projects/PrivateGame/Documents/Plans/Game/PrivatePrereq.md'; oldPath = $null },
				@{ status = 'D'; path = 'Documents/Plans/Engine/AGENTS.md'; oldPath = $null },
				@{ status = 'D'; path = 'Documents/Plans/Engine/SomePlan/notes.txt'; oldPath = $null },
				@{ status = 'D'; path = 'Documents/Plans/Engine/SomePlan/sub.md'; oldPath = $null }
			)
		}
	}
	$res = Invoke-Check @{ RepositoryRoot = $script:ScratchRoot; WorktreeCliExecutable = $script:RealWorktreeCli; LandingInventoryPath = $invCombined }
	Assert-Equal $res.ExitCode 0 'Combined real run exit code'
	Assert-Equal $res.Json.status 'valid' 'Combined real run status'
	Assert-ArrayEqual @($res.Json.unblockedPlans) @(
		'Documents/Plans/Engine/SingleUnblocked.md',
		'Documents/Plans/Engine/MultiAllDeleted.md',
		'Documents/Plans/Engine/MultiDeletedPlusStale.md',
		'Documents/Plans/Engine/ChildOfRenamedAway.md',
		'Projects/PrivateGame/Documents/Plans/Game/PrivateChild.md'
	) 'Combined real run unblockedPlans and selection order'

	# 2c. Unregistered private project: omit PrivateGame from privateProjects -> PrivateChild must not be unblocked
	$invUnregistered = Write-InventoryFile 'Temp\inv-unregistered-private.json' @{
		status = 'pass'
		truncated = $false
		privateProjects = @{}
		landing = @{
			reviewed = @(
				@{ status = 'D'; path = 'Projects/PrivateGame/Documents/Plans/Game/PrivatePrereq.md'; oldPath = $null }
			)
		}
	}
	$res = Invoke-Check @{ RepositoryRoot = $script:ScratchRoot; WorktreeCliExecutable = $script:RealWorktreeCli; LandingInventoryPath = $invUnregistered }
	Assert-Equal $res.ExitCode 0 'Unregistered private project exit code'
	Assert-Equal $res.Json.status 'valid' 'Unregistered private project status'
	Assert-ArrayEqual @($res.Json.unblockedPlans) @() 'Unregistered private project must not unblock PrivateChild'

	# 2d. Invalid/cyclic dependency fixture: child depends on deleted PrereqA plus cyclic Plan on disk
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/CycleA.md' (New-PlanText '2026-07-14T00:00:00.000Z' @('Documents/Plans/Engine/CycleB.md') 'Cycle A')
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/CycleB.md' (New-PlanText '2026-07-14T00:00:00.000Z' @('Documents/Plans/Engine/CycleA.md') 'Cycle B')
	Write-ScratchFile $script:ScratchRoot 'Documents/Plans/Engine/ChildOfCycle.md' (New-PlanText '2026-07-22T00:00:00.000Z' @('Documents/Plans/Engine/CycleA.md', 'Documents/Plans/Engine/PrereqA.md') 'Child Of Cycle')
	[void](Invoke-GitIn $script:ScratchRoot @('add', 'Documents/Plans/Engine/CycleA.md', 'Documents/Plans/Engine/CycleB.md', 'Documents/Plans/Engine/ChildOfCycle.md'))
	[void](Invoke-GitIn $script:ScratchRoot @('commit', '-m', 'Add cyclic fixture'))

	$invCycle = Write-InventoryFile 'Temp\inv-cycle.json' @{
		status = 'pass'
		truncated = $false
		privateProjects = @{}
		landing = @{
			reviewed = @(
				@{ status = 'D'; path = 'Documents/Plans/Engine/PrereqA.md'; oldPath = $null }
			)
		}
	}
	$res = Invoke-Check @{ RepositoryRoot = $script:ScratchRoot; WorktreeCliExecutable = $script:RealWorktreeCli; LandingInventoryPath = $invCycle }
	Assert-Equal $res.ExitCode 0 'Cyclic fixture exit code'
	Assert-Equal $res.Json.status 'invalid' 'Cyclic fixture status'
	$childDiag = @($res.Json.diagnostics | Where-Object { $_.plan -ceq 'Documents/Plans/Engine/ChildOfCycle.md' -and $_.code -ceq 'dependency-excluded' })
	Assert-Equal $childDiag.Count 1 'Cyclic fixture must emit dependency-excluded diagnostic for ChildOfCycle.md'
	$unblocked = @($res.Json.unblockedPlans)
	Assert-True (-not ($unblocked -ccontains 'Documents/Plans/Engine/CycleA.md')) 'CycleA must not appear in unblockedPlans'
	Assert-True (-not ($unblocked -ccontains 'Documents/Plans/Engine/CycleB.md')) 'CycleB must not appear in unblockedPlans'
	Assert-True (-not ($unblocked -ccontains 'Documents/Plans/Engine/ChildOfCycle.md')) 'ChildOfCycle must not appear in unblockedPlans'
	Assert-True ($unblocked -ccontains 'Documents/Plans/Engine/SingleUnblocked.md') 'Valid SingleUnblocked still appears in unblockedPlans'

	Write-Output 'PASS: Test-InvokePlanSchedulerStateCheck.ps1'
}
finally {
	if (Test-Path -LiteralPath $script:ScratchRoot) {
		Remove-Item -LiteralPath $script:ScratchRoot -Recurse -Force -ErrorAction SilentlyContinue
	}
}
