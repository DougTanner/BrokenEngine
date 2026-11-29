# Repairs a session branch in place after the primary branch was rewritten under it: replays the
# session's own commits onto the new primary tip and updates the worktree's recorded session
# baseline in Git worktree config. Run it from the session worktree root. `/finalize-changes` and
# the diverged-session block message of `/next-plan`'s claim script are its documented callers.
# -Advance -Baseline <session baseline> instead brings a session that primary or the Coretide
# upstream moved past forward, the clone first; the step script's sync row is its caller. In both
# modes a replay that stops on a conflict stays in progress, and rerunning the same command after
# resolving and staging the conflicted paths finishes it. Contract:
# .agents/skills/finalize-changes/references/scripts.md ### Session fork-point repair.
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
	# A commit replay starts only from a proven fork point: the session baseline main recorded, while it is still the
	# merge base of HEAD and the primary tip. After a rewrite of primary they differ, and the plain mode applies.
	$forkPoint = $null
	& git -C $worktree merge-base --is-ancestor $context.PrimaryTip HEAD
	$engineBehind = $LASTEXITCODE -ne 0
	if ($engineBehind) {
		$resolved = "$(& git -C $worktree rev-parse --verify --quiet "$Baseline^{commit}" 2>$null)".Trim()
		$mergeBase = "$(& git -C $worktree merge-base HEAD $context.PrimaryTip 2>$null)".Trim()
		if ([string]::IsNullOrEmpty($resolved) -or $resolved -cne $mergeBase) {
			Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "-Baseline '$Baseline' is not $mergeBase, the merge base of HEAD and primary tip $($context.PrimaryTip), so the session's fork point is unproven and nothing was changed. If primary was rewritten under this session, run this script without -Advance." $context -Baseline $unchanged
		}
		$forkPoint = $resolved
	}
	# Coretide first, as the freeze orders them; the clone only fast-forwards.
	$coretide = Get-AgentCoretideRepository $worktree
	$cloneSynced = $false
	if ($null -ne $coretide) {
		try {
			$fetchOutput = @(& git -C $coretide fetch 2>&1)
			if ($LASTEXITCODE -ne 0) { throw "git fetch failed: $($fetchOutput -join '; ')" }
			& git -C $coretide merge-base --is-ancestor '@{upstream}' HEAD
			if ($LASTEXITCODE -ne 0) {
				$held = @(Invoke-AgentGit @('-C', $coretide, 'rev-list', '@{upstream}..HEAD'))
				if ($held.Count -ne 0) {
					Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "The session Coretide clone '$coretide' holds $($held.Count) commit(s) its upstream does not ($($held -join ', ')), so it cannot be fast-forwarded; neither the clone nor the session branch was moved. Report this to the user, who decides how to resolve it; these are ordinary unlanded Coretide commits to land." $context -Baseline $unchanged
				}
				$upstreamTip = @(Invoke-AgentGit @('-C', $coretide, 'rev-parse', '@{upstream}'))[0].Trim()
				$cloneHead = @(Invoke-AgentGit @('-C', $coretide, 'rev-parse', 'HEAD'))[0].Trim()
				$cloneBranch = @(Invoke-AgentGit @('-C', $coretide, 'branch', '--show-current'))[0].Trim()
				[void] (Repair-AgentWorktreeForkPoint $coretide $cloneBranch $upstreamTip $cloneBranch $cloneHead)
				$cloneSynced = $true
			}
		}
		catch { Complete-ForkPointRepair 2 'blocked' 'fork-point.repair-refused' "Syncing the session Coretide clone '$coretide' failed, so the session branch was not synced; after resolving the clone, rerun this command. $($_.Exception.Message)" $context -Baseline $unchanged }
	}
	if (-not $engineBehind) {
		$summary = if ($cloneSynced) { "Fast-forwarded the session Coretide clone '$coretide' onto its upstream; the session branch already holds primary tip $($context.PrimaryTip)." } else { 'Neither the session branch nor the Coretide clone is behind; nothing was changed.' }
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
if ($repair.Outcome -cne 'rebased') {
	Complete-ForkPointRepair 2 'blocked' 'fork-point.not-recoverable' "Fork point $($repair.ForkPoint) is still an ancestor of primary tip $($context.PrimaryTip), so the pre-rewrite fork point is unrecoverable and nothing was changed." $context $repair.ForkPoint $repair.Baseline $false
}
Complete-FinishedReplay $repair.Baseline $repair.ForkPoint ''
