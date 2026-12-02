
# Single pre-approval mutation boundary for a session landing.
# Invoked after reconciliation has produced the final clean session tree (and
# re-invoked after an overlap-recovery rebase), with the same identities,
# branches, and expected tips required by the shared structural sanity check.
#
# The command validates the original candidate, collapses a linear multi-commit
# session range to one deterministic tree-identical commit with the session's
# merge-base with primary as its sole parent, atomically replaces only the expected
# session ref, rolls back a replacement whose postconditions fail, and reruns the
# structural sanity check against the final tip. The replacement commit inherits the
# oldest session commit's message unless -CommitMessageFile supplies one, which also
# forces a replacement commit for a single-commit range so the new message is carried.
# Callers never reconstruct its Git commands
# inline. The review window opens after this finalizer dispatch returns its
# handoff: Show-FinalizeApprovalReview.ps1 owns that SmartGit boundary, the
# finalizer fills its command line in at workflow step 6, once the returned tip
# is bound into a fully staged landing, and main runs it.
#
# Success contract: exit 0, schema broken-engine-finalize-approval-preparation/v4,
# status pass, code ok, final sanity PASS, and `session.currentTip` and
# `candidate.commit` naming the exact same validated approval and landing
# candidate. The tree identity checks preserve
# content across a squash; the returned tip replaces the pre-squash session tip in
# every approval-bound field. A non-overlapping primary advance does not move
# the candidate's merge-base parent and does not rerun this script; landing
# replays the approved candidate onto the live primary tip, whereas overlap
# recovery re-invokes this script after its rebase. A preparation blocker leaves
# primary unchanged; if a replacement occurred, rollback: restored-original is
# required before retrying from current state.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $CurrentWorktree,
	[Parameter(Mandatory)][string] $PrimaryWorktree,
	[Parameter(Mandatory)][string] $CurrentBranch,
	[Parameter(Mandatory)][string] $PrimaryBranch,
	[Parameter(Mandatory)][string] $ExpectedCurrentTip,
	[Parameter(Mandatory)][string] $ExpectedPrimaryTip,
	[string] $VerifiedCandidateCommit,
	[string] $VerifiedCandidateTree,
	[string] $CommitMessageFile
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$verifiedCandidateCommitBound = $PSBoundParameters.ContainsKey('VerifiedCandidateCommit')
$verifiedCandidateTreeBound = $PSBoundParameters.ContainsKey('VerifiedCandidateTree')
$commitMessageFileBound = $PSBoundParameters.ContainsKey('CommitMessageFile')
$workflowModule = Join-Path $PSScriptRoot '..\..\..\scripts\FinalizeWorkflowCommon.psm1'
if (-not (Test-Path -LiteralPath $workflowModule)) {
	$workflowModule = Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts\FinalizeWorkflowCommon.psm1'
}
Import-Module $workflowModule -Force

$result = [ordered]@{
	 schemaVersion = 'broken-engine-finalize-approval-preparation/v4'
	status = 'error'
	code = 'internal.error'
	message = 'Approval preparation did not complete.'
	tips = [ordered]@{
		originalSession = $ExpectedCurrentTip
		primary = $ExpectedPrimaryTip
		approvedSession = $null
	}
	squash = [ordered]@{
		disposition = 'not-run'
		commitCount = 0
		originalTree = $null
		approvedTree = $null
		replacementCommit = $null
		approvedParent = $null
		refUpdated = $false
		rollback = 'not-required'
	}
	verifiedCandidate = [ordered]@{ commit = $VerifiedCandidateCommit; tree = $VerifiedCandidateTree; matched = $false }
	sanity = [ordered]@{
		initial = $null
		final = $null
	}
}

$script:CurrentIdentity = $null
$script:PrimaryIdentity = $null
$script:SessionRef = $null
$script:OriginalTip = $ExpectedCurrentTip
$script:ReplacementTip = $null
$script:RefUpdated = $false
$script:OverrideMessage = $null

