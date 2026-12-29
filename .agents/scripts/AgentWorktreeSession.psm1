Set-StrictMode -Version Latest

Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1')

$script:SupportedSessionClients = @('claude', 'codex', 'agy')
$script:SessionBranchPattern = "^($($script:SupportedSessionClients -join '|'))/([0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12})$"
$script:TargetBranchConfigKey = 'brokenengine.session.targetBranch'
$script:BaselineConfigKey = 'brokenengine.session.baseline'
$script:ForkPointStashFile = 'broken-engine-fork-point-stash'

function Get-AgentWorktreeSupportedClients {
	return $script:SupportedSessionClients
}

function Get-AgentWorktreeSessionId([string] $Branch, [string] $Client) {
	if ($Branch -cmatch $script:SessionBranchPattern -and ([string]::IsNullOrWhiteSpace($Client) -or $Matches[1] -ceq $Client)) {
		return $Matches[2]
	}
	return $null
}

function Format-AgentWorktreeReattachCommand {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory)][string] $Client,
		[Parameter(Mandatory)][string] $Worktree,
		[ValidatePattern('\S')][string] $Resume
	)
	if ($Client -cnotin $script:SupportedSessionClients) {
		$clientList = ($script:SupportedSessionClients | ForEach-Object { "'$_'" }) -join ', '
		throw "Client must be lowercase: $clientList."
	}
	if ([string]::IsNullOrWhiteSpace($Worktree)) { throw 'Worktree path must not be blank.' }
	$quotedWorktree = [Management.Automation.Language.CodeGeneration]::EscapeSingleQuotedStringContent($Worktree)
	$command = ".\.agents\scripts\Start-AgentWorktreeSession.ps1 $Client -ReattachWorktree '$quotedWorktree'"
	if (-not [string]::IsNullOrWhiteSpace($Resume)) {
		$quotedResume = [Management.Automation.Language.CodeGeneration]::EscapeSingleQuotedStringContent($Resume)
		$command += " -Resume '$quotedResume'"
	}
	return $command
}

function Get-AgentWorktreeGitValue([string] $Worktree, [string[]] $Arguments, [string] $Description) {
	$value = @(Invoke-AgentGit (@('-C', $Worktree) + $Arguments))
	if ($value.Count -ne 1 -or [string]::IsNullOrWhiteSpace($value[0])) {
		throw "Git returned no unique $Description for '$Worktree'."
	}
	return $value[0].Trim()
}

function Assert-AgentWorktreeConfigEnabled([string] $Worktree) {
	$value = & git -C $Worktree config --local --type=bool --get extensions.worktreeConfig 2>$null
	if ($LASTEXITCODE -ne 0 -or $value -cne 'true') {
		$quotedWorktree = [Management.Automation.Language.CodeGeneration]::EscapeSingleQuotedStringContent($Worktree)
		throw "Git worktree config is not enabled for '$Worktree' (extensions.worktreeConfig must be true). Enable it with: git -C '$quotedWorktree' config --local --replace-all extensions.worktreeConfig true"
	}
}

function Set-AgentWorktreeSessionConfig {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory)][string] $Worktree,
		[Parameter(Mandatory)][string] $Baseline,
		[string] $TargetBranch
	)
	if ([string]::IsNullOrWhiteSpace($Worktree)) { throw 'Worktree path must not be blank.' }
	Assert-AgentWorktreeConfigEnabled $Worktree
	if ([string]::IsNullOrWhiteSpace($Baseline)) { throw "Session baseline for '$Worktree' must not be blank." }
	if ($PSBoundParameters.ContainsKey('TargetBranch')) {
		if ([string]::IsNullOrWhiteSpace($TargetBranch)) { throw "Session target branch for '$Worktree' must not be blank." }
		Invoke-AgentGit @('-C', $Worktree, 'config', '--worktree', '--replace-all', $script:TargetBranchConfigKey, $TargetBranch.Trim()) | Out-Null
	}
	Invoke-AgentGit @('-C', $Worktree, 'config', '--worktree', '--replace-all', $script:BaselineConfigKey, $Baseline.Trim()) | Out-Null
}

