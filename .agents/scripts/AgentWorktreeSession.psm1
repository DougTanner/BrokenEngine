Set-StrictMode -Version Latest

Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1')

$script:SupportedSessionClients = @('claude', 'codex', 'agy')
$script:SessionBranchPattern = "^($($script:SupportedSessionClients -join '|'))/([0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12})$"
$script:TargetBranchConfigKey = 'brokenengine.session.targetBranch'
$script:BaselineConfigKey = 'brokenengine.session.baseline'
$script:ForkPointStashFile = 'broken-engine-fork-point-stash'
# How long /cleanup-worktrees keeps a worktree after the last sign of activity in it.
$script:WorktreeKeepHours = 48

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
			$current = [ordered]@{ Path = Get-AgentCanonicalPath $field.Substring(9); Head = $null; Branch = $null; Prunable = $false; PrunableReason = $null; Locked = $null; Bare = $false }
		}
		elseif ($null -ne $current -and $field.StartsWith('HEAD ', [StringComparison]::Ordinal)) { $current.Head = $field.Substring(5) }
		elseif ($null -ne $current -and $field.StartsWith('branch refs/heads/', [StringComparison]::Ordinal)) { $current.Branch = $field.Substring(18) }
		elseif ($null -ne $current -and $field.StartsWith('prunable', [StringComparison]::Ordinal)) {
			$current.Prunable = $true
			$current.PrunableReason = $field.Substring(8).Trim()
		}
		elseif ($null -ne $current -and $field.StartsWith('locked', [StringComparison]::Ordinal)) { $current.Locked = $field }
		elseif ($null -ne $current -and $field -ceq 'bare') { $current.Bare = $true }
	}
	if ($null -ne $current) { $records.Add([pscustomobject] $current) }
	return $records.ToArray()
}

# The UTC time from which /cleanup-worktrees may remove a worktree. The last sign of activity is the newest file directly in its
# Temp folder, where every /eod writes one, or the folder's creation when that is later.
function Get-AgentWorktreeKeepEnd([string] $Worktree) {
	$times = @((Get-Item -LiteralPath $Worktree -Force).CreationTimeUtc)
	$temp = Join-Path $Worktree 'Temp'
	if (Test-Path -LiteralPath $temp -PathType Container) { $times += @(Get-ChildItem -LiteralPath $temp -File -Force | ForEach-Object LastWriteTimeUtc) }
	return ($times | Measure-Object -Maximum).Maximum.AddHours($script:WorktreeKeepHours)
}

# One lock covers the last look at a worktree with its removal, and the end of an /eod save, so a removal never follows a save it did not see.
function Invoke-AgentWorktreeRemovalLock([string] $PrimaryRoot, [scriptblock] $Action) {
	return Invoke-AgentRepositoryLock $PrimaryRoot 'WorktreeRemoval' $Action
}

