# Lands session private project clones' changes with Git porcelain only. -Prepare commits every change in one
# -Project clone and squashes the commits its upstream lacks into one commit on their merge base under
# -CommitMessageFile, then fetches it into that project's primary checkout for approval review. -Land, under the
# landing lease the caller already holds, validates the lease and every supplied approval receipt across an ordered
# batch of -ProjectSpec entries ('<Name>|<ApprovedCommit>', plus '|<ApprovalReviewResultFile>' for a SmartGit review
# the user asked for), rebases onto moved upstreams only for
# identical patches, checks combined review-round coverage and that no Plan would keep naming a deleted or moved one,
# and fast-forwards each primary checkout from its clone; already-landed projects are skipped idempotently on retry
# via ancestry, and the Plan claim and review-round chains are released only after every project in the batch has
# landed. Without an engine commit it then releases the caller's lease (lock.released) and runs the post-landing script
# of each project this run landed (postLanding); a failure in either step is a residual and changes neither status nor
# exit code. It never pushes and changes no primary configuration. Result schema
# broken-engine-finalize-private-project/v3; exit 0 for pass, none, or landed, 2 for blocked, 1 for error.
[CmdletBinding()]
param(
	[Parameter(Mandatory, ParameterSetName = 'Prepare')][switch] $Prepare,
	[Parameter(Mandatory, ParameterSetName = 'Land')][switch] $Land,
	[Parameter(Mandatory)][string] $CurrentWorktree,
	[Parameter(Mandatory, ParameterSetName = 'Prepare')][string] $Project,
	[Parameter(Mandatory, ParameterSetName = 'Prepare')][string] $CommitMessageFile,
	[Parameter(Mandatory, ParameterSetName = 'Land')][string] $PrimaryWorktree,
	[Parameter(ParameterSetName = 'Land')][string] $OwnerToken,
	[Parameter(Mandatory, ParameterSetName = 'Land')][string[]] $ProjectSpec,
	[Parameter(ParameterSetName = 'Land')][string] $ApprovedEngineCommit,
	[Parameter(ParameterSetName = 'Land')][string] $EngineApprovalReviewResultFile,
	[Parameter(ParameterSetName = 'Land')][switch] $ReleasePlanClaim,
	# The brief's Save-plan paths: a /save-plan landing of exactly those new files owes no review round.
	[Parameter(ParameterSetName = 'Land')][string[]] $SavePlanPaths,
	# Tracked executable Plan paths mapped by deferred criteria or filed findings; verified as regular files (100644/100755) before any primary advance.
	[Parameter(ParameterSetName = 'Land')][string[]] $MappedDeferralPlanPaths
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$scripts = Join-Path $PSScriptRoot '..\..\..\scripts'
if (-not (Test-Path -LiteralPath (Join-Path $scripts 'FinalizeWorkflowCommon.psm1') -PathType Leaf)) {
	$scripts = Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'
}
Import-Module (Join-Path $scripts 'FinalizeWorkflowCommon.psm1') -Force
Import-Module (Join-Path $scripts 'AgentScriptCommon.psm1') -Force
Import-Module (Join-Path $scripts 'AgentWorktreeSession.psm1') -Force -DisableNameChecking
Import-Module (Join-Path $scripts 'SessionChangeInventory.psm1') -Force

$result = [ordered]@{
	schemaVersion = 'broken-engine-finalize-private-project/v3'
	status = 'error'
	code = 'internal.error'
	message = 'Private project finalization did not run.'
	disposition = 'terminal'
	project = $null
	commit = $null
	projects = [ordered]@{}
	planClaim = [ordered]@{ requested = [bool]$ReleasePlanClaim; released = $false }
	lock = [ordered]@{ released = $false }
	postLanding = [ordered]@{}
	residuals = [Collections.Generic.List[string]]::new()
}

function Complete-FinalizePrivateProject([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message, [string] $Disposition = 'terminal') {
	$result.status = $Status
	$result.code = $Code
	$result.message = $Message
	$result.disposition = $Disposition
	Write-Output ($result | ConvertTo-Json -Depth 32 -Compress)
	exit $ExitCode
}

# The claim is machine-local bookkeeping, so a failed delete is a residual, as in Invoke-FinalizeLanding.ps1. Deleting
# an absent claim reports already-absent, so a rerun after a crash past the advance still releases it.
function Complete-PlanClaimRelease {
	if (-not $ReleasePlanClaim) { return }
	try {
		$unclaim = Invoke-FinalizeNativeText $worktreeCli @('plan', 'unclaim', '--repo', $session.CommonDirectory, '--worktree', $session.Worktree, '--owner', $sessionId, '--session', $sessionId) $session.Worktree
		$unclaimJson = $unclaim.Stdout.Trim() | ConvertFrom-Json -Depth 32 -ErrorAction Stop
		if ($unclaim.ExitCode -ne 0 -or [string]$unclaimJson.code -cnotin @('released', 'already-absent', 'none')) {
			throw "WorktreeCli reported '$($unclaimJson.code)': $($unclaimJson.message)"
		}
		$result.planClaim.released = $true
	}
	catch {
		$result.residuals.Add("Plan claim delete failed after landing; the machine-local claim expires on its own: $($_.Exception.Message)")
	}
}

# A private-project-only landing ends its task, so it ends the review-round chain in the session worktree and every
# session private project clone (Get-ChangeWorkflowSteps.ps1 header); with an engine commit, all chains stay until
# Invoke-FinalizeLanding.ps1 ends them on its final landed result. A failed deletion is a residual.
function Complete-ReviewRoundChainRelease {
	if (-not [string]::IsNullOrWhiteSpace($ApprovedEngineCommit)) { return }
	$repositories = @($session.Worktree) + @(@(Get-AgentPrivateProjectRepositories $session.Worktree) | ForEach-Object Root)
	foreach ($repository in $repositories) {
		try { Invoke-FinalizeGit $repository @('update-ref', '-d', '--no-deref', 'refs/worktree/review-rounds') | Out-Null }
		catch { $result.residuals.Add("Review-round chain not deleted in '$repository'; run /reset-worktree before that worktree's next task: $($_.Exception.Message)") }
	}
}

# Ends a landing without an engine commit; with one, Invoke-FinalizeLanding.ps1 releases the lease and runs the scripts.
# The marker is checked while the lease still excludes other landings, and the lease is released whatever it shows.
function Complete-PrivateLanding {
	if ($hasEngineCommit) { return }
	try {
		try { $notRunReason = if (Test-Path -LiteralPath $batchMarkerPath) { "the incomplete-batch marker '$batchMarkerPath' remains." } else { '' } }
		catch {
			$result.residuals.Add("Checking the incomplete-batch marker '$batchMarkerPath' failed: $($_.Exception.Message)")
			$notRunReason = 'the incomplete-batch marker could not be checked.'
		}
		try {
			$release = Invoke-FinalizeNativeText $worktreeCli @('lock', 'release', '--repo', $session.CommonDirectory, '--owner', $OwnerToken) $session.Worktree
			if ($release.ExitCode -ne 0) { throw "$($release.Stdout.Trim())$($release.Stderr.Trim())" }
			$result.lock.released = $true
		}
		catch {
			$result.residuals.Add("Landing lock release failed: $($_.Exception.Message)")
			$notRunReason = 'the landing lock release failed.'
		}
		$landed = Invoke-FinalizePostLanding $session.Worktree $primaryTip @($batch | Where-Object { -not $_.AlreadyLanded } | ForEach-Object Name) $result.residuals $notRunReason
		$alreadyLanded = Invoke-FinalizePostLanding $session.Worktree $primaryTip @($batch | Where-Object AlreadyLanded | ForEach-Object Name) $result.residuals 'this run landed nothing new for the project, so the command is needed only if no earlier run reported a result.'
		foreach ($entry in @($landed.GetEnumerator()) + @($alreadyLanded.GetEnumerator())) { $result.postLanding[$entry.Key] = $entry.Value }
	}
	catch { $result.residuals.Add("Completing the landing failed after primary advanced: $($_.Exception.Message)") }
}

function Resolve-FinalizeCommit([string] $Repository, [string] $Revision) {
	$run = Invoke-FinalizeNativeText 'git.exe' @('-C', $Repository, 'rev-parse', '--verify', '--quiet', "$Revision^{commit}") $Repository
	if ($run.ExitCode -ne 0) { return $Revision }
	return $run.Stdout.Trim()
}

function Restore-RebasedProjects([Collections.Generic.List[object]] $RebasedEntries) {
	$errors = [Collections.Generic.List[string]]::new()
	foreach ($entry in $RebasedEntries) {
		if ($entry.Advanced) { continue }
		$restore = Restore-FinalizeBranch $entry.Root $entry.Branch $entry.Approved
		if (-not $restore.Restored) { $errors.Add("$($entry.Name): $($restore.Message)") }
	}
	return [string[]]$errors.ToArray()
}

function Test-MatchesApprovedPatch([string] $Repository, [string] $Candidate, [string] $Approved) {
	if ($Candidate -ceq $Approved) { return $true }
	if (-not (Test-FinalizeGitSuccess $Repository @('rev-parse', '--verify', '--quiet', "$Candidate^{commit}"))) { return $false }
	if (-not (Test-FinalizeGitSuccess $Repository @('rev-parse', '--verify', '--quiet', "$Approved^{commit}"))) { return $false }
	try {
		$candId = Get-FinalizeReviewIdentity $Repository $Candidate
		$appId = Get-FinalizeReviewIdentity $Repository $Approved
		return ($candId.PatchId -ceq $appId.PatchId) -and ($candId.Changes -ceq $appId.Changes)
	}
	catch {
		return $false
	}
}

function Test-LiveLandingLease([switch] $Refresh) {
	if ([string]::IsNullOrWhiteSpace($OwnerToken)) {
		return 'The supplied owner token is not a live landing lease for this session and worktree.'
	}
	if ($Refresh) {
		$refreshRun = Invoke-FinalizeNativeText $worktreeCli @('lock', 'refresh', '--repo', $session.CommonDirectory, '--owner', $OwnerToken) $session.Worktree
		if ($refreshRun.ExitCode -ne 0) {
			return "Landing lock refresh failed: $($refreshRun.Stdout.Trim())$($refreshRun.Stderr.Trim())"
		}
	}
	$lockState = Get-FinalizeLandingLockState $worktreeCli $session.CommonDirectory $session.Worktree
	if ($lockState.Kind -cne 'live' -or -not (Test-FinalizeLandingLockClaimIdentity $lockState.Status $OwnerToken $sessionId $session.Worktree)) {
		return 'The supplied owner token is not a live landing lease for this session and worktree.'
	}
	return $null
}

try {
	$liveRepos = @(Get-AgentPrivateProjectRepositories $CurrentWorktree)
	$liveByName = @{}
	foreach ($repo in $liveRepos) { $liveByName[$repo.Name] = $repo }

	if ($Prepare) {
		$result.project = $Project
		if (-not $liveByName.ContainsKey($Project)) {
			Complete-FinalizePrivateProject 0 'none' 'private-project.absent' "'$CurrentWorktree' holds no private project clone '$Project'."
		}
		$clone = $liveByName[$Project].Root
		try { Test-AgentWorktreeNoGitOperation $clone }
		catch { Complete-FinalizePrivateProject 2 'blocked' 'git.operation-active' $_.Exception.Message }
		if (-not (Test-FinalizeGitSuccess $clone @('rev-parse', '--verify', '--quiet', 'HEAD^{commit}'))) {
			Complete-FinalizePrivateProject 2 'blocked' 'private-project.unborn-head' "The private project repository '$Project' at '$clone' has no initial commit (unborn HEAD)."
		}
		# Resolved here because Git reads a relative -F path from the clone, not from the caller's directory.
		$messageFile = [IO.Path]::GetFullPath($CommitMessageFile)
		if (-not (Test-Path -LiteralPath $messageFile -PathType Leaf)) {
			Complete-FinalizePrivateProject 1 'error' 'input.message-file-missing' "CommitMessageFile '$messageFile' is not a file."
		}
		Invoke-FinalizeGit $clone @('add', '-A') | Out-Null
		if (-not (Test-FinalizeGitSuccess $clone @('diff', '--cached', '--quiet'))) {
			Invoke-FinalizeGit $clone @('commit', '-F', $messageFile) | Out-Null
		}
		if ((Invoke-FinalizeGit $clone @('rev-list', '--count', '@{upstream}..HEAD')).Trim() -ceq '0') {
			Complete-FinalizePrivateProject 0 'none' 'private-project.no-changes' "The private project clone '$Project' holds no commit its upstream lacks."
		}
		$base = (Invoke-FinalizeGit $clone @('merge-base', 'HEAD', '@{upstream}')).Trim()
		Invoke-FinalizeGit $clone @('reset', '--soft', $base) | Out-Null
		Invoke-FinalizeGit $clone @('commit', '-F', $messageFile) | Out-Null
		$preparedCommit = (Invoke-FinalizeGit $clone @('rev-parse', 'HEAD')).Trim()
		$result.commit = $preparedCommit
		# SmartGit opens only a repository it already knows, so the review runs in the primary checkout. Fetching
		# the commit by ID adds its objects and FETCH_HEAD there without moving a ref, HEAD, or the working tree.
		$primaryRoot = (Get-AgentWorktreeRecords $CurrentWorktree)[0].Path
		$primaryRepos = @(Get-AgentPrivateProjectRepositories $primaryRoot)
		$primaryRepo = @($primaryRepos | Where-Object { $_.Name -ceq $Project }) | Select-Object -First 1
		if ($null -eq $primaryRepo) {
			Complete-FinalizePrivateProject 1 'error' 'primary.private-project-absent' "The main worktree holds no private project repository '$Project'."
		}
		$isAutonomous = [bool](Test-AgentProjectAutonomousMode $primaryRepo.Root)
		$result.projects[$Project] = [ordered]@{ status = 'pass'; commit = $preparedCommit; autonomous = $isAutonomous }
		Invoke-FinalizeGit $primaryRepo.Root @('fetch', '--no-tags', $clone, $preparedCommit) | Out-Null
		Complete-FinalizePrivateProject 0 'pass' 'ok' "The '$Project' changes are one commit on the merge base with the clone upstream."
	}

	# -Land: validate lease, foreign batch marker, specs, receipts, and combined review-round coverage before advancing any primary checkout.
	$session = Get-FinalizeGitIdentity $CurrentWorktree 'Session worktree'
	$sessionContext = Get-AgentWorktreeSessionContext -Worktree $session.Worktree
	$sessionId = $sessionContext.SessionId
	$primaryTip = $sessionContext.PrimaryTip
	$worktreeCli = Join-Path $PrimaryWorktree 'Tools\WorktreeCli\Platforms\VisualStudio2026\Output\WorktreeCli.exe'
	$leaseError = Test-LiveLandingLease
	if ($null -ne $leaseError) {
		Complete-FinalizePrivateProject 2 'blocked' 'landing-lock.not-held' $leaseError
	}
	$canonicalSessionWorktree = Get-AgentCanonicalPath $session.Worktree
	$batchMarkerPath = Join-Path $session.CommonDirectory 'worktree-landing-batch.lock'

	$primaryRepos = @(Get-AgentPrivateProjectRepositories $PrimaryWorktree)
	$primaryByName = @{}
	foreach ($repo in $primaryRepos) { $primaryByName[$repo.Name] = $repo }

	$batch = [Collections.Generic.List[object]]::new()
	$seenNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	foreach ($rawSpec in @($ProjectSpec)) {
		if ([string]::IsNullOrWhiteSpace($rawSpec)) { continue }
		$parts = $rawSpec.Split('|', 3)
		if ($parts.Count -lt 2 -or [string]::IsNullOrWhiteSpace($parts[0]) -or [string]::IsNullOrWhiteSpace($parts[1])) {
			Complete-FinalizePrivateProject 2 'blocked' 'input.project-spec-invalid' "Invalid -ProjectSpec '$rawSpec'; expected '<Project>|<ApprovedCommit>' or '<Project>|<ApprovedCommit>|<ApprovalReviewResultFile>'."
		}
		$projName = $parts[0].Trim()
		$approvedArg = $parts[1].Trim()
		$receiptArg = if ($parts.Count -ge 3) { $parts[2].Trim() } else { '' }
		if (-not $seenNames.Add($projName)) {
			Complete-FinalizePrivateProject 2 'blocked' 'input.project-spec-invalid' "Duplicate -ProjectSpec entry for project '$projName'."
		}
		if (-not $liveByName.ContainsKey($projName)) {
			Complete-FinalizePrivateProject 2 'blocked' 'private-project.absent' "'$CurrentWorktree' holds no private project clone '$projName'."
		}
		if (-not $primaryByName.ContainsKey($projName)) {
			Complete-FinalizePrivateProject 2 'blocked' 'primary.private-project-absent' "'$PrimaryWorktree' holds no private project repository '$projName'."
		}
		$batch.Add([pscustomobject]@{
			Name = $projName
			Root = $liveByName[$projName].Root
			PrimaryRoot = $primaryByName[$projName].Root
			PrimaryBranch = $null
			ApprovedArg = $approvedArg
			Approved = $null
			Receipt = $receiptArg
			AlreadyLanded = $false
			NeedsCheckoutRepair = $false
			PriorCommit = $null
			Advanced = $false
			Head = $null
			Branch = $null
			Upstream = $null
			LandCommit = $null
		})
	}
	if ($batch.Count -eq 0) {
		Complete-FinalizePrivateProject 2 'blocked' 'input.project-spec-invalid' 'At least one -ProjectSpec entry is required for -Land.'
	}

	$hasEngineCommit = -not [string]::IsNullOrWhiteSpace($ApprovedEngineCommit)
	$needsBatchMarker = ($batch.Count -gt 1) -or $hasEngineCommit -or $ReleasePlanClaim.IsPresent
	$expectedProjects = (@($batch | ForEach-Object Name)) -join ','
	$expectedEngine = if ($hasEngineCommit) { '1' } else { '0' }

	function Assert-NoForeignBatchMarker([Collections.Generic.List[object]] $RebasedEntries = $null) {
		if (-not (Test-Path -LiteralPath $batchMarkerPath)) { return }
		$recordedOwner = $null
		$recordedSession = $null
		$recordedWorktree = $null
		$recordedProjects = $null
		$recordedEngine = $null
		$failCode = $null
		$failMessage = $null
		try {
			foreach ($line in [IO.File]::ReadAllLines($batchMarkerPath)) {
				$eq = $line.IndexOf('=')
				if ($eq -le 0) { continue }
				$key = $line.Substring(0, $eq)
				$val = $line.Substring($eq + 1)
				if ($key -ceq 'owner') { $recordedOwner = $val }
				elseif ($key -ceq 'session') { $recordedSession = $val }
				elseif ($key -ceq 'worktree') { $recordedWorktree = $val }
				elseif ($key -ceq 'projects') { $recordedProjects = $val }
				elseif ($key -ceq 'engine') { $recordedEngine = $val }
			}
		}
		catch {
			$failCode = 'landing-batch.foreign-marker'
			$failMessage = "Incomplete-batch marker '$batchMarkerPath' could not be read: $($_.Exception.Message)"
		}
		if ($null -eq $failCode) {
			if ([string]::IsNullOrWhiteSpace($recordedSession) -or [string]::IsNullOrWhiteSpace($recordedWorktree) -or [string]::IsNullOrWhiteSpace($recordedProjects)) {
				$failCode = 'landing-batch.foreign-marker'
				$failMessage = "Incomplete-batch marker '$batchMarkerPath' is malformed (missing session, worktree, or projects)."
			}
			elseif ($recordedSession -cne $sessionId -or -not $recordedWorktree.Equals($canonicalSessionWorktree, [StringComparison]::OrdinalIgnoreCase)) {
				$ownerLabel = if (-not [string]::IsNullOrWhiteSpace($recordedOwner)) { $recordedOwner } else { $recordedSession }
				$failCode = 'landing-batch.foreign-marker'
				$failMessage = "Another session's incomplete landing batch owns '$batchMarkerPath' (owner '$ownerLabel', session '$recordedSession', worktree '$recordedWorktree'); wait for that batch to finish or recover before landing."
			}
			elseif ($recordedProjects -cne $expectedProjects -or $recordedEngine -cne $expectedEngine) {
				$failCode = 'landing-batch.project-mismatch'
				$failMessage = "Incomplete-batch marker '$batchMarkerPath' records projects '$recordedProjects' (engine=$recordedEngine), which does not match this batch's projects '$expectedProjects' (engine=$expectedEngine); retry with the full original ordered batch."
			}
		}
		if ($null -ne $failCode) {
			if ($null -ne $RebasedEntries -and $RebasedEntries.Count -gt 0) {
				$restoreErrors = @(Restore-RebasedProjects $RebasedEntries)
				if ($restoreErrors.Count -gt 0) {
					Complete-FinalizePrivateProject 2 'blocked' 'rebase.abort-failed' "$failMessage Restore failures: $($restoreErrors -join '; ')"
				}
			}
			Complete-FinalizePrivateProject 2 'blocked' $failCode $failMessage
		}
	}
	function Remove-LandingBatchMarker([switch] $RequireOwner) {
		if (-not (Test-Path -LiteralPath $batchMarkerPath -PathType Leaf)) { return }
		try {
			$recordedOwner = $null
			$recordedSession = $null
			$recordedWorktree = $null
			foreach ($line in [IO.File]::ReadAllLines($batchMarkerPath)) {
				$eq = $line.IndexOf('=')
				if ($eq -le 0) { continue }
				$key = $line.Substring(0, $eq)
				$val = $line.Substring($eq + 1)
				if ($key -ceq 'owner') { $recordedOwner = $val }
				elseif ($key -ceq 'session') { $recordedSession = $val }
				elseif ($key -ceq 'worktree') { $recordedWorktree = $val }
			}
			if ($recordedSession -cne $sessionId -or $null -eq $recordedWorktree -or -not $recordedWorktree.Equals($canonicalSessionWorktree, [StringComparison]::OrdinalIgnoreCase)) {
				return
			}
			if ($RequireOwner -and $recordedOwner -cne $OwnerToken) {
				return
			}
			Remove-Item -LiteralPath $batchMarkerPath -Force
		}
		catch { $result.residuals.Add("Incomplete-batch marker '$batchMarkerPath' could not be removed after landing: $($_.Exception.Message)") }
	}
	function Invoke-DeferredCheckoutRepairs([Collections.Generic.List[object]] $RebasedEntries = $null) {
		foreach ($entry in $batch) {
			if (-not $entry.NeedsCheckoutRepair) { continue }
			$recover = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.PrimaryRoot, 'read-tree', '-m', '-u', $entry.PriorCommit, $entry.Head) $entry.PrimaryRoot
			$recoveredHead = (Invoke-FinalizeGit $entry.PrimaryRoot @('rev-parse', 'HEAD')).Trim()
			$recoveredStatus = Invoke-FinalizeGit $entry.PrimaryRoot @('status', '--porcelain', '-z', '--untracked-files=all')
			if ($recover.ExitCode -ne 0 -or $recoveredHead -cne $entry.Head -or $recoveredStatus.Length -ne 0) {
				$msg = "Recovering the interrupted primary '$($entry.Name)' checkout to '$($entry.Head)' failed: $($recover.Stderr.Trim())"
				if ($null -ne $RebasedEntries -and $RebasedEntries.Count -gt 0) {
					$restoreErrors = @(Restore-RebasedProjects $RebasedEntries)
					if ($restoreErrors.Count -gt 0) {
						Complete-FinalizePrivateProject 2 'blocked' 'rebase.abort-failed' "$msg Restore failures: $($restoreErrors -join '; ')"
					}
				}
				Complete-FinalizePrivateProject 2 'blocked' 'primary.recovery-checkout-failed' $msg
			}
			$entry.NeedsCheckoutRepair = $false
		}
	}
	Assert-NoForeignBatchMarker

	# Fetch, verify each project's approved commit/patch identity, and classify already-landed vs pending.
	$pending = [Collections.Generic.List[object]]::new()
	foreach ($entry in $batch) {
		if (-not (Test-FinalizeGitSuccess $entry.Root @('rev-parse', '--verify', '--quiet', 'HEAD^{commit}'))) {
			Complete-FinalizePrivateProject 2 'blocked' 'private-project.unborn-head' "The private project repository '$($entry.Name)' at '$($entry.Root)' has no initial commit (unborn HEAD)."
		}
		Invoke-FinalizeGit $entry.Root @('fetch') | Out-Null
		$entry.Head = (Invoke-FinalizeGit $entry.Root @('rev-parse', 'HEAD')).Trim()
		$entry.Approved = Resolve-FinalizeCommit $entry.Root $entry.ApprovedArg
		if (-not (Test-MatchesApprovedPatch $entry.Root $entry.Head $entry.Approved)) {
			Complete-FinalizePrivateProject 2 'blocked' 'private-project.unapproved-head' "The '$($entry.Name)' clone HEAD $($entry.Head) does not match the approved commit $($entry.ApprovedArg) or its reviewed patch."
		}
		if (Test-FinalizeGitSuccess $entry.Root @('merge-base', '--is-ancestor', 'HEAD', '@{upstream}')) {
			$entry.AlreadyLanded = $true
			$entry.Advanced = $true
			$entry.LandCommit = $entry.Head
		}
		else {
			$pending.Add($entry)
		}
	}

	# Validate every supplied receipt, including on already-landed entries.
	foreach ($entry in $batch) {
		if (-not [string]::IsNullOrWhiteSpace($entry.Receipt)) {
			$receiptFailure = Test-FinalizeApprovalReviewReceipt $entry.Receipt $entry.Approved $entry.PrimaryRoot
			if ($null -ne $receiptFailure) {
				Complete-FinalizePrivateProject 2 'blocked' $receiptFailure.Code $receiptFailure.Message
			}
		}
		if ($entry.AlreadyLanded) {
			$result.projects[$entry.Name] = [ordered]@{ status = 'already-landed'; commit = $entry.Head }
		}
	}

	if (-not [string]::IsNullOrWhiteSpace($EngineApprovalReviewResultFile)) {
		$engineReceiptFailure = Test-FinalizeApprovalReviewReceipt $EngineApprovalReviewResultFile (Resolve-FinalizeCommit $session.Worktree $ApprovedEngineCommit) $PrimaryWorktree
		if ($null -ne $engineReceiptFailure) {
			Complete-FinalizePrivateProject 2 'blocked' $engineReceiptFailure.Code $engineReceiptFailure.Message
		}
	}

	# Inspect already-landed primary checkouts for active Git operations or an interrupted advance needing checkout repair.
	foreach ($entry in $batch) {
		if (-not $entry.AlreadyLanded) { continue }
		try { Test-AgentWorktreeNoGitOperation $entry.PrimaryRoot }
		catch { Complete-FinalizePrivateProject 2 'blocked' 'primary.git-operation-active' $_.Exception.Message }
		$primaryStatus = Invoke-FinalizeGit $entry.PrimaryRoot @('status', '--porcelain', '-z', '--untracked-files=all')
		if ($primaryStatus.Length -ne 0) {
			$cloneBranchRun = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.Root, 'symbolic-ref', '--short', 'HEAD') $entry.Root
			$primaryBranchRun = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.PrimaryRoot, 'symbolic-ref', '--short', 'HEAD') $entry.PrimaryRoot
			$upstreamBranch = if ($cloneBranchRun.ExitCode -eq 0) {
				$cfg = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.Root, 'config', '--get', "branch.$($cloneBranchRun.Stdout.Trim()).merge") $entry.Root
				if ($cfg.ExitCode -eq 0) { $cfg.Stdout.Trim() -replace '^refs/heads/', '' } else { '' }
			} else { '' }
			$primaryHeadRun = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.PrimaryRoot, 'rev-parse', 'HEAD') $entry.PrimaryRoot
			$headParents = @((Invoke-FinalizeGit $entry.Root @('show', '-s', '--format=%P', $entry.Head)).Trim() -split ' ' | Where-Object { $_ })
			$isInterruptedAdvance = $false
			$priorCommit = $null
			if ($cloneBranchRun.ExitCode -eq 0 -and $primaryBranchRun.ExitCode -eq 0 -and $upstreamBranch.Length -gt 0 -and $primaryBranchRun.Stdout.Trim() -ceq $upstreamBranch -and $primaryHeadRun.ExitCode -eq 0 -and $primaryHeadRun.Stdout.Trim() -ceq $entry.Head -and $headParents.Count -eq 1) {
				$priorCommit = $headParents[0]
				$indexMatch = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.PrimaryRoot, 'diff', '--quiet', '--cached', $priorCommit) $entry.PrimaryRoot
				$workingMatch = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.PrimaryRoot, 'diff', '--quiet', $priorCommit) $entry.PrimaryRoot
				$untrackedMatch = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.PrimaryRoot, 'ls-files', '--others', '--exclude-standard', '-z') $entry.PrimaryRoot
				$isInterruptedAdvance = ($indexMatch.ExitCode -eq 0 -and $workingMatch.ExitCode -eq 0 -and $untrackedMatch.ExitCode -eq 0 -and $untrackedMatch.Stdout.Length -eq 0)
			}
			if (-not $isInterruptedAdvance) {
				Complete-FinalizePrivateProject 2 'blocked' 'primary.dirty' "The primary '$($entry.Name)' checkout is not clean."
			}
			$entry.NeedsCheckoutRepair = $true
			$entry.PriorCommit = $priorCommit
		}
	}

	if ($pending.Count -eq 0) {
		$leaseError = Test-LiveLandingLease -Refresh
		if ($null -ne $leaseError) {
			Complete-FinalizePrivateProject 2 'blocked' 'landing-lock.not-held' $leaseError
		}
		Assert-NoForeignBatchMarker
		Invoke-DeferredCheckoutRepairs
		if (-not $hasEngineCommit) { Remove-LandingBatchMarker }
		Complete-PlanClaimRelease
		Complete-ReviewRoundChainRelease
		Complete-PrivateLanding
		if ($batch.Count -eq 1) {
			$result.project = $batch[0].Name
			$result.commit = $batch[0].Head
		}
		Complete-FinalizePrivateProject 0 'none' 'private-project.already-landed' 'All specified private project clone HEADs are already in their upstreams.'
	}

	# Preflight every project that still needs to advance (PSR-F-007: skip already-landed projects).
	foreach ($entry in $pending) {
		try { Test-AgentWorktreeNoGitOperation $entry.PrimaryRoot }
		catch { Complete-FinalizePrivateProject 2 'blocked' 'primary.git-operation-active' $_.Exception.Message }
		try { Test-AgentWorktreeNoGitOperation $entry.Root }
		catch { Complete-FinalizePrivateProject 2 'blocked' 'private-project.git-operation-active' $_.Exception.Message }
		$entry.Branch = (Invoke-FinalizeGit $entry.Root @('symbolic-ref', '--short', 'HEAD')).Trim()
		$upstreamBranch = (Invoke-FinalizeGit $entry.Root @('config', '--get', "branch.$($entry.Branch).merge")).Trim() -replace '^refs/heads/', ''
		$primaryBranch = (Invoke-FinalizeGit $entry.PrimaryRoot @('symbolic-ref', '--short', 'HEAD')).Trim()
		if ($primaryBranch -cne $upstreamBranch) {
			Complete-FinalizePrivateProject 2 'blocked' 'primary.branch-mismatch' "The primary '$($entry.Name)' checkout is on '$primaryBranch', not the clone upstream branch '$upstreamBranch'."
		}
		$entry.PrimaryBranch = $primaryBranch
		if ((Invoke-FinalizeGit $entry.PrimaryRoot @('status', '--porcelain', '-z', '--untracked-files=all')).Length -ne 0) {
			Complete-FinalizePrivateProject 2 'blocked' 'primary.dirty' "The primary '$($entry.Name)' checkout is not clean."
		}
	}

	# Verified rebase for each pending project whose upstream moved.
	$rebasedEntries = [Collections.Generic.List[object]]::new()
	foreach ($entry in $pending) {
		$entry.LandCommit = $entry.Head
		$entry.Upstream = (Invoke-FinalizeGit $entry.Root @('rev-parse', '@{upstream}')).Trim()
		$aheadCount = (Invoke-FinalizeGit $entry.Root @('rev-list', '--count', "$($entry.Upstream)..$($entry.Head)")).Trim()
		$aheadMerges = (Invoke-FinalizeGit $entry.Root @('rev-list', '--min-parents=2', "$($entry.Upstream)..$($entry.Head)")).Trim()
		$headParents = @((Invoke-FinalizeGit $entry.Root @('show', '-s', '--format=%P', $entry.Head)).Trim() -split ' ' | Where-Object { $_ })
		if ($aheadCount -cne '1' -or $aheadMerges.Length -ne 0 -or $headParents.Count -ne 1) {
			$result.project = $entry.Name
			$result.projects[$entry.Name] = [ordered]@{ status = 'blocked'; code = 'private-project.unapproved-history' }
			$restoreErrors = @(Restore-RebasedProjects $rebasedEntries)
			if ($restoreErrors.Count -gt 0) {
				Complete-FinalizePrivateProject 2 'blocked' 'rebase.abort-failed' "Private project '$($entry.Name)': expected exactly 1 non-merge commit ahead of upstream '$($entry.Upstream)', found $aheadCount. Restore failures: $($restoreErrors -join '; ')"
			}
			Complete-FinalizePrivateProject 2 'blocked' 'private-project.unapproved-history' "Private project '$($entry.Name)': expected exactly 1 non-merge commit ahead of upstream '$($entry.Upstream)', found $aheadCount."
		}
		$headParent = $headParents[0]
		if ($headParent -cne $entry.Upstream) {
			$rebase = Invoke-FinalizeVerifiedRebase -Repository $entry.Root -Branch $entry.Branch -Base $headParent -Commit $entry.Head -Target $entry.Upstream
			if ($rebase.Code -cne 'ok') {
				$result.project = $entry.Name
				$result.projects[$entry.Name] = [ordered]@{ status = 'blocked'; code = $rebase.Code }
				$restoreErrors = @(Restore-RebasedProjects $rebasedEntries)
				if ($restoreErrors.Count -gt 0) {
					Complete-FinalizePrivateProject 2 'blocked' 'rebase.abort-failed' "Private project '$($entry.Name)': $($rebase.Message) Restore failures: $($restoreErrors -join '; ')"
				}
				Complete-FinalizePrivateProject 2 'blocked' $rebase.Code "Private project '$($entry.Name)': $($rebase.Message)" $(if ($rebase.Code -cin @('rebase.conflicted', 'rebase.patch-not-identical')) { 'recovery' } else { 'terminal' })
			}
			$entry.LandCommit = $rebase.Commit
			$rebasedEntries.Add($entry)
		}
	}

	# Combined review-round coverage and Plan dependency checks across all projects in the batch (and engine commit if
	# present), so a refusal comes before the first project lands.
	$privateCandidates = @($batch | ForEach-Object { "$($_.Name)=$($_.LandCommit)" })
	$landedBases = [Collections.Generic.List[string]]::new()
	foreach ($entry in $batch) {
		if ($entry.AlreadyLanded) {
			$landedParent = Resolve-FinalizeCommit $entry.Root "$($entry.LandCommit)^1"
			$landedBases.Add("$($entry.Name)=$landedParent")
		}
	}
	$coverageParameters = @{ RepositoryRoot = $session.Worktree; PrivateProjectCandidate = $privateCandidates; PrimaryWorktree = $PrimaryWorktree }
	$dependencyParameters = @{ SessionWorktree = $session.Worktree; PrivateProjectCandidate = $privateCandidates; PrimaryWorktree = $PrimaryWorktree }
	if ($PSBoundParameters.ContainsKey('SavePlanPaths') -and $null -ne $SavePlanPaths -and @($SavePlanPaths).Count -gt 0) { $coverageParameters.SavePlanPaths = $SavePlanPaths }
	if ($PSBoundParameters.ContainsKey('MappedDeferralPlanPaths') -and $null -ne $MappedDeferralPlanPaths -and @($MappedDeferralPlanPaths).Count -gt 0) { $coverageParameters.MappedDeferralPlanPaths = $MappedDeferralPlanPaths }
	if ($landedBases.Count -gt 0) { $coverageParameters.LandedPrivateProjectBase = [string[]]$landedBases.ToArray() }
	if (-not [string]::IsNullOrWhiteSpace($ApprovedEngineCommit)) {
		$engineCommit = Resolve-FinalizeCommit $session.Worktree $ApprovedEngineCommit
		$coverageParameters.EngineBase = Resolve-FinalizeCommit $session.Worktree "$engineCommit^"
		$coverageParameters.EngineCandidate = $engineCommit
		$dependencyParameters.EngineCandidate = $engineCommit
	}
	$refusal = Test-ReviewRoundCoverage @coverageParameters
	if ($null -eq $refusal) { $refusal = Test-FinalizePlanDependencies @dependencyParameters }
	if ($null -ne $refusal) {
		$restoreErrors = @(Restore-RebasedProjects $rebasedEntries)
		if ($restoreErrors.Count -gt 0) {
			Complete-FinalizePrivateProject 2 'blocked' 'rebase.abort-failed' "$($refusal.Message) Restore failures: $($restoreErrors -join '; ')"
		}
		$disposition = if ($refusal.Code.StartsWith('inventory.review-round-')) { 'review-round' } elseif ($refusal.Code -cin @('inventory.mapped-deferral-plan-missing', 'plans.outdated-dependency', 'rebase.conflicted')) { 'recovery' } else { 'terminal' }
		Complete-FinalizePrivateProject 2 'blocked' $refusal.Code $refusal.Message $disposition
	}

	# Shared incomplete-batch marker with WorktreeCli: created exclusively right before any primary checkout repair or
	# advance when landing >1 project, a mixed private+engine batch, or any private project batch with a Plan claim.
	# Bound to this session, canonical worktree, ordered projects, and engine flag, and removed only once every approved
	# repository in the batch has landed (here for private-only landings, or in Invoke-FinalizeLanding.ps1 for mixed
	# landings, or on pre-advance abort before any primary advance when owned by this token).
	$leaseError = Test-LiveLandingLease -Refresh
	if ($null -ne $leaseError) {
		$restoreErrors = @(Restore-RebasedProjects $rebasedEntries)
		$suffix = if ($restoreErrors.Count -gt 0) { " Restore failures: $($restoreErrors -join '; ')" } else { '' }
		Complete-FinalizePrivateProject 2 'blocked' 'landing-lock.not-held' "$leaseError$suffix"
	}
	$createdBatchMarker = $false
	if ($needsBatchMarker) {
		$markerContent = "owner=$OwnerToken`nsession=$sessionId`nworktree=$canonicalSessionWorktree`nprojects=$expectedProjects`nengine=$expectedEngine`n"
		$markerBytes = [Text.UTF8Encoding]::new($false).GetBytes($markerContent)
		$stream = $null
		try {
			$stream = [IO.File]::Open($batchMarkerPath, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
			$stream.Write($markerBytes, 0, $markerBytes.Length)
			$stream.Flush()
			$createdBatchMarker = $true
		}
		catch [IO.IOException] {
			if (-not (Test-Path -LiteralPath $batchMarkerPath -PathType Leaf)) {
				$restoreErrors = @(Restore-RebasedProjects $rebasedEntries)
				$suffix = if ($restoreErrors.Count -gt 0) { " Restore failures: $($restoreErrors -join '; ')" } else { '' }
				Complete-FinalizePrivateProject 2 'blocked' 'landing-batch.marker-create-failed' "Failed to create incomplete-batch marker '$batchMarkerPath': $($_.Exception.Message)$suffix"
			}
			Assert-NoForeignBatchMarker $rebasedEntries
		}
		finally {
			if ($null -ne $stream) { $stream.Dispose() }
		}
	}
	else {
		Assert-NoForeignBatchMarker $rebasedEntries
	}
	function Clear-BatchMarkerIfUnadvanced {
		if ($createdBatchMarker -and @($batch | Where-Object { $_.Advanced }).Count -eq 0) {
			Remove-LandingBatchMarker -RequireOwner
		}
	}
	$leaseError = Test-LiveLandingLease -Refresh
	if ($null -ne $leaseError) {
		Clear-BatchMarkerIfUnadvanced
		$restoreErrors = @(Restore-RebasedProjects $rebasedEntries)
		$suffix = if ($restoreErrors.Count -gt 0) { " Restore failures: $($restoreErrors -join '; ')" } else { '' }
		Complete-FinalizePrivateProject 2 'blocked' 'landing-lock.not-held' "$leaseError$suffix"
	}
	Invoke-DeferredCheckoutRepairs $rebasedEntries

	# Advance each pending primary checkout in batch order via atomic fetch, ancestor check, compare-and-swap update-ref,
	# and guarded read-tree with compare-and-swap rollback so a failed advance never discards intervening edits or leaves primary inconsistent.
	foreach ($entry in $pending) {
		$leaseError = Test-LiveLandingLease -Refresh
		if ($null -ne $leaseError) {
			Clear-BatchMarkerIfUnadvanced
			$restoreErrors = @(Restore-RebasedProjects $rebasedEntries)
			$suffix = if ($restoreErrors.Count -gt 0) { " Restore failures: $($restoreErrors -join '; ')" } else { '' }
			Complete-FinalizePrivateProject 2 'blocked' 'landing-lock.not-held' "$leaseError$suffix"
		}
		$primaryRef = "refs/heads/$($entry.PrimaryBranch)"
		$primaryHeadBefore = (Invoke-FinalizeGit $entry.PrimaryRoot @('rev-parse', $primaryRef)).Trim()
		$fetch = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.PrimaryRoot, 'fetch', '--no-tags', $entry.Root, $entry.LandCommit) $entry.PrimaryRoot
		if ($fetch.ExitCode -ne 0) {
			Clear-BatchMarkerIfUnadvanced
			$restoreErrors = @(Restore-RebasedProjects $rebasedEntries)
			if ($restoreErrors.Count -gt 0) {
				Complete-FinalizePrivateProject 2 'blocked' 'rebase.abort-failed' "Fetching verified commit for primary '$($entry.Name)' checkout failed: $($fetch.Stderr.Trim()) Restore failures: $($restoreErrors -join '; ')"
			}
			Complete-FinalizePrivateProject 2 'blocked' 'primary.advance-failed' "Fetching verified commit for primary '$($entry.Name)' checkout failed: $($fetch.Stderr.Trim())"
		}
		if (-not (Test-FinalizeGitSuccess $entry.PrimaryRoot @('merge-base', '--is-ancestor', $primaryHeadBefore, $entry.LandCommit))) {
			Clear-BatchMarkerIfUnadvanced
			$restoreErrors = @(Restore-RebasedProjects $rebasedEntries)
			if ($restoreErrors.Count -gt 0) {
				Complete-FinalizePrivateProject 2 'blocked' 'rebase.abort-failed' "Fast-forwarding the primary '$($entry.Name)' checkout failed: '$primaryHeadBefore' is not an ancestor of '$($entry.LandCommit)'. Restore failures: $($restoreErrors -join '; ')"
			}
			Complete-FinalizePrivateProject 2 'blocked' 'primary.advance-failed' "Fast-forwarding the primary '$($entry.Name)' checkout failed: '$primaryHeadBefore' is not an ancestor of '$($entry.LandCommit)'."
		}
		$updateRef = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.PrimaryRoot, 'update-ref', $primaryRef, $entry.LandCommit, $primaryHeadBefore) $entry.PrimaryRoot
		if ($updateRef.ExitCode -ne 0) {
			Clear-BatchMarkerIfUnadvanced
			$restoreErrors = @(Restore-RebasedProjects $rebasedEntries)
			if ($restoreErrors.Count -gt 0) {
				Complete-FinalizePrivateProject 2 'blocked' 'rebase.abort-failed' "Fast-forwarding the primary '$($entry.Name)' checkout from the clone failed: $($updateRef.Stderr.Trim()) Restore failures: $($restoreErrors -join '; ')"
			}
			Complete-FinalizePrivateProject 2 'blocked' 'primary.advance-failed' "Fast-forwarding the primary '$($entry.Name)' checkout from the clone failed: $($updateRef.Stderr.Trim())"
		}
		$readTree = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.PrimaryRoot, 'read-tree', '-m', '-u', $primaryHeadBefore, $entry.LandCommit) $entry.PrimaryRoot
		$primaryAfter = (Invoke-FinalizeGit $entry.PrimaryRoot @('rev-parse', 'HEAD')).Trim()
		$primaryStatusAfter = Invoke-FinalizeGit $entry.PrimaryRoot @('status', '--porcelain', '-z', '--untracked-files=all')
		if ($readTree.ExitCode -ne 0 -or $primaryAfter -cne $entry.LandCommit -or $primaryStatusAfter.Length -ne 0) {
			$failureDetail = if ($readTree.ExitCode -ne 0) {
				"Updating primary '$($entry.Name)' checkout to '$($entry.LandCommit)' failed: $($readTree.Stderr.Trim())"
			}
			elseif ($primaryAfter -cne $entry.LandCommit) {
				"The primary '$($entry.Name)' checkout is at '$primaryAfter', not the verified commit '$($entry.LandCommit)'."
			}
			else {
				"The primary '$($entry.Name)' checkout was left dirty after advancing to '$($entry.LandCommit)'."
			}
			$rollbackRef = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.PrimaryRoot, 'update-ref', $primaryRef, $primaryHeadBefore, $entry.LandCommit) $entry.PrimaryRoot
			if ($rollbackRef.ExitCode -ne 0) {
				$restoreErrors = @(Restore-RebasedProjects $rebasedEntries)
				$details = [Collections.Generic.List[string]]::new()
				$details.Add("Primary '$($entry.Name)' ref '$primaryRef' moved before guarded rollback to '$primaryHeadBefore' could complete: $($rollbackRef.Stderr.Trim())")
				if ($restoreErrors.Count -gt 0) { $details.Add("Restore failures: $($restoreErrors -join '; ')") }
				Complete-FinalizePrivateProject 2 'blocked' 'rebase.abort-failed' "$failureDetail $($details -join ' ')"
			}
			$reverseOk = $true
			if ($readTree.ExitCode -eq 0) {
				$reverseReadTree = Invoke-FinalizeNativeText 'git.exe' @('-C', $entry.PrimaryRoot, 'read-tree', '-m', '-u', $entry.LandCommit, $primaryHeadBefore) $entry.PrimaryRoot
				$rolledBackStatus = Invoke-FinalizeGit $entry.PrimaryRoot @('status', '--porcelain', '-z', '--untracked-files=all')
				$reverseOk = ($reverseReadTree.ExitCode -eq 0 -and $rolledBackStatus.Length -eq 0)
			}
			$rolledBackRef = (Invoke-FinalizeGit $entry.PrimaryRoot @('rev-parse', $primaryRef)).Trim()
			$rolledBackHead = (Invoke-FinalizeGit $entry.PrimaryRoot @('rev-parse', 'HEAD')).Trim()
			$primaryRestored = ($rolledBackRef -ceq $primaryHeadBefore -and $rolledBackHead -ceq $primaryHeadBefore -and $reverseOk)
			if ($primaryRestored) {
				Clear-BatchMarkerIfUnadvanced
			}
			$restoreErrors = @(Restore-RebasedProjects $rebasedEntries)
			if (-not $primaryRestored -or $restoreErrors.Count -gt 0) {
				$details = [Collections.Generic.List[string]]::new()
				if (-not $primaryRestored) { $details.Add("Primary '$($entry.Name)' rollback to '$primaryHeadBefore' could not be proven clean.") }
				if ($restoreErrors.Count -gt 0) { $details.Add("Restore failures: $($restoreErrors -join '; ')") }
				Complete-FinalizePrivateProject 2 'blocked' 'rebase.abort-failed' "$failureDetail $($details -join ' ')"
			}
			Complete-FinalizePrivateProject 2 'blocked' 'primary.advance-failed' $failureDetail
		}
		$entry.Advanced = $true
		$result.projects[$entry.Name] = [ordered]@{ status = 'landed'; commit = $entry.LandCommit }
		try { Invoke-FinalizeGit $entry.Root @('fetch') | Out-Null }
		catch { $result.residuals.Add("Post-advance fetch failed in '$($entry.Name)' clone after primary advanced to $($entry.LandCommit): $($_.Exception.Message)") }
	}

	if ($batch.Count -eq 1) {
		$result.project = $batch[0].Name
		$result.commit = $batch[0].LandCommit
	}
	if (-not $hasEngineCommit) { Remove-LandingBatchMarker }
	$leaseError = Test-LiveLandingLease -Refresh
	if ($null -ne $leaseError) {
		Complete-FinalizePrivateProject 2 'blocked' 'landing-lock.not-held' "$leaseError Plan claim and review-round chain were left intact."
	}
	Complete-PlanClaimRelease
	Complete-ReviewRoundChainRelease
	Complete-PrivateLanding
	Complete-FinalizePrivateProject 0 'landed' 'ok' "Advanced primary checkout(s) for $($pending.Count) private project(s): $((@($pending | ForEach-Object Name)) -join ', ')."
}
catch {
	Complete-FinalizePrivateProject 1 'error' 'internal.error' $_.Exception.Message
}