function Get-AgentWorktreeRecords([string] $RepositoryRoot) {
	$records = [Collections.Generic.List[object]]::new()
	$current = $null
	$output = Get-AgentWorktreeGitValue $RepositoryRoot @('worktree', 'list', '--porcelain', '-z') 'worktree registration list'
	foreach ($field in $output.Split([char]0, [StringSplitOptions]::RemoveEmptyEntries)) {
		if ($field.StartsWith('worktree ', [StringComparison]::Ordinal)) {
			if ($null -ne $current) { $records.Add([pscustomobject] $current) }
			$current = [ordered]@{ Path = Get-AgentCanonicalPath $field.Substring(9); Head = $null; Branch = $null; Prunable = $false; Bare = $false }
		}
		elseif ($null -ne $current -and $field.StartsWith('HEAD ', [StringComparison]::Ordinal)) { $current.Head = $field.Substring(5) }
		elseif ($null -ne $current -and $field.StartsWith('branch refs/heads/', [StringComparison]::Ordinal)) { $current.Branch = $field.Substring(18) }
		elseif ($null -ne $current -and $field.StartsWith('prunable', [StringComparison]::Ordinal)) { $current.Prunable = $true }
		elseif ($null -ne $current -and $field -ceq 'bare') { $current.Bare = $true }
	}
	if ($null -ne $current) { $records.Add([pscustomobject] $current) }
	return $records.ToArray()
}

function Test-AgentWorktreeNoGitOperation([string] $Worktree) {
	$markers = @('MERGE_HEAD', 'CHERRY_PICK_HEAD', 'REVERT_HEAD', 'BISECT_LOG', 'rebase-merge', 'rebase-apply', 'sequencer')
	$arguments = @('-C', $Worktree, 'rev-parse', '--path-format=absolute')
	foreach ($marker in $markers) { $arguments += @('--git-path', $marker) }
	$paths = @(Invoke-AgentGit $arguments)
	if ($paths.Count -ne $markers.Count -or @($paths | Where-Object { [string]::IsNullOrWhiteSpace($_) }).Count -gt 0) {
		throw "Git returned no unique Git operation marker paths for '$Worktree'."
	}
	for ($i = 0; $i -lt $markers.Count; $i++) {
		$marker = $markers[$i]
		if (Test-Path -LiteralPath $paths[$i].Trim()) {
			$refusal = [Exception]::new("Git operation marker '$marker' is active in '$Worktree'.")
			$refusal.Data['Refused'] = $true
			throw $refusal
		}
	}
}

function Test-AgentWorktreeAncestor([string] $RepositoryRoot, [string] $Ancestor, [string] $Descendant, [string] $Description) {
	& git -C $RepositoryRoot merge-base --is-ancestor $Ancestor $Descendant
	if ($LASTEXITCODE -ne 0) { throw "Commit '$Ancestor' is not an ancestor of $Description '$Descendant'." }
}

