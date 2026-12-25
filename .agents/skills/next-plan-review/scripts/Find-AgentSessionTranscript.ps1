[CmdletBinding()]
param(
	[string] $Commit = 'HEAD',
	[string] $Plan,
	[string] $RepositoryRoot = (Get-Location).Path,
	[string] $SessionId,
	[ValidateRange(1, 1440)]
	[int] $WindowMinutes = 360,
	[string] $SessionStoreRoot,
	[string] $ArchivedSessionStoreRoot,
	[string] $ClaudeSessionStoreRoot,
	[string] $AgySessionStoreRoot
)

$ErrorActionPreference = 'Stop'

$sharedScripts = Join-Path $PSScriptRoot '..\..\..\scripts'
if (-not (Test-Path -LiteralPath (Join-Path $sharedScripts 'AgentTranscriptCommon.psm1'))) {
	$sharedScripts = Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'
}
Import-Module (Join-Path $sharedScripts 'AgentTranscriptCommon.psm1') -Force
Import-Module (Join-Path $sharedScripts 'AgentScriptCommon.psm1') -Force

function ConvertTo-UtcTimestamp([string] $Value) {
	if ([string]::IsNullOrWhiteSpace($Value)) { return $null }
	try {
		return ([DateTimeOffset]::Parse(
			$Value,
			[Globalization.CultureInfo]::InvariantCulture,
			[Globalization.DateTimeStyles]::AssumeUniversal -bor [Globalization.DateTimeStyles]::AdjustToUniversal
		)).ToUniversalTime()
	}
	catch { return $null }
}

