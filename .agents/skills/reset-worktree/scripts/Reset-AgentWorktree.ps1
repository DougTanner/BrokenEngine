# Readies a landed wrapper session worktree for another run: fast-forwards the session branch to the
# primary tip (handing off to the updated script in a fresh pwsh process when HEAD advances),
# deletes the worktree's Temp directory, and reruns the setup a newly created session worktree gets.
# Run it from the session worktree root. Initial refusals run before the first change.
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$scripts = Join-Path $PSScriptRoot '..\..\..\scripts'
Import-Module (Join-Path $scripts 'AgentScriptCommon.psm1') -Force
Import-Module (Join-Path $scripts 'AgentWorktreeSession.psm1') -Force -DisableNameChecking

try {
	$context = Get-AgentWorktreeSessionContext
	if ($null -eq $context.SessionId) { throw "'$($context.Worktree)' is on branch '$($context.Branch)', not a wrapper session branch, so nothing was changed." }
	$worktree = $context.Worktree
	$tip = $context.PrimaryTip
	Test-AgentWorktreeNoGitOperation $worktree
	$primaryIdentity = Get-AgentWorktreePrimaryIdentity $context.PrimaryRoot
	$batchMarkerPath = Join-Path $primaryIdentity.CommonDirectory 'worktree-landing-batch.lock'
	if (Test-Path -LiteralPath $batchMarkerPath) {
		$recordedSession = $null
		$recordedWorktree = $null
		$markerUnreadable = $false
		try {
			foreach ($line in [IO.File]::ReadAllLines($batchMarkerPath)) {
				$eq = $line.IndexOf('=')
				if ($eq -le 0) { continue }
				$key = $line.Substring(0, $eq)
				$val = $line.Substring($eq + 1)
				if ($key -ceq 'session') { $recordedSession = $val }
				elseif ($key -ceq 'worktree') { $recordedWorktree = $val }
			}
		}
		catch {
			$markerUnreadable = $true
		}
		if ($markerUnreadable -or [string]::IsNullOrWhiteSpace($recordedSession) -or [string]::IsNullOrWhiteSpace($recordedWorktree)) {
			throw "Unreadable or malformed landing batch marker '$batchMarkerPath' is present, so nothing was changed. Finish or recover the incomplete landing batch before resetting this worktree."
		}
		$canonicalWorktree = Get-AgentCanonicalPath $worktree
		if ($recordedSession -ceq $context.SessionId -and $recordedWorktree.Equals($canonicalWorktree, [StringComparison]::OrdinalIgnoreCase)) {
			throw "This session still owns an unresolved landing batch marker at '$batchMarkerPath', so nothing was changed. Finish or recover the incomplete landing batch before resetting this worktree."
		}
	}
	$privateRepos = @(Get-AgentPrivateProjectRepositories $worktree)
	$privatePrefixes = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	foreach ($repo in $privateRepos) { [void]$privatePrefixes.Add($repo.Prefix) }
	$statusRun = Invoke-AgentProcess 'git' @('-C', $worktree, 'status', '--porcelain=v1', '-z', '--untracked-files=all') $worktree
	if ($statusRun.ExitCode -ne 0) { throw "git status failed in '$worktree': $($statusRun.Stderr.Trim())" }
	$dirty = [Collections.Generic.List[string]]::new()
	$fields = @($statusRun.Stdout -split "`0")
	$index = 0
	while ($index -lt $fields.Count) {
		$record = $fields[$index]
		$index++
		if ($record.Length -lt 4) { continue }
		$state = $record.Substring(0, 2)
		$path = $record.Substring(3)
		if ($state.Contains('R') -or $state.Contains('C')) {
			if ($index -lt $fields.Count) { $index++ }
		}
		if ($state -ceq '??' -and $privatePrefixes.Contains($path)) { continue }
		$dirty.Add("$state $path")
	}
	if ($dirty.Count -ne 0) { throw "The worktree has uncommitted or untracked changes, so nothing was changed: $($dirty -join '; ')" }
	& git -C $worktree merge-base --is-ancestor HEAD $tip
	if ($LASTEXITCODE -gt 1) { throw "git merge-base --is-ancestor HEAD $tip failed." }
	if ($LASTEXITCODE -ne 0) {
		$held = @(Invoke-AgentGit @('-C', $worktree, 'rev-list', "$tip..HEAD"))
		throw "Branch '$($context.Branch)' holds $($held.Count) commit(s) primary tip $tip does not ($($held -join ', ')), so nothing was changed. Land them first; if the primary branch was rewritten under this session, run pwsh -NoProfile -NonInteractive -File .agents/scripts/Repair-SessionForkPoint.ps1 from the session worktree root instead."
	}
	foreach ($repo in $privateRepos) {
		Test-AgentWorktreeNoGitOperation $repo.Root
		$repoDirty = @(Invoke-AgentGit @('-C', $repo.Root, 'status', '--porcelain', '--untracked-files=all'))
		if ($repoDirty.Count -ne 0) { throw "The private project clone '$($repo.Name)' has uncommitted or untracked changes, so nothing was changed: $($repoDirty -join '; ')" }
		& git -C $repo.Root rev-parse --verify --quiet 'HEAD^{commit}' *> $null
		if ($LASTEXITCODE -ne 0) { throw "The private project clone '$($repo.Name)' at '$($repo.Root)' has no initial commit (unborn HEAD), so nothing was changed." }
	}
	$checkedPrivateUpstreams = @{}
	foreach ($repo in $privateRepos) {
		Invoke-AgentGit @('-C', $repo.Root, 'fetch') | Out-Null
		$repoHeld = @(Invoke-AgentGit @('-C', $repo.Root, 'rev-list', '@{upstream}..HEAD'))
		if ($repoHeld.Count -ne 0) { throw "The private project clone '$($repo.Name)' holds $($repoHeld.Count) commit(s) its upstream does not ($($repoHeld -join ', ')); HEADs, review refs, and Temp were left intact (fetch may have refreshed Git metadata). Land them first." }
		$checkedPrivateUpstreams[$repo.Name] = @(Invoke-AgentGit @('-C', $repo.Root, 'rev-parse', '@{upstream}'))[0].Trim()
	}

	$head = @(Invoke-AgentGit @('-C', $worktree, 'rev-parse', 'HEAD'))[0].Trim()
	if ($head -cne $tip) {
		Invoke-AgentGit @('-C', $worktree, 'merge', '--ff-only', $tip) | Out-Null
		& pwsh -NoProfile -NonInteractive -File $PSCommandPath
		if ($LASTEXITCODE -ne 0) {
			[Console]::Error.WriteLine("Fast-forward to $tip completed before the updated reset script failed (exit $LASTEXITCODE); resolve the error above and rerun.")
			exit $LASTEXITCODE
		}
		exit 0
	}
	# The next task starts with no reviewed round (Get-ChangeWorkflowSteps.ps1 header); deleting an absent ref succeeds.
	foreach ($repository in (@($worktree) + @($privateRepos | ForEach-Object Root))) {
		Invoke-AgentGit @('-C', $repository, 'update-ref', '-d', '--no-deref', 'refs/worktree/review-rounds') | Out-Null
	}
	$temp = Join-Path $worktree 'Temp'
	if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force -Confirm:$false }
	foreach ($repo in $privateRepos) {
		Invoke-AgentGit @('-C', $repo.Root, 'merge', '--ff-only', [string]$checkedPrivateUpstreams[$repo.Name]) | Out-Null
	}
	New-Item -ItemType Directory -Path $temp -Force | Out-Null
	$setupLogRelativePath = 'Temp/reset-worktree-setup.log'
	$setupLogPath = Join-Path $temp 'reset-worktree-setup.log'
	$initScript = Join-Path $scripts 'Initialize-AgentWorktreeSession.ps1'
	$checkedPrivateUpstreamsJson = ConvertTo-Json -InputObject $checkedPrivateUpstreams -Compress
	$setupCommand = '$ErrorActionPreference = ''Stop''; $LASTEXITCODE = 0; & $args[0] -RepositoryRoot $args[1] -Worktree $args[2] -TargetBranch $args[3] -Baseline $args[4] -CheckedPrivateUpstreams (ConvertFrom-Json -InputObject $args[5] -AsHashtable); if (-not $?) { exit $(if ($LASTEXITCODE -ne 0) { $LASTEXITCODE } else { 1 }) }; exit 0'
	$setupLines = @(& pwsh -NoProfile -NonInteractive -CommandWithArgs $setupCommand $initScript $context.PrimaryRoot $worktree $context.PrimaryBranch $tip $checkedPrivateUpstreamsJson *>&1 | ForEach-Object { "$_" })
	$setupExitCode = $LASTEXITCODE
	if (-not (Test-Path -LiteralPath $temp)) { New-Item -ItemType Directory -Path $temp -Force | Out-Null }
	[IO.File]::WriteAllLines($setupLogPath, [string[]]$setupLines, [Text.UTF8Encoding]::new($false))
	if ($setupExitCode -ne 0) {
		$tail = @($setupLines | Where-Object { -not [string]::IsNullOrWhiteSpace($_) } | Select-Object -Last 40)
		foreach ($line in $tail) { [Console]::Error.WriteLine($line) }
		[Console]::Error.WriteLine("Setup log: $setupLogRelativePath")
		[Console]::Error.WriteLine("Worktree setup failed (exit $setupExitCode).")
		exit $setupExitCode
	}
	Write-Host "Setup log: $setupLogRelativePath"
	Write-Host "Reset worktree $worktree on branch $($context.Branch) to baseline $tip."
	exit 0
}
catch {
	[Console]::Error.WriteLine($_.Exception.Message)
	exit 1
}
