# The next-plan claim refresh of a held claim behind the primary tip: Invoke-NextPlanClaim.ps1 -Plan carries a
# mergeable uncommitted edit across the session or Coretide clone fast-forward (a merge=union incident-log append, a
# separated clone hunk, an edit to a path primary renamed), and stops with claim.worktree-dirty, touching nothing, on a
# conflict, a staged or untracked overlap, or -ResumeRetained; a session carry or fast-forward records the primary tip
# as the session baseline. Each case is a scratch primary with a linked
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
$peerLocks = [Collections.Generic.List[object]]::new()
$cleanupPaths = [Collections.Generic.List[string]]::new()
$asyncProcs = [Collections.Generic.List[object]]::new()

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
function Invoke-Claim([object] $Case, [string[]] $Extra = @(), [switch] $Bare) {
	$log = Join-Path $ScratchRoot "claim-$([guid]::NewGuid().ToString('N')).txt"
	$argList = @('-NoProfile', '-NonInteractive', '-File', "`"$claimScript`"")
	if (-not $Bare) { $argList += @('-Plan', $plan) }
	$argList += $Extra
	$p = Start-Process pwsh -WorkingDirectory $Case.Session -Wait -PassThru -NoNewWindow -RedirectStandardOutput $log -RedirectStandardError "$log.err" `
		-ArgumentList $argList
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
		Assert ("$(git -C $c.Session config --worktree --get brokenengine.session.baseline)".Trim() -eq (git -C $c.Primary rev-parse main).Trim()) 'case a: the carry records the primary tip as the session baseline'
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
		Assert ("$(git -C $c.Session config --worktree --get brokenengine.session.baseline)".Trim() -eq (git -C $c.Primary rev-parse main).Trim()) 'case b: the session fast-forward records the primary tip as the session baseline'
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

	"## case i" | Out-Host
	$c = New-ClaimCase 'case-i'
	$cliI = Join-Path $c.Primary "$outputRelative/WorktreeCli.exe"
	$peerOwnerI = (& $cliI lock token).Trim()
	$markerI = Join-Path $c.Common 'worktree-landing-batch.lock'
	$peerLocks.Add([pscustomobject] @{ Cli = $cliI; Common = $c.Common; Owner = $peerOwnerI; BatchMarker = $markerI })
	& $cliI lock claim --repo $c.Common --owner $peerOwnerI --session peer-i --worktree $c.Primary --lease-seconds 60 --wait-seconds 5 | Out-Null
	Assert ($LASTEXITCODE -eq 0) 'case i: peer landing lock is acquired'
	Write-Text $markerI "session=peer-i`nworktree=$($c.Primary)`n"
	$logI = Join-Path $ScratchRoot "claim-i-$([guid]::NewGuid().ToString('N')).txt"
	$observedLiveI = Join-Path $ScratchRoot "observed-live-i-$([guid]::NewGuid().ToString('N')).flag"
	$observedWindowI = Join-Path $ScratchRoot "observed-window-i-$([guid]::NewGuid().ToString('N')).flag"
	$runnerI = Join-Path $ScratchRoot "runner-i-$([guid]::NewGuid().ToString('N')).ps1"
	$cleanupPaths.Add($observedLiveI); $cleanupPaths.Add($observedWindowI); $cleanupPaths.Add($runnerI)
	Write-Text $runnerI @"
`$cliPath = '$($cliI.Replace("'", "''"))'
`$commonDir = '$($c.Common.Replace("'", "''"))'
`$liveFlag = '$($observedLiveI.Replace("'", "''"))'
`$windowFlag = '$($observedWindowI.Replace("'", "''"))'
`$markerFile = '$($markerI.Replace("'", "''"))'
`$targetScript = '$($claimScript.Replace("'", "''"))'
Set-PSBreakpoint -Script `$targetScript -Variable waited -Mode Write -Action {
	if (`$waited -and `$null -ne `$lockState -and `$lockState.Kind -ceq 'live' -and -not [IO.File]::Exists(`$liveFlag)) {
		[IO.File]::WriteAllText(`$liveFlag, 'live')
	}
} | Out-Null
Set-PSBreakpoint -Script `$targetScript -Variable seenOrphanMarkerText -Mode Write -Action {
	if (-not [string]::IsNullOrEmpty(`$seenOrphanMarkerText) -and [IO.File]::Exists(`$liveFlag) -and `$null -ne `$lockState -and `$lockState.Kind -ceq 'absent') {
		`$savedExit = `$LASTEXITCODE
		`$statusRaw = (& `$cliPath lock status --repo `$commonDir 2>`$null) -join "`n"
		`$statusExit = `$LASTEXITCODE
		`$LASTEXITCODE = `$savedExit
		`$statusJson = try { `$statusRaw | ConvertFrom-Json } catch { `$null }
		`$isAbsent = `$statusExit -eq 2 -and `$null -ne `$statusJson -and `$statusJson.PSObject.Properties.Name -ccontains 'held' -and `$statusJson.held -is [bool] -and -not `$statusJson.held
		if (`$isAbsent) {
			[IO.File]::WriteAllText(`$windowFlag, 'observed')
			if ([IO.File]::Exists(`$markerFile)) { [IO.File]::Delete(`$markerFile) }
		}
	}
} | Out-Null
& `$targetScript -Plan '$($plan.Replace("'", "''"))'
exit `$LASTEXITCODE
"@
	$procI = Start-Process pwsh -WorkingDirectory $c.Session -PassThru -NoNewWindow -RedirectStandardOutput $logI -RedirectStandardError "$logI.err" `
		-ArgumentList @('-NoProfile', '-NonInteractive', '-File', "`"$runnerI`"")
	$asyncProcs.Add($procI)
	$liveWatchI = [Diagnostics.Stopwatch]::StartNew()
	while (-not (Test-Path -LiteralPath $observedLiveI) -and -not $procI.HasExited -and $liveWatchI.Elapsed.TotalSeconds -lt 30) {
		Start-Sleep -Milliseconds 50
	}
	Assert ((Test-Path -LiteralPath $observedLiveI) -and -not $procI.HasExited) 'case i: claim waits passively while the peer landing lock is live'
	Assert (-not (Test-Path -LiteralPath $observedWindowI) -and (Test-Path -LiteralPath $markerI)) 'case i: post-release marker window is not entered while peer landing lock is live'
	Add-Commit $c.Primary @{ 'Other.txt' = "case i primary`n" }
	$tipI = (git -C $c.Primary rev-parse main).Trim()
	& $cliI lock release --repo $c.Common --owner $peerOwnerI | Out-Null
	Assert ($LASTEXITCODE -eq 0) 'case i: peer landing lock is released before batch marker removal'
	$finishedI = $procI.WaitForExit(60000)
	Assert $finishedI 'case i: claim completes after peer releases lock and removes batch marker'
	Assert (Test-Path -LiteralPath $observedWindowI) 'case i: reader observed the post-release batch marker window before marker removal'
	$textI = "$(Get-Content -Raw -LiteralPath $logI)".Trim()
	"claim case-i exit $($procI.ExitCode): $textI" | Out-Host
	$jsonI = try { $textI | ConvertFrom-Json } catch { $null }
	Assert ($procI.ExitCode -eq 0 -and $null -ne $jsonI -and $jsonI.status -ceq 'pass' -and $jsonI.code -ceq 'ok' -and $jsonI.sync.fastForwarded -eq $true) 'case i: claim waits through lease and post-release marker window, fast-forwards, and exits 0 with ok'
	Assert ((git -C $c.Session rev-parse HEAD).Trim() -ceq $tipI -and "$(git -C $c.Session config --worktree --get brokenengine.session.baseline)".Trim() -ceq $tipI) 'case i: session HEAD and baseline match the advanced primary tip'

	"## case j" | Out-Host
	$c = New-ClaimCase 'case-j'
	$markerJ = Join-Path $c.Common 'worktree-landing-batch.lock'
	$cleanupPaths.Add($markerJ)
	Write-Text $markerJ "session=orphan-j`nworktree=$($c.Primary)`n"
	$watchJ = [Diagnostics.Stopwatch]::StartNew()
	$runJ = Invoke-Claim $c
	$watchJ.Stop()
	Assert ($runJ.Code -eq 2 -and $null -ne $runJ.Json -and $runJ.Json.status -ceq 'blocked' -and $runJ.Json.code -ceq 'claim.landing-in-progress' -and $runJ.Json.nextAction -ceq 'stop-report-to-user') 'case j: orphaned batch marker without live lease fails fast with exit 2, claim.landing-in-progress, stop-report-to-user'
	Assert ($watchJ.Elapsed.TotalSeconds -lt 15) "case j: orphaned batch marker failed fast ($([Math]::Round($watchJ.Elapsed.TotalSeconds, 2))s)"
	Remove-Item -LiteralPath $markerJ -Force

	"## case k" | Out-Host
	$c = New-ClaimCase 'case-k'
	$cliK = Join-Path $c.Primary "$outputRelative/WorktreeCli.exe"
	$peerOwnerK = (& $cliK lock token).Trim()
	$peerLocks.Add([pscustomobject] @{ Cli = $cliK; Common = $c.Common; Owner = $peerOwnerK; BatchMarker = $null })
	$b0K = (git -C $c.Session rev-parse HEAD).Trim()
	Add-Commit $c.Primary @{ 'Other.txt' = "case k b1`n" }
	$b1K = (git -C $c.Primary rev-parse main).Trim()
	$sentinelK = Join-Path $ScratchRoot "hook-k-$([guid]::NewGuid().ToString('N')).flag"
	$hookPathK = Join-Path $c.Common 'hooks/post-merge'
	$cleanupPaths.Add($sentinelK); $cleanupPaths.Add($hookPathK)
	Write-Text $sentinelK "1`n"
	New-Item -ItemType Directory -Force (Split-Path -Parent $hookPathK) | Out-Null
	Write-Text $hookPathK "#!/bin/sh`nunset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_PREFIX`nif [ -f `"$($sentinelK.Replace('\', '/'))`" ]; then`n  `"$($cliK.Replace('\', '/'))`" lock claim --repo `"$($c.Common.Replace('\', '/'))`" --owner `"$peerOwnerK`" --session peer-k --worktree `"$($c.Primary.Replace('\', '/'))`" --lease-seconds 60 --wait-seconds 5 >/dev/null && rm -f `"$($sentinelK.Replace('\', '/'))`"`nfi`n"
	$logK = Join-Path $ScratchRoot "claim-k-$([guid]::NewGuid().ToString('N')).txt"
	$observedRejectK = Join-Path $ScratchRoot "observed-reject-k-$([guid]::NewGuid().ToString('N')).flag"
	$runnerK = Join-Path $ScratchRoot "runner-k-$([guid]::NewGuid().ToString('N')).ps1"
	$cleanupPaths.Add($observedRejectK); $cleanupPaths.Add($runnerK)
	Write-Text $runnerK @"
`$rejectFlag = '$($observedRejectK.Replace("'", "''"))'
`$targetScript = '$($claimScript.Replace("'", "''"))'
Set-PSBreakpoint -Script `$targetScript -Variable claim -Mode Write -Action {
	if (`$null -ne `$claim -and `$claim.PSObject.Properties.Name -ccontains 'code' -and [string]`$claim.code -ceq 'landing-in-progress') {
		[IO.File]::WriteAllText(`$rejectFlag, 'landing-in-progress')
	}
} | Out-Null
& `$targetScript -Plan '$($plan.Replace("'", "''"))'
exit `$LASTEXITCODE
"@
	$procK = Start-Process pwsh -WorkingDirectory $c.Session -PassThru -NoNewWindow -RedirectStandardOutput $logK -RedirectStandardError "$logK.err" `
		-ArgumentList @('-NoProfile', '-NonInteractive', '-File', "`"$runnerK`"")
	$asyncProcs.Add($procK)
	$hookWatchK = [Diagnostics.Stopwatch]::StartNew()
	while (-not (Test-Path -LiteralPath $observedRejectK) -and -not $procK.HasExited -and $hookWatchK.Elapsed.TotalSeconds -lt 30) {
		Start-Sleep -Milliseconds 50
	}
	Assert (-not (Test-Path -LiteralPath $sentinelK)) 'case k: post-merge hook acquired peer landing lock after first fast-forward'
	Assert ((Test-Path -LiteralPath $observedRejectK) -and -not $procK.HasExited) 'case k: plan claim-next returned landing-in-progress and entered bounded retry'
	Add-Commit $c.Primary @{ 'Other.txt' = "case k b2`n" }
	$b2K = (git -C $c.Primary rev-parse main).Trim()
	& $cliK lock release --repo $c.Common --owner $peerOwnerK | Out-Null
	Assert ($LASTEXITCODE -eq 0) 'case k: peer landing lock is released after advancing primary to b2'
	$finishedK = $procK.WaitForExit(60000)
	Assert $finishedK 'case k: claim completes after mid-sync peer landing lock is released'
	$textK = "$(Get-Content -Raw -LiteralPath $logK)".Trim()
	"claim case-k exit $($procK.ExitCode): $textK" | Out-Host
	$jsonK = try { $textK | ConvertFrom-Json } catch { $null }
	Assert ($b2K -cne $b1K) 'case k: peer hook acquired lease and peer advanced primary to b2'
	Assert ($procK.ExitCode -eq 0 -and $null -ne $jsonK -and $jsonK.status -ceq 'pass' -and $jsonK.code -ceq 'ok' -and $jsonK.sync.fastForwarded -eq $true -and $jsonK.sync.from -ceq $b0K -and $jsonK.sync.to -ceq $b2K) 'case k: mid-sync landing-in-progress retries and claims with cumulative sync.from..sync.to'
	Assert ((git -C $c.Session rev-parse HEAD).Trim() -ceq $b2K -and "$(git -C $c.Session config --worktree --get brokenengine.session.baseline)".Trim() -ceq $b2K) 'case k: session HEAD and baseline match b2'

	"## case l" | Out-Host
	$c = New-ClaimCase 'case-l'
	$b0L = (git -C $c.Session rev-parse HEAD).Trim()
	git -C $c.Primary rm -q $plan
	git -C $c.Primary commit -q -m remove-initial-plan
	$b1L = (git -C $c.Primary rev-parse main).Trim()
	$landedPlan = 'Documents/Plans/Scratch/LandedPlan.md'
	$sentinelL = Join-Path $ScratchRoot "hook-l-$([guid]::NewGuid().ToString('N')).flag"
	$hookPathL = Join-Path $c.Common 'hooks/post-merge'
	$cleanupPaths.Add($sentinelL); $cleanupPaths.Add($hookPathL)
	Write-Text $sentinelL "1`n"
	$landedPlanFullL = (Join-Path $c.Primary $landedPlan).Replace('\', '/')
	$landedPlanDirL = (Split-Path -Parent (Join-Path $c.Primary $landedPlan)).Replace('\', '/')
	New-Item -ItemType Directory -Force (Split-Path -Parent $hookPathL) | Out-Null
	Write-Text $hookPathL "#!/bin/sh`nunset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_COMMON_DIR GIT_PREFIX`nif [ -f `"$($sentinelL.Replace('\', '/'))`" ]; then`n  rm -f `"$($sentinelL.Replace('\', '/'))`"`n  mkdir -p `"$landedPlanDirL`"`n  printf '<!-- broken-engine-plan/v2 {`"createdUtc`":`"2026-11-30T00:00:00.000Z`",`"dependsOn`":[]} -->\n# Landed Plan\n\n## Context\n\nScratch.\n' > `"$landedPlanFullL`"`n  git -C `"$($c.Primary.Replace('\', '/'))`" add -A && git -C `"$($c.Primary.Replace('\', '/'))`" commit -q -m land-plan-l`nfi`n"
	$runL = Invoke-Claim $c -Bare
	$b2L = (git -C $c.Primary rev-parse main).Trim()
	Assert ($b2L -cne $b1L) 'case l: post-merge hook landed a new Plan on primary at b2'
	Assert ($runL.Code -eq 0 -and $null -ne $runL.Json -and $runL.Json.status -ceq 'pass' -and $runL.Json.code -ceq 'ok' -and $runL.Json.claim.plan -ceq $landedPlan -and $runL.Json.sync.fastForwarded -eq $true -and $runL.Json.sync.from -ceq $b0L -and $runL.Json.sync.to -ceq $b2L) 'case l: stale none retries after primary advance, fast-forwards to b2, and claims newly landed Plan with cumulative sync'
	Assert ((git -C $c.Session rev-parse HEAD).Trim() -ceq $b2L -and "$(git -C $c.Session config --worktree --get brokenengine.session.baseline)".Trim() -ceq $b2L) 'case l: session HEAD and baseline match b2'
} finally {
	foreach ($proc in $asyncProcs) {
		if ($null -ne $proc -and -not $proc.HasExited) {
			try { $proc.Kill() } catch {}
		}
	}
	foreach ($pl in $peerLocks) {
		$releaseOk = $false
		try {
			& $pl.Cli lock release --repo $pl.Common --owner $pl.Owner 2>&1 | Out-Null
			$releaseOk = ($LASTEXITCODE -eq 0)
		} catch {}
		if (-not [string]::IsNullOrEmpty($pl.BatchMarker) -and (Test-Path -LiteralPath $pl.BatchMarker)) {
			$canDeleteMarker = $releaseOk
			if (-not $canDeleteMarker) {
				try {
					$stRaw = (& $pl.Cli lock status --repo $pl.Common 2>$null) -join "`n"
					$stExit = $LASTEXITCODE
					$stJson = $stRaw | ConvertFrom-Json
					$canDeleteMarker = $stExit -eq 2 -and $null -ne $stJson -and $stJson.PSObject.Properties.Name -ccontains 'held' -and $stJson.held -is [bool] -and -not $stJson.held
				} catch {}
			}
			if ($canDeleteMarker) {
				try { Remove-Item -LiteralPath $pl.BatchMarker -Force } catch {}
			}
		}
	}
	foreach ($p in $cleanupPaths) {
		if (Test-Path -LiteralPath $p) {
			try { Remove-Item -LiteralPath $p -Force } catch {}
		}
	}
	foreach ($c in $cases) {
		$release = & (Join-Path $c.Primary "$outputRelative/WorktreeCli.exe") plan unclaim --repo $c.Common --worktree $c.Session --owner $c.Id --session $c.Id 2>&1
		Assert ($LASTEXITCODE -eq 0 -and "$release" -match '"code":"(released|already-absent)"') "the scratch claim of $(Split-Path -Leaf $c.Session) is released"
	}
}
