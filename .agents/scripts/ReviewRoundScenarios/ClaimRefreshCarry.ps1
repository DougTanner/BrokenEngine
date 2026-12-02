# The next-plan claim refresh of a held claim behind the primary tip: Invoke-NextPlanClaim.ps1 -Plan carries a
# mergeable uncommitted edit across the session or Coretide clone fast-forward (a merge=union incident-log append, a
# separated clone hunk, an edit to a path primary renamed), and stops with claim.worktree-dirty, touching nothing, on a
# conflict, a staged or untracked overlap, or -ResumeRetained. Each case is a scratch primary with a linked
# claude/<uuid> session worktree whose WorktreeCli Output links to the primary's copy of this worktree's WorktreeCli.exe;
# the session claims the Plan, makes the case's edit, primary (or the clone's upstream, seeded at the primary's own
# Projects/Coretide as WorktreeCli requires) advances, and the claim reruns from the session. Every scratch claim is
# released at the end.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')
$claimScript = Join-Path $script:Wt '.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1'
$outputRelative = 'Tools/WorktreeCli/Platforms/VisualStudio2026/Output'
$realCli = Join-Path $script:Wt "$outputRelative/WorktreeCli.exe"
$plan = 'Documents/Plans/Scratch/HeldPlan.md'
$planText = "<!-- broken-engine-plan/v2 {`"createdUtc`":`"2026-11-30T00:00:00.000Z`",`"dependsOn`":[]} -->`n# Held Plan`n`n## Context`n`nScratch.`n"
# Clone edits append to the first table while upstream appends at end of file, so the hunks are separated; conflicting
# edits rewrite the same first-table row on both sides.
$rowsBase = "# Log`n`n| s0 |`n`n## Primary`n`n| p0 |`n"
$rowsSession = "# Log`n`n| s0 |`n| s1 |`n`n## Primary`n`n| p0 |`n"
$rowsPrimary = "# Log`n`n| s0 |`n`n## Primary`n`n| p0 |`n| p1 |`n"
$rowsMerged = "# Log`n`n| s0 |`n| s1 |`n`n## Primary`n`n| p0 |`n| p1 |`n"
$rowsSessionConflict = "# Log`n`n| s0 session |`n`n## Primary`n`n| p0 |`n"
$rowsPrimaryConflict = "# Log`n`n| s0 primary |`n`n## Primary`n`n| p0 |`n"
$incidentLog = 'Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md'
$logBase = "# Workflow incidents`n`n| Date | Incident |`n| --- | --- |`n| r0 | base |`n"
$logSession = "$logBase| r1 | session |`n"
$logPrimary = "$logBase| r2 | primary |`n"
$renameText = "line one`nline two`nline three`n"
$cases = [Collections.Generic.List[object]]::new()