function Complete-Preparation([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message)
{
	$result.status = $Status
	$result.code = $Code
	$result.message = $Message
	Write-Output ((New-ApprovalPreparationProjection) | ConvertTo-Json -Depth 8 -Compress)
	exit $ExitCode
}

function Get-BoundedApprovalText([AllowNull()] $Value, [int] $Limit)
{
	if ($null -eq $Value) { return [pscustomobject]@{ Text = $null; Length = 0; Truncated = $false } }
	$Value = [string]$Value
	return [pscustomobject]@{ Text = $(if ($Value.Length -gt $Limit) { $Value.Substring(0, $Limit) } else { $Value }); Length = $Value.Length; Truncated = ($Value.Length -gt $Limit) }
}

function Get-ApprovalGitObjectId([AllowNull()] $Value)
{
	if ($null -ne $Value -and [string]$Value -cmatch '^[0-9a-f]{40}\z') { return [string]$Value }
	return $null
}

function New-ApprovalPreparationProjection
{
	$message = Get-BoundedApprovalText ([string]$result.message) 512
	$code = Get-BoundedApprovalText ([string]$result.code) 128
	$diagnostics = @()
	if ($result.status -cne 'pass')
	{
		$diagnosticMessage = Get-BoundedApprovalText ([string]$result.message) 512
		$diagnosticCode = Get-BoundedApprovalText ([string]$result.code) 128
		$diagnostics = @([ordered]@{ source = 'Invoke-FinalizeApprovalPreparation'; code = $diagnosticCode.Text; codeLength = $diagnosticCode.Length; codeTruncated = $diagnosticCode.Truncated; path = $null; pathLength = 0; pathTruncated = $false; message = $diagnosticMessage.Text; messageLength = $diagnosticMessage.Length; messageTruncated = $diagnosticMessage.Truncated })
	}
	$initialState = if ($null -ne $result.sanity.initial -and $result.sanity.initial.Ok) { 'pass' } else { 'not-run' }
	$finalState = if ($null -ne $result.sanity.final -and $result.sanity.final.Ok) { 'pass' } else { 'not-run' }
	return [ordered]@{
		schemaVersion = 'broken-engine-finalize-approval-preparation/v4'; status = $result.status; code = $code.Text
		message = $message.Text; messageLength = $message.Length; messageTruncated = $message.Truncated
		session = [ordered]@{ originalTip = Get-ApprovalGitObjectId $result.tips.originalSession; currentTip = Get-ApprovalGitObjectId $result.tips.approvedSession; primaryTip = Get-ApprovalGitObjectId $result.tips.primary }
		candidate = [ordered]@{ commit = Get-ApprovalGitObjectId $result.tips.approvedSession; tree = Get-ApprovalGitObjectId $result.squash.approvedTree; parent = Get-ApprovalGitObjectId $result.squash.approvedParent }
		squash = [ordered]@{ disposition = $result.squash.disposition; commitCount = $result.squash.commitCount; refUpdated = $result.squash.refUpdated; rollback = $result.squash.rollback }
		sanity = [ordered]@{ initial = $initialState; final = $finalState }
		verifiedCandidate = [ordered]@{ supplied = $verifiedCandidateCommitBound; matched = [bool]$result.verifiedCandidate.matched }
		diagnostics = [ordered]@{ totalCount = $diagnostics.Count; items = $diagnostics; truncated = $false; selector = $null; requery = $(if ($diagnostics.Count -gt 0) { 'Invoke-FinalizeApprovalPreparation' } else { $null }) }
	}
}

function Throw-Preparation([int] $ExitCode, [string] $Code, [string] $Message)
{
	$exception = [InvalidOperationException]::new($Message)
	$exception.Data['ExitCode'] = $ExitCode
	$exception.Data['Code'] = $Code
	throw $exception
}

function Assert-Input([bool] $Condition, [string] $Message)
{
	if (-not $Condition)
	{
		Throw-Preparation 1 'input.invalid' $Message
	}
}

function Invoke-LandingSanity([string] $CurrentTip)
{
	$sanity = Test-FinalizeLandingSanity -SessionWorktree $CurrentWorktree -PrimaryWorktree $PrimaryWorktree `
		-SessionBranch $CurrentBranch -PrimaryBranch $PrimaryBranch -ExpectedSessionTip $CurrentTip -ExpectedPrimaryTip $ExpectedPrimaryTip
	if (-not $sanity.Ok)
	{
		Throw-Preparation 2 "sanity.$($sanity.Code)" "Landing sanity failed: $($sanity.Message)"
	}
	return $sanity
}

function Get-GitText([string[]] $Arguments)
{
	return (Invoke-FinalizeGit $script:CurrentIdentity $Arguments).TrimEnd("`r", "`n")
}

function Get-CommitField([string] $Commit, [string] $Format)
{
	return Get-GitText @('show', '--no-show-signature', '-s', "--format=$Format", $Commit)
}

function New-ReplacementCommit([string] $Tree, [string] $Parent, [string] $SourceCommit, [string] $OverrideMessage)
{
	$message = if ([string]::IsNullOrEmpty($OverrideMessage)) { Get-CommitField $SourceCommit '%B' } else { $OverrideMessage }
	$authorName = Get-CommitField $SourceCommit '%an'
	$authorEmail = Get-CommitField $SourceCommit '%ae'
	$authorDate = Get-CommitField $SourceCommit '%aI'
	$committerName = Get-CommitField $SourceCommit '%cn'
	$committerEmail = Get-CommitField $SourceCommit '%ce'
	$committerDate = Get-CommitField $SourceCommit '%cI'
	foreach ($value in @($message, $authorName, $authorEmail, $authorDate, $committerName, $committerEmail, $committerDate))
	{
		if ([string]::IsNullOrWhiteSpace($value))
		{
			Throw-Preparation 2 'git.commit-metadata-invalid' 'The oldest session commit does not provide complete message, author, and committer metadata.'
		}
	}

	$messagePath = Join-Path ([IO.Path]::GetTempPath()) ('BrokenEngineFinalizeMessage-' + [guid]::NewGuid().ToString('N') + '.txt')
	try
	{
		[IO.File]::WriteAllText($messagePath, $message.TrimEnd("`r", "`n") + "`n", [Text.UTF8Encoding]::new($false))
		$start = [Diagnostics.ProcessStartInfo]::new()
		$start.FileName = 'git.exe'
		$start.WorkingDirectory = $script:CurrentIdentity
		$start.UseShellExecute = $false
		$start.CreateNoWindow = $true
		$start.RedirectStandardOutput = $true
		$start.RedirectStandardError = $true
		$start.StandardOutputEncoding = [Text.UTF8Encoding]::new($false, $true)
		$start.StandardErrorEncoding = [Text.UTF8Encoding]::new($false, $true)
		foreach ($argument in @('-C', $script:CurrentIdentity, 'commit-tree', $Tree, '-p', $Parent, '-F', $messagePath))
		{
			[void] $start.ArgumentList.Add($argument)
		}
		$start.Environment['GIT_AUTHOR_NAME'] = $authorName
		$start.Environment['GIT_AUTHOR_EMAIL'] = $authorEmail
		$start.Environment['GIT_AUTHOR_DATE'] = $authorDate
		$start.Environment['GIT_COMMITTER_NAME'] = $committerName
		$start.Environment['GIT_COMMITTER_EMAIL'] = $committerEmail
		$start.Environment['GIT_COMMITTER_DATE'] = $committerDate

		$process = [Diagnostics.Process]::new()
		$process.StartInfo = $start
		if (-not $process.Start())
		{
			Throw-Preparation 1 'git.commit-tree-start-failed' 'Could not start git commit-tree.'
		}
		$stdoutTask = $process.StandardOutput.ReadToEndAsync()
		$stderrTask = $process.StandardError.ReadToEndAsync()
		$process.WaitForExit()
		$stdout = $stdoutTask.GetAwaiter().GetResult().Trim()
		$stderr = $stderrTask.GetAwaiter().GetResult().Trim()
		$exitCode = $process.ExitCode
		$process.Dispose()
		if ($exitCode -ne 0 -or $stdout -cnotmatch '^[0-9a-f]{40}$')
		{
			Throw-Preparation 1 'git.commit-tree-failed' "git commit-tree failed: $stderr"
		}
		return $stdout
	}
	finally
	{
		Remove-Item -LiteralPath $messagePath -Force -ErrorAction SilentlyContinue
	}
}