function Get-CanonicalMetadataCwd([string] $Path) {
	if ([string]::IsNullOrWhiteSpace($Path)) { return $null }
	if (-not [IO.Path]::IsPathFullyQualified($Path)) { return $null }
	foreach ($segment in $Path.Split([char[]]@('\', '/'), [StringSplitOptions]::RemoveEmptyEntries)) {
		if ($segment -eq '.' -or $segment -eq '..') { return $null }
	}
	return ConvertTo-AgentLexicalCanonicalPath $Path
}

function Invoke-GitRaw([string[]] $Arguments) {
	$startInfo = [Diagnostics.ProcessStartInfo]::new()
	$startInfo.FileName = 'git'
	$startInfo.UseShellExecute = $false
	$startInfo.RedirectStandardOutput = $true
	$startInfo.RedirectStandardError = $true
	[void] $startInfo.ArgumentList.Add('-C')
	[void] $startInfo.ArgumentList.Add($RepositoryRoot)
	foreach ($argument in $Arguments) { [void] $startInfo.ArgumentList.Add($argument) }
	$process = [Diagnostics.Process]::new()
	$process.StartInfo = $startInfo
	[void] $process.Start()
	$output = $process.StandardOutput.ReadToEnd()
	$errorOutput = $process.StandardError.ReadToEnd()
	$process.WaitForExit()
	if ($process.ExitCode -ne 0) { throw 'Git metadata query failed.' }
	return $output
}

function Test-CommitContainedBy([string] $RepoRoot, [string] $CommitHash, [string] $HeadHash) {
	if ($CommitHash -ceq $HeadHash) { return $true }
	$run = Invoke-AgentProcess 'git' @('-C', $RepoRoot, 'merge-base', '--is-ancestor', $CommitHash, $HeadHash) $RepoRoot
	if ($run.ExitCode -eq 0) { return $true }
	if ($run.ExitCode -eq 1) { return $false }
	throw 'Git ancestry query failed.'
}

function Get-EligibleWorktreeRoots([string] $CommitHash, [string] $CommonDirectory, [string] $PrivateProjectName) {
	# `git worktree list` is queried from the selected checkout, so every record is registered in its common directory.
	if ([string]::IsNullOrWhiteSpace($CommonDirectory)) { throw 'Git common directory is invalid.' }
	$raw = Invoke-GitRaw @('worktree', 'list', '--porcelain', '-z')
	$records = [Collections.Generic.List[object]]::new()
	$current = $null
	foreach ($entry in $raw.Split([char] 0)) {
		if ([string]::IsNullOrEmpty($entry)) { continue }
		$separator = $entry.IndexOf(' ')
		$field = if ($separator -lt 0) { $entry } else { $entry.Substring(0, $separator) }
		$value = if ($separator -lt 0) { $null } else { $entry.Substring($separator + 1) }
		if ($field -eq 'worktree') {
			if ($null -ne $current) { $records.Add([pscustomobject] $current) }
			$current = [ordered]@{ Path = $value; Head = $null; Bare = $false; Prunable = $false }
			continue
		}
		if ($null -eq $current) { throw 'Git worktree metadata is malformed.' }
		switch ($field) {
			'HEAD' { $current.Head = $value }
			'bare' { $current.Bare = $true }
			'prunable' { $current.Prunable = $true }
		}
	}
	if ($null -ne $current) { $records.Add([pscustomobject] $current) }

	$roots = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
	foreach ($record in $records) {
		if ($record.Bare -or $record.Prunable -or [string]::IsNullOrWhiteSpace($record.Path) -or [string]::IsNullOrWhiteSpace($record.Head)) { continue }
		$root = ConvertTo-AgentLexicalCanonicalPath $record.Path
		if ($null -eq $root) { throw 'Git worktree metadata is malformed.' }
		if ([string]::IsNullOrWhiteSpace($PrivateProjectName)) {
			if (Test-CommitContainedBy $RepositoryRoot $CommitHash $record.Head) { [void] $roots.Add($root) }
			continue
		}
		$nestedClone = ConvertTo-AgentLexicalCanonicalPath (Join-Path $root "Projects\$PrivateProjectName")
		if ($null -eq $nestedClone -or -not [IO.Directory]::Exists($nestedClone)) { continue }
		$topRun = Invoke-AgentProcess 'git' @('-C', $nestedClone, 'rev-parse', '--show-toplevel') $nestedClone
		$nestedTop = if ($topRun.ExitCode -eq 0) { ConvertTo-AgentLexicalCanonicalPath $topRun.Stdout.Trim() } else { $null }
		if ($null -eq $nestedTop -or -not $nestedTop.Equals($nestedClone, [StringComparison]::OrdinalIgnoreCase)) { continue }
		$headRun = Invoke-AgentProcess 'git' @('-C', $nestedClone, 'rev-parse', '--verify', '--quiet', 'HEAD') $nestedClone
		$nestedHead = $headRun.Stdout.Trim()
		if ($headRun.ExitCode -ne 0 -or $nestedHead -cnotmatch '^[0-9a-f]{40}$') { continue }
		$commitRun = Invoke-AgentProcess 'git' @('-C', $nestedClone, 'rev-parse', '--verify', '--quiet', '--end-of-options', "$CommitHash^{commit}") $nestedClone
		if ($commitRun.ExitCode -ne 0) { continue }
		if (Test-CommitContainedBy $nestedClone $CommitHash $nestedHead) { [void] $roots.Add($root) }
	}
	return (, $roots)
}

function Get-Locator([string] $Path) {
	foreach ($store in @(
		@{ Name = 'sessions'; Root = $SessionStoreRoot },
		@{ Name = 'archived_sessions'; Root = $ArchivedSessionStoreRoot },
		@{ Name = 'projects'; Root = $ClaudeSessionStoreRoot },
		@{ Name = 'brain'; Root = $AgySessionStoreRoot }
	)) {
		if (-not [string]::IsNullOrWhiteSpace($store.Root) -and (Test-AgentPathWithin $Path $store.Root)) {
			$relative = [IO.Path]::GetRelativePath($store.Root, $Path).Replace('\', '/')
			return "$($store.Name)/$relative"
		}
	}
	return [IO.Path]::GetFileName($Path)
}

function Add-ReadError([Collections.Generic.Dictionary[string, object]] $ReadErrors, [string] $Locator, [string] $Code, [string] $Message) {
	$key = "$Code`0$Locator"
	if (-not $ReadErrors.ContainsKey($key)) {
		$ReadErrors[$key] = [pscustomobject]@{ locator = $Locator; code = $Code; message = $Message }
	}
}

function Get-SafeStoreRoot([string] $Name, [string] $Root, [Collections.Generic.Dictionary[string, object]] $ReadErrors) {
	$safety = Get-AgentPathSafety $Root
	if ($safety.Status -eq 'missing') { return $null }
	if ($safety.Status -ne 'safe' -or -not $safety.Item.PSIsContainer) {
		$code = if ($safety.Status -eq 'unsafe') { 'transcript.unsafe-path' } else { 'transcript.read-failed' }
		Add-ReadError $ReadErrors $Name $code 'Transcript store path could not be safely read.'
		return $null
	}
	return $safety.Path
}

function Get-ThreadSpawn($Payload) {
	# `payload.source` is a plain string ('cli', 'vscode') on root sessions, so every hop is probed
	# rather than dereferenced; chained access would fail under the caller's strict mode.
	$source = $Payload.PSObject.Properties['source']
	if ($null -eq $source -or $null -eq $source.Value -or $source.Value -is [string]) { return $null }
	$subagent = $source.Value.PSObject.Properties['subagent']
	if ($null -eq $subagent -or $null -eq $subagent.Value) { return $null }
	$threadSpawn = $subagent.Value.PSObject.Properties['thread_spawn']
	if ($null -eq $threadSpawn) { return $null }
	return $threadSpawn.Value
}

function Get-TranscriptMetadata([string] $Path, [string] $CommitHash) {
	$stream = [IO.FileStream]::new($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
	$reader = [IO.StreamReader]::new($stream)
	try {
		$start = $null
		$end = $null
		$cwd = $null
		$transcriptId = $null
		$rootSessionId = $null
		$depth = $null
		$agentPath = $null
		$commitHashMentions = 0
		while (($line = $reader.ReadLine()) -ne $null) {
			if ([string]::IsNullOrWhiteSpace($line)) { continue }
			if ($line.Contains($CommitHash, [StringComparison]::OrdinalIgnoreCase)) { $commitHashMentions++ }
			$record = $line | ConvertFrom-Json -Depth 64 -DateKind String
			$eventTime = ConvertTo-UtcTimestamp ([string](Get-AgentTranscriptField $record 'timestamp'))
			if ($null -ne $eventTime) {
				if ($null -eq $start -or $eventTime -lt $start) { $start = $eventTime }
				if ($null -eq $end -or $eventTime -gt $end) { $end = $eventTime }
			}
			if ($record.type -eq 'session_meta') {
				$cwd = [string](Get-AgentTranscriptField $record.payload 'cwd')
				# `payload.session_id` is the root thread id, not this transcript's own id, so the two
				# are kept apart: identity comes from `id`, and their relationship classifies the record.
				$transcriptId = [string](Get-AgentTranscriptField $record.payload 'id')
				$rootSessionIdVal = Get-AgentTranscriptField $record.payload 'session_id'
				$rootSessionId = if ($null -ne $rootSessionIdVal) { [string] $rootSessionIdVal } else { $null }
				$threadSpawn = Get-ThreadSpawn $record.payload
				if ($null -ne $threadSpawn) {
					$agentPathVal = Get-AgentTranscriptField $threadSpawn 'agent_path'
					$agentPath = if ($null -ne $agentPathVal) { [string] $agentPathVal } else { $null }
					$depthProperty = $threadSpawn.PSObject.Properties['depth']
					if ($null -ne $depthProperty) { $depth = $depthProperty.Value }
				}
			}
		}
		$id = if ([string]::IsNullOrWhiteSpace($transcriptId)) { $rootSessionId } else { $transcriptId }
		if ($null -eq $start -or $null -eq $end -or [string]::IsNullOrWhiteSpace($cwd) -or [string]::IsNullOrWhiteSpace($id)) {
			throw 'Required session metadata is missing.'
		}
		return [pscustomobject]@{
			SessionId = $id
			RootSessionId = $rootSessionId
			IsRoot = [string]::IsNullOrWhiteSpace($rootSessionId) -or $rootSessionId -ceq $id
			Depth = $depth
			AgentPath = $agentPath
			CommitHashMentions = $commitHashMentions
			Start = $start
			End = $end
			Cwd = $cwd
		}
	}
	finally {
		$reader.Dispose()
		$stream.Dispose()
	}
}

function Get-TranscriptSessionMeta([string] $Path) {
	$stream = [IO.FileStream]::new($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
	$reader = [IO.StreamReader]::new($stream)
	try {
		while (($line = $reader.ReadLine()) -ne $null) {
			if ([string]::IsNullOrWhiteSpace($line)) { continue }
			$record = $line | ConvertFrom-Json -Depth 64 -DateKind String
			if ($record.type -ne 'session_meta') { continue }
			$transcriptId = [string](Get-AgentTranscriptField $record.payload 'id')
			$rootSessionIdVal = Get-AgentTranscriptField $record.payload 'session_id'
			$rootSessionId = if ($null -ne $rootSessionIdVal) { [string] $rootSessionIdVal } else { $null }
			$id = if ([string]::IsNullOrWhiteSpace($transcriptId)) { $rootSessionId } else { $transcriptId }
			if ([string]::IsNullOrWhiteSpace($id)) { throw 'Required session metadata is missing.' }
			return [pscustomobject]@{
				SessionId = $id
				RootSessionId = $rootSessionId
				IsRoot = [string]::IsNullOrWhiteSpace($rootSessionId) -or $rootSessionId -ceq $id
			}
		}
		throw 'Required session metadata is missing.'
	}
	finally {
		$reader.Dispose()
		$stream.Dispose()
	}
}

function Get-ClaudeTranscriptMetadata([string] $Path, [string] $CommitHash, [switch] $RequireCommitHash) {
	# A Claude transcript carries no session_meta record, so identity, working directory, and window
	# come from ordinary records. One file is one whole session, so it is always reported as a root
	# with no root session id: its subagents live under a sibling directory, not in the store's sessions.
	$stream = [IO.FileStream]::new($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
	$reader = [IO.StreamReader]::new($stream)
	try {
		# The file is read once; the hash test and the line parse share that text, so a bounded search
		# skips a file that never mentions the commit before any JSON parsing.
		$text = $reader.ReadToEnd()
		if ($RequireCommitHash -and -not $text.Contains($CommitHash, [StringComparison]::OrdinalIgnoreCase)) { return $null }
		$lines = [IO.StringReader]::new($text)
		$start = $null
		$end = $null
		$cwd = $null
		$sessionId = $null
		$commitHashMentions = 0
		while (($line = $lines.ReadLine()) -ne $null) {
			if ([string]::IsNullOrWhiteSpace($line)) { continue }
			if ($line.Contains($CommitHash, [StringComparison]::OrdinalIgnoreCase)) { $commitHashMentions++ }
			$record = $line | ConvertFrom-Json -Depth 64 -DateKind String
			$eventTime = ConvertTo-UtcTimestamp ([string](Get-AgentTranscriptField $record 'timestamp'))
			if ($null -ne $eventTime) {
				if ($null -eq $start -or $eventTime -lt $start) { $start = $eventTime }
				if ($null -eq $end -or $eventTime -gt $end) { $end = $eventTime }
			}
			if ([string]::IsNullOrWhiteSpace($cwd)) { $cwd = [string](Get-AgentTranscriptField $record 'cwd') }
			if ([string]::IsNullOrWhiteSpace($sessionId)) { $sessionId = [string](Get-AgentTranscriptField $record 'sessionId') }
		}
		if ($null -eq $start -or $null -eq $end -or [string]::IsNullOrWhiteSpace($cwd) -or [string]::IsNullOrWhiteSpace($sessionId)) {
			throw 'Required session metadata is missing.'
		}
		return [pscustomobject]@{
			SessionId = $sessionId
			RootSessionId = $null
			IsRoot = $true
			Depth = $null
			AgentPath = $null
			CommitHashMentions = $commitHashMentions
			Start = $start
			End = $end
			Cwd = $cwd
		}
	}
	finally {
		$reader.Dispose()
		$stream.Dispose()
	}
}

function Get-AgyTranscriptMetadata([string] $Path, [string] $SessionId, [string] $CommitHash, [switch] $RequireCommitHash) {
	$stream = [IO.FileStream]::new($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
	$reader = [IO.StreamReader]::new($stream)
	try {
		$text = $reader.ReadToEnd()
		if ($RequireCommitHash -and -not $text.Contains($CommitHash, [StringComparison]::OrdinalIgnoreCase)) { return $null }
		$lines = [IO.StringReader]::new($text)
		$start = $null
		$end = $null
		$commitHashMentions = 0
		$hasUserExplicit = $false
		while (($line = $lines.ReadLine()) -ne $null) {
			if ([string]::IsNullOrWhiteSpace($line)) { continue }
			if ($line.Contains($CommitHash, [StringComparison]::OrdinalIgnoreCase)) { $commitHashMentions++ }
			$record = $line | ConvertFrom-Json -Depth 64 -DateKind String
			if ($record -isnot [Management.Automation.PSCustomObject]) { throw 'Transcript record is not a JSON object.' }
			$eventTime = ConvertTo-UtcTimestamp ([string](Get-AgentTranscriptField $record 'created_at'))
			if ($null -ne $eventTime) {
				if ($null -eq $start -or $eventTime -lt $start) { $start = $eventTime }
				if ($null -eq $end -or $eventTime -gt $end) { $end = $eventTime }
			}
			$recordType = [string](Get-AgentTranscriptField $record 'type')
			$recordSource = [string](Get-AgentTranscriptField $record 'source')
			if ($recordType -ceq 'USER_INPUT' -and $recordSource -ceq 'USER_EXPLICIT') {
				$hasUserExplicit = $true
			}
		}
		if ($null -eq $start -or $null -eq $end) {
			throw 'Required session metadata is missing.'
		}
		return [pscustomobject]@{
			SessionId = $SessionId
			RootSessionId = $null
			IsRoot = $hasUserExplicit
			Depth = $null
			AgentPath = $null
			CommitHashMentions = $commitHashMentions
			Start = $start
			End = $end
			Cwd = $null
			HasUserExplicit = $hasUserExplicit
		}
	}
	finally {
		$reader.Dispose()
		$stream.Dispose()
	}
}

function Add-Files(
	[Collections.Generic.Dictionary[string, IO.FileInfo]] $Files,
	[Collections.Generic.Dictionary[string, object]] $ReadErrors,
	[string] $Root,
	[string] $Filter,
	[switch] $Recurse,
	[scriptblock] $Include,
	[scriptblock] $IncludeReparseDirectory
) {
	if ([string]::IsNullOrWhiteSpace($Root)) { return }
	$rootSafety = Get-AgentPathSafety $Root
	if ($rootSafety.Status -eq 'missing') { return }
	if ($rootSafety.Status -ne 'safe' -or -not $rootSafety.Item.PSIsContainer) {
		$code = if ($rootSafety.Status -eq 'unsafe') { 'transcript.unsafe-path' } else { 'transcript.read-failed' }
		Add-ReadError $ReadErrors (Get-Locator $Root) $code 'Transcript store path could not be safely read.'
		return
	}
	$Root = $rootSafety.Path
	$directories = [Collections.Generic.Stack[string]]::new()
	$directories.Push($Root)
	while ($directories.Count -ne 0) {
		$directory = $directories.Pop()
		try { $entries = @(Get-ChildItem -LiteralPath $directory -Force -ErrorAction Stop) }
		catch {
			Add-ReadError $ReadErrors (Get-Locator $directory) 'transcript.read-failed' 'Transcript store contents could not be read.'
			continue
		}
		foreach ($entry in $entries) {
			$isReparse = (([IO.FileAttributes] $entry.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0)
			if ($entry.PSIsContainer) {
				if ($isReparse) {
					if ($null -ne $IncludeReparseDirectory -and (& $IncludeReparseDirectory $entry $Root)) {
						Add-ReadError $ReadErrors (Get-Locator $entry.FullName) 'transcript.unsafe-path' 'Transcript store contents could not be safely read.'
					}
				}
				elseif ($Recurse) { $directories.Push($entry.FullName) }
				continue
			}
			if ($entry.Name -notlike $Filter) { continue }
			if ($null -ne $Include -and -not (& $Include $entry)) { continue }
			if ($isReparse) {
				Add-ReadError $ReadErrors (Get-Locator $entry.FullName) 'transcript.unsafe-path' 'Transcript candidate is an unsafe reparse path.'
				continue
			}
			$safety = Get-AgentPathSafety $entry.FullName
			if ($safety.Status -ne 'safe') {
				$code = if ($safety.Status -eq 'unsafe') { 'transcript.unsafe-path' } else { 'transcript.read-failed' }
				Add-ReadError $ReadErrors (Get-Locator $entry.FullName) $code 'Transcript candidate path could not be safely read.'
				continue
			}
			$Files[$safety.Path] = $entry
		}
	}
}

function Write-Result($Result, [int] $ExitCode) {
	$Result | ConvertTo-Json -Depth 8
	$global:LASTEXITCODE = $ExitCode
	exit $ExitCode
}

try {
	$hasPlan = $PSBoundParameters.ContainsKey('Plan')
	if ($hasPlan -and $PSBoundParameters.ContainsKey('Commit')) {
		throw 'Pass either -Commit or -Plan, not both.'
	}
	if ($hasPlan -and [string]::IsNullOrWhiteSpace($Plan)) {
		throw 'Plan path is invalid.'
	}
	$RepositoryRoot = ConvertTo-AgentLexicalCanonicalPath $RepositoryRoot
	if ($null -eq $RepositoryRoot) { throw 'RepositoryRoot is invalid.' }
	$actualRoot = ConvertTo-AgentLexicalCanonicalPath (@(Invoke-AgentGit @('-C', $RepositoryRoot, 'rev-parse', '--show-toplevel'))[0].Trim())
	if ($null -eq $actualRoot -or -not $actualRoot.Equals($RepositoryRoot, [StringComparison]::OrdinalIgnoreCase)) {
		throw 'RepositoryRoot is not the selected Git worktree root.'
	}
	$commonDirectory = ConvertTo-AgentLexicalCanonicalPath (@(Invoke-AgentGit @('-C', $RepositoryRoot, 'rev-parse', '--path-format=absolute', '--git-common-dir'))[0].Trim())
	if ($null -eq $commonDirectory) { throw 'Git common directory is invalid.' }
	$commitRepoRoot = $null
	$commitRepository = $null
	$privateProjectName = $null
	$commitHash = $null
	if ($hasPlan) {
		$trimmedPlan = $Plan.Trim()
		$normalizedPlan = $trimmedPlan.Replace('\', '/')
		if ([IO.Path]::IsPathRooted($Plan) -or [IO.Path]::IsPathRooted($trimmedPlan) -or $normalizedPlan.StartsWith('/')) {
			throw 'Plan path must be repository-relative.'
		}
		foreach ($segment in $normalizedPlan.Split('/')) {
			if ([string]::IsNullOrEmpty($segment) -or $segment -ceq '.' -or $segment -ceq '..') {
				throw 'Plan path contains an invalid segment.'
			}
		}
		$matchedRepo = $null
		foreach ($repo in @(Get-AgentPrivateProjectRepositories $RepositoryRoot)) {
			if ($normalizedPlan.StartsWith($repo.Prefix, [StringComparison]::Ordinal)) {
				$matchedRepo = $repo
				break
			}
		}
		$repoRelativePlan = $null
		if ($null -ne $matchedRepo) {
			$repoRelativePlan = $normalizedPlan.Substring($matchedRepo.Prefix.Length)
			if ($repoRelativePlan -cnotmatch '^Documents/Plans/[^/]+/[^/]+\.md$' -or [IO.Path]::GetFileName($repoRelativePlan) -ceq 'AGENTS.md') {
				throw 'Plan path is not a valid private project Plan file.'
			}
			$commitRepoRoot = $matchedRepo.Root
			$commitRepository = "Projects/$($matchedRepo.Name)"
			$privateProjectName = $matchedRepo.Name
		}
		else {
			if ($normalizedPlan -cnotmatch '^Documents/Plans/[^/]+/[^/]+\.md$' -or [IO.Path]::GetFileName($normalizedPlan) -ceq 'AGENTS.md') {
				throw 'Plan path is not a valid Plan file.'
			}
			$commitRepoRoot = $RepositoryRoot
			$commitRepository = '.'
			$privateProjectName = $null
			$repoRelativePlan = $normalizedPlan
		}
		$logRun = Invoke-AgentProcess 'git' @('--literal-pathspecs', '-C', $commitRepoRoot, 'log', '--follow', '--diff-filter=A', '-n', '1', '--format=%H', 'HEAD', '--', $repoRelativePlan) $commitRepoRoot
		$commitHash = $logRun.Stdout.Trim()
		if ($logRun.ExitCode -ne 0 -or $commitHash -cnotmatch '^[0-9a-f]{40}$') {
			throw 'Could not resolve Plan-adding commit.'
		}
	}
	else {
		if ([string]::IsNullOrWhiteSpace($Commit)) { throw 'Commit is invalid.' }
		$engineRev = Invoke-AgentProcess 'git' @('-C', $RepositoryRoot, 'rev-parse', '--verify', '--quiet', '--end-of-options', "$Commit^{commit}") $RepositoryRoot
		$engineHash = $engineRev.Stdout.Trim()
		if ($engineRev.ExitCode -eq 0 -and $engineHash -cmatch '^[0-9a-f]{40}$') {
			$commitRepoRoot = $RepositoryRoot
			$commitRepository = '.'
			$privateProjectName = $null
			$commitHash = $engineHash
		}
		elseif ($Commit -cmatch '^[0-9a-f]{40}$') {
			$privateMatches = [Collections.Generic.List[object]]::new()
			foreach ($repo in @(Get-AgentPrivateProjectRepositories $RepositoryRoot)) {
				$privateRev = Invoke-AgentProcess 'git' @('-C', $repo.Root, 'rev-parse', '--verify', '--quiet', '--end-of-options', "$Commit^{commit}") $repo.Root
				$privateHash = $privateRev.Stdout.Trim()
				if ($privateRev.ExitCode -eq 0 -and $privateHash -cmatch '^[0-9a-f]{40}$') {
					$privateMatches.Add([pscustomobject]@{ Repo = $repo; Hash = $privateHash })
				}
			}
			if ($privateMatches.Count -ne 1) { throw 'Could not uniquely resolve commit.' }
			$commitRepoRoot = $privateMatches[0].Repo.Root
			$commitRepository = "Projects/$($privateMatches[0].Repo.Name)"
			$privateProjectName = $privateMatches[0].Repo.Name
			$commitHash = $privateMatches[0].Hash
		}
		else {
			throw 'Could not resolve commit.'
		}
	}
	$showRun = Invoke-AgentProcess 'git' @('-C', $commitRepoRoot, 'show', '-s', '--format=%aI%n%cI', $commitHash) $commitRepoRoot
	if ($showRun.ExitCode -ne 0) { throw 'Could not read commit timestamps.' }
	$commitDates = @($showRun.Stdout -split '\r?\n' | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
	if ($commitDates.Count -ne 2) { throw 'Commit timestamp is invalid.' }
	$authorTimestamp = ConvertTo-UtcTimestamp $commitDates[0].Trim()
	$commitTimestamp = ConvertTo-UtcTimestamp $commitDates[1].Trim()
	if ($null -eq $authorTimestamp -or $null -eq $commitTimestamp) { throw 'Commit timestamp is invalid.' }
	if (-not [string]::IsNullOrWhiteSpace($SessionId) -and $SessionId -cnotmatch '^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$') {
		throw 'SessionId must be an exact lowercase UUID.'
	}
	$eligibleWorktreeRoots = Get-EligibleWorktreeRoots $commitHash $commonDirectory $privateProjectName

	# The inherited profile first: a Codex sandbox reports its own account's special folder.
	$userProfile = $env:USERPROFILE
	if ([string]::IsNullOrWhiteSpace($userProfile)) { $userProfile = [Environment]::GetFolderPath([Environment+SpecialFolder]::UserProfile) }
	if ([string]::IsNullOrWhiteSpace($SessionStoreRoot)) { $SessionStoreRoot = Join-Path $userProfile '.codex\sessions' }
	if ([string]::IsNullOrWhiteSpace($ArchivedSessionStoreRoot)) { $ArchivedSessionStoreRoot = Join-Path $userProfile '.codex\archived_sessions' }
	if ([string]::IsNullOrWhiteSpace($ClaudeSessionStoreRoot)) { $ClaudeSessionStoreRoot = Join-Path $userProfile '.claude\projects' }
	if ([string]::IsNullOrWhiteSpace($AgySessionStoreRoot)) { $AgySessionStoreRoot = Get-AgentAgyBrainRoot }
	$SessionStoreRoot = ConvertTo-AgentLexicalCanonicalPath $SessionStoreRoot
	$ArchivedSessionStoreRoot = ConvertTo-AgentLexicalCanonicalPath $ArchivedSessionStoreRoot
	$ClaudeSessionStoreRoot = ConvertTo-AgentLexicalCanonicalPath $ClaudeSessionStoreRoot
	$AgySessionStoreRoot = ConvertTo-AgentLexicalCanonicalPath $AgySessionStoreRoot
	if ($null -eq $SessionStoreRoot -or $null -eq $ArchivedSessionStoreRoot -or $null -eq $ClaudeSessionStoreRoot -or $null -eq $AgySessionStoreRoot) { throw 'Transcript store path is invalid.' }

	$files = [Collections.Generic.Dictionary[string, IO.FileInfo]]::new([StringComparer]::OrdinalIgnoreCase)
	$claudeFiles = [Collections.Generic.Dictionary[string, IO.FileInfo]]::new([StringComparer]::OrdinalIgnoreCase)
	$agyFiles = [Collections.Generic.Dictionary[string, object]]::new([StringComparer]::OrdinalIgnoreCase)
	$readErrors = [Collections.Generic.Dictionary[string, object]]::new([StringComparer]::OrdinalIgnoreCase)
	$SessionStoreRoot = Get-SafeStoreRoot 'sessions' $SessionStoreRoot $readErrors
	$ArchivedSessionStoreRoot = Get-SafeStoreRoot 'archived_sessions' $ArchivedSessionStoreRoot $readErrors
	$ClaudeSessionStoreRoot = Get-SafeStoreRoot 'projects' $ClaudeSessionStoreRoot $readErrors
	$AgySessionStoreRoot = Get-SafeStoreRoot 'brain' $AgySessionStoreRoot $readErrors
	$selection = if ([string]::IsNullOrWhiteSpace($SessionId)) { 'bounded-commit-window' } else { 'explicit-session-id' }
	$windowStart = $commitTimestamp.AddMinutes(-$WindowMinutes)
	$windowEnd = $commitTimestamp.AddMinutes($WindowMinutes)
	if ($selection -eq 'explicit-session-id') {
		Add-Files -Files $files -ReadErrors $readErrors -Root $SessionStoreRoot -Filter "*-$SessionId.jsonl" -Recurse
		Add-Files -Files $files -ReadErrors $readErrors -Root $ArchivedSessionStoreRoot -Filter "*-$SessionId.jsonl" -Recurse
		if (-not [string]::IsNullOrWhiteSpace($ClaudeSessionStoreRoot)) {
			# A Claude session file sits at the top level of its project directory, so the override lists
			# those directories and looks only there; `<sessionId>/subagents/` is never a discovery target.
			try { $projectDirectories = @(Get-ChildItem -LiteralPath $ClaudeSessionStoreRoot -Directory -Force -ErrorAction Stop) }
			catch {
				$projectDirectories = @()
				Add-ReadError $readErrors (Get-Locator $ClaudeSessionStoreRoot) 'transcript.read-failed' 'Transcript store contents could not be read.'
			}
			foreach ($projectDirectory in $projectDirectories) {
				Add-Files -Files $claudeFiles -ReadErrors $readErrors -Root $projectDirectory.FullName -Filter "$SessionId.jsonl"
			}
		}
		if (-not [string]::IsNullOrWhiteSpace($AgySessionStoreRoot)) {
			$resolvedAgy = Resolve-AgentAgyTranscriptPath -SessionId $SessionId -BrainRoot $AgySessionStoreRoot
			switch ($resolvedAgy.Status) {
				'safe' { $agyFiles[$resolvedAgy.Path] = [pscustomobject]@{ SessionId = $SessionId; Path = $resolvedAgy.Path } }
				'missing' { }
				'unsafe' { Add-ReadError $readErrors (Get-Locator $resolvedAgy.Path) 'transcript.unsafe-path' 'Transcript candidate path could not be safely read.' }
				default { Add-ReadError $readErrors (Get-Locator $resolvedAgy.Path) 'transcript.read-failed' 'Transcript candidate path could not be safely read.' }
			}
		}
	}
	else {
		for ($date = $windowStart.Date; $date -le $windowEnd.Date; $date = $date.AddDays(1)) {
			$dateText = $date.ToString('yyyy-MM-dd', [Globalization.CultureInfo]::InvariantCulture)
			$dateDirectory = if ([string]::IsNullOrWhiteSpace($SessionStoreRoot)) { $null } else { Join-Path $SessionStoreRoot ($date.ToString('yyyy\\MM\\dd', [Globalization.CultureInfo]::InvariantCulture)) }
			Add-Files -Files $files -ReadErrors $readErrors -Root $dateDirectory -Filter 'rollout-*.jsonl'
			Add-Files -Files $files -ReadErrors $readErrors -Root $SessionStoreRoot -Filter "rollout-$dateText*.jsonl"
			Add-Files -Files $files -ReadErrors $readErrors -Root $ArchivedSessionStoreRoot -Filter "rollout-$dateText*.jsonl" -Recurse
		}
		$includeLastWrite = {
			param($File)
			return $File.LastWriteTimeUtc -ge $windowStart.UtcDateTime -and $File.LastWriteTimeUtc -le $windowEnd.UtcDateTime
		}
		Add-Files -Files $files -ReadErrors $readErrors -Root $SessionStoreRoot -Filter '*.jsonl' -Recurse -Include $includeLastWrite
		Add-Files -Files $files -ReadErrors $readErrors -Root $ArchivedSessionStoreRoot -Filter '*.jsonl' -Recurse -Include $includeLastWrite
		# Claude filenames carry no date, so file times are the only Claude prefilter, applied to every
		# project directory in the store and never below its top level. A file last written before the
		# window or created after the commit cannot span the commit. No last-write upper bound is kept:
		# a session appended to after the window still spans it.
		$includeClaudeFileTimes = {
			param($File)
			return $File.LastWriteTimeUtc -ge $windowStart.UtcDateTime -and $File.CreationTimeUtc -le $commitTimestamp.UtcDateTime
		}
		if (-not [string]::IsNullOrWhiteSpace($ClaudeSessionStoreRoot)) {
			try { $projectDirectories = @(Get-ChildItem -LiteralPath $ClaudeSessionStoreRoot -Directory -Force -ErrorAction Stop) }
			catch {
				$projectDirectories = @()
				Add-ReadError $readErrors (Get-Locator $ClaudeSessionStoreRoot) 'transcript.read-failed' 'Transcript store contents could not be read.'
			}
			foreach ($projectDirectory in $projectDirectories) {
				Add-Files -Files $claudeFiles -ReadErrors $readErrors -Root $projectDirectory.FullName -Filter '*.jsonl' -Include $includeClaudeFileTimes
			}
		}
		if (-not [string]::IsNullOrWhiteSpace($AgySessionStoreRoot)) {
			try { $brainDirectories = @(Get-ChildItem -LiteralPath $AgySessionStoreRoot -Force -ErrorAction Stop) }
			catch {
				$brainDirectories = @()
				Add-ReadError $readErrors (Get-Locator $AgySessionStoreRoot) 'transcript.read-failed' 'Transcript store contents could not be read.'
			}
			foreach ($entry in $brainDirectories) {
				if (-not $entry.PSIsContainer) { continue }
				if (([IO.FileAttributes] $entry.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
					Add-ReadError $readErrors (Get-Locator $entry.FullName) 'transcript.unsafe-path' 'Transcript store contents could not be safely read.'
					continue
				}
				if ($entry.Name -cnotmatch '^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$') { continue }
				$resolvedAgy = Resolve-AgentAgyTranscriptPath -SessionId $entry.Name -BrainRoot $AgySessionStoreRoot
				if ($resolvedAgy.Status -ceq 'missing') { continue }
				if ($resolvedAgy.Status -ceq 'unsafe') {
					Add-ReadError $readErrors (Get-Locator $resolvedAgy.Path) 'transcript.unsafe-path' 'Transcript candidate path could not be safely read.'
					continue
				}
				if ($resolvedAgy.Status -cne 'safe') {
					Add-ReadError $readErrors (Get-Locator $resolvedAgy.Path) 'transcript.read-failed' 'Transcript candidate path could not be safely read.'
					continue
				}
				try { $logFile = Get-Item -LiteralPath $resolvedAgy.Path -Force -ErrorAction Stop }
				catch {
					Add-ReadError $readErrors (Get-Locator $resolvedAgy.Path) 'transcript.read-failed' 'Transcript candidate path could not be safely read.'
					continue
				}
				if ($logFile.LastWriteTimeUtc -ge $windowStart.UtcDateTime -and $logFile.CreationTimeUtc -le $commitTimestamp.UtcDateTime) {
					$agyFiles[$resolvedAgy.Path] = [pscustomobject]@{ SessionId = $entry.Name; Path = $resolvedAgy.Path }
				}
			}
		}
	}

	$records = [Collections.Generic.List[object]]::new()
	foreach ($file in @($files.Values | Sort-Object FullName)) {
		$locator = Get-Locator $file.FullName
		try { $metadata = Get-TranscriptMetadata $file.FullName $commitHash }
		catch {
			Add-ReadError $readErrors $locator 'transcript.read-failed' 'Transcript metadata could not be read.'
			continue
		}
		$records.Add([pscustomobject]@{ Client = 'codex'; Locator = $locator; Metadata = $metadata })
	}
	foreach ($file in @($claudeFiles.Values | Sort-Object FullName)) {
		$locator = Get-Locator $file.FullName
		try { $metadata = Get-ClaudeTranscriptMetadata $file.FullName $commitHash -RequireCommitHash:($selection -eq 'bounded-commit-window') }
		catch {
			Add-ReadError $readErrors $locator 'transcript.read-failed' 'Transcript metadata could not be read.'
			continue
		}
		if ($null -eq $metadata) { continue }
		$records.Add([pscustomobject]@{ Client = 'claude'; Locator = $locator; Metadata = $metadata })
	}
	foreach ($entry in @($agyFiles.Values | Sort-Object Path)) {
		$locator = Get-Locator $entry.Path
		try { $metadata = Get-AgyTranscriptMetadata $entry.Path $entry.SessionId $commitHash -RequireCommitHash:($selection -eq 'bounded-commit-window') }
		catch {
			Add-ReadError $readErrors $locator 'transcript.read-failed' 'Transcript metadata could not be read.'
			continue
		}
		if ($null -eq $metadata) { continue }
		$records.Add([pscustomobject]@{ Client = 'agy'; Locator = $locator; Metadata = $metadata })
	}

	# The bounded set supplies the descendant count for a needs-selection result. A single candidate
	# gets a separate finite store pass below so its complete list does not inherit the commit window.
	$descendantsByRoot = [Collections.Generic.Dictionary[string, object]]::new([StringComparer]::Ordinal)
	if ($selection -eq 'bounded-commit-window') {
		foreach ($record in $records) {
			$metadata = $record.Metadata
			if ($metadata.IsRoot -or [string]::IsNullOrWhiteSpace($metadata.RootSessionId)) { continue }
			if (-not $descendantsByRoot.ContainsKey($metadata.RootSessionId)) {
				$descendantsByRoot[$metadata.RootSessionId] = [Collections.Generic.List[object]]::new()
			}
			$descendantsByRoot[$metadata.RootSessionId].Add([pscustomobject]@{
				sessionId = $metadata.SessionId
				locator = $record.Locator
				sessionStartUtc = $metadata.Start.ToString('O')
				sessionEndUtc = $metadata.End.ToString('O')
				agentPath = $metadata.AgentPath
				depth = $metadata.Depth
			})
		}
	}

	$candidates = [Collections.Generic.List[object]]::new()
	foreach ($record in $records) {
		$metadata = $record.Metadata
		if ($selection -eq 'explicit-session-id') {
			# The caller named one exact transcript, so it is returned whether root or descendant, and
			# the commit-derived gates below never discard it: the named session can predate the reviewed
			# commit or run outside a worktree that still contains it. Its evidence fields carry that signal
			# to the reviewer, who owns production proof.
			if ($metadata.SessionId -cne $SessionId) { continue }
		}
		else {
			if (-not $metadata.IsRoot) { continue }
			# A Claude record already passed the full-hash prefilter, and its project directory may name a
			# removed worktree, so only a Codex record must come from an eligible retained worktree.
			if ($record.Client -ceq 'codex') {
				$metadataRoot = Get-CanonicalMetadataCwd $metadata.Cwd
				if ($null -eq $metadataRoot -or -not $eligibleWorktreeRoots.Contains($metadataRoot)) { continue }
			}
			if ($metadata.Start -gt $commitTimestamp -or $metadata.End -lt $commitTimestamp) { continue }
			if ($record.Client -ceq 'agy') {
				if (-not $metadata.HasUserExplicit) { continue }
				$parentInfo = Resolve-AgentAgyParentSession -SessionId $metadata.SessionId -BrainRoot $AgySessionStoreRoot
				foreach ($readError in $parentInfo.ReadErrors) {
					Add-ReadError $readErrors $readError.locator $readError.code $readError.message
				}
				if ($parentInfo.CycleDetected -or $null -ne $parentInfo.ParentSessionId) { continue }
			}
		}
		$descendants = $null
		# Claude and agy sessions track children outside the flat Codex rollout store (sibling subagents/
		# directories), so both descendant fields stay null rather than falsely asserting zero children.
		if ($selection -eq 'bounded-commit-window' -and $record.Client -ceq 'codex') {
			$descendants = @()
			if ($descendantsByRoot.ContainsKey($metadata.SessionId)) {
				$descendants = @($descendantsByRoot[$metadata.SessionId] | Sort-Object sessionStartUtc, sessionId)
			}
		}
		$candidates.Add([pscustomobject]@{
			client = $record.Client
			locator = $record.Locator
			sessionId = $metadata.SessionId
			sessionStartUtc = $metadata.Start.ToString('O')
			sessionEndUtc = $metadata.End.ToString('O')
			startsBeforeAuthorUtc = ($metadata.Start -lt $authorTimestamp)
			commitHashMentions = $metadata.CommitHashMentions
			descendantCount = if ($null -eq $descendants) { $null } else { $descendants.Count }
			descendants = $descendants
		})
	}

	if ($selection -eq 'bounded-commit-window' -and $candidates.Count -eq 1 -and $candidates[0].client -ceq 'codex') {
		$selectedCandidate = $candidates[0]
		$selectedRootMetadata = $null
		foreach ($record in $records) {
			$metadata = $record.Metadata
			$metadataRoot = Get-CanonicalMetadataCwd $metadata.Cwd
			if (-not $metadata.IsRoot -or $metadata.SessionId -cne $selectedCandidate.sessionId -or
				$null -eq $metadataRoot -or -not $eligibleWorktreeRoots.Contains($metadataRoot) -or
				$metadata.Start -gt $commitTimestamp -or $metadata.End -lt $commitTimestamp) { continue }
			$selectedRootMetadata = $metadata
			break
		}
		if ($null -eq $selectedRootMetadata) { throw 'Selected root metadata is missing.' }

		$descendantDateStart = $selectedRootMetadata.Start.UtcDateTime.Date.AddDays(-1)
		$descendantDateEnd = $selectedRootMetadata.End.UtcDateTime.Date.AddDays(1)
		$includeDescendantFilename = {
			param($File)
			$match = [Text.RegularExpressions.Regex]::Match(
				$File.Name,
				'^rollout-(?<date>\d{4}-\d{2}-\d{2})',
				[Text.RegularExpressions.RegexOptions]::CultureInvariant)
			if (-not $match.Success) { return $false }
			try {
				$fileDate = [DateTime]::ParseExact(
					$match.Groups['date'].Value,
					'yyyy-MM-dd',
					[Globalization.CultureInfo]::InvariantCulture,
					[Globalization.DateTimeStyles]::None
				).Date
			}
			catch { return $false }
			return $fileDate -ge $descendantDateStart -and $fileDate -le $descendantDateEnd
		}
		$includeDescendantReparseDirectory = {
			param($Directory, $StoreRoot)
			$relative = [IO.Path]::GetRelativePath($StoreRoot, $Directory.FullName)
			$segments = @($relative.Split([char[]]@('\', '/'), [StringSplitOptions]::RemoveEmptyEntries))
			$hasDateSegment = $false
			for ($i = 0; $i -le $segments.Count - 3; $i++) {
				$date = [DateTime]::MinValue
				$dateText = "$($segments[$i])-$($segments[$i + 1])-$($segments[$i + 2])"
				if (-not [DateTime]::TryParseExact(
					$dateText,
					'yyyy-MM-dd',
					[Globalization.CultureInfo]::InvariantCulture,
					[Globalization.DateTimeStyles]::None,
					[ref] $date)) { continue }
				$hasDateSegment = $true
				if ($date.Date -ge $descendantDateStart -and $date.Date -le $descendantDateEnd) { return $true }
			}
			return -not $hasDateSegment
		}
		$descendantFiles = [Collections.Generic.Dictionary[string, IO.FileInfo]]::new([StringComparer]::OrdinalIgnoreCase)
		Add-Files -Files $descendantFiles -ReadErrors $readErrors -Root $SessionStoreRoot -Filter 'rollout-*.jsonl' -Recurse -Include $includeDescendantFilename -IncludeReparseDirectory $includeDescendantReparseDirectory
		Add-Files -Files $descendantFiles -ReadErrors $readErrors -Root $ArchivedSessionStoreRoot -Filter 'rollout-*.jsonl' -Recurse -Include $includeDescendantFilename -IncludeReparseDirectory $includeDescendantReparseDirectory

		$descendantRecords = [Collections.Generic.List[object]]::new()
		foreach ($file in @($descendantFiles.Values | Sort-Object FullName)) {
			$locator = Get-Locator $file.FullName
			try { $relationship = Get-TranscriptSessionMeta $file.FullName }
			catch {
				Add-ReadError $readErrors $locator 'transcript.read-failed' 'Transcript session metadata could not be read.'
				continue
			}
			if ($relationship.IsRoot -or $relationship.RootSessionId -cne $selectedCandidate.sessionId) { continue }
			try { $metadata = Get-TranscriptMetadata $file.FullName $commitHash }
			catch {
				Add-ReadError $readErrors $locator 'transcript.read-failed' 'Transcript metadata could not be read.'
				continue
			}
			if ($metadata.IsRoot -or $metadata.RootSessionId -cne $selectedCandidate.sessionId) { continue }
			$descendantRecords.Add([pscustomobject]@{
				sessionId = $metadata.SessionId
				locator = $locator
				sessionStartUtc = $metadata.Start.ToString('O')
				sessionEndUtc = $metadata.End.ToString('O')
				agentPath = $metadata.AgentPath
				depth = $metadata.Depth
			})
		}
		$selectedCandidate.descendants = @($descendantRecords | Sort-Object sessionStartUtc, sessionId)
		$selectedCandidate.descendantCount = $selectedCandidate.descendants.Count
	}

	$orderedReadErrors = @($readErrors.Values | Sort-Object locator, code)
	# Ordering is presentational only. Round-trip 'O' formatting of a UTC-adjusted DateTimeOffset is
	# fixed width, so the lexical sort is chronological; the evidence fields never order candidates.
	$orderedCandidates = @($candidates | Sort-Object sessionStartUtc, sessionId)
	$result = [ordered]@{
		schemaVersion = 'broken-engine-agent-session-transcript/v3'
		status = 'blocked'
		code = $null
		message = $null
		commit = [ordered]@{ repository = $commitRepository; hash = $commitHash; authoredUtc = $authorTimestamp.ToString('O'); committedUtc = $commitTimestamp.ToString('O') }
		selection = [ordered]@{
			mode = $selection
			sessionId = if ($selection -eq 'explicit-session-id') { $SessionId } else { $null }
			windowStartUtc = if ($selection -eq 'bounded-commit-window') { $windowStart.ToString('O') } else { $null }
			windowEndUtc = if ($selection -eq 'bounded-commit-window') { $windowEnd.ToString('O') } else { $null }
		}
		candidate = $null
		candidates = $orderedCandidates
		readErrors = $orderedReadErrors
	}
	if ($orderedReadErrors.Count -ne 0) {
		$result.code = 'transcript.read-error'
		$result.message = 'One or more transcript metadata reads failed.'
		Write-Result $result 2
	}
	if ($orderedCandidates.Count -eq 0) {
		$result.code = 'transcript.not-found'
		$result.message = if ($selection -eq 'explicit-session-id') {
			'No transcript matched the requested session ID; commit-time and eligible-worktree gates were not applied.'
		}
		else {
			'No root transcript spanned the commit time with its client rule met: a Codex root needs an eligible retained worktree, a Claude root a full commit hash mention, and an agy root a USER_EXPLICIT entry, full commit hash mention, and no parent subagent registration.'
		}
		Write-Result $result 2
	}
	if ($orderedCandidates.Count -ne 1) {
		$result.status = 'needs-selection'
		$result.code = 'transcript.needs-selection'
		$result.message = 'Multiple root transcripts matched; select one from the reported evidence and prove production.'
		# A multi-candidate listing must stay under host tool-output limits, because truncation there
		# destroys candidate boundaries, so only the count is reported; the full descendant list
		# appears only on a single-candidate pass.
		foreach ($candidate in $orderedCandidates) { $candidate.descendants = $null }
		Write-Result $result 2
	}
	$result.status = 'pass'
	$result.code = 'transcript.found'
	$result.message = if ($selection -eq 'explicit-session-id') { 'One transcript matched the requested session id.' } else { 'One transcript matched the bounded metadata constraints.' }
	$result.candidate = $orderedCandidates[0]
	$result.candidates = @()
	Write-Result $result 0
}
catch {
	Write-Result ([ordered]@{
		schemaVersion = 'broken-engine-agent-session-transcript/v3'
		status = 'blocked'
		code = 'finder.setup-error'
		message = 'Transcript finder setup or input validation failed.'
		commit = $null
		selection = $null
		candidate = $null
		candidates = @()
		readErrors = @()
	}) 2
}