# A scratch primary Name and its session worktree with the session's worktree config and WorktreeCli Output link.
function New-ClaimCase([string] $Name) {
	$primary = New-Case $Name @{
		'.gitignore' = "Temp/`nProjects/Coretide/`n$outputRelative`n"
		$plan = $planText
		'Notes/rows.md' = $rowsBase
		'Other.txt' = "other`n"
		# The incident-log line of the repository's .gitattributes.
		'.gitattributes' = "$incidentLog merge=union`n"
		$incidentLog = $logBase
		'Staged.txt' = "staged base`n"
		'Rename.txt' = $renameText
	}
	$b0 = (git -C $primary rev-parse HEAD).Trim()
	git -C $primary config --local extensions.worktreeConfig true
	New-Item -ItemType Directory -Force (Join-Path $primary $outputRelative) | Out-Null
	Copy-Item -LiteralPath $realCli -Destination (Join-Path $primary "$outputRelative/WorktreeCli.exe")
	$id = [guid]::NewGuid().ToString()
	$session = Join-Path $ScratchRoot "$Name-session"
	git -C $primary worktree add -q -b "claude/$id" $session $b0 2>$null
	git -C $session config --worktree brokenengine.session.targetBranch main
	git -C $session config --worktree brokenengine.session.baseline $b0
	New-Item -ItemType Junction -Path (Join-Path $session $outputRelative) -Target (Join-Path $primary $outputRelative) | Out-Null
	$case = [pscustomobject] @{ Primary = $primary; Session = $session; Id = $id; Common = (git -C $session rev-parse --path-format=absolute --git-common-dir).Trim(); Clone = $null; Seed = $null }
	$cases.Add($case)
	return $case
}
# A Coretide clone at the session's Projects/Coretide of a seed repository at the primary's own Projects/Coretide.
function Add-CoretideClone([object] $Case) {
	$seed = Join-Path $Case.Primary 'Projects/Coretide'
	New-ScratchRepo $seed
	New-Item -ItemType Directory -Force (Join-Path $seed 'Notes') | Out-Null
	Write-Text (Join-Path $seed 'Notes/rows.md') $rowsBase
	git -C $seed add -A; git -C $seed commit -q -m seed
	$clone = Join-Path $Case.Session 'Projects/Coretide'
	git clone -q -c core.autocrlf=false $seed $clone 2>$null
	git -C $clone config user.name scratch; git -C $clone config user.email scratch@example.invalid
	$Case.Clone = $clone; $Case.Seed = $seed
}
function Invoke-Claim([object] $Case, [string[]] $Extra = @()) {
	$log = Join-Path $ScratchRoot "claim-$([guid]::NewGuid().ToString('N')).txt"
	$p = Start-Process pwsh -WorkingDirectory $Case.Session -Wait -PassThru -NoNewWindow -RedirectStandardOutput $log -RedirectStandardError "$log.err" `
		-ArgumentList (@('-NoProfile', '-NonInteractive', '-File', "`"$claimScript`"", '-Plan', $plan) + $Extra)
	$text = "$(Get-Content -Raw -LiteralPath $log)".Trim()
	"claim $($Extra -join ' ') exit $($p.ExitCode): $text" | Out-Host
	$json = $null
	try { $json = $text | ConvertFrom-Json } catch { $json = $null }
	return [pscustomobject] @{ Code = $p.ExitCode; Json = $json }
}
function Add-Commit([string] $Repo, [hashtable] $Files) {
	foreach ($path in $Files.Keys) { Write-Text (Join-Path $Repo $path) $Files[$path] }
	git -C $Repo add -A; git -C $Repo commit -q -m advance
}
function Get-Text([string] $Path) { if (Test-Path -LiteralPath $Path) { return [IO.File]::ReadAllText($Path) } return 'absent' }
function Get-Stashes([string] $Repo) { return @(git -C $Repo stash list '--format=%H %gs') }
function Get-Tagged([string[]] $Before, [string[]] $After) { return @($After | Where-Object { $Before -notcontains $_ -and $_ -match ': fork-point-recovery-' }) }
# Both HEADs, the hashes of the case's files, every entry of both indexes, and both stash lists.
function Get-CaseState([object] $Case, [string[]] $Files) {
	$parts = @((git -C $Case.Session rev-parse HEAD).Trim(), (@(git -C $Case.Session ls-files -s) -join ','), ((Get-Stashes $Case.Session) -join ','))
	if ($Case.Clone) { $parts += @((git -C $Case.Clone rev-parse HEAD).Trim(), (@(git -C $Case.Clone ls-files -s) -join ','), ((Get-Stashes $Case.Clone) -join ',')) }
	foreach ($file in $Files) { $parts += $(if (Test-Path -LiteralPath $file) { (Get-FileHash -LiteralPath $file).Hash } else { 'absent' }) }
	return $parts -join '|'
}
function Test-Carried([object] $Run) { return $Run.Code -eq 0 -and $Run.Json.status -eq 'pass' -and $Run.Json.sync.fastForwarded -eq $true }
function Test-Stopped([object] $Run, [string] $Prefix, [string] $Path) {
	return $Run.Code -eq 2 -and $Run.Json.code -eq 'claim.worktree-dirty' -and $Run.Json.message.StartsWith("The claim cannot proceed because fast-forwarding $Prefix", [StringComparison]::Ordinal) -and
		$Run.Json.message.Contains("would touch 1 retained path(s): $Path. No new Plan was claimed and the worktree was not touched.", [StringComparison]::Ordinal)
}
# A case whose session claims the Plan; returns $null after a FAIL line when the first claim does not hold it.
function Start-ClaimCase([string] $Key, [switch] $WithClone) {
	"## case $Key" | Out-Host
	$c = New-ClaimCase "case-$Key"
	if ($WithClone) { Add-CoretideClone $c }
	$first = Invoke-Claim $c
	$held = $first.Code -eq 0 -and $null -ne $first.Json -and [string]$first.Json.code -in @('ok', 'reused')
	if (-not $held) { Assert $false "case ${Key}: the first claim holds the Plan" | Out-Host }
	return $(if ($held) { $c } else { $null })
}
# Case a's session edits: an unstaged incident-log row and a staged Staged.txt, with primary appending its own row.
function Set-LogEdits([object] $Case) {
	Write-Text (Join-Path $Case.Session $incidentLog) $logSession
	Write-Text (Join-Path $Case.Session 'Staged.txt') "staged edit`n"
	git -C $Case.Session add -- Staged.txt
	Add-Commit $Case.Primary @{ $incidentLog = $logPrimary }
}

