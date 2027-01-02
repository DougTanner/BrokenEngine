[CmdletBinding()]
param(
	[switch] $Preview
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Get-CanonicalPath {
	param([Parameter(Mandatory = $true)][string] $Path)
	return [IO.Path]::GetFullPath($Path).TrimEnd('\', '/')
}

function Invoke-Git {
	param([Parameter(Mandatory = $true)][string[]] $Arguments)

	$output = @(& git @Arguments 2>&1)
	if ($LASTEXITCODE -eq 0) { $output = @($output | Where-Object { $_ -is [string] }) }
	return [pscustomobject] @{
		ExitCode = $LASTEXITCODE
		Output = $output
	}
}

function Get-PrimaryState {
	param([Parameter(Mandatory = $true)][string] $RepositoryRoot)

	$branchResult = Invoke-Git -Arguments @('-C', $RepositoryRoot, 'branch', '--show-current')
	$headResult = Invoke-Git -Arguments @('-C', $RepositoryRoot, 'rev-parse', 'HEAD')
	return [pscustomobject] @{
		Branch = if ($branchResult.ExitCode -eq 0 -and $branchResult.Output.Count -eq 1) { $branchResult.Output[0].Trim() } else { '' }
		Head = if ($headResult.ExitCode -eq 0 -and $headResult.Output.Count -eq 1) { $headResult.Output[0].Trim() } else { '' }
	}
}

function Add-Retained {
	param(
		[Parameter(Mandatory = $true)][AllowEmptyCollection()][Collections.Generic.List[object]] $List,
		[Parameter(Mandatory = $true)][string] $Path,
		[Parameter(Mandatory = $true)][string] $Reason,
		[bool] $Expected = $false
	)

	$List.Add([pscustomobject] @{ Path = $Path; Reason = $Reason; Expected = $Expected })
}

function Remove-AgedFiles {
	param(
		[Parameter(Mandatory = $true)][string] $Root,
		[Parameter(Mandatory = $true)][DateTime] $Cutoff,
		[string] $RelativePathPattern = '',
		[Parameter(Mandatory = $true)][string] $Label,
		[Parameter(Mandatory = $true)][AllowEmptyCollection()][Collections.Generic.List[string]] $Residuals,
		[switch] $Preview
	)

	$files = @(Get-ChildItem -LiteralPath $Root -Recurse -File -Force |
		Where-Object { -not ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -and $_.LastWriteTime -le $Cutoff -and
			(-not $RelativePathPattern -or [IO.Path]::GetRelativePath($Root, $_.FullName) -cmatch $RelativePathPattern) })
	foreach ($file in $files) {
		if ($Preview) { $file; continue }
		try {
			Remove-Item -LiteralPath $file.FullName -Force -Confirm:$false -ErrorAction Stop
			$file
		}
		catch { $Residuals.Add("$Label file deletion failed for $($file.FullName)") }
	}
	if (-not $Preview) {
		# Descending ordinal order visits children before parents, so nested
		# just-emptied folders unwind bottom-up. Directory age uses CreationTime:
		# deleting contents refreshes the folder's LastWriteTime, which would
		# otherwise keep every just-emptied folder alive past this run.
		$directories = @(Get-ChildItem -LiteralPath $Root -Recurse -Directory -Force |
			Where-Object { -not ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -and $_.CreationTime -le $Cutoff } |
			ForEach-Object { $_.FullName })
		[Array]::Sort($directories, [StringComparer]::OrdinalIgnoreCase)
		[Array]::Reverse($directories)
		foreach ($directory in $directories) {
			if (@(Get-ChildItem -LiteralPath $directory -Force).Count -ne 0) { continue }
			try {
				Remove-Item -LiteralPath $directory -Force -Confirm:$false -ErrorAction Stop
				[IO.DirectoryInfo]::new($directory)
			}
			catch { $Residuals.Add("$Label directory deletion failed for $directory") }
		}
	}
}

function Write-Report {
	param(
		[Parameter(Mandatory = $true)][string] $Status,
		[Parameter(Mandatory = $true)][string] $RepositoryRoot,
		[Parameter(Mandatory = $true)][string] $PrimaryBranch,
		[Parameter(Mandatory = $true)][string] $PrimaryHead,
		[Parameter(Mandatory = $true)][AllowEmptyCollection()][Collections.Generic.List[object]] $Removed,
		[Parameter(Mandatory = $true)][AllowEmptyCollection()][Collections.Generic.List[object]] $Retained,
		[Parameter(Mandatory = $true)][AllowEmptyCollection()][Collections.Generic.List[string]] $TempRemoved,
		[Parameter(Mandatory = $true)][AllowEmptyCollection()][Collections.Generic.List[object]] $CodexLogsRemoved,
		[Parameter(Mandatory = $true)][AllowEmptyCollection()][string[]] $AntigravityHistoryRemoved,
		[Parameter(Mandatory = $true)][AllowEmptyCollection()][object[]] $SnapshotRefs,
		[Parameter(Mandatory = $true)][AllowEmptyCollection()][string[]] $Residuals,
		[bool] $IsPrimaryCheckout = $true,
		[switch] $Preview
	)

	Write-Output "Cleanup: $Status"
	Write-Output $(if ($IsPrimaryCheckout) { 'Primary:' } else { 'Invoking checkout:' })
	Write-Output "- Checkout: $RepositoryRoot"
	Write-Output "- Branch: $PrimaryBranch"
	Write-Output "- HEAD: $PrimaryHead"
	Write-Output 'Removed:'
	if ($Removed.Count -eq 0) { Write-Output '- none' }
	else {
		foreach ($item in $Removed) { Write-Output "- $($item.Path) | branch $($item.Branch): $($item.BranchStatus)" }
	}
	Write-Output 'Retained:'
	if ($Retained.Count -eq 0) { Write-Output '- none' }
	else {
		foreach ($item in $Retained) { Write-Output "- $($item.Path) | $($item.Reason)" }
	}
	Write-Output 'Temp removed:'
	if ($TempRemoved.Count -eq 0) { Write-Output '- none' }
	else {
		foreach ($item in $TempRemoved) { Write-Output "- $item" }
	}
	Write-Output 'Codex logs removed:'
	$codexLines = [Collections.Generic.List[string]]::new()
	foreach ($group in @($CodexLogsRemoved | Where-Object { $_ -is [IO.FileInfo] } | Group-Object -Property DirectoryName)) {
		$bytes = [long] ($group.Group | Measure-Object -Property Length -Sum).Sum
		$codexLines.Add("$($group.Name) | $($group.Count) files, $bytes bytes$(if ($Preview) { ' | eligible (preview)' })")
	}
	foreach ($item in @($CodexLogsRemoved | Where-Object { $_ -is [IO.DirectoryInfo] })) { $codexLines.Add("$($item.FullName) | emptied folder removed") }
	$codexLines.Sort([StringComparer]::OrdinalIgnoreCase)
	if ($codexLines.Count -eq 0) { Write-Output '- none' }
	else {
		foreach ($item in $codexLines) { Write-Output "- $item" }
	}
	Write-Output 'Antigravity history removed:'
	if ($AntigravityHistoryRemoved.Count -eq 0) { Write-Output '- none' }
	else {
		foreach ($item in $AntigravityHistoryRemoved) { Write-Output "- $item" }
	}
	Write-Output 'Snapshot refs:'
	if ($SnapshotRefs.Count -eq 0) { Write-Output '- none' }
	else {
		foreach ($item in $SnapshotRefs) { Write-Output "- $($item.Ref) | $($item.Object) | $($item.Date)" }
	}
	if ($Residuals.Count -eq 0) { Write-Output 'Residuals: none' }
	else { Write-Output "Residuals: $($Residuals -join '; ')" }
}

$removed = [Collections.Generic.List[object]]::new()
$retained = [Collections.Generic.List[object]]::new()
$tempRemoved = [Collections.Generic.List[string]]::new()
$codexLogsRemoved = [Collections.Generic.List[object]]::new()
$residuals = [Collections.Generic.List[string]]::new()
$snapshotRefs = @()
$antigravityHistoryRemoved = @()
$repositoryRoot = ''
$isPrimaryCheckout = $false
$primaryBranch = '<unproven>'
$primaryHead = '<unproven>'

try {
	Import-Module (Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts\AgentWorktreeSession.psm1') -Force -DisableNameChecking

	$rootResult = Invoke-Git -Arguments @('rev-parse', '--show-toplevel')
	if ($rootResult.ExitCode -ne 0 -or $rootResult.Output.Count -ne 1) { throw 'cleanup-worktrees must run inside a Git repository' }
	$repositoryRoot = Get-CanonicalPath -Path $rootResult.Output[0].Trim()

	$gitDirResult = Invoke-Git -Arguments @('-C', $repositoryRoot, 'rev-parse', '--path-format=absolute', '--git-dir')
	$commonDirResult = Invoke-Git -Arguments @('-C', $repositoryRoot, 'rev-parse', '--path-format=absolute', '--git-common-dir')
	if ($gitDirResult.ExitCode -ne 0 -or $commonDirResult.ExitCode -ne 0) { throw 'unable to resolve Git directories' }
	$gitDir = Get-CanonicalPath -Path $gitDirResult.Output[0].Trim()
	$commonDir = Get-CanonicalPath -Path $commonDirResult.Output[0].Trim()
	if (-not $gitDir.Equals($commonDir, [StringComparison]::OrdinalIgnoreCase)) { throw "cleanup-worktrees must run from the primary checkout: run $(if ($Preview) { '/cleanup-worktrees preview' } else { '/cleanup-worktrees' }) in a session opened on the primary checkout" }
	$isPrimaryCheckout = $true

	$initialPrimary = Get-PrimaryState -RepositoryRoot $repositoryRoot
	$primaryBranch = $initialPrimary.Branch
	$primaryHead = $initialPrimary.Head
	if ([string]::IsNullOrWhiteSpace($primaryBranch) -or [string]::IsNullOrWhiteSpace($primaryHead)) { throw 'primary checkout must have an attached branch and readable HEAD' }

	$snapshotResult = Invoke-Git -Arguments @('-C', $repositoryRoot, 'for-each-ref', 'refs/codex/snapshots', '--format=%(refname)%09%(objectname)%09%(creatordate:iso-strict)')
	if ($snapshotResult.ExitCode -ne 0) { $residuals.Add('unable to enumerate Codex snapshot refs') }
	else {
		foreach ($line in $snapshotResult.Output) {
			$parts = $line -split "`t", 3
			if ($parts.Count -eq 3) { $snapshotRefs += [pscustomobject] @{ Ref = $parts[0]; Object = $parts[1]; Date = $parts[2] } }
		}
	}

	$cutoff = [DateTime]::Now.AddHours(-48)
	$eligible = @()
	foreach ($record in @(Get-AgentWorktreeRecords $repositoryRoot)) {
		$path = $record.Path
		if ($path.Equals($repositoryRoot, [StringComparison]::OrdinalIgnoreCase)) { continue }

		if ($record.Prunable) { Add-Retained -List $retained -Path $path -Reason "prunable: $($record.PrunableReason)"; continue }
		if (-not (Test-Path -LiteralPath $path)) { Add-Retained -List $retained -Path $path -Reason 'path is missing'; continue }
		if ((Get-AgentWorktreeKeepEnd $path) -gt [DateTime]::UtcNow) { Add-Retained -List $retained -Path $path -Reason 'recently active' -Expected $true; continue }
		if ($Preview) { Add-Retained -List $retained -Path $path -Reason 'eligible (preview)' -Expected $true }
		else { $eligible += $path }
	}

	foreach ($candidate in $eligible) {
		$currentRecords = @(Get-AgentWorktreeRecords $repositoryRoot | Where-Object { $_.Path.Equals($candidate, [StringComparison]::OrdinalIgnoreCase) })
		if ($currentRecords.Count -ne 1) { Add-Retained -List $retained -Path $candidate -Reason 'registration changed before removal'; continue }
		$current = $currentRecords[0]
		if (-not (Test-Path -LiteralPath $candidate)) { Add-Retained -List $retained -Path $candidate -Reason 'path is missing before removal'; continue }

		$movedPath = "$candidate.removed-$([guid]::NewGuid())"
		$retainReason = Invoke-AgentWorktreeRemovalLock $repositoryRoot {
			if ((Get-AgentWorktreeKeepEnd $candidate) -gt [DateTime]::UtcNow) { return 'recently active' }
			if ($null -ne $current.Locked) { return $current.Locked }
			# Git drops a worktree's registration even when it fails to delete a folder in use. Windows refuses to move
			# such a folder, so the move comes first and Git never deletes a worktree's files.
			try { [IO.Directory]::Move($candidate, $movedPath) }
			catch { return "in use: $($_.Exception.GetBaseException().Message)" }
			try {
				$removeResult = Invoke-Git -Arguments @('-c', 'core.longpaths=true', '-C', $repositoryRoot, 'worktree', 'remove', '--force', $candidate)
				# Git can fail after it has dropped the registration, so its list decides, not the exit code.
				$remaining = @(Get-AgentWorktreeRecords $repositoryRoot | Where-Object { $_.Path.Equals($candidate, [StringComparison]::OrdinalIgnoreCase) })
				if ($remaining.Count -eq 0) { return $null }
				[IO.Directory]::Move($movedPath, $candidate)
				return "git worktree remove failed: $($removeResult.Output -join '; ')"
			}
			catch { throw "removal of $candidate stopped with its folder at ${movedPath}: $($_.Exception.GetBaseException().Message)" }
		}
		if ($null -ne $retainReason) {
			Add-Retained -List $retained -Path $candidate -Reason $retainReason -Expected ($retainReason -ceq 'recently active')
			continue
		}
		try { Remove-Item -LiteralPath $movedPath -Recurse -Force -Confirm:$false -ErrorAction Stop }
		catch { $residuals.Add("worktree folder deletion failed for ${movedPath}: $($_.Exception.Message)") }
		if ([string]::IsNullOrWhiteSpace($current.Branch)) {
			$removed.Add([pscustomobject] @{ Path = $candidate; Branch = '<none>'; BranchStatus = 'no branch to delete' })
			continue
		}
		# Only wrapper-created session branches are disposable; any other branch is the user's.
		if ($null -eq (Get-AgentWorktreeSessionId -Branch $current.Branch)) {
			$removed.Add([pscustomobject] @{ Path = $candidate; Branch = $current.Branch; BranchStatus = 'left (not a session branch)' })
			continue
		}
		$removedItem = [pscustomobject] @{ Path = $candidate; Branch = $current.Branch; BranchStatus = 'retained' }
		$removed.Add($removedItem)
		$branchResult = Invoke-Git -Arguments @('-C', $repositoryRoot, 'branch', '-D', '--', $current.Branch)
		if ($branchResult.ExitCode -ne 0) {
			$residuals.Add("branch deletion failed for $($current.Branch)")
			continue
		}
		$removedItem.BranchStatus = 'deleted'
	}

	$tempRoot = Get-CanonicalPath -Path (Join-Path $repositoryRoot 'Temp')
	if (Test-Path -LiteralPath $tempRoot -PathType Container) {
		if ((Get-Item -LiteralPath $tempRoot -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
			$residuals.Add('Temp root is a reparse point; Temp cleanup skipped')
		}
		else {
			Remove-AgedFiles -Root $tempRoot -Cutoff $cutoff -Label 'temp' -Residuals $residuals -Preview:$Preview |
				ForEach-Object { $tempRemoved.Add($(if ($Preview) { "$($_.FullName) | eligible (preview)" } else { $_.FullName })) }
			$tempRemoved.Sort([StringComparer]::OrdinalIgnoreCase)
		}
	}

	$codexHome = Get-CanonicalPath -Path (Join-Path ([Environment]::GetFolderPath([Environment+SpecialFolder]::UserProfile)) '.codex')
	$codexRoot = Join-Path $codexHome 'sessions'
	if (Test-Path -LiteralPath $codexRoot -PathType Container) {
		if (((Get-Item -LiteralPath $codexHome -Force).Attributes -bor (Get-Item -LiteralPath $codexRoot -Force).Attributes) -band [IO.FileAttributes]::ReparsePoint) {
			$residuals.Add('Codex sessions root is a reparse point; Codex logs skipped')
		}
		else {
			Remove-AgedFiles -Root $codexRoot -Cutoff ([DateTime]::Now.AddDays(-30)) -RelativePathPattern '^\d{4}\\\d{2}\\\d{2}\\rollout-\d{4}-\d{2}-\d{2}T\d{2}-\d{2}-\d{2}-[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}\.jsonl(\.zst)?$' -Label 'Codex log' -Residuals $residuals -Preview:$Preview |
				ForEach-Object { $codexLogsRemoved.Add($_) }
		}
	}

	$agy = Get-Command agy -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
	if ($null -eq $agy) { $residuals.Add('agy was not found on PATH; Antigravity history skipped') }
	else {
		$agyArguments = @('conversations', 'clean', '--older-than', '30d', '--yes')
		if ($Preview) { $agyArguments += '--dry-run' }
		# The CLI prints one indented table row per conversation; keep only its
		# non-indented summary lines.
		$agyOutput = @(& $agy.Source @agyArguments 2>&1 | ForEach-Object { $_.ToString() } | Where-Object { $_ -match '^\S' })
		if ($LASTEXITCODE -eq 0) { $antigravityHistoryRemoved = $agyOutput }
		else { $residuals.Add("agy conversations clean failed with exit code ${LASTEXITCODE}: $($agyOutput -join '; ')") }
	}

	$unexpectedRetained = @($retained | Where-Object { -not $_.Expected })
	if ($Preview) { $cleanupStatus = 'PREVIEW' }
	elseif ($residuals.Count -ne 0 -or $unexpectedRetained.Count -ne 0) { $cleanupStatus = 'PARTIAL' }
	else { $cleanupStatus = 'COMPLETED' }
	if ($unexpectedRetained.Count -ne 0) { $residuals.Add("$($unexpectedRetained.Count) worktree(s) retained for safety; see Retained") }
	Write-Report -Status $cleanupStatus -RepositoryRoot $repositoryRoot -PrimaryBranch $primaryBranch -PrimaryHead $primaryHead -Removed $removed -Retained $retained -TempRemoved $tempRemoved -CodexLogsRemoved $codexLogsRemoved -AntigravityHistoryRemoved $antigravityHistoryRemoved -SnapshotRefs $snapshotRefs -Residuals $residuals.ToArray() -Preview:$Preview
	if ($cleanupStatus -eq 'PARTIAL') { exit 2 }
}
catch {
	$residuals.Add($_.Exception.Message)
	Write-Report -Status 'BLOCKED' -RepositoryRoot $(if ($repositoryRoot) { $repositoryRoot } else { '<unproven>' }) -PrimaryBranch $(if ($primaryBranch) { $primaryBranch } else { '<unproven>' }) -PrimaryHead $(if ($primaryHead) { $primaryHead } else { '<unproven>' }) -Removed $removed -Retained $retained -TempRemoved $tempRemoved -CodexLogsRemoved $codexLogsRemoved -AntigravityHistoryRemoved $antigravityHistoryRemoved -SnapshotRefs $snapshotRefs -Residuals $residuals.ToArray() -IsPrimaryCheckout $isPrimaryCheckout -Preview:$Preview
	exit 1
}