# Ends an /eod save and returns the local time until which /cleanup-worktrees keeps the worktree. Fails when a removal came first.
function Confirm-AgentWorktreeSave([string] $Worktree, [string] $PrimaryRoot) {
	return Invoke-AgentWorktreeRemovalLock $PrimaryRoot {
		$path = Get-AgentCanonicalPath $Worktree
		if (@(Get-AgentWorktreeRecords $PrimaryRoot | Where-Object { $_.Path.Equals($path, [StringComparison]::OrdinalIgnoreCase) }).Count -ne 1) { throw "Git no longer lists '$path' as a worktree, so its save is lost or unprotected." }
		return (Get-AgentWorktreeKeepEnd $path).ToLocalTime()
	}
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

# A shared target exists only on the Git remote; ReadSharedTarget in Tools/WorktreeCli decides by the same prefix.
function Test-AgentSharedTargetBranch([string] $Branch) {
	return $Branch.StartsWith('shared/', [StringComparison]::Ordinal)
}

function Get-AgentUnknownPushedMainMessage([string] $RepositoryRoot) {
	return "pushed main is unknown for '$RepositoryRoot': a shared branch needs local ``main`` to have a fetched upstream on a Git remote; in that repository run ``git fetch <remote>``, then ``git branch --set-upstream-to=<remote>/main main``, or ``git branch --track main <remote>/main`` when there is no local ``main``"
}

# Pushed main is the upstream of local main, never of the branch the primary checkout has open. Its tracking ref may
# not exist before the first fetch.
function Get-AgentPushedMain([string] $RepositoryRoot) {
	$upstream = "$(Invoke-AgentGit @('-C', $RepositoryRoot, 'for-each-ref', '--format=%(upstream:remotename) %(upstream:remoteref) %(upstream)', 'refs/heads/main'))"
	$fields = @($upstream.Split(' ', [StringSplitOptions]::RemoveEmptyEntries))
	# Git names a local branch used as an upstream with the remote ".".
	if ($fields.Count -ne 3 -or $fields[0] -ceq '.') { throw (Get-AgentUnknownPushedMainMessage $RepositoryRoot) }
	return [pscustomobject]@{ Remote = $fields[0]; RemoteBranch = $fields[1]; TrackingReference = $fields[2] }
}

# One fetch reads pushed main and every shared branch from the same reply and drops deleted shared branches.
function Invoke-AgentSharedTargetFetch([string] $RepositoryRoot, $PushedMain) {
	$arguments = @('-C', $RepositoryRoot, 'fetch', '--quiet', '--prune', '--no-tags', '--no-auto-maintenance', '--no-write-fetch-head', '--no-recurse-submodules', $PushedMain.Remote,
		"+$($PushedMain.RemoteBranch):$($PushedMain.TrackingReference)", "+refs/heads/shared/*:refs/remotes/$($PushedMain.Remote)/shared/*")
	# Two sessions fetching at the same moment can collide on a ref.
	try { Invoke-AgentGit $arguments | Out-Null }
	catch { Invoke-AgentGit $arguments | Out-Null }
}

# The commit of a shared branch's tracking ref Reference as last fetched, or $null when no ref has exactly that name.
# On Windows Git resolves a ref name typed in another case, so the name is compared with the names Git lists.
function Get-AgentSharedTargetTip([string] $RepositoryRoot, [string] $Reference) {
	foreach ($line in @(Invoke-AgentGit @('-C', $RepositoryRoot, 'for-each-ref', '--ignore-case', '--format=%(objectname) %(refname)', $Reference))) {
		$commit, $name = $line.Split(' ', 2)
		if ($name.Equals($Reference, [StringComparison]::Ordinal)) { return $commit }
	}
	return $null
}

# A second `/` would make a ref folder, and on Windows Git stores refs of folders that differ only in case under one spelling.
function Assert-AgentSharedTargetBranchName([string] $Branch) {
	$valid = (Test-AgentSharedTargetBranch $Branch) -and $Branch.Split('/').Count -eq 2
	if ($valid) {
		& git check-ref-format "refs/heads/$Branch"
		$valid = $LASTEXITCODE -eq 0
	}
	if (-not $valid) { throw "Target branch '$Branch' is not a valid shared branch name: it must be 'shared/' followed by exactly one name, without another '/', that Git accepts." }
}

# Fetches, then returns the commit of the shared branch Branch. Create first publishes that branch at pushed main's commit.
function Resolve-AgentSharedTargetBranch([string] $RepositoryRoot, [string] $Branch, [switch] $Create) {
	Assert-AgentSharedTargetBranchName $Branch
	$pushedMain = Get-AgentPushedMain $RepositoryRoot
	Invoke-AgentSharedTargetFetch $RepositoryRoot $pushedMain
	$remotePrefix = "refs/remotes/$($pushedMain.Remote)/"
	$reference = "$remotePrefix$Branch"
	if ($Create) {
		$existing = @(Invoke-AgentGit @('-C', $RepositoryRoot, 'for-each-ref', '--format=%(refname)', "${remotePrefix}shared/"))
		$taken = @($existing | Where-Object { $_.Equals($reference, [StringComparison]::OrdinalIgnoreCase) })
		if ($taken.Count -ne 0) { throw "Shared branch '$Branch' cannot be created: '$($taken[0].Substring($remotePrefix.Length))' already exists on '$($pushedMain.Remote)'." }
		$commit = @(& git -C $RepositoryRoot rev-parse --quiet --verify "$($pushedMain.TrackingReference)^{commit}" 2>$null)
		if ($LASTEXITCODE -ne 0 -or $commit.Count -ne 1) { throw (Get-AgentUnknownPushedMainMessage $RepositoryRoot) }
		# The empty lease refuses a branch another computer created at another commit since the fetch.
		Invoke-AgentGit @('-C', $RepositoryRoot, 'push', '--no-recurse-submodules', '--no-follow-tags', "--force-with-lease=refs/heads/${Branch}:", $pushedMain.Remote, "$($commit[0].Trim()):refs/heads/$Branch") | Out-Null
	}
	$tip = Get-AgentSharedTargetTip $RepositoryRoot $reference
	if ($null -eq $tip) {
		if (-not $Create) { throw "Shared branch '$Branch' does not exist on '$($pushedMain.Remote)'; -CreateTargetBranch creates it." }
		# On Windows a new tracking ref takes the spelling of an existing ref folder that differs only in case, such as
		# the folder `Shared` that an ordinary `git fetch` makes for a branch Shared/<name>.
		throw "Shared branch '$Branch' was published on '$($pushedMain.Remote)', but '$RepositoryRoot' has no tracking ref with exactly that name, so no session was started."
	}
	return $tip
}

# Session identity is entirely Git-derived: the branch names the session, the Git common directory
# names the primary checkout, and the baseline is the attribution point the session diverged from.
# A checkout not on a claude/, codex/, or agy/ session branch skips the worktree-config check and
# reads, resolving with SessionId $null instead of failing.
# A session worktree's primary branch is the one recorded in its per-worktree Git config
# (config.worktree), not the branch the primary checkout currently has checked out.
# PrimaryReference is the ref PrimaryTip was read from: the local primary branch, or, for a session whose
# recorded target is shared, that branch's remote-tracking ref as last fetched. The two switches change
# only such a session: -Fetch fetches before the tip is read, and -AllowMissingTarget returns $null for
# PrimaryTip, Baseline, and OrphanedBaseline instead of failing when the tracking ref does not exist.
function Get-AgentWorktreeSessionContext {
	[CmdletBinding()] param([string] $Worktree, [switch] $Fetch, [switch] $AllowMissingTarget)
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
	$context = [pscustomobject]@{
		Worktree = $top; Branch = $branch; SessionId = $sessionId
		PrimaryRoot = $primaryRoot; PrimaryBranch = $primaryBranch; PrimaryReference = "refs/heads/$primaryBranch"; PrimaryTip = $null; Baseline = $null
		OrphanedBaseline = $null
	}
	if ($null -ne $sessionId -and (Test-AgentSharedTargetBranch $primaryBranch)) {
		$pushedMain = Get-AgentPushedMain $primaryRoot
		$context.PrimaryReference = "refs/remotes/$($pushedMain.Remote)/$primaryBranch"
		if ($Fetch) { Invoke-AgentSharedTargetFetch $primaryRoot $pushedMain }
		$primaryTip = Get-AgentSharedTargetTip $primaryRoot $context.PrimaryReference
		if ($null -eq $primaryTip) {
			if ($AllowMissingTarget) { return $context }
			throw "Shared branch '$primaryBranch', the recorded target of '$top', no longer exists on '$($pushedMain.Remote)': there is no '$($context.PrimaryReference)' in '$primaryRoot'."
		}
	}
	else { $primaryTip = Get-AgentWorktreeGitValue $primaryRoot @('rev-parse', $context.PrimaryReference) 'primary tip commit' }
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
		$forkPoint = @(& git -C $top merge-base --fork-point $context.PrimaryReference HEAD 2>$null)
		if ($LASTEXITCODE -eq 0 -and $forkPoint.Count -eq 1) { $baseline = $forkPoint[0].Trim() }
	}
	if ([string]::IsNullOrWhiteSpace($baseline)) { $baseline = Get-AgentWorktreeGitValue $top @('merge-base', 'HEAD', $primaryTip) 'merge base with the primary tip' }
	$context.PrimaryTip = $primaryTip
	$context.Baseline = $baseline
	$context.OrphanedBaseline = $orphaned
	return $context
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

Export-ModuleMember -Function Get-AgentWorktreeSupportedClients, Get-AgentWorktreeSessionId, Format-AgentWorktreeReattachCommand, Get-AgentWorktreePrimaryCheckout, Get-AgentWorktreePrimaryIdentity, Get-AgentWorktreeRecords, Get-AgentWorktreeKeepEnd, Invoke-AgentWorktreeRemovalLock, Confirm-AgentWorktreeSave, Test-AgentWorktreeNoGitOperation, Test-AgentWorktreeAncestor, Set-AgentWorktreeSessionConfig, Test-AgentSharedTargetBranch, Get-AgentSharedTargetTip, Assert-AgentSharedTargetBranchName, Resolve-AgentSharedTargetBranch, Get-AgentWorktreeSessionContext, Repair-AgentWorktreeForkPoint, Resume-AgentWorktreeForkPoint, Test-AgentWorktreeBuildInputsChanged
