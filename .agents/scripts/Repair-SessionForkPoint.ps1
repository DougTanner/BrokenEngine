# Repairs a session branch in place after the primary branch was rewritten under it: replays the
# session's own commits onto the new primary tip and updates the worktree's recorded session
# baseline in Git worktree config. Run it from the session worktree root.
# -Advance -Baseline <session baseline> advances a session when primary moved past or was rewritten
# under it, or when a private project upstream moved past it: when the session branch is behind, it
# validates -Baseline against the merge base or primary's reflog --fork-point before moving any
# repository, then fast-forwards the clones first; the step script's sync row is its caller. In both
# modes a replay that stops on a conflict stays in progress, and rerunning the same command after
# resolving and staging the conflicted paths finishes it. Contract:
# .agents/references/session-fork-point-repair.md.
[CmdletBinding(DefaultParameterSetName = 'Repair')]
param(
	[Parameter(Mandatory, ParameterSetName = 'Advance')][switch] $Advance,
	[Parameter(Mandatory, ParameterSetName = 'Advance')][string] $Baseline
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Complete-ForkPointRepair([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message, $Context = $null, $ForkPoint = $null, $Baseline = $null, [bool] $Rebased = $false) {
	[ordered]@{
		schemaVersion = 'broken-engine-fork-point-repair/v1'
		status = $Status
		code = $Code
		message = $Message
		exitCode = $ExitCode
		forkPoint = $ForkPoint
		primaryTip = if ($null -ne $Context) { $Context.PrimaryTip } else { $null }
		branch = if ($null -ne $Context) { $Context.Branch } else { $null }
		baseline = $Baseline
		rebased = $Rebased
	} | ConvertTo-Json -Compress -Depth 8
	exit $ExitCode
}

# Records Tip, the commit a finished replay is onto, as the session baseline and completes. Failure is a restore
# failure after the replay, which only -Advance passes, still recording Tip so a rerun skips the synced side.
function Complete-FinishedReplay([string] $Tip, $ForkPoint, [string] $Failure) {
	$replayed = "Replayed branch '$($context.Branch)'$(if ($null -ne $ForkPoint) { " from fork point $ForkPoint" }) onto $Tip"
	try { Set-AgentWorktreeSessionConfig -Worktree $context.Worktree -Baseline $Tip }
	catch {
		$quotedWorktree = [Management.Automation.Language.CodeGeneration]::EscapeSingleQuotedStringContent($context.Worktree)
		$reported = if ($Advance) { $Tip } else { $null }
		Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "$replayed, but recording the new baseline in Git worktree config failed: $($_.Exception.Message) $Failure Record it manually with: ``git -C '$quotedWorktree' config --worktree --replace-all brokenengine.session.baseline $Tip``" $context $ForkPoint $reported $true
	}
	if (-not [string]::IsNullOrEmpty($Failure)) { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "Replay target $Tip was recorded as the new baseline. $Failure" $context $ForkPoint $Tip $true }
	Complete-ForkPointRepair 0 'pass' 'ok' "$replayed, and recorded that tip as the new baseline." $context $ForkPoint $Tip $true
}

function Complete-UnrecoverableForkPoint([string] $ForkPoint, [string] $Baseline) {
	Complete-ForkPointRepair 2 'blocked' 'fork-point.not-recoverable' "Fork point $ForkPoint is still an ancestor of primary tip $($context.PrimaryTip), so the pre-rewrite fork point is unrecoverable and nothing was changed." $context $ForkPoint $Baseline $false
}

Import-Module (Join-Path $PSScriptRoot 'AgentWorktreeSession.psm1') -Force -DisableNameChecking

# A replay this repair stopped is finished before session resolution, which fails while Git has HEAD detached.
$resume = $null
$resumeFailure = ''
try { $resume = Resume-AgentWorktreeForkPoint (Get-Location).Path }
catch {
	if ($_.Exception.Data['Rebased'] -ne $true) { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' $_.Exception.Message }
	$resumeFailure = $_.Exception.Message
	$resume = [pscustomobject]@{ Outcome = 'rebased'; ForkPoint = $null; Baseline = $_.Exception.Data['Baseline'] }
}

$context = $null
try { $context = Get-AgentWorktreeSessionContext }
catch { Complete-ForkPointRepair 1 'error' 'session.unresolved' "The session worktree could not be resolved: $($_.Exception.Message)" }

if ($Advance) {
	Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1') -Force -DisableNameChecking
	Import-Module (Join-Path $PSScriptRoot 'SessionChangeInventory.psm1') -Force -DisableNameChecking
	$worktree = $context.Worktree
	$unchanged = $context.Baseline
	if ($null -eq $context.SessionId) { Complete-ForkPointRepair 1 'error' 'session.unresolved' "'$worktree' is on branch '$($context.Branch)', not a session branch, so nothing was changed." $context -Baseline $unchanged }
	if ($null -ne $resume) { Complete-FinishedReplay $resume.Baseline $null $resumeFailure }
	if ((Get-ReviewRoundState -RepositoryRoot $worktree -ChainOnly).Open) { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "A review round is open in '$worktree'; close it before syncing. Nothing was changed." $context -Baseline $unchanged }
	# A commit replay starts only from a proven fork point, validated before either repository moves: -Baseline when it
	# is the merge base of HEAD and primary tip (unless an orphaned recorded baseline is on HEAD), or primary's reflog
	# --fork-point when primary was rewritten under it.
	$forkPoint = $null
	& git -C $worktree merge-base --is-ancestor $context.PrimaryTip HEAD
	$engineBehind = $LASTEXITCODE -ne 0
	if ($engineBehind) {
		$resolved = "$(& git -C $worktree rev-parse --verify --quiet "$Baseline^{commit}" 2>$null)".Trim()
		$mergeBase = "$(& git -C $worktree merge-base HEAD $context.PrimaryTip 2>$null)".Trim()
		$hasMergeBase = -not [string]::IsNullOrEmpty($mergeBase)
		if ([string]::IsNullOrEmpty($resolved)) {
			Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "-Baseline '$Baseline' could not be resolved as a commit, so the session's fork point is unproven and nothing was changed." $context -Baseline $unchanged
		}
		$orphaned = $context.OrphanedBaseline
		$configuredOrphaned = $false
		if (-not [string]::IsNullOrEmpty($orphaned)) {
			& git -C $worktree merge-base --is-ancestor $orphaned HEAD
			$configuredOrphaned = $LASTEXITCODE -eq 0
		}
		if ($hasMergeBase -and $resolved -ceq $mergeBase -and -not $configuredOrphaned) { $forkPoint = $resolved }
		else {
			if ($resolved -cne $mergeBase) {
				& git -C $worktree merge-base --is-ancestor $resolved $context.PrimaryTip
				if ($LASTEXITCODE -eq 0) {
					$refusal = if ($hasMergeBase) {
						"-Baseline '$Baseline' is not $mergeBase, the merge base of HEAD and primary tip $($context.PrimaryTip), so the session's fork point is unproven and nothing was changed."
					} else {
						"HEAD and primary tip $($context.PrimaryTip) share no merge base, so -Baseline '$Baseline' cannot prove the session's fork point and nothing was changed."
					}
					Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' $refusal $context -Baseline $unchanged
				}
			}
			$lookup = @(& git -C $worktree merge-base --fork-point "refs/heads/$($context.PrimaryBranch)" HEAD 2>$null)
			$recovered = if ($LASTEXITCODE -eq 0 -and $lookup.Count -eq 1 -and -not [string]::IsNullOrWhiteSpace($lookup[0])) { $lookup[0].Trim() } else { $mergeBase }
			$recoveredOffPrimary = $false
			if (-not [string]::IsNullOrEmpty($recovered)) {
				& git -C $worktree merge-base --is-ancestor $recovered $context.PrimaryTip
				$recoveredOffPrimary = $LASTEXITCODE -eq 1
			}
			$recoveredValid = $recoveredOffPrimary
			if ($recoveredValid -and $configuredOrphaned) {
				& git -C $worktree merge-base --is-ancestor $orphaned $recovered
				$recoveredValid = $LASTEXITCODE -eq 0
			}
			if ($recoveredValid) {
				if ($resolved -cne $recovered) {
					Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "-Baseline '$Baseline' is not primary's reflog fork point $recovered, so the session's fork point is unproven and nothing was changed." $context -Baseline $unchanged
				}
				$forkPoint = $recovered
			}
			else {
				if ($configuredOrphaned -and ($resolved -ceq $orphaned -or ($hasMergeBase -and $resolved -ceq $mergeBase))) {
					if (-not $hasMergeBase) {
						Complete-ForkPointRepair 1 'error' 'session.unresolved' "HEAD and primary tip $($context.PrimaryTip) share no common ancestor, so the pre-rewrite fork point is unrecoverable and nothing was changed." $context
					}
					Complete-UnrecoverableForkPoint $mergeBase $mergeBase
				}
				$refusal = if ($hasMergeBase) {
					"-Baseline '$Baseline' is not $mergeBase, the merge base of HEAD and primary tip $($context.PrimaryTip), or a valid pre-rewrite fork point, so the session's fork point is unproven and nothing was changed."
				} else {
					"HEAD and primary tip $($context.PrimaryTip) share no merge base, and -Baseline '$Baseline' is not a valid pre-rewrite fork point, so the session's fork point is unproven and nothing was changed."
				}
				Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' $refusal $context -Baseline $unchanged
			}
		}
	}
	# Private project clones first, in ordinal order; preflight every clone that needs to advance before mutating any.
	$privateRepos = @(Get-AgentPrivateProjectRepositories $worktree)
	$clonesToSync = [Collections.Generic.List[object]]::new()
	foreach ($repo in $privateRepos) {
		try {
			$fetchOutput = @(& git -C $repo.Root fetch 2>&1)
			if ($LASTEXITCODE -ne 0) { throw "git fetch failed: $($fetchOutput -join '; ')" }
			& git -C $repo.Root rev-parse --verify --quiet 'HEAD^{commit}' *> $null
			if ($LASTEXITCODE -ne 0) { throw "The private project repository '$($repo.Name)' at '$($repo.Root)' has no initial commit (unborn HEAD)." }
			& git -C $repo.Root merge-base --is-ancestor '@{upstream}' HEAD
			if ($LASTEXITCODE -gt 1) { throw "git merge-base --is-ancestor @{upstream} HEAD failed." }
			if ($LASTEXITCODE -ne 0) {
				$held = @(Invoke-AgentGit @('-C', $repo.Root, 'rev-list', '@{upstream}..HEAD'))
				if ($held.Count -ne 0) {
					Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "The session private project clone '$($repo.Name)' ('$($repo.Root)') holds $($held.Count) commit(s) its upstream does not ($($held -join ', ')), so it cannot be fast-forwarded; neither any clone nor the session branch was moved. Report this to the user, who decides how to resolve it; these are ordinary unlanded private-project commits to land." $context -Baseline $unchanged
				}
				Test-AgentWorktreeNoGitOperation $repo.Root
				$unmerged = @(Invoke-AgentGit @('-C', $repo.Root, 'ls-files', '--unmerged'))
				if ($unmerged.Count -ne 0) {
					throw "The private project clone '$($repo.Name)' at '$($repo.Root)' has unmerged index entries; resolve and mark them resolved before syncing."
				}
				$upstreamTip = @(Invoke-AgentGit @('-C', $repo.Root, 'rev-parse', '@{upstream}'))[0].Trim()
				$cloneHead = @(Invoke-AgentGit @('-C', $repo.Root, 'rev-parse', 'HEAD'))[0].Trim()
				$cloneBranch = @(Invoke-AgentGit @('-C', $repo.Root, 'branch', '--show-current'))[0].Trim()
				$clonesToSync.Add([pscustomobject]@{ Name = $repo.Name; Root = $repo.Root; Branch = $cloneBranch; UpstreamTip = $upstreamTip; Head = $cloneHead })
			}
		}
		catch { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "Syncing the session private project clone '$($repo.Name)' ('$($repo.Root)') failed, so neither any clone nor the session branch was synced; after resolving the clone, rerun this command. $($_.Exception.Message)" $context -Baseline $unchanged }
	}
	if ($engineBehind) {
		try {
			Test-AgentWorktreeNoGitOperation $worktree
			$unmerged = @(Invoke-AgentGit @('-C', $worktree, 'ls-files', '--unmerged'))
			if ($unmerged.Count -ne 0) {
				throw "Worktree '$worktree' has unmerged index entries; resolve and mark them resolved before syncing."
			}
		}
		catch { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' $_.Exception.Message $context $forkPoint $unchanged $false }
	}
	$syncedNames = [Collections.Generic.List[string]]::new()
	foreach ($entry in $clonesToSync) {
		try {
			[void] (Repair-AgentWorktreeForkPoint $entry.Root $entry.Branch $entry.UpstreamTip $entry.Branch $entry.Head)
			$syncedNames.Add($entry.Name)
		}
		catch { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "Syncing the session private project clone '$($entry.Name)' ('$($entry.Root)') failed, so the session branch was not synced; after resolving the clone, rerun this command. $($_.Exception.Message)" $context -Baseline $unchanged }
	}
	if (-not $engineBehind) {
		$summary = if ($syncedNames.Count -gt 0) { "Fast-forwarded session private project clone(s) ($($syncedNames -join ', ')) onto upstream; the session branch already holds primary tip $($context.PrimaryTip)." } else { 'Neither the session branch nor any private project clone is behind; nothing was changed.' }
		Complete-ForkPointRepair 0 'pass' 'ok' $summary $context -Baseline $unchanged
	}
	$failure = ''
	try { [void] (Repair-AgentWorktreeForkPoint $worktree $context.PrimaryBranch $context.PrimaryTip $context.Branch $forkPoint) }
	catch {
		if ($_.Exception.Data['Rebased'] -ne $true) { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' $_.Exception.Message $context $forkPoint $unchanged $false }
		$failure = $_.Exception.Message
	}
	Complete-FinishedReplay $context.PrimaryTip $forkPoint $failure
}

# Without -Advance a restore failure after a finished replay records no baseline.
$repair = $resume
if (-not [string]::IsNullOrEmpty($resumeFailure)) { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' $resumeFailure $context -Rebased $true }
if ($null -eq $repair) {
	try { $repair = Repair-AgentWorktreeForkPoint $context.Worktree $context.PrimaryBranch $context.PrimaryTip $context.Branch }
	catch { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' $_.Exception.Message $context -Rebased ($_.Exception.Data['Rebased'] -eq $true) }
}

# This caller runs only because the primary branch was rewritten. An ancestor fork
# point therefore means the pre-rewrite tip has expired from the reflog and the true fork point is
# unrecoverable, which is a blocker to report rather than a baseline to guess from.
if ($repair.Outcome -cne 'rebased') { Complete-UnrecoverableForkPoint $repair.ForkPoint $repair.Baseline }
Complete-FinishedReplay $repair.Baseline $repair.ForkPoint ''
