# Repairs a session branch in place after the primary branch was rewritten under it: replays the
# session's own commits onto the new primary tip and updates the worktree's recorded session
# baseline in Git worktree config. Run it from the session worktree root.
# Contract: .agents/references/session-fork-point-repair.md.
[CmdletBinding(DefaultParameterSetName = 'Repair')]
param(
	[Parameter(Mandatory, ParameterSetName = 'Advance')][switch] $Advance,
	[Parameter(Mandatory, ParameterSetName = 'Advance')][string] $Baseline
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Complete-ForkPointRepair([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message, $Context = $null, $ForkPoint = $null, $Baseline = $null, [bool] $Rebased = $false, [Nullable[bool]] $BuildInputsChanged = $null) {
	if ($ExitCode -ne 0) {
		$Message = "Recovery guidance: .agents/references/session-fork-point-repair.md. $Message"
	}
	[ordered]@{
		schemaVersion = 'broken-engine-fork-point-repair/v2'
		status = $Status
		code = $Code
		message = $Message
		exitCode = $ExitCode
		forkPoint = $ForkPoint
		primaryTip = if ($null -ne $Context) { $Context.PrimaryTip } else { $null }
		branch = if ($null -ne $Context) { $Context.Branch } else { $null }
		baseline = $Baseline
		rebased = $Rebased
		buildInputsChanged = $BuildInputsChanged
	} | ConvertTo-Json -Compress -Depth 8
	exit $ExitCode
}

# Records Tip, the commit a finished replay is onto, as the session baseline and completes. Failure is a restore
# failure after the replay, still recording Tip so the recorded baseline stays the session's fork point.
function Complete-FinishedReplay([string] $Tip, $ForkPoint, [string] $Failure, [string[]] $SyncedPrivateProjects = @()) {
	$syncedPrefix = if ($SyncedPrivateProjects.Count -gt 0) { "Replayed or fast-forwarded session private project clone(s) ($($SyncedPrivateProjects -join ', ')) onto upstream. " } else { '' }
	$replayed = "Replayed branch '$($context.Branch)'$(if ($null -ne $ForkPoint) { " from fork point $ForkPoint" }) onto $Tip"
	try { Set-AgentWorktreeSessionConfig -Worktree $context.Worktree -Baseline $Tip }
	catch {
		$quotedWorktree = [Management.Automation.Language.CodeGeneration]::EscapeSingleQuotedStringContent($context.Worktree)
		$reported = if ($Advance) { $Tip } else { $null }
		Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "${syncedPrefix}$replayed, but recording the new baseline in Git worktree config failed: $($_.Exception.Message) $Failure Record it manually with: ``git -C '$quotedWorktree' config --worktree --replace-all brokenengine.session.baseline $Tip``" $context $ForkPoint $reported $true
	}
	if (-not [string]::IsNullOrEmpty($Failure)) { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "${syncedPrefix}Replay target $Tip was recorded as the new baseline. $Failure" $context $ForkPoint $Tip $true }
	$buildInputsChanged = $SyncedPrivateProjects.Count -gt 0 -or $null -eq $ForkPoint -or (Test-AgentWorktreeBuildInputsChanged $context.Worktree $ForkPoint $Tip)
	Complete-ForkPointRepair 0 'pass' 'ok' "${syncedPrefix}$replayed, and recorded that tip as the new baseline." $context $ForkPoint $Tip $true $buildInputsChanged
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
	$resume = [pscustomobject]@{ Baseline = $_.Exception.Data['Baseline'] }
}

# A finished replay is recorded and its failure reported without the target tip, so neither a failed fetch nor a
# deleted shared branch may hide $resumeFailure. -Advance also accepts a deleted shared branch, to finish stopped private
# project clone replays before it stops.
$context = $null
try { $context = Get-AgentWorktreeSessionContext -Fetch:($Advance -and $null -eq $resume) -AllowMissingTarget:($Advance -or $null -ne $resume) }
catch { Complete-ForkPointRepair 1 'error' 'session.unresolved' "The session worktree could not be resolved: $($_.Exception.Message)" }

$syncedNames = [Collections.Generic.List[string]]::new()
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
	$engineBehind = $false
	$targetMissing = $null -eq $context.PrimaryTip
	if (-not $targetMissing) {
		& git -C $worktree merge-base --is-ancestor $context.PrimaryTip HEAD
		# A primary moved back to an older commit is still an ancestor of HEAD, so only the orphaned baseline shows the
		# replay is owed.
		$engineBehind = $LASTEXITCODE -ne 0 -or $null -ne $context.OrphanedBaseline
	}
	if ($engineBehind) {
		$resolved = "$(& git -C $worktree rev-parse --verify --quiet "$Baseline^{commit}" 2>$null)".Trim()
		$mergeBase = "$(& git -C $worktree merge-base HEAD $context.PrimaryTip 2>$null)".Trim()
		$hasMergeBase = -not [string]::IsNullOrEmpty($mergeBase)
		if ([string]::IsNullOrEmpty($resolved)) {
			Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "-Baseline '$Baseline' could not be resolved as a commit, so the session's fork point is unproven and nothing was changed." $context -Baseline $unchanged
		}
		$orphaned = $context.OrphanedBaseline
		$configuredOrphaned = -not [string]::IsNullOrEmpty($orphaned)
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
			$lookup = @(& git -C $worktree merge-base --fork-point $context.PrimaryReference HEAD 2>$null)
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
	# Private project clones first, in ordinal order: finish every stopped clone replay, whose detached HEAD has no
	# upstream to check, then preflight every clone that needs to advance before starting any new replay.
	$privateRepos = @(Get-AgentPrivateProjectRepositories $worktree)
	$clonesToSync = [Collections.Generic.List[object]]::new()
	try {
		foreach ($repo in $privateRepos) {
			if ($null -ne (Resume-AgentWorktreeForkPoint $repo.Root)) { $syncedNames.Add($repo.Name) }
		}
		if ($targetMissing) {
			$finished = if ($syncedNames.Count -gt 0) { "Finished the stopped replay of session private project clone(s) ($($syncedNames -join ', ')). " } else { '' }
			Complete-ForkPointRepair 1 'error' 'session.unresolved' "${finished}Shared branch '$($context.PrimaryBranch)', this session's recorded target, no longer exists on the remote, so no new replay was started and the session branch was not synced." $context -Baseline $unchanged
		}
		foreach ($repo in $privateRepos) {
			$fetchOutput = @(& git -C $repo.Root fetch 2>&1)
			if ($LASTEXITCODE -ne 0) { throw "git fetch failed: $($fetchOutput -join '; ')" }
			& git -C $repo.Root rev-parse --verify --quiet 'HEAD^{commit}' *> $null
			if ($LASTEXITCODE -ne 0) { throw "The private project repository '$($repo.Name)' at '$($repo.Root)' has no initial commit (unborn HEAD)." }
			& git -C $repo.Root merge-base --is-ancestor '@{upstream}' HEAD
			if ($LASTEXITCODE -gt 1) { throw "git merge-base --is-ancestor @{upstream} HEAD failed." }
			if ($LASTEXITCODE -ne 0) {
				$upstreamTip = @(Invoke-AgentGit @('-C', $repo.Root, 'rev-parse', '@{upstream}'))[0].Trim()
				$cloneForkPoint = "$(& git -C $repo.Root merge-base HEAD $upstreamTip 2>$null)".Trim()
				if ([string]::IsNullOrEmpty($cloneForkPoint)) { throw "HEAD and upstream tip $upstreamTip share no merge base, so the clone has no fork point to replay from." }
				$reflogForkPoint = "$(& git -C $repo.Root merge-base --fork-point '@{upstream}' HEAD 2>$null)".Trim()
				if (-not [string]::IsNullOrEmpty($reflogForkPoint) -and $reflogForkPoint -cne $cloneForkPoint) {
					throw "The upstream was rewritten under the clone: its merge base with HEAD is $cloneForkPoint, but its reflog fork point is $reflogForkPoint, so a replay would bring dropped upstream commits back."
				}
				Test-AgentWorktreeNoGitOperation $repo.Root
				$unmerged = @(Invoke-AgentGit @('-C', $repo.Root, 'ls-files', '--unmerged'))
				if ($unmerged.Count -ne 0) {
					throw "The private project clone '$($repo.Name)' at '$($repo.Root)' has unmerged index entries; resolve and mark them resolved before syncing."
				}
				$cloneBranch = @(Invoke-AgentGit @('-C', $repo.Root, 'branch', '--show-current'))[0].Trim()
				$clonesToSync.Add([pscustomobject]@{ Name = $repo.Name; Root = $repo.Root; Branch = $cloneBranch; UpstreamTip = $upstreamTip; ForkPoint = $cloneForkPoint })
			}
		}
	}
	catch { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "Syncing the session private project clone '$($repo.Name)' ('$($repo.Root)') failed, so no new clone replay was started and the session branch was not synced; after resolving the clone, rerun this command. $($_.Exception.Message)" $context -Baseline $unchanged }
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
	foreach ($entry in $clonesToSync) {
		try {
			[void] (Repair-AgentWorktreeForkPoint $entry.Root $entry.UpstreamTip $entry.Branch $entry.ForkPoint)
			if (-not $syncedNames.Contains($entry.Name)) { $syncedNames.Add($entry.Name) }
		}
		catch { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "Syncing the session private project clone '$($entry.Name)' ('$($entry.Root)') failed, so the session branch was not synced; after resolving the clone, rerun this command. $($_.Exception.Message)" $context -Baseline $unchanged }
	}
	if (-not $engineBehind) {
		$summary = if ($syncedNames.Count -gt 0) { "Replayed or fast-forwarded session private project clone(s) ($($syncedNames -join ', ')) onto upstream; the session branch already holds primary tip $($context.PrimaryTip)." } else { 'Neither the session branch nor any private project clone is behind; nothing was changed.' }
		Complete-ForkPointRepair 0 'pass' 'ok' $summary $context -Baseline $unchanged -BuildInputsChanged ($syncedNames.Count -gt 0)
	}
}
else {
	if ($null -ne $resume) { Complete-FinishedReplay $resume.Baseline $null $resumeFailure }
	# The replay starts only from the recorded baseline, the fork point this repair trusts.
	$forkPoint = $context.OrphanedBaseline
	$unchanged = $null
	if ($null -eq $forkPoint) {
		Complete-ForkPointRepair 2 'blocked' 'fork-point.not-recoverable' "No recorded session baseline is both off the history of primary tip $($context.PrimaryTip) and on the history of HEAD, so the session's fork point is unrecoverable and nothing was changed." $context
	}
}
$failure = ''
try { [void] (Repair-AgentWorktreeForkPoint $context.Worktree $context.PrimaryTip $context.Branch $forkPoint) }
catch {
	if ($_.Exception.Data['Rebased'] -ne $true) { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' $_.Exception.Message $context $forkPoint $unchanged $false }
	$failure = $_.Exception.Message
}
Complete-FinishedReplay $context.PrimaryTip $forkPoint $failure ([string[]] $syncedNames.ToArray())