try {
	$c = Start-ClaimCase 'a'
	if ($c) {
		Set-LogEdits $c
		$blob = "$(git -C $c.Session rev-parse ':Staged.txt')".Trim()
		$stashes = Get-Stashes $c.Session
		$run = Invoke-Claim $c
		$status = @(git -C $c.Session status --porcelain=v1)
		Assert ((Test-Carried $run) -and (git -C $c.Session rev-parse HEAD).Trim() -eq (git -C $c.Primary rev-parse main).Trim()) 'case a: the union-log overlap passes and fast-forwards the session to the primary tip'
		Assert ((Get-Text (Join-Path $c.Session $incidentLog)) -ceq "$logPrimary| r1 | session |`n" -and $status -contains " M $incidentLog") 'case a: the log holds primary''s row then the session''s, still unstaged'
		Assert ("$(git -C $c.Session rev-parse ':Staged.txt')".Trim() -eq $blob -and $status -contains 'M  Staged.txt') 'case a: Staged.txt stays staged with the same blob'
		Assert ((Get-Tagged $stashes (Get-Stashes $c.Session)).Count -eq 1 -and (Get-Stashes $c.Session).Count -eq $stashes.Count + 1) 'case a: the session stash list gains exactly one fork-point-recovery entry'
	}

	$c = Start-ClaimCase 'b' -WithClone
	if ($c) {
		$cloneRows = Join-Path $c.Clone 'Notes/rows.md'
		Write-Text $cloneRows $rowsSession
		Add-Commit $c.Seed @{ 'Notes/rows.md' = $rowsPrimary }
		Add-Commit $c.Primary @{ 'Other.txt' = "other advanced`n" }
		$sessionStashes = Get-Stashes $c.Session
		$cloneStashes = Get-Stashes $c.Clone
		$run = Invoke-Claim $c
		$range = @(git -C $c.Clone rev-parse HEAD '@{upstream}')
		Assert ((Test-Carried $run) -and @($run.Json.retained.paths) -contains 'Projects/Coretide/Notes/rows.md') 'case b: the clone overlap passes, the clone path retained'
		Assert ($range.Count -eq 2 -and $range[0] -eq $range[1] -and $range[0] -eq (git -C $c.Seed rev-parse HEAD).Trim() -and (Get-Text $cloneRows) -ceq $rowsMerged) 'case b: the clone sits at its upstream holding the upstream rows plus the edit'
		Assert ((Get-Tagged $cloneStashes (Get-Stashes $c.Clone)).Count -eq 1 -and (Get-Stashes $c.Clone).Count -eq $cloneStashes.Count + 1 -and ((Get-Stashes $c.Session) -join ',') -eq ($sessionStashes -join ',')) 'case b: the clone stash list gains exactly one fork-point-recovery entry and the session stash list is unchanged'
	}

	# The stop cases: each leaves both HEADs, the file hashes, both indexes, and both stash lists unchanged.
	foreach ($key in @('c', 'd', 'e', 'f', 'g')) {
		$c = Start-ClaimCase $key -WithClone:($key -eq 'd')
		if (-not $c) { continue }
		switch ($key) {
			'c' {
				$files = @(Join-Path $c.Session 'Notes/rows.md')
				Write-Text $files[0] $rowsSessionConflict
				Add-Commit $c.Primary @{ 'Notes/rows.md' = $rowsPrimaryConflict }
				$prefix = 'the session from'; $path = 'Notes/rows.md'; $what = 'a conflicting session edit'
			}
			'd' {
				$files = @(Join-Path $c.Clone 'Notes/rows.md')
				Write-Text $files[0] $rowsSessionConflict
				Add-Commit $c.Seed @{ 'Notes/rows.md' = $rowsPrimaryConflict }
				Add-Commit $c.Primary @{ 'Other.txt' = "other advanced`n" }
				$prefix = "the session private project clone 'Coretide'"; $path = 'Projects/Coretide/Notes/rows.md'; $what = 'a conflicting clone edit'
			}
			{ $_ -in @('e', 'f') } {
				$files = @((Join-Path $c.Session $incidentLog), (Join-Path $c.Session 'Staged.txt'))
				Set-LogEdits $c
				if ($key -eq 'e') { git -C $c.Session add -- $incidentLog }
				$prefix = 'the session from'; $path = $incidentLog; $what = $(if ($key -eq 'e') { 'a staged log edit' } else { '-ResumeRetained' })
			}
			'g' {
				$files = @(Join-Path $c.Session 'New.txt')
				Write-Text $files[0] "session new`n"
				Add-Commit $c.Primary @{ 'New.txt' = "primary new`n" }
				$prefix = 'the session from'; $path = 'New.txt'; $what = 'an untracked collision'
			}
		}
		$before = Get-CaseState $c $files
		$run = Invoke-Claim $c $(if ($key -eq 'f') { @('-ResumeRetained') } else { @() })
		Assert ((Test-Stopped $run $prefix $path) -and (Get-CaseState $c $files) -ceq $before) "case ${key}: $what exits 2 with claim.worktree-dirty and the current message, changing nothing"
	}

	$c = Start-ClaimCase 'h'
	if ($c) {
		Write-Text (Join-Path $c.Session 'Rename.txt') "$($renameText)line four`n"
		git -C $c.Primary mv Rename.txt Renamed.txt; git -C $c.Primary commit -q -m rename
		$stashes = Get-Stashes $c.Session
		$run = Invoke-Claim $c
		Assert ((Test-Carried $run) -and (Get-Text (Join-Path $c.Session 'Renamed.txt')) -ceq "$($renameText)line four`n" -and @(git -C $c.Session status --porcelain=v1) -contains ' M Renamed.txt' -and (Get-Text (Join-Path $c.Session 'Rename.txt')) -eq 'absent') 'case h: an edit to a path primary renamed is carried, unstaged, to the new path'
		Assert ((Get-Tagged $stashes (Get-Stashes $c.Session)).Count -eq 1 -and (Get-Stashes $c.Session).Count -eq $stashes.Count + 1) 'case h: the session stash list gains exactly one fork-point-recovery entry'
	}
} finally {
	foreach ($c in $cases) {
		$release = & (Join-Path $c.Primary "$outputRelative/WorktreeCli.exe") plan unclaim --repo $c.Common --worktree $c.Session --owner $c.Id --session $c.Id 2>&1
		Assert ($LASTEXITCODE -eq 0 -and "$release" -match '"code":"(released|already-absent)"') "the scratch claim of $(Split-Path -Leaf $c.Session) is released"
	}
}