function Test-CleanSession
{
	return (Invoke-FinalizeGit $script:CurrentIdentity @('status', '--porcelain', '-z', '--untracked-files=all')).Length -eq 0
}

function Restore-OriginalRef
{
	if (-not $script:RefUpdated)
	{
		return
	}
	$result.squash.rollback = 'failed'
	$response = Invoke-FinalizeNativeText 'git.exe' @('-C', $script:CurrentIdentity, 'update-ref', $script:SessionRef, $script:OriginalTip, $script:ReplacementTip) $script:CurrentIdentity
	if ($response.ExitCode -ne 0)
	{
		throw "Atomic rollback failed: $($response.Stderr.Trim())"
	}
	$restoredTip = Get-GitText @('rev-parse', $script:SessionRef)
	if ($restoredTip -cne $script:OriginalTip)
	{
		throw 'Atomic rollback did not restore the original session ref.'
	}
	$script:RefUpdated = $false
	$result.squash.refUpdated = $false
	$result.squash.rollback = 'restored-original'
	$result.tips.approvedSession = $script:OriginalTip
	$result.squash.approvedParent = $null
}

try
{
	foreach ($hash in @($ExpectedCurrentTip, $ExpectedPrimaryTip))
	{
		# \z rather than $: .NET's $ also matches before a trailing newline, so a hex value carrying one would pass.
		Assert-Input ($hash -cmatch '^[0-9a-f]{8,40}\z') 'Commit inputs must be 8 to 40 lowercase hexadecimal characters.'
	}
	Assert-Input ($verifiedCandidateCommitBound -eq $verifiedCandidateTreeBound) 'Verified candidate commit and tree must be supplied together.'
	if ($verifiedCandidateCommitBound) {
		Assert-Input ($VerifiedCandidateCommit -cmatch '^[0-9a-f]{40}$' -and $VerifiedCandidateTree -cmatch '^[0-9a-f]{40}$') 'Verified candidate identities must be lowercase 40-character object IDs.'
	}
	if ($commitMessageFileBound)
	{
		Assert-Input (Test-Path -LiteralPath $CommitMessageFile -PathType Leaf) 'CommitMessageFile must be an existing ordinary file.'
		$script:OverrideMessage = [IO.File]::ReadAllText($CommitMessageFile)
		Assert-Input (-not [string]::IsNullOrWhiteSpace($script:OverrideMessage)) 'CommitMessageFile must not be empty.'
	}

	$script:CurrentIdentity = Get-FinalizeExistingWindowsIdentity $CurrentWorktree 'Current worktree'
	$script:PrimaryIdentity = Get-FinalizeExistingWindowsIdentity $PrimaryWorktree 'Primary worktree'
	if ($verifiedCandidateCommitBound) {
		Assert-Input (Test-FinalizeGitSuccess $script:CurrentIdentity @('rev-parse', '--verify', "$VerifiedCandidateCommit^{commit}")) 'Verified candidate commit does not exist.'
		Assert-Input ((Invoke-FinalizeGit $script:CurrentIdentity @('rev-parse', "$VerifiedCandidateCommit^{tree}")).Trim() -ceq $VerifiedCandidateTree) 'Verified candidate tree does not match its commit.'
	}
	# Only abbreviated inputs are expanded, here, so every later comparison against Git output reads a full ID;
	# a full 40-character input keeps the unchanged path that never resolved it.
	$expandedTips = @()
	foreach ($tip in @($ExpectedCurrentTip, $ExpectedPrimaryTip))
	{
		if ($tip.Length -eq 40)
		{
			$expandedTips += $tip
			continue
		}
		$expansion = Invoke-FinalizeNativeText 'git.exe' @('-C', $script:CurrentIdentity, 'rev-parse', '--verify', '--quiet', "$tip^{commit}") $script:CurrentIdentity
		$expandedTip = $expansion.Stdout.Trim()
		Assert-Input ($expansion.ExitCode -eq 0 -and $expandedTip -cmatch '^[0-9a-f]{40}\z') "Commit input '$tip' does not resolve to exactly one commit."
		$expandedTips += $expandedTip
	}
	$ExpectedCurrentTip = $expandedTips[0]
	$ExpectedPrimaryTip = $expandedTips[1]
	$result.tips.originalSession = $ExpectedCurrentTip
	$result.tips.primary = $ExpectedPrimaryTip
	$script:OriginalTip = $ExpectedCurrentTip
	Assert-Input (-not $script:CurrentIdentity.Equals($script:PrimaryIdentity, [StringComparison]::OrdinalIgnoreCase)) 'Approval preparation requires distinct session and primary worktrees.'
	Assert-Input (Test-FinalizeGitSuccess $script:CurrentIdentity @('check-ref-format', '--branch', $CurrentBranch)) 'CurrentBranch is malformed.'
	$script:SessionRef = "refs/heads/$CurrentBranch"

	if (-not (Test-CleanSession))
	{
		Throw-Preparation 2 'git.session-dirty' 'Session worktree or index is not clean.'
	}
	$result.sanity.initial = Invoke-LandingSanity $ExpectedCurrentTip

	$actualBranch = Get-GitText @('branch', '--show-current')
	$actualTip = Get-GitText @('rev-parse', 'HEAD')
	if ($actualBranch -cne $CurrentBranch -or $actualTip -cne $ExpectedCurrentTip)
	{
		Throw-Preparation 2 'git.session-identity-changed' 'Session branch or tip changed after the initial sanity check.'
	}
	$script:OriginalTip = $actualTip
	$result.tips.originalSession = $actualTip
	$result.tips.primary = $ExpectedPrimaryTip

	# A primary rewrite that drops the session baseline from primary's history lowers the merge-base
	# below it, so the squash would absorb the rewritten-away primary commits and leave a parent the
	# later primary movement check accepts. The ancestry operand is the context's own PrimaryTip, the
	# tip the context tested a recorded baseline against. Once the pre-rewrite tip has expired from
	# primary's reflog the context falls back to a baseline that passes this test, so a recorded
	# baseline the context dropped as orphaned also refuses.
	Import-Module (Join-Path (Split-Path -Parent $workflowModule) 'AgentWorktreeSession.psm1') -Force -DisableNameChecking
	$context = Get-AgentWorktreeSessionContext -Worktree $script:CurrentIdentity
	$ancestry = Invoke-FinalizeNativeText 'git.exe' @('-C', $script:CurrentIdentity, 'merge-base', '--is-ancestor', $context.Baseline, $context.PrimaryTip) $script:CurrentIdentity
	if ($ancestry.ExitCode -ne 0 -and $ancestry.ExitCode -ne 1)
	{
		throw "Session baseline ancestry test failed with exit $($ancestry.ExitCode): $($ancestry.Stderr.Trim())"
	}
	if ($null -ne $context.OrphanedBaseline -or $ancestry.ExitCode -eq 1)
	{
		# A baseline that passed the ancestry test was the fallback the repair's own fork-point lookup
		# also reaches, so the repair cannot recover the orphaned one.
		$offPrimary = if ($null -ne $context.OrphanedBaseline) { $context.OrphanedBaseline } else { $context.Baseline }
		$message = "Session baseline '$offPrimary' is not an ancestor of primary tip '$($context.PrimaryTip)'; primary history was rewritten"
		if ($ancestry.ExitCode -eq 0)
		{
			$message += " and its reflog no longer holds the pre-rewrite tip, so .agents/scripts/Repair-SessionForkPoint.ps1 returns fork-point.not-recoverable. Return that as a user blocker naming '$offPrimary' as the recorded baseline, which may predate the fork point, and '$actualTip' as the session tip."
		}
		else
		{
			$message += ". Repair with .agents/scripts/Repair-SessionForkPoint.ps1, then compare the replayed session against the pre-repair range '$($context.Baseline)'..'$actualTip' before rerunning."
		}
		Throw-Preparation 2 'git.baseline-not-in-primary' $message
	}

	# The squash grafts the session tree onto this base, so a base the session already contains
	# can never drop intervening primary commits, and an advanced primary needs no rebase here:
	# landing replays the candidate onto the live primary tip. $ExpectedPrimaryTip is the operand
	# because it is already expanded, validated, and proven equal to the live primary head, while
	# $PrimaryBranch is never ref-format-checked.
	$base = Get-GitText @('merge-base', $ExpectedPrimaryTip, $actualTip)
	if ($base -cnotmatch '^[0-9a-f]{40}\z')
	{
		throw "git merge-base did not return one commit ID: '$base'."
	}

	$range = @((Get-GitText @('rev-list', '--reverse', "$base..$actualTip")) -split "`n" | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
	$result.squash.commitCount = $range.Count
	if ($range.Count -eq 0)
	{
		Throw-Preparation 2 'git.session-range-empty' 'Session has no approval candidate above primary.'
	}
	$mergeCommits = Get-GitText @('rev-list', '--min-parents=2', "$base..$actualTip")
	if (-not [string]::IsNullOrWhiteSpace($mergeCommits))
	{
		Throw-Preparation 2 'git.session-range-has-merge' 'Session range contains a merge commit.'
	}
	$originalTree = Get-GitText @('rev-parse', "$actualTip^{tree}")
	if ($verifiedCandidateCommitBound -and $originalTree -cne $VerifiedCandidateTree) { Throw-Preparation 2 'candidate.tree-changed' 'Reconciled session tree no longer equals the reviewed candidate tree.' }
	if ($verifiedCandidateCommitBound) { $result.verifiedCandidate.matched = $true }
	$result.squash.originalTree = $originalTree

	# A single session commit already satisfies the landing shape, so it is replaced only to
	# carry a supplied message.
	if ($range.Count -eq 1 -and -not $commitMessageFileBound)
	{
		$result.squash.disposition = 'one-commit-no-op'
		$result.squash.approvedTree = $originalTree
		$result.squash.approvedParent = Get-GitText @('rev-parse', "$actualTip^")
		$result.tips.approvedSession = $actualTip
	}
	else
	{
		$replacementTip = New-ReplacementCommit $originalTree $base $range[0] $script:OverrideMessage
		$script:ReplacementTip = $replacementTip
		$result.squash.replacementCommit = $replacementTip
		$update = Invoke-FinalizeNativeText 'git.exe' @('-C', $script:CurrentIdentity, 'update-ref', $script:SessionRef, $replacementTip, $actualTip) $script:CurrentIdentity
		if ($update.ExitCode -ne 0)
		{
			Throw-Preparation 2 'git.compare-and-swap-failed' 'Session branch changed before its atomic replacement; the original tip remains selected.'
		}
		$script:RefUpdated = $true
		$result.squash.refUpdated = $true
		$result.squash.disposition = if ($range.Count -eq 1) { 'message-replaced' } else { 'squashed' }
		$result.tips.approvedSession = $replacementTip

		$resolvedTip = Get-GitText @('rev-parse', $script:SessionRef)
		$approvedTree = Get-GitText @('rev-parse', "$replacementTip^{tree}")
		$result.squash.approvedTree = $approvedTree
		$parents = @((Get-GitText @('rev-list', '--parents', '-n', '1', $replacementTip)) -split ' ')
		$result.squash.approvedParent = $parents[1]
		$approvedRangeCount = [int](Get-GitText @('rev-list', '--count', "$base..$replacementTip"))
		if ($resolvedTip -cne $replacementTip -or $parents.Count -ne 2 -or $parents[1] -cne $base -or $approvedRangeCount -ne 1 -or $approvedTree -cne $originalTree -or -not (Test-CleanSession))
		{
			Throw-Preparation 2 'git.squash-postcondition-failed' 'Squashed session did not preserve the required parent, tree, range, ref, and clean-state invariants.'
		}
	}

	$result.sanity.final = Invoke-LandingSanity $result.tips.approvedSession
	if ($result.sanity.final.SessionTip -cne $result.tips.approvedSession -or $result.sanity.final.PrimaryTip -cne $ExpectedPrimaryTip)
	{
		Throw-Preparation 2 'sanity.final-identity-mismatch' 'The final sanity check did not bind the approved session tip and primary tip.'
	}
	if (-not (Test-CleanSession))
	{
		Throw-Preparation 2 'git.session-dirty-after-sanity' 'Session worktree or index changed during final approval preparation.'
	}

	Complete-Preparation 0 'pass' 'ok' 'Approval candidate is prepared and bound to the final sanity check.'
}
catch
{
	$failure = $_.Exception
	$exitCode = if ($failure.Data.Contains('ExitCode')) { [int]$failure.Data['ExitCode'] } else { 1 }
	$code = if ($failure.Data.Contains('Code')) { [string]$failure.Data['Code'] } else { 'internal.error' }
	$message = $failure.Message
	if ($script:RefUpdated)
	{
		try
		{
			Restore-OriginalRef
		}
		catch
		{
			$result.squash.rollback = 'failed'
			Complete-Preparation 1 'error' 'git.rollback-failed' "$message Rollback blocker: $($_.Exception.Message)"
		}
	}
	$status = if ($exitCode -eq 2) { 'blocked' } else { 'error' }
	Complete-Preparation $exitCode $status $code $message
}