function Get-AgentWorktreePrimaryCheckout([string] $RepositoryRoot) {
	$root = Get-AgentCanonicalPath $RepositoryRoot
	$top = Get-AgentWorktreeGitValue $root @('rev-parse', '--show-toplevel') 'repository top-level'
	$top = Get-AgentCanonicalPath $top
	if (-not $root.Equals($top, [StringComparison]::OrdinalIgnoreCase)) { throw "RepositoryRoot is not repository root: '$root'." }
	$git = Get-Item -LiteralPath (Join-Path $root '.git') -Force -ErrorAction Stop
	if (-not $git.PSIsContainer -or ($git.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "RepositoryRoot is not an ordinary primary checkout: '$root'." }
	$common = Get-AgentWorktreeGitValue $root @('rev-parse', '--path-format=absolute', '--git-common-dir') 'Git common directory'
	$common = Get-AgentCanonicalPath $common
	if (-not $common.Equals((Get-AgentCanonicalPath $git.FullName), [StringComparison]::OrdinalIgnoreCase)) { throw "RepositoryRoot does not own its Git common directory: '$root'." }
	return [pscustomobject]@{ Root = $root; CommonDirectory = $common }
}

function Get-AgentWorktreePrimaryIdentity([string] $RepositoryRoot) {
	$primary = Get-AgentWorktreePrimaryCheckout $RepositoryRoot
	$root = $primary.Root
	$branch = Get-AgentWorktreeGitValue $root @('branch', '--show-current') 'primary branch'
	$head = Get-AgentWorktreeGitValue $root @('rev-parse', 'HEAD') 'primary HEAD'
	if ($head -cnotmatch '^[0-9a-f]{40}$') { throw "Primary HEAD is malformed: '$head'." }
	Test-AgentWorktreeNoGitOperation $root
	return [pscustomobject]@{ Root = $root; CommonDirectory = $primary.CommonDirectory; Branch = $branch; Head = $head }
}

# Session identity is entirely Git-derived: the branch names the session, the Git common directory
# names the primary checkout, and the baseline is the attribution point the session diverged from.
# A checkout not on a claude/, codex/, or agy/ session branch skips the worktree-config check and
# reads, resolving with SessionId $null instead of failing.
# A session worktree's primary branch is the one recorded in its per-worktree Git config
# (config.worktree), not the branch the primary checkout currently has checked out.
function Get-AgentWorktreeSessionContext {
	[CmdletBinding()] param([string] $Worktree)
	if ([string]::IsNullOrWhiteSpace($Worktree)) { $Worktree = (Get-Location).Path }
	try { $top = Get-AgentCanonicalPath (Get-AgentWorktreeGitValue $Worktree @('rev-parse', '--show-toplevel') 'repository top-level') }
	catch { throw "'$Worktree' is not inside a Git worktree: $($_.Exception.Message)" }
	$branch = Get-AgentWorktreeGitValue $top @('branch', '--show-current') 'current branch'
	$sessionId = Get-AgentWorktreeSessionId -Branch $branch
	$common = Get-AgentCanonicalPath (Get-AgentWorktreeGitValue $top @('rev-parse', '--path-format=absolute', '--git-common-dir') 'Git common directory')
	$primaryRoot = Get-AgentCanonicalPath (Split-Path -Parent $common)
	$primaryBranch = if ($null -ne $sessionId) {
		# The recorded landing target lives in Git's per-worktree config (config.worktree), outside
		# disposable Temp/. Live primary-branch lookup is deliberately not a fallback: the session lands
		# onto its recorded parent, not whatever the primary checkout has checked out right now.
		Assert-AgentWorktreeConfigEnabled $top
		try { Get-AgentWorktreeGitValue $top @('config', '--worktree', '--get-all', $script:TargetBranchConfigKey) "worktree config '$script:TargetBranchConfigKey'" }
		catch {
			$quotedTop = [Management.Automation.Language.CodeGeneration]::EscapeSingleQuotedStringContent($top)
			throw "$($_.Exception.Message) Restore '$script:TargetBranchConfigKey' with: git -C '$quotedTop' config --worktree --replace-all $script:TargetBranchConfigKey <branch>"
		}
	}
	else { Get-AgentWorktreeGitValue $primaryRoot @('branch', '--show-current') 'primary branch' }
	$primaryTip = Get-AgentWorktreeGitValue $primaryRoot @('rev-parse', "refs/heads/$primaryBranch") 'primary tip commit'
	# Rewriting the primary branch (a daily history squash) leaves the recorded baseline resolvable but
	# orphaned, and plain merge-base then resolves to before the rewritten commits, so the session diff
	# would silently include work already on primary. Accept the recorded baseline only while it is still
	# on the primary tip's history, and otherwise recover the true fork point from the primary branch's
	# reflog. --fork-point can still answer with an older ancestor once the pre-rewrite tip has expired
	# from that reflog, so the plain merge-base stays as the last resort rather than failing closed.
	# Rebasing the session onto an advanced primary is the second way the recorded baseline goes
	# stale: it stays on the primary tip's history, so it is still accepted, but it now sits
	# before commits the rebase already put under the session, and the diff would claim them.
	# The same holds once the primary tip reaches or passes the session HEAD, which then resolves
	# the baseline to the merge base and leaves only the open stage in the diff. Substituting the
	# merge base directly instead of falling back to --fork-point keeps the answer deterministic
	# and reflog-independent.
	$baseline = $null
	# The wrapper records the baseline hint in Git's per-worktree config (config.worktree); a missing,
	# empty, or non-unique entry is simply no hint. Fork-point repair updates it in place.
	# OrphanedBaseline reports a recorded baseline dropped for being off the primary tip's history
	# while still on HEAD's history, which the fallbacks below hide once the pre-rewrite tip has
	# expired from the reflog.
	$configured = $null
	$orphaned = $null
	if ($null -ne $sessionId) {
		$configuredValues = @(& git -C $top config --worktree --get-all $script:BaselineConfigKey 2>$null)
		if ($LASTEXITCODE -eq 0 -and $configuredValues.Count -eq 1) { $configured = $configuredValues[0].Trim() }
	}
	if (-not [string]::IsNullOrWhiteSpace($configured)) {
		$resolved = @(& git -C $top rev-parse --quiet --verify "$configured^{commit}" 2>$null)
		if ($LASTEXITCODE -eq 0 -and $resolved.Count -eq 1) {
			$candidate = $resolved[0].Trim()
			& git -C $top merge-base --is-ancestor $candidate $primaryTip
			if ($LASTEXITCODE -eq 0) {
				$baseline = $candidate
				$divergence = @(& git -C $top merge-base HEAD $primaryTip 2>$null)
				if ($LASTEXITCODE -eq 0 -and $divergence.Count -eq 1) {
					$divergencePoint = $divergence[0].Trim()
					if ($divergencePoint -cne $candidate) {
						& git -C $top merge-base --is-ancestor $candidate $divergencePoint
						if ($LASTEXITCODE -eq 0) { $baseline = $divergencePoint }
					}
				}
			}
			elseif ($LASTEXITCODE -eq 1) {
				& git -C $top merge-base --is-ancestor $candidate HEAD
				if ($LASTEXITCODE -eq 0) { $orphaned = $candidate }
			}
		}
	}
	if ([string]::IsNullOrWhiteSpace($baseline)) {
		$forkPoint = @(& git -C $top merge-base --fork-point "refs/heads/$primaryBranch" HEAD 2>$null)
		if ($LASTEXITCODE -eq 0 -and $forkPoint.Count -eq 1) { $baseline = $forkPoint[0].Trim() }
	}
	if ([string]::IsNullOrWhiteSpace($baseline)) { $baseline = Get-AgentWorktreeGitValue $top @('merge-base', 'HEAD', $primaryTip) 'merge base with the primary tip' }
	return [pscustomobject]@{
		Worktree = $top; Branch = $branch; SessionId = $sessionId
		PrimaryRoot = $primaryRoot; PrimaryBranch = $primaryBranch; PrimaryTip = $primaryTip; Baseline = $baseline
		OrphanedBaseline = $orphaned
	}
}

# The rebase-merge or rebase-apply state directory of a replay in progress in Worktree, or $null.
function Get-AgentWorktreeRebaseState([string] $Worktree) {
	foreach ($marker in @('rebase-merge', 'rebase-apply')) {
		$markerPath = Get-AgentWorktreeGitValue $Worktree @('rev-parse', '--path-format=absolute', '--git-path', $marker) "Git operation marker '$marker'"
		if (Test-Path -LiteralPath $markerPath) { return $markerPath }
	}
	return $null
}

# The diagnostic of a replay stopped in progress: what to resolve before rerunning, then the commands that abandon it.
function Format-AgentWorktreeStoppedReplay([string] $Worktree, [string] $Onto, [string] $GitOutput, [string] $Snapshot, [string] $Recovery) {
	$stopped = "$(& git -C $Worktree rev-parse --verify --quiet REBASE_HEAD 2>$null)".Trim()
	# Git quotes a non-ASCII name without -z, and Invoke-AgentGit decodes names with the console's encoding.
	$listing = Invoke-AgentProcess 'git' @('-C', $Worktree, 'diff', '--name-only', '--diff-filter=U', '-z') $Worktree
	if ($listing.ExitCode -ne 0) { throw "git diff --name-only --diff-filter=U failed in '$Worktree': $($listing.Stderr.Trim())" }
	$unmerged = $listing.Stdout.Split([char]0, [StringSplitOptions]::RemoveEmptyEntries)
	$quotedWorktree = [Management.Automation.Language.CodeGeneration]::EscapeSingleQuotedStringContent($Worktree)
	$abandon = ": ``git -C '$quotedWorktree' rebase --abort``"
	if (-not [string]::IsNullOrEmpty($Snapshot)) {
		# The abort returns HEAD to the stash's base commit, so the staged tree is the stash's own and needs no merge.
		$abandon = " (the last command restores the staged state; run it even when the command before it reports a path that already exists)$abandon then ``git -C '$quotedWorktree' stash apply --quiet $Snapshot`` then ``git -C '$quotedWorktree' read-tree -m -i '$Snapshot^2'``"
	}
	# Git also refuses to continue with no unmerged path left, when a staged resolution was edited again.
	$pending = ''
	$resolve = 'Stage your changes'
	if ($unmerged.Count -ne 0) {
		$pending = " with unmerged paths: $($unmerged -join ', ')"
		$resolve = 'Resolve and stage those paths'
	}
	return "The replay of '$Worktree' onto $Onto is stopped at commit $stopped$pending; the rebase is left in progress and saved local work was not restored. $resolve, then rerun this command to finish the replay. $GitOutput $Recovery To abandon the replay instead, run in order$abandon"
}

# Restores Snapshot with its index. Returns $null, or the diagnostic of a failed restore led by Lead and ending
# with the command that finishes it, if any: a staged change that conflicts with HEAD, or only untracked paths
# primary now tracks, changes nothing, and otherwise the restore is partial.
# The index is restored as a merged tree because stash apply --index writes every staged file into a binary patch.
# read-tree takes -m -i because without them it drops the skip-worktree marks of a sparse session worktree, and
# stash apply takes --quiet because its status listing would predate the index step.
function Restore-AgentWorktreeLocalWork([string] $Worktree, [string] $Snapshot, [string] $Lead, [string] $Recovery) {
	$quotedWorktree = [Management.Automation.Language.CodeGeneration]::EscapeSingleQuotedStringContent($Worktree)
	$mergeOutput = @(& git -C $Worktree merge-tree --write-tree --name-only "--merge-base=$Snapshot^1" HEAD "$Snapshot^2" 2>&1)
	if ($LASTEXITCODE -ne 0) {
		return "$Lead Git refused to restore the saved index, so nothing was restored; the staged-only changes are in $Snapshot^2. $($mergeOutput -join '; ') $Recovery Restore the work without its index with: ``git -C '$quotedWorktree' stash apply $Snapshot``"
	}
	$stagedTree = @($mergeOutput | Where-Object { $_ -is [string] })[0]
	$restoreOutput = @(& git -C $Worktree stash apply --quiet $Snapshot 2>&1)
	$applied = $LASTEXITCODE -eq 0
	# Also after a failed apply, to keep the staged state; Git refuses while the index has unmerged entries.
	$restoreOutput += @(& git -C $Worktree read-tree -m -i $stagedTree 2>&1)
	# When a file removed from the index but kept on disk is in both Snapshot's tree and Snapshot^3, and primary left
	# it alone, the apply refuses the Snapshot^3 copy and the restore is reported as partial though the file is intact.
	# That false report is deliberately unhandled: the case is considered rare, and handling it adds machinery. The
	# restore really is partial when primary deleted such a file and the session edited it.
	# An ignored file is never in Snapshot^3. When the session removed one from the index without committing the
	# removal or editing the file, and primary deleted it, the apply takes primary's deletion: the file is gone from
	# disk and success is reported. That loss is accepted because the commit Snapshot^1 holds the same content.
	if ($applied -and $LASTEXITCODE -eq 0) {
		[Console]::Error.WriteLine("Restored local work in '$Worktree'. $Recovery")
		return $null
	}
	if (@(Invoke-AgentGit @('-C', $Worktree, 'status', '--porcelain', '--untracked-files=all')).Count -eq 0) {
		return "$Lead Git restored nothing because primary now tracks a path the session left untracked; primary's bytes stay, and the session's untracked copies are in $Snapshot^3. $($restoreOutput -join '; ') $Recovery"
	}
	# The stash has a third parent even when it saved no untracked file.
	$untracked = if (@(& git -C $Worktree ls-tree --name-only "$Snapshot^3" 2>$null).Count -ne 0) { " The session's untracked copies are in $Snapshot^3." } else { '' }
	$failure = "$Lead The restore is partial.$untracked $($restoreOutput -join '; ') $Recovery"
	if (@(Invoke-AgentGit @('-C', $Worktree, 'diff', '--name-only', '--diff-filter=U')).Count -ne 0) {
		# --reset is -m that also discards unmerged entries, so the command needs no path.
		$failure += " After resolving the conflicted paths ``git -C '$quotedWorktree' status`` lists, and before committing, mark them resolved and restore the staged state with: ``git -C '$quotedWorktree' read-tree --reset -i $stagedTree``"
	}
	return $failure
}

# Explicit fork-point repair: replays Branch from the caller-proven ForkPoint onto PrimaryTip. Local work is
# saved before replay and restored with its index afterward; the uniquely named stash remains available even
# after successful recovery. A replay that stops on a conflict stays in progress with the saved work unrestored,
# its state directory naming that stash, and Resume-AgentWorktreeForkPoint finishes it on a rerun.
function Repair-AgentWorktreeForkPoint([string] $Worktree, [string] $PrimaryTip, [string] $Branch, [string] $ForkPoint) {
	Test-AgentWorktreeNoGitOperation $Worktree
	$snapshot = $null
	$recovery = ''
	if (@(Invoke-AgentGit @('-C', $Worktree, 'status', '--porcelain', '-z', '--untracked-files=all')).Count -ne 0) {
		$tag = "fork-point-recovery-$([guid]::NewGuid()) worktree '$Worktree'"
		$recovery = "Recovery stash tag: $tag. No recovery stash is automatically dropped."
		try {
			$saveOutput = @(& git -C $Worktree stash push --include-untracked -m $tag 2>&1)
			$saveExit = $LASTEXITCODE
			# refs/stash is shared by linked worktrees and may have moved since push; find our UUID instead.
			$entries = @(Invoke-AgentGit @('-C', $Worktree, 'stash', 'list', '--format=%H%x09%gs') | Where-Object { $_.EndsWith($tag, [StringComparison]::Ordinal) })
			if ($entries.Count -eq 1) {
				$snapshot = $entries[0].Split("`t")[0]
				$recovery = "Retained recovery stash $snapshot (tag: $tag). No recovery stash is automatically dropped."
			}
			if ($saveExit -ne 0 -or $null -eq $snapshot) { throw "Stash save did not complete with an identified snapshot: $($saveOutput -join '; ')" }
			if (@(Invoke-AgentGit @('-C', $Worktree, 'status', '--porcelain', '-z', '--untracked-files=all')).Count -ne 0) { throw 'Stash save left local changes in the worktree.' }
		}
		catch { throw "Could not preserve local work in '$Worktree'; no rebase was started. $($_.Exception.Message) $recovery" }
	}
	# Git's merge-conflict advice would tell the operator to continue in Git, which skips the restore and the baseline.
	$rebaseOutput = @(& git -C $Worktree -c advice.mergeConflict=false rebase --onto $PrimaryTip $ForkPoint $Branch 2>&1)
	if ($LASTEXITCODE -ne 0) {
		$state = Get-AgentWorktreeRebaseState $Worktree
		if ($null -ne $state) {
			# Git removes the file with its state directory when the replay finishes or is aborted.
			[IO.File]::WriteAllText((Join-Path $state $script:ForkPointStashFile), "$snapshot")
			throw (Format-AgentWorktreeStoppedReplay $Worktree $PrimaryTip ($rebaseOutput -join '; ') $snapshot $recovery)
		}
		if ($null -ne $snapshot) {
			$failure = Restore-AgentWorktreeLocalWork $Worktree $snapshot "Git refused to start replaying this session, and restoring saved local work also failed in '$Worktree'." $recovery
			if ($null -ne $failure) { throw $failure }
		}
		throw "Git refused to start replaying this session; saved local work was restored when present. $($rebaseOutput -join '; ') $recovery Correct the cause Git reports, then rerun this command."
	}
	if ($null -ne $snapshot) {
		$message = Restore-AgentWorktreeLocalWork $Worktree $snapshot "The rebase completed onto $PrimaryTip, but restoring saved local work failed in '$Worktree'; the rebased branch was preserved." $recovery
		if ($null -ne $message) {
			$failure = [Exception]::new($message)
			$failure.Data['Rebased'] = $true
			throw $failure
		}
	}
}

# Finishes a replay Repair-AgentWorktreeForkPoint stopped in the worktree whose top level Worktree resolves to,
# then restores the stash its state directory names. Returns $null outside Git or when no replay carries that file,
# such as another tool's rebase; a stop throws its diagnostic, and a failed restore throws with Data Rebased and Baseline.
function Resume-AgentWorktreeForkPoint([string] $Worktree) {
	$top = @(& git -C $Worktree rev-parse --show-toplevel 2>$null)
	if ($LASTEXITCODE -ne 0 -or $top.Count -ne 1) { return $null }
	$Worktree = Get-AgentCanonicalPath $top[0].Trim()
	$state = Get-AgentWorktreeRebaseState $Worktree
	if ($null -eq $state) { return $null }
	$stashFile = Join-Path $state $script:ForkPointStashFile
	if (-not (Test-Path -LiteralPath $stashFile -PathType Leaf)) { return $null }
	$snapshot = [IO.File]::ReadAllText($stashFile).Trim()
	$onto = [IO.File]::ReadAllText((Join-Path $state 'onto')).Trim()
	$recovery = if ([string]::IsNullOrEmpty($snapshot)) { '' } else { "Retained recovery stash $snapshot. No recovery stash is automatically dropped." }
	if (@(Invoke-AgentGit @('-C', $Worktree, 'diff', '--name-only', '--diff-filter=U')).Count -ne 0) {
		throw (Format-AgentWorktreeStoppedReplay $Worktree $onto '' $snapshot $recovery)
	}
	# GIT_EDITOR outranks core.editor, so only it keeps the continue from opening an editor.
	$editor = $env:GIT_EDITOR
	$env:GIT_EDITOR = 'true'
	try { $continueOutput = @(& git -C $Worktree -c advice.mergeConflict=false rebase --continue 2>&1) }
	finally { $env:GIT_EDITOR = $editor }
	if ($null -ne (Get-AgentWorktreeRebaseState $Worktree)) {
		throw (Format-AgentWorktreeStoppedReplay $Worktree $onto ($continueOutput -join '; ') $snapshot $recovery)
	}
	if (-not [string]::IsNullOrEmpty($snapshot)) {
		$message = Restore-AgentWorktreeLocalWork $Worktree $snapshot "The replay finished onto $onto, but restoring saved local work failed in '$Worktree'; the rebased branch was preserved." $recovery
		if ($null -ne $message) {
			$failure = [Exception]::new($message)
			$failure.Data['Rebased'] = $true
			$failure.Data['Baseline'] = $onto
			throw $failure
		}
	}
	return [pscustomobject]@{ Baseline = $onto }
}

# Single owner of the path exclusions for deciding whether an engine sync changed any build or data input.
# Fails closed ($true) on missing/flag-like refs or any non-zero git diff exit (including git errors).
function Test-AgentWorktreeBuildInputsChanged([string] $RepositoryRoot, [string] $From, [string] $To) {
	if ([string]::IsNullOrWhiteSpace($RepositoryRoot) -or [string]::IsNullOrWhiteSpace($From) -or [string]::IsNullOrWhiteSpace($To)) {
		return $true
	}
	$fromRef = $From.Trim()
	$toRef = $To.Trim()
	if ($fromRef.StartsWith('-', [StringComparison]::Ordinal) -or $toRef.StartsWith('-', [StringComparison]::Ordinal)) {
		return $true
	}
	$arguments = @(
		'-C', $RepositoryRoot,
		'diff', '--quiet', '--no-renames', $fromRef, $toRef, '--',
		'.',
		':(exclude)Documents',
		':(exclude).agents/*.md',
		':(exclude,glob)**/AGENTS.md',
		':(exclude).agents/skills/code-quality-metrics/references/history'
	)
	$run = Invoke-AgentProcess 'git' $arguments $RepositoryRoot
	return $run.ExitCode -ne 0
}

Export-ModuleMember -Function Get-AgentWorktreeSupportedClients, Get-AgentWorktreeSessionId, Format-AgentWorktreeReattachCommand, Get-AgentWorktreePrimaryCheckout, Get-AgentWorktreePrimaryIdentity, Get-AgentWorktreeRecords, Test-AgentWorktreeNoGitOperation, Test-AgentWorktreeAncestor, Set-AgentWorktreeSessionConfig, Get-AgentWorktreeSessionContext, Repair-AgentWorktreeForkPoint, Resume-AgentWorktreeForkPoint, Test-AgentWorktreeBuildInputsChanged
