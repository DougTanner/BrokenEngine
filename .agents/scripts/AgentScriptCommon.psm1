Set-StrictMode -Version Latest

# Exports are Agent-prefixed so they can never shadow a host script's local Invoke-Git/Get-CanonicalPath
# when this module is imported by a script invoked in-process from that host (same convention as
# FinalizeWorkflowCommon's Finalize-prefixed exports).

function Get-AgentCanonicalPath([string] $Path) {
	$full = [System.IO.Path]::GetFullPath($Path)
	if ($full.StartsWith('\\?\UNC\', [StringComparison]::OrdinalIgnoreCase) -or
		$full.StartsWith('\\.\UNC\', [StringComparison]::OrdinalIgnoreCase)) {
		$full = [System.IO.Path]::GetFullPath('\\' + $full.Substring(8))
	}
	elseif (($full.StartsWith('\\?\', [StringComparison]::Ordinal) -or $full.StartsWith('\\.\', [StringComparison]::Ordinal)) -and
		$full.Length -ge 6 -and $full[5] -eq ':') {
		$full = [System.IO.Path]::GetFullPath($full.Substring(4))
	}
	$root = [System.IO.Path]::GetPathRoot($full)
	if ($full.Length -gt $root.Length) { return $full.TrimEnd('\', '/') }
	return $full
}

function Invoke-AgentGit([string[]] $Arguments) {
	$output = @(& git @Arguments 2>&1)
	if ($LASTEXITCODE -ne 0) { throw "git $($Arguments -join ' ') failed: $($output -join '; ')" }
	return @($output | Where-Object { $_ -is [string] })
}

# Runs a child process with captured UTF-8 stdout/stderr and GIT_OPTIONAL_LOCKS=0; the other scripts keep
# their own ProcessStartInfo runners until they are next changed.
function Invoke-AgentProcess([string] $FileName, [string[]] $Arguments, [string] $WorkingDirectory) {
	$utf8 = [Text.UTF8Encoding]::new($false)
	$start = [Diagnostics.ProcessStartInfo]::new()
	$start.FileName = $FileName
	$start.WorkingDirectory = $WorkingDirectory
	$start.UseShellExecute = $false
	$start.RedirectStandardOutput = $true
	$start.RedirectStandardError = $true
	$start.StandardOutputEncoding = $utf8
	$start.StandardErrorEncoding = $utf8
	$start.Environment['GIT_OPTIONAL_LOCKS'] = '0'
	foreach ($argument in $Arguments) { [void] $start.ArgumentList.Add($argument) }
	$process = [Diagnostics.Process]::new()
	$process.StartInfo = $start
	if (-not $process.Start()) { throw "Could not start $FileName with: $($Arguments -join ' ')" }
	$stdoutTask = $process.StandardOutput.ReadToEndAsync()
	$stderrTask = $process.StandardError.ReadToEndAsync()
	$process.WaitForExit()
	$run = [pscustomobject] @{
		ExitCode = $process.ExitCode
		Stdout = $stdoutTask.GetAwaiter().GetResult()
		Stderr = $stderrTask.GetAwaiter().GetResult()
	}
	$process.Dispose()
	return $run
}

function Get-AgentNormalizedText([byte[]] $Bytes) {
	$offset = 0
	if ($Bytes.Length -ge 3 -and $Bytes[0] -eq 0xEF -and $Bytes[1] -eq 0xBB -and $Bytes[2] -eq 0xBF)
	{
		$offset = 3
	}

	$strictUtf8 = [Text.UTF8Encoding]::new($false, $true)
	$text = $strictUtf8.GetString($Bytes, $offset, $Bytes.Length - $offset)
	return $text.Replace("`r`n", "`n").Replace("`r", "`n")
}

function Measure-AgentTokenCount([string] $Text) {
	$byteCount = [Text.UTF8Encoding]::new($false).GetByteCount($Text)
	return [int64](($byteCount + 3) -shr 2)
}

function Get-AgentMarkdownSearchText
{
	param(
		[string] $Body,
		[switch] $KeepInlineCode
	)

	$characters = $Body.ToCharArray()
	$inFence = $false
	$fenceCharacter = [char] 0
	$fenceLength = 0
	$offset = 0
	while ($offset -lt $Body.Length)
	{
		$newline = $Body.IndexOfAny([char[]]@("`r", "`n"), $offset)
		$lineEnd = if ($newline -lt 0) { $Body.Length } else { $newline }
		$line = $Body.Substring($offset, $lineEnd - $offset)
		$maskLine = $inFence
		if ($inFence)
		{
			$closingPattern = '^ {{0,3}}{0}{{{1},}}[ \t]*$' -f [regex]::Escape([string] $fenceCharacter), $fenceLength
			if ($line -match $closingPattern)
			{
				$inFence = $false
			}
		}
		else
		{
			$fenceMatch = [regex]::Match($line, '^ {0,3}(?<fence>`{3,}|~{3,})(?<info>.*)$')
			if ($fenceMatch.Success)
			{
				$fence = $fenceMatch.Groups['fence'].Value
				$info = $fenceMatch.Groups['info'].Value
				if ($fence[0] -ne '`' -or -not $info.Contains('`'))
				{
					$fenceCharacter = $fence[0]
					$fenceLength = $fence.Length
					$inFence = $true
					$maskLine = $true
				}
			}
		}
		if ($maskLine)
		{
			for ($i = $offset; $i -lt $lineEnd; $i++)
			{
				$characters[$i] = ' '
			}
		}
		if ($newline -lt 0)
		{
			$offset = $Body.Length
		}
		elseif ($Body[$newline] -eq "`r" -and ($newline + 1) -lt $Body.Length -and $Body[$newline + 1] -eq "`n")
		{
			$offset = $newline + 2
		}
		else
		{
			$offset = $newline + 1
		}
	}

	if ($KeepInlineCode)
	{
		return [string]::new($characters)
	}

	for ($i = 0; $i -lt $characters.Length; $i++)
	{
		if ($characters[$i] -ne '`')
		{
			continue
		}
		$openingStart = $i
		while ($i -lt $characters.Length -and $characters[$i] -eq '`')
		{
			$i++
		}
		$openingLength = $i - $openingStart
		$closingStart = -1
		for ($candidate = $i; $candidate -lt $characters.Length; $candidate++)
		{
			if ($characters[$candidate] -ne '`')
			{
				continue
			}
			$runStart = $candidate
			while ($candidate -lt $characters.Length -and $characters[$candidate] -eq '`')
			{
				$candidate++
			}
			if ($candidate - $runStart -eq $openingLength)
			{
				$closingStart = $runStart
				break
			}
			$candidate--
		}
		if ($closingStart -lt 0)
		{
			$i--
			continue
		}
		$closingEnd = $closingStart + $openingLength
		for ($masked = $openingStart; $masked -lt $closingEnd; $masked++)
		{
			if ($characters[$masked] -ne "`n" -and $characters[$masked] -ne "`r")
			{
				$characters[$masked] = ' '
			}
		}
		$i = $closingEnd - 1
	}
	return [string]::new($characters)
}

# Null when the slug is not gpt-<version>-<family>, such as gpt-5.5 or codex-auto-review.
function Get-AgentModelFamily([string] $Slug) {
	if ($Slug -cmatch '^gpt-(\d+(?:\.\d+)*)-([a-z][a-z0-9-]*)$') {
		return [pscustomobject] @{ Version = $Matches[1]; Family = $Matches[2] }
	}

	return $null
}

# Part by part with a missing part read as 0, so 6 equals 6.0, 6 < 6.1, and 5.10 > 5.9.
function Compare-AgentModelVersion([string] $Left, [string] $Right) {
	$leftParts = @($Left.Split('.') | ForEach-Object { [long] $_ })
	$rightParts = @($Right.Split('.') | ForEach-Object { [long] $_ })
	for ($index = 0; $index -lt [Math]::Max($leftParts.Count, $rightParts.Count); $index++) {
		$leftPart = if ($index -lt $leftParts.Count) { $leftParts[$index] } else { 0 }
		$rightPart = if ($index -lt $rightParts.Count) { $rightParts[$index] } else { 0 }
		if ($leftPart -ne $rightPart) {
			return [Math]::Sign($leftPart - $rightPart)
		}
	}

	return 0
}

# The game projects under Root: each Projects/<Name> directory holding the client/server pair
# Platforms/VisualStudio2026/<Name>.vcxproj and <Name>Server.vcxproj, read from the filesystem so an untracked project
# counts. A client-only application such as ModelViewer is not a game project. Names are in ordinal order.
function Get-AgentGameProjects([string] $Root) {
	$projectsDir = Join-Path $Root 'Projects'
	if (-not [IO.Directory]::Exists($projectsDir)) { return [string[]]@() }
	[string[]] $names = @([IO.Directory]::GetDirectories($projectsDir) | ForEach-Object { [IO.Path]::GetFileName($_) } |
		Where-Object {
			[IO.File]::Exists((Join-Path $Root "Projects/$_/Platforms/VisualStudio2026/$_.vcxproj")) -and
			[IO.File]::Exists((Join-Path $Root "Projects/$_/Platforms/VisualStudio2026/${_}Server.vcxproj"))
		})
	[Array]::Sort($names, [StringComparer]::Ordinal)
	return $names
}

# The repository holding Root's Projects/<Project>, as a { Name, Prefix, Root } record: the private nested one when that
# directory is its own git toplevel, with the Prefix 'Projects/<Project>/', else Root with an empty Prefix. A failed
# query throws an InvalidOperationException, which callers catch by type so that Git failing to start still propagates.
function Get-AgentProjectRepository([string] $Root, [string] $Project) {
	$candidate = Get-AgentCanonicalPath (Join-Path $Root "Projects\$Project")
	$run = Invoke-AgentProcess 'git' @('-C', $candidate, 'rev-parse', '--show-toplevel') $candidate
	if ($run.ExitCode -ne 0) {
		throw [InvalidOperationException]::new("git rev-parse --show-toplevel failed in '$candidate' with exit $($run.ExitCode): $($run.Stderr.Trim())")
	}
	$isPrivate = (Get-AgentCanonicalPath $run.Stdout.Trim()).Equals($candidate, [StringComparison]::OrdinalIgnoreCase)
	return [pscustomobject]@{
		Name = $Project
		Prefix = if ($isPrivate) { "Projects/$Project/" } else { '' }
		Root = if ($isPrivate) { $candidate } else { $Root }
	}
}

# The Get-AgentProjectRepository records of the private nested Git repositories under Root's Projects/ directory, in
# ordinal order by Name; a directory whose query fails is left out.
function Get-AgentPrivateProjectRepositories([string] $Root) {
	$projectsDir = Join-Path $Root 'Projects'
	if (-not [IO.Directory]::Exists($projectsDir)) { return [object[]]@() }
	[string[]] $names = @([IO.Directory]::GetDirectories($projectsDir) | ForEach-Object { [IO.Path]::GetFileName($_) })
	[Array]::Sort($names, [StringComparer]::Ordinal)
	$repos = [Collections.Generic.List[object]]::new()
	foreach ($name in $names) {
		try { $repo = Get-AgentProjectRepository $Root $name }
		catch [InvalidOperationException] { continue }
		if ($repo.Prefix.Length -eq 0) { continue }
		if ($name -cnotmatch '^[A-Za-z0-9._-]+$') {
			throw "Private project repository directory '$name' under '$projectsDir' has an invalid name; private project names must match '^[A-Za-z0-9._-]+$'."
		}
		$repos.Add($repo)
	}
	return [object[]]@($repos)
}

# True iff PrimaryProjectRoot is a Git repository root whose committed HEAD:AGENTS.md is a regular-file blob
# (100644 or 100755) containing the standalone opt-in marker line outside fenced code blocks and inline code spans.
# Fails closed ($false) on missing directories, unborn HEAD, symlinks (120000), or any Git/I/O error.
function Test-AgentProjectAutonomousMode([string] $PrimaryProjectRoot) {
	try {
		if ([string]::IsNullOrWhiteSpace($PrimaryProjectRoot)) { return $false }
		$projectRoot = Get-AgentCanonicalPath $PrimaryProjectRoot
		if (-not [IO.Directory]::Exists($projectRoot)) { return $false }
		$topRun = Invoke-AgentProcess 'git' @('-C', $projectRoot, 'rev-parse', '--show-toplevel') $projectRoot
		if ($topRun.ExitCode -ne 0 -or -not (Get-AgentCanonicalPath $topRun.Stdout.Trim()).Equals($projectRoot, [StringComparison]::OrdinalIgnoreCase)) {
			return $false
		}
		$lsTree = Invoke-AgentProcess 'git' @('-C', $projectRoot, 'ls-tree', '-z', 'HEAD', '--', 'AGENTS.md') $projectRoot
		if ($lsTree.ExitCode -ne 0) { return $false }
		$entries = @($lsTree.Stdout -split "`0" | Where-Object { $_.Length -gt 0 })
		if ($entries.Count -ne 1 -or $entries[0] -cnotmatch '^(100644|100755) blob [0-9a-f]{40}\tAGENTS\.md\z') {
			return $false
		}
		$show = Invoke-AgentProcess 'git' @('-C', $projectRoot, 'show', 'HEAD:AGENTS.md') $projectRoot
		if ($show.ExitCode -ne 0) { return $false }
		$text = $show.Stdout
		if ($text.Length -gt 0 -and $text[0] -eq [char]0xFEFF) { $text = $text.Substring(1) }
		$masked = Get-AgentMarkdownSearchText -Body $text
		foreach ($line in ($masked -split "`r?`n")) {
			if ($line.Trim() -ceq '<!-- broken-engine-autonomous-mode/v1 -->') { return $true }
		}
		return $false
	}
	catch {
		return $false
	}
}

# True iff ChangedPaths is non-empty, every path resolves cleanly (no blank entries or '..' segments) inside a primary
# private project repository under the primary checkout resolved from RepositoryRoot, and every matched primary private
# project opts in via Test-AgentProjectAutonomousMode. Fails closed ($false) on any error.
function Test-AgentSessionAutonomousMode([string] $RepositoryRoot, [string[]] $ChangedPaths) {
	try {
		if ([string]::IsNullOrWhiteSpace($RepositoryRoot) -or $null -eq $ChangedPaths -or $ChangedPaths.Count -eq 0) {
			return $false
		}
		$worktree = Get-AgentCanonicalPath $RepositoryRoot
		if (-not [IO.Directory]::Exists($worktree)) { return $false }
		$commonDirRun = Invoke-AgentProcess 'git' @('-C', $worktree, 'rev-parse', '--path-format=absolute', '--git-common-dir') $worktree
		$commonDirText = $commonDirRun.Stdout.Trim()
		if ($commonDirRun.ExitCode -ne 0 -or [string]::IsNullOrWhiteSpace($commonDirText)) { return $false }
		$commonDir = Get-AgentCanonicalPath $commonDirText
		$primaryDir = [IO.Path]::GetDirectoryName($commonDir)
		if ([string]::IsNullOrWhiteSpace($primaryDir)) { return $false }
		$primaryRoot = Get-AgentCanonicalPath $primaryDir
		$primaryGit = Get-Item -LiteralPath (Join-Path $primaryRoot '.git') -Force -ErrorAction SilentlyContinue
		if ($null -eq $primaryGit -or -not $primaryGit.PSIsContainer -or [bool]($primaryGit.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
			return $false
		}
		$primaryRepos = @(Get-AgentPrivateProjectRepositories $primaryRoot)
		if ($primaryRepos.Count -eq 0) { return $false }
		$matchedRepos = [ordered]@{}
		foreach ($rawPath in $ChangedPaths) {
			if ([string]::IsNullOrWhiteSpace($rawPath)) { return $false }
			$normalized = $rawPath.Replace('\', '/')
			foreach ($segment in $normalized.Split('/')) {
				if ($segment -ceq '..') { return $false }
			}
			$matched = $null
			foreach ($repo in $primaryRepos) {
				if ($normalized.StartsWith($repo.Prefix, [StringComparison]::Ordinal) -and $normalized.Length -gt $repo.Prefix.Length) {
					$matched = $repo
					break
				}
			}
			if ($null -eq $matched) { return $false }
			$matchedRepos[$matched.Name] = $matched
		}
		if ($matchedRepos.Count -eq 0) { return $false }
		foreach ($repo in $matchedRepos.Values) {
			if (-not (Test-AgentProjectAutonomousMode $repo.Root)) { return $false }
		}
		return $true
	}
	catch {
		return $false
	}
}

# Dirty tracked or untracked entries from git status --porcelain=v1 -z --untracked-files=all,
# ignoring specified untracked directory prefixes or one exact untracked path.
function Get-AgentDirtyPaths([string] $RepoRoot, [string] $RepoLabel, [Collections.Generic.HashSet[string]] $IgnoreUntrackedPrefixes = $null, [string] $IgnoreUntrackedPath = '') {
	$statusRun = Invoke-AgentProcess 'git' @('-C', $RepoRoot, 'status', '--porcelain=v1', '-z', '--untracked-files=all') $RepoRoot
	if ($statusRun.ExitCode -ne 0) { throw "Failed to check working tree status in $RepoLabel (git status exited $($statusRun.ExitCode)): $($statusRun.Stderr.Trim())" }
	$dirtyList = [Collections.Generic.List[string]]::new()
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
		if ($state -ceq '??' -and $null -ne $IgnoreUntrackedPrefixes -and $IgnoreUntrackedPrefixes.Contains($path)) { continue }
		if ($state -ceq '??' -and $IgnoreUntrackedPath -and [string]::Equals($path, $IgnoreUntrackedPath, [StringComparison]::OrdinalIgnoreCase)) { continue }
		$dirtyList.Add("$state $path")
	}
	return [string[]]@($dirtyList)
}

# True when the '/'-separated repository-relative Path is a data input of game Project: a path under DataPacker,
# Engine/Data, or Projects/<Project>/Data, or Common/DataFile.h, matched case-sensitively as a Git pathspec matches.
# Repository agent documentation is never a data-pipeline input, so an AGENTS.md leaf is dropped. The Raw carve-out
# mirrors ExportRaw, which packs any file under a directory segment named Raw whatever its extension.
function Test-AgentDataInputPath([string] $Path, [string] $Project) {
	$isInput = $Path -ceq 'Common/DataFile.h'
	foreach ($root in @('DataPacker', 'Engine/Data', "Projects/$Project/Data")) {
		if ($Path -ceq $root -or $Path.StartsWith("$root/", [StringComparison]::Ordinal)) { $isInput = $true }
	}
	if (-not $isInput) { return $false }
	$segments = $Path.Split('/')
	return -not ($segments[-1].Equals('AGENTS.md', [StringComparison]::OrdinalIgnoreCase) -and
		@($segments | Select-Object -SkipLast 1 | Where-Object { $_.Equals('Raw', [StringComparison]::OrdinalIgnoreCase) }).Count -eq 0)
}

# The paths that differ, committed, staged, unstaged, or untracked, from commit Base in Root and, for a private project's
# Repository (a Get-AgentProjectRepository record, or null for Root alone), from ProjectCommit in it: relative to Root,
# '/'-separated, unique, in ordinal order. A moved file gives both its paths, because only the old one may still be named
# by a project file.
function Get-AgentChangedPaths([string] $Root, [string] $Base, [object] $Repository, [string] $ProjectCommit) {
	$paths = [Collections.Generic.SortedSet[string]]::new([StringComparer]::Ordinal)
	$scans = @([pscustomobject]@{ Root = $Root; Commit = $Base; Prefix = '' })
	if ($null -ne $Repository -and $Repository.Prefix.Length -gt 0) { $scans += [pscustomobject]@{ Root = $Repository.Root; Commit = $ProjectCommit; Prefix = $Repository.Prefix } }
	foreach ($scan in $scans) {
		foreach ($arguments in @(
			[string[]]@('-c', 'core.quotepath=false', '-C', $scan.Root, 'diff', '--name-only', '--no-renames', $scan.Commit, '--'),
			[string[]]@('-c', 'core.quotepath=false', '-C', $scan.Root, 'ls-files', '--others', '--exclude-standard'))) {
			# Stdout only: a git warning on stderr, such as a line-ending notice, must never read as a path.
			$run = Invoke-AgentProcess 'git' $arguments $scan.Root
			if ($run.ExitCode -ne 0) { throw "git $($arguments -join ' ') failed with exit $($run.ExitCode): $($run.Stderr.Trim())" }
			foreach ($line in ($run.Stdout -split "`n")) {
				$path = $line.Trim().Replace('\', '/')
				if ($path.Length -eq 0) { continue }
				[void] $paths.Add("$($scan.Prefix)$path")
			}
		}
	}
	return [string[]]@($paths)
}

# The Get-AgentChangedPaths paths that Test-AgentDataInputPath accepts for Repository's project.
function Get-AgentDataInputChanges([string] $Root, [string] $Base, [object] $Repository, [string] $ProjectCommit) {
	return [string[]]@(Get-AgentChangedPaths $Root $Base $Repository $ProjectCommit | Where-Object { Test-AgentDataInputPath $_ $Repository.Name })
}

# The stamp of the bootstrap Shared-data refresh that last exported the Project's data, beside its Output\Data under Root.
function Get-AgentSharedDataStampPath([string] $Root, [string] $Project) {
	return Join-Path $Root "Projects\$Project\Platforms\VisualStudio2026\Output\SharedDataStamp.txt"
}

# The publish identity DataPacker records beside the Project's Output\Data under Root before its first changing write in a run.
function Get-AgentSharedDataPublishPath([string] $Root, [string] $Project) {
	return Join-Path $Root "Projects\$Project\Platforms\VisualStudio2026\Output\SharedDataPublish.txt"
}

# The Project's data stamp and current publish identity under Root, read independently. The stamp is exactly a 40-hex
# engine repository Commit line, a 40-hex ProjectCommit line for the repository holding the project (the same commit for
# a tracked project), and a nonempty PublishIdentity line; all three are null when it is absent or has any other form,
# and whether the commits resolve is the caller's check. CurrentPublishIdentity is null when the identity file is absent
# or unreadable. DataPacker publishes the identity by rename outside the bootstrap mutex, so the read shares writes and
# deletes and sees a complete token.
function Get-AgentSharedDataStamp([string] $Root, [string] $Project) {
	$stamp = [pscustomobject] @{ StampPresent = $false; Commit = $null; ProjectCommit = $null; PublishIdentity = $null; CurrentPublishIdentity = $null }
	$stampText = $null
	try { $stampText = [IO.File]::ReadAllText((Get-AgentSharedDataStampPath $Root $Project)) }
	catch [IO.FileNotFoundException], [IO.DirectoryNotFoundException] { }
	if ($null -ne $stampText) {
		$stamp.StampPresent = $true
		[string[]] $lines = @($stampText.Trim() -split '\r?\n' | ForEach-Object { $_.Trim() })
		if ($lines.Count -eq 3 -and $lines[0] -cmatch '^[0-9a-f]{40}$' -and $lines[1] -cmatch '^[0-9a-f]{40}$' -and $lines[2].Length -gt 0) {
			$stamp.Commit = $lines[0]
			$stamp.ProjectCommit = $lines[1]
			$stamp.PublishIdentity = $lines[2]
		}
	}
	try {
		$identityStream = [IO.FileStream]::new((Get-AgentSharedDataPublishPath $Root $Project), [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete)
		$identityReader = [IO.StreamReader]::new($identityStream)
		try { $identity = $identityReader.ReadToEnd().Trim() }
		finally { $identityReader.Dispose() }
		$stamp.CurrentPublishIdentity = $identity
	}
	catch [IO.IOException], [UnauthorizedAccessException] { }
	return $stamp
}

# Evaluates whether PrimaryCheckout's Shared data stamp for Project matches WorktreeRoot's data inputs, with a
# post-scan locked recheck so a publish during the input scan cannot slip past. Returns { Reason, Commit, ProjectCommit,
# PublishIdentity, CurrentPublishIdentity, DataInputChanges } with Reason in
# stamp-match|stamp-missing|stamp-unresolvable|stamp-stale|inputs-differ.
function Resolve-AgentSharedDataStatus([string] $WorktreeRoot, [string] $PrimaryCheckout, [string] $Project) {
	function New-SharedDataStatus {
		param(
			[string] $Reason,
			$Stamp,
			[string[]] $DataInputChanges = [string[]]@(),
			$CurrentPublishIdentity
		)
		return [pscustomobject] @{
			Reason = $Reason
			Commit = $Stamp.Commit
			ProjectCommit = $Stamp.ProjectCommit
			PublishIdentity = $Stamp.PublishIdentity
			CurrentPublishIdentity = if ($PSBoundParameters.ContainsKey('CurrentPublishIdentity')) { $CurrentPublishIdentity } else { $Stamp.CurrentPublishIdentity }
			DataInputChanges = $DataInputChanges
		}
	}

	# A build that will use Local data waits here too, because this wait is bounded and fails with a TimeoutException.
	# While the holder's Bootstrap-AgentTools.ps1 export runs, skipping this wait only moves that build, in the same
	# Windows session, to its own DataPacker run's wait on the BrokenEngineDataPacker mutex, which has no timeout.
	$stamp = Invoke-AgentBootstrapLock -PrimaryCheckout $PrimaryCheckout -Action { return Get-AgentSharedDataStamp $PrimaryCheckout $Project }
	try {
		if (-not $stamp.StampPresent) { return New-SharedDataStatus 'stamp-missing' $stamp }
		if ($null -eq $stamp.Commit) { return New-SharedDataStatus 'stamp-unresolvable' $stamp }
		$repository = Get-AgentProjectRepository $WorktreeRoot $Project
		$previousAlternates = $env:GIT_ALTERNATE_OBJECT_DIRECTORIES
		try {
			# The session's clone of a private project may lack a commit landed in primary since, so Git reads it from
			# primary's objects without writing anything to the clone.
			if ($repository.Prefix.Length -gt 0) { $env:GIT_ALTERNATE_OBJECT_DIRECTORIES = Join-Path $PrimaryCheckout "Projects\$Project\.git\objects" }
			foreach ($source in @(@($WorktreeRoot, $stamp.Commit), @($repository.Root, $stamp.ProjectCommit))) {
				$stampResponse = Invoke-AgentProcess 'git' @('-C', $source[0], 'rev-parse', '--verify', '--quiet', '--end-of-options', "$($source[1])^{commit}") $source[0]
				if ($stampResponse.ExitCode -eq 0) { continue }
				# --quiet reports a commit that is absent as exit 1 with no message; an unreadable object can also exit 1, but
				# with an error on stderr.
				if ($stampResponse.ExitCode -eq 1 -and [string]::IsNullOrWhiteSpace($stampResponse.Stderr)) { return New-SharedDataStatus 'stamp-unresolvable' $stamp }
				throw "git rev-parse --verify of stamped commit $($source[1]) failed in '$($source[0])' with exit $($stampResponse.ExitCode): $($stampResponse.Stderr.Trim())"
			}
			if ($null -eq $stamp.CurrentPublishIdentity -or $stamp.PublishIdentity -cne $stamp.CurrentPublishIdentity) {
				return New-SharedDataStatus 'stamp-stale' $stamp
			}

			[string[]] $dataInputChanges = @(Get-AgentDataInputChanges $WorktreeRoot $stamp.Commit $repository $stamp.ProjectCommit)
		}
		finally { $env:GIT_ALTERNATE_OBJECT_DIRECTORIES = $previousAlternates }
		if ($dataInputChanges.Count -gt 0) {
			return New-SharedDataStatus 'inputs-differ' $stamp $dataInputChanges
		}

		$recheck = Invoke-AgentBootstrapLock -PrimaryCheckout $PrimaryCheckout -Action { return Get-AgentSharedDataStamp $PrimaryCheckout $Project }
		if (-not $recheck.StampPresent) { return New-SharedDataStatus 'stamp-missing' $recheck }
		if ($null -eq $recheck.Commit -or $null -eq $recheck.PublishIdentity) {
			return New-SharedDataStatus 'stamp-unresolvable' $recheck
		}
		if ($null -eq $recheck.CurrentPublishIdentity -or $recheck.CurrentPublishIdentity -cne $stamp.PublishIdentity) {
			return New-SharedDataStatus 'stamp-stale' $stamp -CurrentPublishIdentity $recheck.CurrentPublishIdentity
		}
		if ($recheck.PublishIdentity -cne $stamp.PublishIdentity) {
			return New-SharedDataStatus 'stamp-stale' $recheck
		}
		return New-SharedDataStatus 'stamp-match' $stamp -CurrentPublishIdentity $recheck.CurrentPublishIdentity
	}
	catch {
		if ($null -ne $_.Exception -and $null -ne $_.Exception.Data -and -not $_.Exception.Data.IsReadOnly) {
			$_.Exception.Data['SharedDataStamp'] = $stamp.Commit
			$_.Exception.Data['SharedDataPublishIdentity'] = $stamp.PublishIdentity
		}
		throw
	}
}

# Guards linked-worktree default Local Visual Studio game builds whose Output\Data is a reparse point.
# Pre-ClCompile (ExpectedPublishIdentity empty) validates the symlink target and live Shared data status,
# writing only the verified PublishIdentity to stdout; post-ClCompile / pre-Link re-validates the symlink
# and requires primary SharedDataStamp.txt and SharedDataPublish.txt to still match ExpectedPublishIdentity.
function Invoke-AgentLinkedWorktreeSharedDataCheck([string] $WorktreeRoot, [string] $GameDataDirectory, [string] $ExpectedPublishIdentity = '') {
	$worktree = Get-AgentCanonicalPath $WorktreeRoot
	$dataDir = Get-AgentCanonicalPath $GameDataDirectory

	$project = $null
	$matchedSuffix = $null
	foreach ($candidate in @(Get-AgentGameProjects $worktree)) {
		$suffix = "Projects\$candidate\Platforms\VisualStudio2026\Output\Data"
		if ($dataDir.Equals((Get-AgentCanonicalPath (Join-Path $worktree $suffix)), [StringComparison]::OrdinalIgnoreCase)) {
			$project = $candidate
			$matchedSuffix = $suffix
			break
		}
	}
	if ($null -eq $project) {
		throw "Linked-worktree Shared data check failed (invalid-link): '$dataDir' does not match any game project's Projects\<Name>\Platforms\VisualStudio2026\Output\Data under '$worktree'. Remove or correct the link before rerunning /compile."
	}

	$commonDirRun = Invoke-AgentProcess 'git' @('-C', $worktree, 'rev-parse', '--path-format=absolute', '--git-common-dir') $worktree
	$commonDirText = $commonDirRun.Stdout.Trim()
	if ($commonDirRun.ExitCode -ne 0 -or [string]::IsNullOrWhiteSpace($commonDirText)) {
		throw "Linked-worktree Shared data check failed: could not resolve Git common directory for '$worktree' (git exit $($commonDirRun.ExitCode)): $($commonDirRun.Stderr.Trim())"
	}
	$commonDir = Get-AgentCanonicalPath $commonDirText
	$primaryDir = [IO.Path]::GetDirectoryName($commonDir)
	if ([string]::IsNullOrWhiteSpace($primaryDir)) {
		throw "Linked-worktree Shared data check failed: Git common directory '$commonDir' for '$worktree' has no parent checkout directory."
	}
	$primary = Get-AgentCanonicalPath $primaryDir
	$primaryGit = Get-Item -LiteralPath (Join-Path $primary '.git') -Force -ErrorAction SilentlyContinue
	if ($null -eq $primaryGit -or -not $primaryGit.PSIsContainer -or [bool]($primaryGit.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
		throw "Linked-worktree Shared data check failed: resolved primary checkout '$primary' for worktree '$worktree' does not contain an ordinary '.git' directory."
	}

	$expectedTarget = Get-AgentCanonicalPath (Join-Path $primary $matchedSuffix)
	function Confirm-LinkedSharedDataDirectory {
		$item = Get-Item -LiteralPath $dataDir -Force -ErrorAction SilentlyContinue
		if ($null -eq $item -or -not $item.PSIsContainer -or $item.LinkType -cne 'SymbolicLink' -or [string]::IsNullOrWhiteSpace($item.LinkTarget)) {
			$state = if ($null -eq $item) {
				'missing'
			}
			else {
				$linkTypeText = if ([string]::IsNullOrWhiteSpace($item.LinkType)) { 'none' } else { $item.LinkType }
				"container=$($item.PSIsContainer), attributes=$($item.Attributes), linkType=$linkTypeText"
			}
			throw "Linked-worktree Shared data check failed (invalid-link): '$dataDir' must be a directory SymbolicLink (observed: $state). Remove or correct the link before rerunning /compile."
		}

		$resolvedTarget = Get-AgentCanonicalPath ([IO.Path]::GetFullPath($item.LinkTarget, $item.Parent.FullName))
		if (-not $resolvedTarget.Equals($expectedTarget, [StringComparison]::OrdinalIgnoreCase) -or -not [IO.Directory]::Exists($resolvedTarget)) {
			$existsText = if ([IO.Directory]::Exists($resolvedTarget)) { 'exists' } else { 'missing' }
			throw "Linked-worktree Shared data check failed (invalid-link): '$dataDir' targets '$resolvedTarget' ($existsText), expected existing primary directory '$expectedTarget'. Remove or correct the link before rerunning /compile."
		}
	}

	Confirm-LinkedSharedDataDirectory

	if ([string]::IsNullOrEmpty($ExpectedPublishIdentity)) {
		$status = Resolve-AgentSharedDataStatus $worktree $primary $project
		if ($status.Reason -ceq 'stamp-match') {
			Confirm-LinkedSharedDataDirectory
			return $status.PublishIdentity
		}
		switch -CaseSensitive ($status.Reason) {
			'stamp-stale' {
				$publishPath = Get-AgentSharedDataPublishPath $primary $project
				$currentIdentity = if ([string]::IsNullOrEmpty($status.CurrentPublishIdentity)) { '<missing>' } else { $status.CurrentPublishIdentity }
				throw "Linked-worktree Shared data check failed (stamp-stale): primary SharedDataStamp.txt publish identity '$($status.PublishIdentity)' does not match current publish identity '$currentIdentity' in '$publishPath'. Run /compile to rebuild with current data."
			}
			'inputs-differ' {
				$reportedPaths = @($status.DataInputChanges | Select-Object -First 5) -join ', '
				throw "Linked-worktree Shared data check failed (inputs-differ): $($status.DataInputChanges.Count) data input(s) differ from primary Shared data stamp engine commit $($status.Commit) and project repository commit $($status.ProjectCommit) ($reportedPaths). Run /compile to build with Local data."
			}
			default {
				$stampPath = Get-AgentSharedDataStampPath $primary $project
				$commitDetail = if ([string]::IsNullOrEmpty($status.Commit)) { '' } else { " (engine commit '$($status.Commit)', project repository commit '$($status.ProjectCommit)')" }
				throw "Linked-worktree Shared data check failed ($($status.Reason)): primary Shared data stamp '$stampPath'$commitDetail is not usable in '$worktree'. Run /compile to refresh Shared data or build Local data."
			}
		}
	}

	$stamp = Invoke-AgentBootstrapLock -PrimaryCheckout $primary -Action { return Get-AgentSharedDataStamp $primary $project }
	Confirm-LinkedSharedDataDirectory
	if ($stamp.StampPresent -and $stamp.PublishIdentity -ceq $ExpectedPublishIdentity -and $stamp.CurrentPublishIdentity -ceq $ExpectedPublishIdentity) {
		return
	}
	$stampIdentity = if ($stamp.StampPresent -and -not [string]::IsNullOrEmpty($stamp.PublishIdentity)) { $stamp.PublishIdentity } else { '<missing>' }
	$currentIdentity = if ([string]::IsNullOrEmpty($stamp.CurrentPublishIdentity)) { '<missing>' } else { $stamp.CurrentPublishIdentity }
	$stampPath = Get-AgentSharedDataStampPath $primary $project
	$publishPath = Get-AgentSharedDataPublishPath $primary $project
	throw "Linked-worktree Shared data check failed (publish-changed): primary Shared data changed during compilation; expected publish identity '$ExpectedPublishIdentity', observed stamp '$stampIdentity' in '$stampPath' and current '$currentIdentity' in '$publishPath'. Run /compile to rebuild cleanly."
}

function Get-AgentWorktreeCliRepositoryIdentity([string] $GitCommonDir) {
	$common = Get-AgentCanonicalPath $GitCommonDir
	$sha256 = [Security.Cryptography.SHA256]::Create()
	try { $sha = $sha256.ComputeHash([Text.Encoding]::UTF8.GetBytes($common.ToUpperInvariant())) } finally { $sha256.Dispose() }
	$hash = [BitConverter]::ToString($sha).Replace('-', '').ToLowerInvariant()
	$sid = [Security.Principal.WindowsIdentity]::GetCurrent().User.Value.Replace('-', '_')
	$directory = Join-Path $env:LOCALAPPDATA 'BrokenEngineLocks'
	return [pscustomobject]@{
		Repository = $common
		LedgerPath = Join-Path $directory "worktreecli-sessions-$hash.json"
		MutexName = "Global\BrokenEngine_WorktreeCli_${sid}_$hash"
	}
}

# Runs Action while holding the repository's PC-global mutex Name (Global\ + SID + repo hash + _Name).
function Invoke-AgentRepositoryLock([string] $PrimaryCheckout, [string] $Name, [scriptblock] $Action, [int] $WaitSeconds = 500) {
	$lockMutexName = "$((Get-AgentWorktreeCliRepositoryIdentity (Join-Path $PrimaryCheckout '.git')).MutexName)_$Name"
	$lockMutex = [Threading.Mutex]::new($false, $lockMutexName)
	$lockHeld = $false
	try {
		$lockDeadline = [DateTime]::UtcNow.AddSeconds($WaitSeconds)
		$lockMilliseconds = [Math]::Max(0, [Math]::Min([int]::MaxValue, [Math]::Ceiling(($lockDeadline - [DateTime]::UtcNow).TotalMilliseconds)))
		try { $lockHeld = $lockMutex.WaitOne([int]$lockMilliseconds) } catch [Threading.AbandonedMutexException] { $lockHeld = $true }
		if (-not $lockHeld) {
			throw [TimeoutException]::new("Timed out after $WaitSeconds seconds waiting for the $Name mutex. If another live worktree session is holding it, wrap up active worktree sessions and retry.")
		}
		return & $Action
	}
	finally {
		if ($lockHeld) { $lockMutex.ReleaseMutex() }
		$lockMutex.Dispose()
	}
}

# Serializes primary AgentTools/Shared-data refreshes and primary SharedDataStamp.txt reads/writes.
function Invoke-AgentBootstrapLock([string] $PrimaryCheckout, [scriptblock] $Action, [int] $WaitSeconds = 500) {
	return Invoke-AgentRepositoryLock $PrimaryCheckout 'AgentToolsBootstrap' $Action $WaitSeconds
}

# The Shared data record sits under the gitignored per-worktree game Output.
function Get-AgentSharedDataRecordPath([string] $Root, [string] $Project, [string] $Target, [string] $Configuration) {
	return Join-Path $Root "Projects\$Project\Platforms\VisualStudio2026\Output\SharedDataRecord.$Target.$Configuration.txt"
}

# A record written before the format marker existed starts with a listing line instead, so it reads as missing.
$SharedDataRecordFormat = 'broken-engine-shared-data-record/v2'

function Write-AgentSharedDataRecord([string] $Path, [string] $GameDataDirectory, [string[]] $Listing) {
	[IO.File]::WriteAllLines($Path, [string[]]@($SharedDataRecordFormat, $GameDataDirectory) + $Listing)
}

# The record's GameDataDirectory and Listing, or nothing when the record is missing or not in the current format.
function Get-AgentSharedDataRecord([string] $Root, [string] $Project, [string] $Target, [string] $Configuration) {
	$recordPath = Get-AgentSharedDataRecordPath $Root $Project $Target $Configuration
	if (-not [IO.File]::Exists($recordPath)) { return }
	[string[]] $lines = [IO.File]::ReadAllLines($recordPath)
	if ($lines.Count -lt 2 -or $lines[0] -cne $SharedDataRecordFormat) { return }
	return [pscustomobject] @{ GameDataDirectory = $lines[1]; Listing = [string[]]@($lines | Select-Object -Skip 2) }
}

# One line per file at any depth, hidden included: relative path, size, and last-write time in UTC ticks, tab-separated
# and sorted ordinally. DataPacker publishes every data file by temp-file rename, so each publish moves the time. Only
# directory metadata is read, so no file is opened and DataPacker's publish probe never meets a handle held here.
function Get-AgentDataListing([string] $Directory) {
	if (-not [IO.Directory]::Exists($Directory)) { return }
	$directoryInfo = [IO.DirectoryInfo]::new($Directory)
	$options = [IO.EnumerationOptions]::new()
	$options.RecurseSubdirectories = $true
	$options.AttributesToSkip = [IO.FileAttributes]::None
	[string[]] $lines = @(foreach ($file in $directoryInfo.EnumerateFiles('*', $options)) {
		"$([IO.Path]::GetRelativePath($directoryInfo.FullName, $file.FullName))`t$($file.Length)`t$($file.LastWriteTimeUtc.Ticks)"
	})
	[Array]::Sort($lines, [StringComparer]::Ordinal)
	return $lines
}

# The one Shared data comparison the harness claim and launch scripts run, against the listing in the Target and
# Configuration record. Nothing when the data directory is under the worktree root (Local output, or a derived copy under
# Temp, which the worktree owns) or the record's listing equals the current listing; otherwise a Code and Message result.
function Compare-AgentSharedDataRecord([string] $Root, [string] $DataDirectory, [string] $Project, [string] $Target, [string] $Configuration) {
	if ((Get-AgentCanonicalPath $DataDirectory).StartsWith((Get-AgentCanonicalPath $Root) + '\', [StringComparison]::OrdinalIgnoreCase)) { return }
	$dataRecord = Get-AgentSharedDataRecord $Root $Project $Target $Configuration
	if ($null -eq $dataRecord) {
		return [pscustomobject] @{
			Code = 'shared-data.record-missing'
			Message = "No current-format data record exists for $Target $Configuration; /compile of $Target $Configuration writes it."
		}
	}
	$record = [Collections.Generic.HashSet[string]]::new($dataRecord.Listing, [StringComparer]::Ordinal)
	$listing = [Collections.Generic.HashSet[string]]::new([string[]]@(Get-AgentDataListing $DataDirectory), [StringComparer]::Ordinal)
	[string[]] $differing = @(@($record | Where-Object { -not $listing.Contains($_) }) + @($listing | Where-Object { -not $record.Contains($_) }))
	if ($differing.Count -eq 0) { return }
	[Array]::Sort($differing, [StringComparer]::Ordinal)
	return [pscustomobject] @{
		Code = 'shared-data.changed'
		Message = ("The Shared data differs from this worktree's $Target $Configuration record: $($differing.Count) line(s) are in only one " +
			"of the record and the listing, first '$(($differing[0] -split "`t", 2)[0])'. The record is stale; /compile of $Target $Configuration rewrites it.")
	}
}

# The ModelViewer Build\ResolvedData.props under Root, which Visual Studio imports so it builds with the same resolved data
# properties as the last /compile of ModelViewer. A Shared build saves the publish identity its
# stamp vouched for, which the project's precompile target requires to equal the current one; Local saves it empty.
function Write-AgentModelViewerResolvedData([string] $Root, [string] $DataBuildMode, [string] $RunDataPacker, [string] $GameDataDirectory, [string] $GeneratedDataIncludeRoot, [string] $SharedDataPublishIdentity) {
	$viewerBuildDirectory = Join-Path $Root 'Projects\ModelViewer\Platforms\VisualStudio2026\Build'
	[void] [IO.Directory]::CreateDirectory($viewerBuildDirectory)
	$escapedDataDirectory = [Security.SecurityElement]::Escape($GameDataDirectory)
	$escapedIncludeRoot = [Security.SecurityElement]::Escape($GeneratedDataIncludeRoot)
	$escapedPublishIdentity = if ($DataBuildMode -ceq 'Shared') { [Security.SecurityElement]::Escape($SharedDataPublishIdentity) } else { '' }
	$resolvedProperties = @"
<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <PropertyGroup>
    <DataBuildMode>$DataBuildMode</DataBuildMode>
    <RunDataPacker>$RunDataPacker</RunDataPacker>
    <GameDataDirectory>$escapedDataDirectory</GameDataDirectory>
    <GeneratedDataIncludeRoot>$escapedIncludeRoot</GeneratedDataIncludeRoot>
    <SharedDataPublishIdentity>$escapedPublishIdentity</SharedDataPublishIdentity>
  </PropertyGroup>
</Project>
"@
	[IO.File]::WriteAllText((Join-Path $viewerBuildDirectory 'ResolvedData.props'), $resolvedProperties)
}

# The harness launch configuration for a game data directory: the project its
# Projects\<Name>\Platforms\VisualStudio2026\Output\Data suffix names, and the Output directory and executables the
# project hub's machine-readable launch configuration assigns, so the executables can never belong to a different game
# than the data. Only those three assignments are read, and the hub's hardcoded Debug suffix becomes the requested
# configuration's suffix: none for Release, whose TargetName is the bare project name. Failure is null on success,
# otherwise 'project-underivable' or 'launch-doc-unreadable' with its Message, which the caller maps to its own code.
function Get-AgentHarnessLaunchConfiguration([string] $Root, [string] $DataDirectory, [string] $Configuration) {
	$launch = [pscustomobject] @{
		Failure = $null; Message = $null; Project = $null; OutputRelative = $null; OutputDirectory = $null
		ServerExe = $null; ClientExe = $null
	}
	$segments = (Get-AgentCanonicalPath $DataDirectory).Split('\')
	if ($segments.Count -lt 6 -or $segments[-6] -cne 'Projects' -or $segments[-4] -cne 'Platforms' -or
		$segments[-3] -cne 'VisualStudio2026' -or $segments[-2] -cne 'Output' -or $segments[-1] -cne 'Data') {
		$launch.Failure = 'project-underivable'
		$launch.Message = "GameDataDirectory '$(Get-AgentCanonicalPath $DataDirectory)' does not end in " +
			'Projects\<Name>\Platforms\VisualStudio2026\Output\Data, so its game project cannot be derived.'
		return $launch
	}
	$launch.Project = $segments[-5]
	$harnessDocument = Join-Path $Root "Projects\$($launch.Project)\Documents\AgentHarness.md"
	$launchText = ''
	if (Test-Path -LiteralPath $harnessDocument -PathType Leaf) {
		# A read failure leaves the text empty so it reports the same unreadable-doc failure as a parse failure.
		$launchText = [string](Get-Content -LiteralPath $harnessDocument -Raw -ErrorAction SilentlyContinue)
	}
	$outputMatch = [regex]::Match($launchText, '(?m)^\s*\$Output\s*=\s*Join-Path \$ROOT ''([^'']+)''\s*$')
	$serverMatch = [regex]::Match($launchText, '(?m)^\s*\$ServerExe\s*=\s*Join-Path \$Output ''([^'']+)''\s*$')
	$clientMatch = [regex]::Match($launchText, '(?m)^\s*\$ClientExe\s*=\s*Join-Path \$Output ''([^'']+)''\s*$')
	if (-not $outputMatch.Success -or -not $serverMatch.Success -or -not $clientMatch.Success) {
		$launch.Failure = 'launch-doc-unreadable'
		$launch.Message = "Output, ServerExe, and ClientExe could not be read from '$harnessDocument'."
		return $launch
	}
	$launch.OutputRelative = $outputMatch.Groups[1].Value
	$launch.OutputDirectory = Join-Path $Root $launch.OutputRelative
	$suffix = if ($Configuration -ieq 'Release') { '' } else { ".$Configuration" }
	$launch.ServerExe = [regex]::Replace($serverMatch.Groups[1].Value, '\.Debug\.exe$', "$suffix.exe")
	$launch.ClientExe = [regex]::Replace($clientMatch.Groups[1].Value, '\.Debug\.exe$', "$suffix.exe")
	return $launch
}

# The Documents/Plans/AGENTS.md `## Plan files` layout violations in the index and working tree, as {rule, path} rows
# sorted ordinally. The index stands for presence, so a staged Plan and its staged support files count as present.
# Every path deeper than <Area>/<Name>.md lies in the support folder <Area>/<Name>/, a nested Plan included. With
# -Folder (a support-folder path), only the support-markdown and support-uncommitted rules apply, over that folder.
# Each session private project clone's Documents/Plans is checked under the same rules, its rows and a -Folder under it
# carrying the Projects/<Name>/ prefix.
function Get-AgentPlansLayoutViolation([string] $RepositoryRoot, [string] $Folder) {
	$root = [IO.Path]::GetFullPath($RepositoryRoot, (Get-Location).ProviderPath)
	$privateRepos = @(Get-AgentPrivateProjectRepositories $root)
	# Each tree is (repository, prefix, folder below that repository's root or empty).
	$trees = [Collections.Generic.List[object[]]]::new()
	$matchedPrivate = $null
	if ($Folder) {
		foreach ($repo in $privateRepos) {
			if ($Folder.StartsWith($repo.Prefix, [StringComparison]::Ordinal)) {
				$matchedPrivate = $repo
				break
			}
		}
	}
	if ($null -ne $matchedPrivate) {
		$trees.Add(@($matchedPrivate.Root, $matchedPrivate.Prefix, $Folder.Substring($matchedPrivate.Prefix.Length)))
	} elseif (-not $Folder -or -not $Folder.StartsWith('Projects/', [StringComparison]::Ordinal)) {
		$trees.Add(@($root, '', $Folder))
		if (-not $Folder) {
			foreach ($repo in $privateRepos) { $trees.Add(@($repo.Root, $repo.Prefix, '')) }
		}
	}

	$keys = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	foreach ($tree in $trees) {
		$repository, $prefix, $treeFolder = $tree
		$scope = if ($treeFolder) { ':(literal)' + $treeFolder + '/' } else { 'Documents/Plans' }
		$listing = Invoke-AgentProcess 'git' @('-C', $repository, 'ls-files', '-z', '--', $scope) $repository
		if ($listing.ExitCode -ne 0) { throw "git ls-files failed for '$prefix$scope': $($listing.Stderr.Trim())" }
		$status = Invoke-AgentProcess 'git' @('-C', $repository, 'status', '--porcelain=v1', '-z', '--untracked-files=all', '--ignored=matching', '--', $scope) $repository
		if ($status.ExitCode -ne 0) { throw "git status failed for '$prefix$scope': $($status.Stderr.Trim())" }

		$indexed = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		foreach ($path in ($listing.Stdout -split "`0")) { if ($path.Length -ne 0) { [void] $indexed.Add($path) } }
		$paths = [Collections.Generic.HashSet[string]]::new($indexed, [StringComparer]::Ordinal)
		$uncommitted = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		$fields = @($status.Stdout -split "`0")
		for ($index = 0; $index -lt $fields.Count; $index++) {
			$record = $fields[$index]
			if ($record.Length -lt 4) { continue }
			$state = $record.Substring(0, 2)
			$path = $record.Substring(3)
			[void] $paths.Add($path)
			if ($state -ceq '??' -or $state -ceq '!!' -or $state[1] -ne ' ') { [void] $uncommitted.Add($path) }
			# A rename or copy record carries one extra field, its original path.
			if ($state.Contains('R') -or $state.Contains('C')) { $index++ }
		}

		foreach ($path in $paths) {
			$segments = $path.Substring('Documents/Plans/'.Length).Split('/')
			if ($segments.Count -eq 1) {
				if (-not $Folder -and $segments[0] -cne 'AGENTS.md') { [void] $keys.Add("$prefix$path`0root-file") }
				continue
			}
			if ($segments.Count -eq 2) {
				if (-not $Folder -and -not $segments[1].EndsWith('.md', [StringComparison]::Ordinal)) { [void] $keys.Add("$prefix$path`0area-file") }
				continue
			}
			$supportFolder = "Documents/Plans/$($segments[0])/$($segments[1])"
			if ($path.EndsWith('.md', [StringComparison]::Ordinal)) { [void] $keys.Add("$prefix$path`0support-markdown") }
			if ($uncommitted.Contains($path)) { [void] $keys.Add("$prefix$path`0support-uncommitted") }
			if (-not $Folder -and -not $indexed.Contains("$supportFolder.md")) { [void] $keys.Add("$prefix$supportFolder`0support-orphan") }
		}
	}
	# NUL sorts below every path character, so sorting the keys orders the rows by path, then rule.
	[string[]] $sorted = @($keys)
	[Array]::Sort($sorted, [StringComparer]::Ordinal)
	return @($sorted | ForEach-Object { $parts = $_.Split("`0"); [pscustomobject] @{ rule = $parts[1]; path = $parts[0] } })
}

# The tracked live Plans under RepositoryRoot's Documents/Plans and each private project's Documents/Plans, as
# repository-relative '/'-separated paths (private ones carrying the Projects/<Name>/ prefix), skipping non-.md,
# AGENTS.md, and worktree-deleted files, in engine-then-private-projects (ordinal by project name) git ls-files order.
function Get-AgentLivePlanPaths([string] $RepositoryRoot) {
	$root = [IO.Path]::GetFullPath($RepositoryRoot, (Get-Location).ProviderPath)
	$listing = Invoke-AgentProcess 'git' @('-C', $root, 'ls-files', '-z', '--', 'Documents/Plans') $root
	if ($listing.ExitCode -ne 0) { throw "git ls-files failed for 'Documents/Plans': $($listing.Stderr.Trim())" }
	$listedPaths = @($listing.Stdout -split "`0")
	foreach ($repo in @(Get-AgentPrivateProjectRepositories $root)) {
		$repoListing = Invoke-AgentProcess 'git' @('-C', $repo.Root, 'ls-files', '-z', '--', 'Documents/Plans') $repo.Root
		if ($repoListing.ExitCode -ne 0) { throw "git ls-files failed for '$($repo.Prefix)Documents/Plans': $($repoListing.Stderr.Trim())" }
		$listedPaths += @(($repoListing.Stdout -split "`0") | Where-Object { $_.Length -ne 0 } | ForEach-Object { "$($repo.Prefix)$_" })
	}

	# A Plan deleted in the worktree is still listed until the deletion is staged.
	return [string[]]@($listedPaths | Where-Object {
		$_.EndsWith('.md', [StringComparison]::Ordinal) -and [IO.Path]::GetFileName($_) -cne 'AGENTS.md' -and
			(Test-Path -LiteralPath (Join-Path $root $_) -PathType Leaf)
	})
}

function ConvertTo-AgentCandidatePath([string] $Value) {
	return [regex]::Replace($Value.Trim().Replace('\', '/'), ':\d+(?:-\d+)?(?:,\s*\d+(?:-\d+)?)*$', '')
}

# The normalized backticked spans without whitespace inside the text's `## Critical files` and `## In scope` sections.
function Get-AgentPlanSectionPaths([string] $Text) {
	$paths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	$sections = [regex]::Matches($Text.Replace("`r`n", "`n"), '(?ms)^## (?:Critical files|In scope)[ \t]*\n(?<body>.*?)(?=^## |\z)')
	foreach ($section in $sections) {
		foreach ($span in [regex]::Matches($section.Groups['body'].Value, '`([^`]+)`')) {
			$value = $span.Groups[1].Value
			if ($value -match '\s') { continue }
			$normalized = ConvertTo-AgentCandidatePath $value
			if ($normalized.Length -ne 0) { [void] $paths.Add($normalized) }
		}
	}
	return , $paths
}

# Get-AgentLivePlanPaths Plans other than Plan itself that name Plan's file name after line 1, in that listing's order
# and ascending 1-based line order. Does not require Plan to exist on disk.
function Find-AgentLivePlanCitations([string] $RepositoryRoot, [string] $Plan) {
	$root = [IO.Path]::GetFullPath($RepositoryRoot, (Get-Location).ProviderPath)
	$normalizedPlan = $Plan.Trim().Replace('\', '/')
	$fileName = [IO.Path]::GetFileName($normalizedPlan)
	if ([string]::IsNullOrWhiteSpace($fileName)) { throw "Plan path '$Plan' must include a non-empty file name." }

	$citation = [regex]::new('(?<![A-Za-z0-9])' + [regex]::Escape($fileName))
	$items = [Collections.Generic.List[object]]::new()
	foreach ($path in @(Get-AgentLivePlanPaths $root)) {
		if ($path -ceq $normalizedPlan) { continue }
		$lines = [IO.File]::ReadAllLines((Join-Path $root $path))
		for ($index = 1; $index -lt $lines.Count; $index++) {
			if ($citation.IsMatch($lines[$index])) {
				$items.Add([pscustomobject] @{ path = $path; line = $index + 1 })
			}
		}
	}

	return [pscustomobject] @{
		plan = $normalizedPlan
		fileName = $fileName
		totalCount = $items.Count
		items = [object[]]@($items)
	}
}

# The C++ token pattern with named groups comment, literal (delimiter for a raw string), space, and code.
# Literals remain opaque tokens; comments are trivia. Numbers consume digit separators before the
# character-literal alternative can mistake an apostrophe for an opening quote.
function Get-AgentCppTokenPattern() {
	return '(?<comment>//(?:[^\n]*\\\n)*[^\n]*|/\*[\s\S]*?(?:\*/|\z))|(?<literal>(?:u8|u|U|L)?R"(?<delimiter>[^\s()\\]{0,16})\([\s\S]*?\)\k<delimiter>"|\b[0-9][\w''.]*|"(?:\\[\s\S]|[^"\\])*"|''(?:\\[\s\S]|[^''\\])*'')|(?<space>\s+)|(?<code>.)'
}

# Parses a strict subset of TOML v1.0.0: blank/comment lines and top-level single-line bare-key
# basic-string assignments, returning an ordinal dictionary of { Raw, Value } objects. Fails closed
# (returns an empty dictionary) on any lone CR, duplicate key, disallowed control character, invalid
# escape or Unicode scalar, or line outside that subset.
function ConvertFrom-AgentTomlBasicStrings([string] $Text) {
	$fields = [Collections.Generic.Dictionary[string, object]]::new([StringComparer]::Ordinal)
	if ($null -eq $Text -or $Text -cmatch "`r(?!`n)") { return ,$fields }
	$blankOrCommentPattern = '^[ \t]*(?:#[^\x00-\x08\x0A-\x1F\x7F]*)?\z'
	$stringPattern = '^[ \t]*(?<key>[A-Za-z0-9_-]+)[ \t]*=[ \t]*(?<raw>"(?<inner>(?:\\(?:["\\bfnrt]|u[0-9A-Fa-f]{4}|U[0-9A-Fa-f]{8})|[^"\\\x00-\x08\x0A-\x1F\x7F])*)")[ \t]*(?:#[^\x00-\x08\x0A-\x1F\x7F]*)?\z'
	foreach ($line in ($Text -split "`r?`n")) {
		if ([regex]::IsMatch($line, $blankOrCommentPattern)) { continue }
		$match = [regex]::Match($line, $stringPattern)
		if (-not $match.Success) {
			$fields.Clear()
			return ,$fields
		}
		$key = $match.Groups['key'].Value
		if ($fields.ContainsKey($key)) {
			$fields.Clear()
			return ,$fields
		}
		$inner = $match.Groups['inner'].Value
		$builder = [Text.StringBuilder]::new($inner.Length)
		for ($i = 0; $i -lt $inner.Length; $i++) {
			$ch = $inner[$i]
			if ($ch -ne '\') {
				[void] $builder.Append($ch)
				continue
			}
			$i++
			switch -CaseSensitive ([string] $inner[$i]) {
				'"' { [void] $builder.Append('"') }
				'\' { [void] $builder.Append('\') }
				'b' { [void] $builder.Append("`b") }
				'f' { [void] $builder.Append("`f") }
				'n' { [void] $builder.Append("`n") }
				'r' { [void] $builder.Append("`r") }
				't' { [void] $builder.Append("`t") }
				'u' {
					$codePoint = [Convert]::ToUInt32($inner.Substring($i + 1, 4), 16)
					if ($codePoint -ge 0xD800u -and $codePoint -le 0xDFFFu) {
						$fields.Clear()
						return ,$fields
					}
					[void] $builder.Append([char]::ConvertFromUtf32([int] $codePoint))
					$i += 4
				}
				'U' {
					$codePoint = [Convert]::ToUInt32($inner.Substring($i + 1, 8), 16)
					if ($codePoint -gt 0x10FFFFu -or ($codePoint -ge 0xD800u -and $codePoint -le 0xDFFFu)) {
						$fields.Clear()
						return ,$fields
					}
					[void] $builder.Append([char]::ConvertFromUtf32([int] $codePoint))
					$i += 8
				}
			}
		}
		$fields[$key] = [pscustomobject] @{
			Raw = $match.Groups['raw'].Value
			Value = $builder.ToString()
		}
	}
	return ,$fields
}

# Builds the shared headless codex exec argument list for ProcessStartInfo.ArgumentList and
# native PowerShell splatting.
# --disable hooks prevents .codex/config.toml SessionStart hooks from injecting main-session
# workflow context into headless runs if hook trust is persisted.
# -c 'windows.sandbox="unelevated"' prevents headless runs from inheriting a user's elevated
# Windows sandbox, which leaks lsass.exe handles and stalls parallel reads. Unelevated mode
# (RestrictedToken) omits Windows Firewall/WFP outbound rules; it relies on default proxy
# environment variables when unset and ssh/scp stubs only when effective network access is
# restricted, and skips those controls when workspace-write inherits
# sandbox_workspace_write.network_access=true.
function Get-AgentCodexExecArguments(
	[ValidateSet('read-only', 'workspace-write')][string] $Sandbox,
	[string] $Worktree,
	[string] $Model,
	[string] $Effort,
	[string] $OutFile,
	[string] $ServiceTier = '',
	[string[]] $ConfigOverrides = @()
) {
	$arguments = @(
		'-a', 'never',
		'exec',
		'--sandbox', $Sandbox,
		'-C', $Worktree,
		'-m', $Model,
		'-c', "model_reasoning_effort=`"$Effort`""
	)
	if ($ServiceTier) {
		$arguments += @('-c', "service_tier=`"$ServiceTier`"")
	}
	$arguments += @(
		'-c', 'windows.sandbox="unelevated"'
	)
	foreach ($override in $ConfigOverrides) {
		$arguments += @('-c', $override)
	}
	$arguments += @(
		'--disable', 'hooks',
		'--ephemeral',
		'-o', $OutFile,
		'-'
	)
	return [string[]] $arguments
}

# True when the '/'-separated repository-relative Path triggers Invoke-StaticChecks.ps1's
# worktreecli-self-test row: Tools/WorktreeCli/, Tools/ToolCommon/, or Common/ProcessPriority.h.
function Test-AgentWorktreeCliSelfTestTriggerPath([string] $Path) {
	if ([string]::IsNullOrEmpty($Path)) { return $false }
	return $Path.StartsWith('Tools/WorktreeCli/', [StringComparison]::OrdinalIgnoreCase) -or
		$Path.StartsWith('Tools/ToolCommon/', [StringComparison]::OrdinalIgnoreCase) -or
		$Path.Equals('Common/ProcessPriority.h', [StringComparison]::OrdinalIgnoreCase)
}

function Get-AgentProcessStartUtc([int] $ProcessId) {
	$startTime = $null
	$failure = 'its start time read as null'
	try { $startTime = [Diagnostics.Process]::GetProcessById($ProcessId).StartTime }
	catch [ArgumentException] { return $null }
	catch { $failure = $_.Exception.Message }
	if ($null -ne $startTime) { return $startTime.ToUniversalTime().ToString('O') }
	# A process that exits before StartTime opens its handle reads as null or throws, like a failed query;
	# only a recheck that finds the PID gone tells the two apart.
	if ($null -eq (Get-Process -Id $ProcessId -ErrorAction SilentlyContinue)) { return $null }
	throw "Unable to verify process $ProcessId liveness: $failure"
}

# The parent of a Git Bash process whose Windows parent has exited, or $null. When Git Bash starts one of its own
# programs, a copy of the shell starts it and exits, so Windows records a parent that is gone; Git Bash's process
# table (ps) still names the shell. The table lists a process that waits for a Windows program under that program's
# PID, so Child, the process below, is looked up too. A parent that started later than the process is a reused PID.
# A failed ps throws, because no answer must not read as no parent.
function Get-AgentGitBashParent($Process, $Child) {
	$folder = Split-Path (Invoke-AgentGit 'var', 'GIT_SHELL_PATH')
	if ([IO.Path]::GetDirectoryName($Process.Path) -ine $folder) { return $null }
	$run = Invoke-AgentProcess (Join-Path $folder 'ps.exe') @('-a') $folder
	if ($run.ExitCode -ne 0) { throw "Git Bash ps failed with exit $($run.ExitCode): $($run.Stderr.Trim())" }
	$parentIds = @{}
	$windowsIds = @{}
	foreach ($line in $run.Stdout -split "`n") {
		if ($line -cnotmatch '^.\s*(\d+)\s+(\d+)\s+\d+\s+(\d+)\s') { continue }
		$parentIds[$Matches[3]] = $Matches[2]
		$windowsIds[$Matches[1]] = $Matches[3]
	}
	$parentId = $parentIds["$($Process.Id)"] ?? $parentIds["$($Child.Id)"]
	if ($null -eq $parentId -or -not $windowsIds.ContainsKey($parentId)) { return $null }
	$parent = Get-Process -Id $windowsIds[$parentId] -ErrorAction SilentlyContinue
	if ($null -eq $parent -or $parent.StartTime -gt $Process.StartTime) { return $null }
	return $parent
}

# "<pid>|<start>" of the nearest agent CLI process above a process, or $null when none is found. PowerShell
# returns no Parent for an exited parent or a reused PID, so there the walk goes on only through Git Bash's table.
function Get-AgentCliAncestor([int] $ProcessId, [string[]] $ClientNames) {
	$child = Get-Process -Id $ProcessId -ErrorAction SilentlyContinue
	$ancestor = if ($null -ne $child) { $child.Parent } else { $null }
	while ($null -ne $ancestor -and $ClientNames -notcontains $ancestor.ProcessName) {
		$parent = $ancestor.Parent ?? (Get-AgentGitBashParent $ancestor $child)
		$child = $ancestor
		$ancestor = $parent
	}
	if ($null -eq $ancestor) { return $null }
	$startUtc = Get-AgentProcessStartUtc $ancestor.Id
	if ($null -eq $startUtc) { return $null }
	return "$($ancestor.Id)|$startUtc"
}

function Test-AgentClaimProcessLive($Claim) {
	$actual = Get-AgentProcessStartUtc ([int]$Claim.pid)
	if ($null -eq $actual) { return $false }
	return $actual -eq $Claim.processStartUtc
}

# A harness lock record's session is the claimant's -Session label, followed by |<pid>|<start> of its holder: the
# launch program for a normal launch, otherwise the agent CLI process found above the claim script when there was one.
function Split-AgentHarnessSession([string] $Session) {
	if ($Session -cmatch '^(.*)\|(\d+)\|([^|]+)$') {
		return [pscustomobject]@{ label = $Matches[1]; pid = $Matches[2]; processStartUtc = $Matches[3] }
	}
	return [pscustomobject]@{ label = $Session; pid = $null; processStartUtc = $null }
}

# Splits a Windows command line into unquoted tokens with each token's end offset in CommandLine.
function Split-AgentCommandLineTokens([string] $CommandLine) {
	$tokens = [Collections.Generic.List[object]]::new()
	$len = $CommandLine.Length
	$i = 0
	while ($i -lt $len) {
		while ($i -lt $len -and [char]::IsWhiteSpace($CommandLine[$i])) { $i++ }
		if ($i -ge $len) { break }
		$sb = [Text.StringBuilder]::new()
		while ($i -lt $len -and -not [char]::IsWhiteSpace($CommandLine[$i])) {
			$ch = $CommandLine[$i]
			if ($ch -eq '"' -or $ch -eq '''') {
				$quote = $ch
				$i++
				while ($i -lt $len) {
					if ($CommandLine[$i] -eq $quote) {
						if (($i + 1) -lt $len -and $CommandLine[$i + 1] -eq $quote) {
							[void]$sb.Append($quote)
							$i += 2
						}
						else { $i++; break }
					}
					else { [void]$sb.Append($CommandLine[$i]); $i++ }
				}
			}
			else { [void]$sb.Append($ch); $i++ }
		}
		$tokens.Add([pscustomobject]@{ Value = $sb.ToString(); EndIndex = $i })
	}
	return $tokens
}

# Scripts with one of the given file names (pwsh/powershell -File ...<name>) running for a worktree, read
# from their command lines. Label is empty without -Session. The caller and its ancestors are left out.
function Get-AgentHarnessScriptProcesses([string] $RepositoryRoot, [string[]] $ScriptNames) {
	$root = Get-AgentCanonicalPath $RepositoryRoot
	$callers = @()
	for ($process = Get-Process -Id $PID; $null -ne $process; $process = $process.Parent) { $callers += $process.Id }
	$value = '\s+(?:"(?<dq>[^"]*)"|''(?<sq>(?:[^'']|'''')*)''|(?<bare>\S+))'
	$nameFilter = ($ScriptNames | ForEach-Object { "CommandLine LIKE '%$_%'" }) -join ' OR '
	$namePattern = "(?i)(?:^|[\\/])(?:$(($ScriptNames | ForEach-Object { [regex]::Escape($_) }) -join '|'))$"
	$scripts = @()
	foreach ($candidate in @(Get-CimInstance Win32_Process -Filter "(Name = 'pwsh.exe' OR Name = 'powershell.exe') AND ($nameFilter)")) {
		if ($callers -contains [int]$candidate.ProcessId) { continue }
		$cmdLine = [string]$candidate.CommandLine
		$tokens = Split-AgentCommandLineTokens $cmdLine
		$tail = $null
		for ($t = 1; $t -lt $tokens.Count; $t++) {
			$tok = $tokens[$t].Value
			if (-not $tok.StartsWith('-', [StringComparison]::Ordinal) -or $tok.StartsWith('--', [StringComparison]::Ordinal)) { break }
			$colon = $tok.IndexOf(':')
			$hasInlineValue = $colon -ge 0
			$switchName = if ($hasInlineValue) { $tok.Substring(1, $colon - 1) } else { $tok.Substring(1) }
			$switchName = $switchName.ToLowerInvariant()
			if ($switchName -cmatch '^f(?:i(?:le?)?)?$') {
				if ($hasInlineValue) {
					$scriptPath = $tok.Substring($colon + 1)
					$scriptEnd = $tokens[$t].EndIndex
				}
				elseif (($t + 1) -lt $tokens.Count) {
					$scriptPath = $tokens[$t + 1].Value
					$scriptEnd = $tokens[$t + 1].EndIndex
				}
				else { break }
				if ([regex]::IsMatch($scriptPath, $namePattern)) {
					$tail = $cmdLine.Substring($scriptEnd)
				}
				break
			}
			if ($switchName.Length -gt 0 -and (
				'command'.StartsWith($switchName, [StringComparison]::Ordinal) -or
				'commandwithargs'.StartsWith($switchName, [StringComparison]::Ordinal) -or
				$switchName -ceq 'cwa' -or
				'encodedcommand'.StartsWith($switchName, [StringComparison]::Ordinal) -or
				$switchName -ceq 'ec')) {
				break
			}
			if (-not $hasInlineValue -and
				$switchName -cmatch '^(?:ep|ex[a-z]*|w|wi[a-z]*|wd|wo[a-z]*|cf|conf[a-z]*|cu[a-z]*|se[a-z]*|if|inp[a-z]*|o|of|ou[a-z]*|ps[a-z]*|v[a-z]*)$') {
				$t++
			}
		}
		if ($null -eq $tail) { continue }
		$rootMatch = [regex]::Match($tail, "(?i)(?:^|\s)-RepositoryRoot$value")
		$sessionMatch = [regex]::Match($tail, "(?i)(?:^|\s)-Session$value")
		if (-not $rootMatch.Success) { continue }
		$scriptRoot = if ($rootMatch.Groups['sq'].Success) { $rootMatch.Groups['sq'].Value -replace "''", "'" }
			elseif ($rootMatch.Groups['dq'].Success) { $rootMatch.Groups['dq'].Value }
			else { $rootMatch.Groups['bare'].Value }
		$scriptSession = if ($sessionMatch.Groups['sq'].Success) { $sessionMatch.Groups['sq'].Value -replace "''", "'" }
			elseif ($sessionMatch.Groups['dq'].Success) { $sessionMatch.Groups['dq'].Value }
			else { $sessionMatch.Groups['bare'].Value }
		if (-not [IO.Path]::IsPathFullyQualified($scriptRoot) -or
			-not [string]::Equals((Get-AgentCanonicalPath $scriptRoot), $root, [StringComparison]::OrdinalIgnoreCase)) { continue }
		$startTimeUtc = if ($candidate.CreationDate -is [datetime]) { $candidate.CreationDate.ToUniversalTime() } else { $null }
		$scripts += [pscustomobject]@{
			ProcessId = [int]$candidate.ProcessId
			Label = (Split-AgentHarnessSession $scriptSession).label
			StartTimeUtc = $startTimeUtc
		}
	}
	return $scripts
}

# Stops orphaned Invoke-HarnessClaim.ps1 and Invoke-HarnessLaunch.ps1 processes for RepositoryRoot
# (excluding normal-launch and scripts under another live agent CLI), verifying each handle-held process
# StartTime before Kill(). Codex can leave a script running when its worker is interrupted, and a launch
# script that still runs could start a game after recovery has looked for one.
function Stop-AgentHarnessOrphanScriptProcesses {
	param(
		[Parameter(Mandatory)][string] $RepositoryRoot,
		[AllowEmptyString()][AllowNull()][string] $OwnAgentCli = $null,
		[Parameter(Mandatory)][ValidateNotNullOrEmpty()][string[]] $ClientNames
	)
	$stopped = @()
	foreach ($candidate in @(Get-AgentHarnessScriptProcesses $RepositoryRoot 'Invoke-HarnessClaim.ps1', 'Invoke-HarnessLaunch.ps1')) {
		if ($candidate.Label -ieq 'normal-launch') { continue }
		if ($null -eq $candidate.StartTimeUtc) { continue }
		$candidateCli = $null
		try { $candidateCli = Get-AgentCliAncestor $candidate.ProcessId $ClientNames }
		catch { continue }
		if ($null -ne $candidateCli -and $candidateCli -cne $OwnAgentCli) { continue }
		$proc = Get-Process -Id $candidate.ProcessId -ErrorAction SilentlyContinue
		if ($null -eq $proc) { continue }
		try {
			# Open the handle before comparing StartTime so the OS cannot reuse the PID before Kill().
			[void]$proc.Handle
			if ($proc.HasExited) { continue }
			if ([Math]::Abs(($proc.StartTime.ToUniversalTime() - $candidate.StartTimeUtc).Ticks) -ge 10) { continue }
			$proc.Kill()
			$proc.WaitForExit()
			$stopped += [pscustomobject]@{
				ProcessId = $candidate.ProcessId
				Label = $candidate.Label
			}
		}
		catch { continue }
		finally {
			$proc.Dispose()
		}
	}
	return $stopped
}

# Classifies a release-only recovery lock-status result into 'recover', 'early-exit', or 'error'.
function Resolve-AgentHarnessRecoveryHolder {
	param(
		[Parameter(Mandatory)][string] $RepositoryRoot,
		[Parameter(Mandatory)][int] $LockStatusExitCode,
		[AllowEmptyString()][AllowNull()][string] $LockStatusStdout = '',
		[AllowEmptyString()][AllowNull()][string] $OwnAgentCli = $null
	)
	if ($LockStatusExitCode -eq 2) {
		return [pscustomobject]@{ Status = 'early-exit'; Owner = $null; Reason = 'Lock is not held (lock status exit 2).' }
	}
	if ($LockStatusExitCode -ne 0) {
		return [pscustomobject]@{ Status = 'error'; Owner = $null; Reason = "lock status failed with exit $LockStatusExitCode." }
	}
	if ([string]::IsNullOrWhiteSpace($LockStatusStdout)) {
		return [pscustomobject]@{ Status = 'error'; Owner = $null; Reason = 'lock status produced empty stdout.' }
	}
	$record = $null
	try { $record = $LockStatusStdout | ConvertFrom-Json -ErrorAction Stop }
	catch {
		return [pscustomobject]@{ Status = 'error'; Owner = $null; Reason = "lock status JSON could not be parsed: $($_.Exception.Message)" }
	}
	if ($null -eq $record -or -not ($record -is [pscustomobject])) {
		return [pscustomobject]@{ Status = 'error'; Owner = $null; Reason = 'lock status JSON was not an object.' }
	}
	$ownerProp = $record.PSObject.Properties['owner']
	$owner = if ($null -ne $ownerProp -and $null -ne $ownerProp.Value) { [string]$ownerProp.Value } else { '' }
	if ([string]::IsNullOrWhiteSpace($owner)) {
		return [pscustomobject]@{ Status = 'error'; Owner = $null; Reason = 'Held lock record has a missing or empty owner field.' }
	}
	$worktreeProp = $record.PSObject.Properties['worktree']
	$recordWorktree = if ($null -ne $worktreeProp -and $null -ne $worktreeProp.Value) { [string]$worktreeProp.Value } else { '' }
	$expectedRoot = Get-AgentCanonicalPath $RepositoryRoot
	if (-not [IO.Path]::IsPathFullyQualified($recordWorktree) -or
		-not [string]::Equals((Get-AgentCanonicalPath $recordWorktree), $expectedRoot, [StringComparison]::OrdinalIgnoreCase)) {
		return [pscustomobject]@{ Status = 'early-exit'; Owner = $null; Reason = "Lock holder belongs to another worktree ('$recordWorktree')." }
	}
	$sessionProp = $record.PSObject.Properties['session']
	$recordSession = if ($null -ne $sessionProp -and $null -ne $sessionProp.Value) { [string]$sessionProp.Value } else { '' }
	$holder = Split-AgentHarnessSession $recordSession
	if ($null -ne $holder.pid) {
		$holderCli = "$($holder.pid)|$($holder.processStartUtc)"
		if ($holderCli -cne $OwnAgentCli) {
			try {
				if (Test-AgentClaimProcessLive $holder) {
					return [pscustomobject]@{ Status = 'early-exit'; Owner = $null; Reason = "Lock holder is another live process ($holderCli)." }
				}
			}
			catch {
				return [pscustomobject]@{ Status = 'error'; Owner = $null; Reason = "Could not verify lock holder process liveness ($holderCli): $($_.Exception.Message)" }
			}
		}
	}
	return [pscustomobject]@{ Status = 'recover'; Owner = $owner; Reason = $null }
}

# Opens the named mutex only to test that it exists, never creating or waiting on it. Access denied
# means it exists under another security context, such as an elevated game.
function Test-AgentNamedMutexExists([string] $Name) {
	$mutex = $null
	try {
		if (-not [Threading.Mutex]::TryOpenExisting($Name, [ref]$mutex)) { return $false }
		$mutex.Dispose()
		return $true
	}
	catch [UnauthorizedAccessException] { return $true }
}

# Bounded from above twice. A flight capture that waits this out must still end inside the agent hosts' 600 s limit
# for one call. A launch refreshes its harness lock's heartbeat only right before and right after the wait, so this
# stays below $StaleHeartbeatSeconds in Invoke-HarnessClaim.ps1, past which another claim of the same agent session
# may take the lock over.
$NamedMutexWaitSeconds = 240

# Waits until none of the named mutexes exists and returns nothing, or returns the name that blocked once the limit
# passed. The first name is the one the caller's own program will create. The start gate, a mutex only these scripts
# use, lets one waiting script at a time go on to start its program. It is never released: the script variable keeps
# it open until the script's process ends, when Windows frees it, and by then the started program holds the first
# name or has exited.
function Wait-AgentNamedMutexAbsent([string[]] $Names) {
	$clock = [Diagnostics.Stopwatch]::StartNew()
	$script:NamedMutexStartGate = [Threading.Mutex]::new($false, "$($Names[0]) Start Gate")
	try { $gateHeld = $script:NamedMutexStartGate.WaitOne($NamedMutexWaitSeconds * 1000) } catch [Threading.AbandonedMutexException] { $gateHeld = $true }
	if (-not $gateHeld) { return $Names[0] }
	while ($true) {
		$heldName = $null
		foreach ($name in $Names) {
			if (Test-AgentNamedMutexExists $name) { $heldName = $name; break }
		}
		if ($null -eq $heldName) { return }
		if ($clock.Elapsed.TotalSeconds -ge $NamedMutexWaitSeconds) { return $heldName }
		Start-Sleep -Seconds 1
	}
}

# The single-instance mutex name every game's server, or every game's client and ModelViewer, creates at startup.
# engine::kpcInstanceMutexName in Engine/Source/LaunchOptions.h owns both names.
function Get-AgentInstanceMutexName([Parameter(Mandatory)][ValidateSet('server', 'client')][string] $Role) {
	if ($Role -ieq 'server') { return 'Broken Engine Server' }
	return 'Broken Engine Client'
}

Export-ModuleMember -Function Get-AgentCanonicalPath, Invoke-AgentGit, Invoke-AgentProcess, Get-AgentCodexExecArguments, Get-AgentNormalizedText, Measure-AgentTokenCount, Get-AgentMarkdownSearchText, Get-AgentModelFamily, Compare-AgentModelVersion, Get-AgentGameProjects, Get-AgentProjectRepository, Get-AgentPrivateProjectRepositories, Test-AgentProjectAutonomousMode, Test-AgentSessionAutonomousMode, Get-AgentDirtyPaths, Test-AgentDataInputPath, Get-AgentChangedPaths, Get-AgentDataInputChanges, Get-AgentSharedDataStampPath, Get-AgentSharedDataPublishPath, Get-AgentSharedDataStamp, Resolve-AgentSharedDataStatus, Invoke-AgentLinkedWorktreeSharedDataCheck, Get-AgentWorktreeCliRepositoryIdentity, Invoke-AgentRepositoryLock, Invoke-AgentBootstrapLock, Get-AgentSharedDataRecordPath, Write-AgentSharedDataRecord, Get-AgentSharedDataRecord, Get-AgentDataListing, Compare-AgentSharedDataRecord, Write-AgentModelViewerResolvedData, Get-AgentHarnessLaunchConfiguration, Get-AgentPlansLayoutViolation, Get-AgentLivePlanPaths, ConvertTo-AgentCandidatePath, Get-AgentPlanSectionPaths, Find-AgentLivePlanCitations, Get-AgentCppTokenPattern, ConvertFrom-AgentTomlBasicStrings, Test-AgentWorktreeCliSelfTestTriggerPath, Get-AgentProcessStartUtc, Get-AgentCliAncestor, Test-AgentClaimProcessLive, Split-AgentHarnessSession, Get-AgentHarnessScriptProcesses, Stop-AgentHarnessOrphanScriptProcesses, Resolve-AgentHarnessRecoveryHolder, Test-AgentNamedMutexExists, Wait-AgentNamedMutexAbsent, Get-AgentInstanceMutexName
