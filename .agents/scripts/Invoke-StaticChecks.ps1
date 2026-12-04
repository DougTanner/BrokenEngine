# The static checks for the Run targeted pre-review checks
# step, selected from the session change inventory and run in one pass: `validate-skill`
# for each changed skill package, `markdown-links` for every changed markdown file,
# `file-hygiene` for every changed text file: Git's whitespace errors (`git diff --check` under the
# `.gitattributes` whitespace attribute) and space-indented GLSL on added lines, and per file invalid
# UTF-8, an added BOM, and a missing final newline the baseline side had; and `line-length` for every
# changed markdown file and `Documents/<name>.txt` guide: every line of the whole file, not only the
# added lines, longer than 500 characters without its line ending (Grep elides such a line), apart
# from, in a markdown file only, fence delimiters, lines inside a fence, table rows (first
# non-space character `|`), and a line 1 starting with the Plan metadata marker prefix. Two rows cover
# the instruction-prose set (root `AGENTS.md`, `.md` under `.agents/` or `.claude/`, `.toml` under
# `.codex/agents/`): the report-only `instruction-size`, which never fails, gives each changed entry's
# baseline and head token counts as Measure-Tokens.ps1 measures a whole file, deletions included, and
# their `netTokens` sum, leaving out an entry with a side that is not valid UTF-8; `model-names` fails
# on a model family name or slug in an added line, apart from a `model` setting line in an
# `.agents/agents/`, `.claude/agents/`, or `.codex/agents/` file. `workflow-incidents` checks
# `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` when it changes (and exists on the
# head side), requiring `## Entries` with its fixed 5-column table header, 5-cell separator and data
# rows (literal `|` splitting), and unique normalized `(Owner, Symptom, Session branch)` rows.
# `comment-values` fails on a `//` comment in an added line of a changed `cpp`, `dual-language-header`, or
# `glsl` entry that copies a `k`-prefixed constant's value (`CommentValuePattern`), splitting each line
# with AgentScriptCommon's C++ token pattern so a `//` inside a literal is not a comment.
# `vcxproj-affinity` runs the project-pair validator (`-AllGameProjects`) when a discovered game project's
# `.vcxproj`/`.vcxproj.filters`, a `.h`/`.cpp` under a discovered game project, `Engine/Source/`,
# `Engine/Data/Shaders/`, or `Common/`, or the validator/affinity/discovery scripts change.
# `review-round-scenarios` runs every case file under `ReviewRoundScenarios/` but `ScenarioCommon.ps1`
# with up to `ReviewRoundScenarioMaxConcurrency` cases at once, plus `WorktreeCli.exe self-test` (resolved
# candidate-first from `Temp\AgentToolsCandidate\WorktreeCli.exe`, then canonical
# `Tools\WorktreeCli\Platforms\VisualStudio2026\Output\WorktreeCli.exe` under a transient WorktreeCli
# operation claim and the repository's AgentTools bootstrap mutex both held from canonical lookup
# through process exit), each in its own subdirectory of one
# scratch directory under the worktree's `Temp/`, when a path there, a script the cases run,
# `Tools/WorktreeCli/`, `Tools/ToolCommon/`, or `Common/ProcessPriority.h` changes; a case still
# running `ReviewRoundScenarioDeadlineSeconds` after the run started is stopped and blocks the row, so the
# run reports inside the host's foreground limit. The
# row runs under a suite lock that the runner's runs share across the repository's worktrees under the same
# Windows account (the mutex name carries the account SID and the Git common-directory hash): while another
# such run holds it, the row waits inside that same deadline, and reports `blocked` with no case started only
# when the deadline passes during the wait. A PowerShell case that exits non-zero or is stopped adds one
# failure entry carrying `caseFile`, `exitCode` (`timeout` when stopped), `lastStep`, the last `## ` or
# `### ` heading line the case printed, and `lastStderr`, the last non-empty line of its stderr, each `$null`
# when there is none. `WorktreeCli.exe self-test` exit 2 with valid `broken-engine-self-test/v1` JSON reports
# `fail` (unless already `blocked`) and adds `runner` (`worktreecli-self-test`), `name`, and `message`
# entries; timeout, missing binary, malformed or inconsistent JSON, or any other non-zero exit reports
# `blocked` with a `runner` entry carrying `message` and, when available, `exitCode` and `lastStderr`.
# `session-context` runs the `-RepositoryRoot` checkout's Write-SessionWorkflowContext.ps1 once when
# `.agents/references/change-workflow.md`, `.agents/references/risk-tiers.md`, or the writer changes;
# every writer run checks every part, so the row fails with the writer's stderr line on its exit 2 and is
# blocked on any other non-zero exit.
# `role-parity` triggers on any changed path (deletions and rename endpoints included) under
# `.agents/agents/`, `.claude/agents/`, or `.codex/agents/`, and fails when any role present in one
# directory is missing from another or differs on `name`, `description`, or whitespace-collapsed body
# (comparing Markdown body after frontmatter against TOML `developer_instructions` minus the Codex
# no-dispatch sentence).
# `validate-skill`, `vcxproj-affinity`, and `session-context` compose existing scripts (the bundled skill
# validator, the project-pair validator, and the session-context writer). The run reports results only — it
# never decides whether a failing check blocks a slice and never edits a file. Every other row writes nothing to disk (GIT_OPTIONAL_LOCKS=0 keeps Git
# from refreshing the index); `review-round-scenarios` writes its scratch directory under `Temp/` (which it
# removes) and, on canonical `WorktreeCli.exe` fallback, updates its transient claim in the
# `LOCALAPPDATA\BrokenEngineLocks` ledger, so under a read-only sandbox it reports `blocked`. Stdout carries
# only the result document.
# The result document holds one `checks` row per check, each carrying a boolean `triggered` and a
# `status` (pass, fail, blocked, or skipped); a passing or failing `line-length` row's detail also
# carries the enforced `limit`. The run passes (exit 0) when no triggered row fails or is
# blocked, including when none triggers; otherwise it exits 2 if any triggered row is blocked, else 1. A
# setup failure (invalid root, missing composed script, unavailable inventory) exits 2 with no rows, and
# an unexpected error exits 1 with status `error`. `-Head <commit>` selects the changed
# files from a committed head instead of the working tree, and `-IncludeUntracked` adds the untracked
# files when checking the working tree. `markdown-links`, `file-hygiene`, `line-length`,
# `instruction-size`, `model-names`, `workflow-incidents`, `comment-values`, and `role-parity` read content
# from that commit; `validate-skill`, `vcxproj-affinity`, `review-round-scenarios`, and `session-context`
# run against the working tree.
# Every Git read of a Projects/<Name>/ private-project entry runs in that session clone, against the inventory's
# `privateProjects.<Name>` baseline and head.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $RepositoryRoot,
	[Parameter(Mandatory)][string] $Baseline,
	[string] $Head,
	[switch] $IncludeUntracked
)

$script:RunStartUtc = [DateTime]::UtcNow
$script:RunClock = [Diagnostics.Stopwatch]::StartNew()
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1') -Force

$script:MaximumMessageLength = 256
$script:MaximumLineLength = 500
# Leaves the rest of the host's 600-second foreground command limit for stopping overdue cases, removing the
# scratch directory, and writing the result.
$script:ReviewRoundScenarioDeadlineSeconds = 540
$script:ReviewRoundScenarioMaxConcurrency = 4

$script:InventoryModule = Join-Path $PSScriptRoot 'SessionChangeInventory.psm1'
$script:ValidateSkillScript = Join-Path $PSScriptRoot '../skills/external-skill-creator/scripts/Validate-Skill.ps1'
$script:VcxprojPairCheckScript = Join-Path $PSScriptRoot '../skills/update-vcxproj/scripts/Invoke-VcxprojPairCheck.ps1'
$script:ScenarioCommonScript = Join-Path $PSScriptRoot 'ReviewRoundScenarios/ScenarioCommon.ps1'
# Set once the root resolves: the writer reads the references beside itself, so the row runs the
# -RepositoryRoot checkout's copy to measure that checkout.
$script:SessionContextScript = $null
$script:Utf8 = [Text.UTF8Encoding]::new($false)
$script:Root = $null
$script:HeadSha = ''
$script:HeadPaths = $null
$script:UntrackedPaths = @()
# Ordered map of Name -> { Name, Prefix, Root, BaselineSha, HeadSha, HeadPaths } for each session private project clone.
$script:PrivateProjects = [ordered]@{}
$script:WorkflowIncidentsPath = 'Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md'
$script:HeadingSlugs = @{}
# Inline markdown link: the target is everything up to the closing parenthesis or the optional title.
$script:LinkPattern = '\[(?:[^\[\]]*)\]\(\s*([^)\s]+)'
$script:SchemePattern = '^[A-Za-z][A-Za-z0-9+.-]*:'
# A model slug or family name, bounded as `git grep -w` bounds a word: no adjacent letter, digit, or
# underscore, so a hyphen-joined name still matches.
$script:ModelNamePattern = [regex]::new('(?<![A-Za-z0-9_])(?:gpt-[0-9][A-Za-z0-9]*(?:[.-][A-Za-z0-9]+)*|claude-[A-Za-z]+-[0-9][A-Za-z0-9]*(?:[.-][A-Za-z0-9]+)*|opus|sonnet|haiku|astra|sol|luna|fable)(?![A-Za-z0-9_])', [Text.RegularExpressions.RegexOptions]::IgnoreCase)
$script:CppTokenPattern = Get-AgentCppTokenPattern
# A `k`-prefixed constant name followed by `=` or `==` and a number: a comment copying the constant's value.
$script:CommentValuePattern = [regex]::new('\bk[a-z]*[A-Z]\w*\s*==?\s*-?[0-9]')

$result = [ordered]@{
	schemaVersion = 'broken-engine-static-checks/v13'
	status = 'error'
	code = 'internal.error'
	message = 'Static checks did not run.'
	truncated = $false
	checks = @()
}

function Complete-StaticChecks([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message) {
	$result.status = $Status
	$result.code = $Code
	$result.message = if ($Message.Length -gt $script:MaximumMessageLength) { $Message.Substring(0, $script:MaximumMessageLength) } else { $Message }
	$stream = [Console]::OpenStandardOutput()
	$bytes = $script:Utf8.GetBytes(($result | ConvertTo-Json -Depth 32 -Compress))
	$stream.Write($bytes, 0, $bytes.Length)
	$stream.Flush()
	exit $ExitCode
}

function Invoke-StaticCheckProcess([string] $FileName, [string[]] $Arguments, [string] $WorkingDirectory, [switch] $RawStdout) {
	$start = [Diagnostics.ProcessStartInfo]::new()
	$start.FileName = $FileName
	$start.WorkingDirectory = $WorkingDirectory
	$start.UseShellExecute = $false
	$start.CreateNoWindow = $true
	$start.RedirectStandardOutput = $true
	$start.RedirectStandardError = $true
	$start.StandardOutputEncoding = $script:Utf8
	$start.StandardErrorEncoding = $script:Utf8
	$start.Environment['GIT_OPTIONAL_LOCKS'] = '0'
	foreach ($argument in $Arguments) { [void] $start.ArgumentList.Add($argument) }
	$process = [Diagnostics.Process]::new()
	$process.StartInfo = $start
	if (-not $process.Start()) { throw "Could not start $FileName with: $($Arguments -join ' ')" }
	# Decoding stdout as text would hide a BOM and turn invalid bytes into replacement characters, so the
	# byte checks read it raw.
	$memory = [IO.MemoryStream]::new()
	$stdoutTask = if ($RawStdout) { $process.StandardOutput.BaseStream.CopyToAsync($memory) } else { $process.StandardOutput.ReadToEndAsync() }
	$stderrTask = $process.StandardError.ReadToEndAsync()
	$process.WaitForExit()
	$stdout = $stdoutTask.GetAwaiter().GetResult()
	if ($RawStdout) { $stdout = $memory.ToArray() }
	$run = [pscustomobject] @{
		ExitCode = $process.ExitCode
		Stdout = $stdout
		Stderr = $stderrTask.GetAwaiter().GetResult()
	}
	$process.Dispose()
	return $run
}

function Get-StaticCheckShell() {
	$shell = [Environment]::ProcessPath
	if ([string]::IsNullOrEmpty($shell)) { $shell = 'pwsh' }
	return $shell
}

function Invoke-StaticCheckGit([string[]] $Arguments, [switch] $RawStdout, [string] $Root = $script:Root) {
	$run = Invoke-StaticCheckProcess 'git' (@('-C', $Root, '--no-pager') + $Arguments) $Root -RawStdout:$RawStdout
	if ($run.ExitCode -ne 0) { throw "git $($Arguments -join ' ') failed with exit $($run.ExitCode): $($run.Stderr.Trim())" }
	# The comma keeps a raw byte[] from being unrolled into the pipeline.
	return , $run.Stdout
}

function Find-PrivateProjectForPath([string] $Path) {
	foreach ($proj in $script:PrivateProjects.get_Values()) {
		if ($Path.StartsWith($proj.Prefix, [StringComparison]::Ordinal)) { return $proj }
	}
	return $null
}

function Get-InventoryDocument() {
	$inventoryParams = @{ RepositoryRoot = $script:Root; Baseline = $Baseline }
	if (-not [string]::IsNullOrWhiteSpace($Head)) { $inventoryParams.Head = $Head }
	if ($IncludeUntracked) {
		# The hygiene check enumerates the same untracked set for itself.
		$script:UntrackedPaths = @((Invoke-StaticCheckGit @('ls-files', '--others', '--exclude-standard', '-z')) -split "`0" | Where-Object { -not [string]::IsNullOrEmpty($_) })
		foreach ($repo in @(Get-AgentPrivateProjectRepositories $script:Root)) {
			$script:UntrackedPaths += @((Invoke-StaticCheckGit @('ls-files', '--others', '--exclude-standard', '-z') -Root $repo.Root) -split "`0" |
				Where-Object { -not [string]::IsNullOrEmpty($_) } | ForEach-Object { $repo.Prefix + $_ })
		}
		$inventoryParams.IncludeUntracked = $true
	}
	$document = Get-SessionChangeInventory @inventoryParams
	if ($null -eq $document -or $document.status -cne 'pass') {
		$reason = if ($null -ne $document) { "$($document.code): $($document.message)" } else { 'no result returned' }
		Complete-StaticChecks 2 'blocked' 'static-checks.inventory-unavailable' "The session change inventory did not produce a selectable result: $reason"
	}
	return $document
}

function Test-HeadPath([string] $Path) {
	# A commit-valued head is answered from its tree, so a file the working tree happens to hold but
	# that commit does not is never treated as present.
	if ([string]::IsNullOrEmpty($script:HeadSha)) { return Test-Path -LiteralPath (Join-Path $script:Root ($Path -replace '/', [IO.Path]::DirectorySeparatorChar)) -PathType Leaf }
	$proj = Find-PrivateProjectForPath $Path
	if ($null -ne $proj) {
		if ($null -eq $proj.HeadPaths) {
			$proj.HeadPaths = [Collections.Generic.HashSet[string]]::new([string[]] @())
			foreach ($line in ((Invoke-StaticCheckGit @('ls-tree', '-r', '--name-only', '-z', $proj.HeadSha) -Root $proj.Root) -split "`0")) {
				if (-not [string]::IsNullOrEmpty($line)) { [void] $proj.HeadPaths.Add($proj.Prefix + $line) }
			}
		}
		return $proj.HeadPaths.Contains($Path)
	}
	if ($null -eq $script:HeadPaths) {
		$script:HeadPaths = [Collections.Generic.HashSet[string]]::new([string[]] @())
		foreach ($line in ((Invoke-StaticCheckGit @('ls-tree', '-r', '--name-only', '-z', $script:HeadSha)) -split "`0")) {
			if (-not [string]::IsNullOrEmpty($line)) { [void] $script:HeadPaths.Add($line) }
		}
	}
	return $script:HeadPaths.Contains($Path)
}

function Get-HeadText([string] $Path) {
	if ([string]::IsNullOrEmpty($script:HeadSha)) { return [IO.File]::ReadAllText((Join-Path $script:Root ($Path -replace '/', [IO.Path]::DirectorySeparatorChar)), $script:Utf8) }
	$proj = Find-PrivateProjectForPath $Path
	if ($null -ne $proj) { return Invoke-StaticCheckGit @('show', "$($proj.HeadSha):$($Path.Substring($proj.Prefix.Length))") -Root $proj.Root }
	return Invoke-StaticCheckGit @('show', "$($script:HeadSha):$Path")
}

function Get-ChangedPath([object] $Inventory, [scriptblock] $Predicate) {
	# A deleted path has no head side to check, and a rename is checked at its new path.
	$paths = [Collections.Generic.List[string]]::new()
	foreach ($entry in $Inventory.entries) {
		if ($entry.status -ceq 'D') { continue }
		if (-not (& $Predicate $entry)) { continue }
		if (-not (Test-HeadPath $entry.path)) { continue }
		if (-not $paths.Contains($entry.path)) { $paths.Add($entry.path) }
	}
	return , $paths
}

function Get-HeadingSlug([string] $Path) {
	# GitHub's heading slug: lowercased, everything but alphanumerics, spaces, hyphens, and underscores
	# dropped, spaces turned into hyphens, and a repeated slug suffixed -1, -2, ... in document order.
	if ($script:HeadingSlugs.ContainsKey($Path)) { return , $script:HeadingSlugs[$Path] }
	$slugs = [Collections.Generic.HashSet[string]]::new([string[]] @())
	$counts = @{}
	$fenced = $false
	foreach ($line in ((Get-HeadText $Path) -split "`r`n|`n|`r")) {
		if ($line -match '^\s*(?:```|~~~)') { $fenced = -not $fenced; continue }
		if ($fenced) { continue }
		if ($line -match '^#{1,6}\s+(.*)$') {
			$text = $Matches[1].Trim().TrimEnd('#').Trim()
			$slug = ($text.ToLowerInvariant() -replace '[^a-z0-9 \-_]', '') -replace ' ', '-'
			if ($counts.ContainsKey($slug)) {
				$counts[$slug] = $counts[$slug] + 1
				$slug = "$slug-$($counts[$slug])"
			}
			else { $counts[$slug] = 0 }
			[void] $slugs.Add($slug)
		}
	}
	$script:HeadingSlugs[$Path] = $slugs
	return , $slugs
}

function Resolve-RepositoryPath([string] $Directory, [string] $Target) {
	# Repository-relative resolution stays textual, because the checked path is a Git path and never the
	# host file system's: a target that walks above the repository root has nothing to resolve to.
	$segments = [Collections.Generic.List[string]]::new()
	if (-not [string]::IsNullOrEmpty($Directory)) { foreach ($segment in ($Directory -split '/')) { $segments.Add($segment) } }
	foreach ($segment in ($Target -split '/')) {
		if ($segment -ceq '' -or $segment -ceq '.') { continue }
		if ($segment -ceq '..') {
			if ($segments.Count -eq 0) { return $null }
			$segments.RemoveAt($segments.Count - 1)
			continue
		}
		$segments.Add($segment)
	}
	if ($segments.Count -eq 0) { return $null }
	return ($segments -join '/')
}

function Get-MarkdownLinkFailure([string] $Path, [ref] $LinkCount) {
	$failures = [Collections.Generic.List[object]]::new()
	$directory = if ($Path.Contains('/')) { $Path.Substring(0, $Path.LastIndexOf('/')) } else { '' }
	$number = 0
	foreach ($line in ((Get-AgentMarkdownSearchText ((Get-HeadText $Path) -replace "`r`n?", "`n")) -split "`n")) {
		$number++
		foreach ($match in [regex]::Matches($line, $script:LinkPattern)) {
			$target = $match.Groups[1].Value.Trim('<', '>')
			# Only repository-relative targets are checkable here; a scheme names an external resource.
			if ([string]::IsNullOrEmpty($target) -or $target -match $script:SchemePattern -or $target.StartsWith('//')) { continue }
			$LinkCount.Value++
			$hashIndex = $target.IndexOf('#')
			$targetPath = if ($hashIndex -ge 0) { $target.Substring(0, $hashIndex) } else { $target }
			$anchor = if ($hashIndex -ge 0) { $target.Substring($hashIndex + 1) } else { $null }
			# A bare anchor names a heading in the linking file itself.
			$resolvedPath = if ([string]::IsNullOrEmpty($targetPath)) { $Path } else { Resolve-RepositoryPath $directory $targetPath }
			$resolves = $null -ne $resolvedPath -and (Test-HeadPath $resolvedPath)
			$anchorPresent = $null
			if (-not [string]::IsNullOrEmpty($anchor)) {
				$anchorPresent = $resolves -and $resolvedPath.ToLowerInvariant().EndsWith('.md') -and (Get-HeadingSlug $resolvedPath).Contains($anchor.ToLowerInvariant())
			}
			if ($resolves -and ($null -eq $anchorPresent -or $anchorPresent)) { continue }
			$failures.Add([ordered]@{ path = $Path; line = $number; target = $target; resolves = $resolves; anchorPresent = $anchorPresent })
		}
	}
	return , $failures
}

function New-CheckRow([string] $Name, [bool] $Triggered, [string] $Status, $Detail) {
	return [ordered]@{ name = $Name; triggered = $Triggered; status = $Status; detail = $Detail }
}

function Get-SkillPackageName([string] $Path) {
	# Every file under `.agents/skills/<package>/` belongs to that package; a path elsewhere has none.
	if ([string]::IsNullOrEmpty($Path)) { return $null }
	if ($Path -cmatch '^\.agents/skills/([^/]+)/') { return $Matches[1] }
	return $null
}

function Get-HeadSkillPackageName() {
	# The sweep's candidate packages come from the head side itself — the head tree's path set under -Head,
	# and the working tree otherwise — so a package only the working tree holds is never swept for a
	# commit-valued head. Whether a candidate has a SKILL.md is still decided by Test-HeadPath.
	$names = [Collections.Generic.List[string]]::new()
	if ([string]::IsNullOrEmpty($script:HeadSha)) {
		$directory = Join-Path $script:Root ('.agents/skills' -replace '/', [IO.Path]::DirectorySeparatorChar)
		if (Test-Path -LiteralPath $directory -PathType Container) {
			foreach ($child in (Get-ChildItem -LiteralPath $directory -Directory)) {
				$names.Add($child.Name)
			}
		}
		return , $names
	}
	# Asking for any path fills the cached head path set this enumeration then reads.
	[void] (Test-HeadPath '.agents/skills')
	foreach ($path in $script:HeadPaths) {
		$name = Get-SkillPackageName $path
		if ($null -ne $name -and -not $names.Contains($name)) { $names.Add($name) }
	}
	return , $names
}

function Invoke-ValidateSkillCheck([object] $Inventory) {
	# The changed packages are the inventory's triggers.validateSkill SKILL.md paths.
	$sweepPaths = @('.agents/skills/external-skill-creator/scripts/Validate-Skill.ps1', '.agents/scripts/AgentScriptCommon.psm1')
	$paths = [Collections.Generic.List[string]]::new([string[]] @($Inventory.triggers.validateSkill))
	$sweep = $false
	foreach ($entry in $Inventory.entries) {
		if ($sweepPaths -ccontains $entry.path -or $sweepPaths -ccontains $entry.oldPath) { $sweep = $true; break }
	}
	# A change to the validator or to the shared module it imports can change every package's verdict, so
	# it sweeps the whole tree. Only a package with a head-side SKILL.md is validatable; pointing the
	# validator at a package directory without one is a setup error.
	if ($sweep) {
		foreach ($name in (Get-HeadSkillPackageName)) {
			$path = ".agents/skills/$name/SKILL.md"
			if ((Test-HeadPath $path) -and -not $paths.Contains($path)) { $paths.Add($path) }
		}
	}
	if ($paths.Count -eq 0) { return New-CheckRow 'validate-skill' $false 'skipped' $null }
	$failures = [Collections.Generic.List[object]]::new()
	$status = 'pass'
	foreach ($path in $paths) {
		$run = Invoke-StaticCheckProcess (Get-StaticCheckShell) @('-NoProfile', '-File', $script:ValidateSkillScript, '-Path', (Join-Path $script:Root ($path -replace '/', [IO.Path]::DirectorySeparatorChar))) $script:Root
		# Exit 1 is the validator's ordinary INVALID result; only its exit 2 setup error blocks the check.
		$rowStatus = switch ($run.ExitCode) { 0 { 'pass' } 1 { 'fail' } default { 'blocked' } }
		if ($rowStatus -ceq 'blocked' -or ($rowStatus -ceq 'fail' -and $status -cne 'blocked')) { $status = $rowStatus }
		# Only a package that did not pass is listed in failures, with its exit code and the validator's
		# output; a passing package only adds to packageCount, because its exit code already states the
		# result and a sweep runs every package.
		if ($rowStatus -ceq 'pass') { continue }
		$lines = @(($run.Stdout -split "`r`n|`n|`r") | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
		$failures.Add([ordered]@{ path = $path; exitCode = $run.ExitCode; lines = [object[]] $lines })
	}
	return New-CheckRow 'validate-skill' $true $status ([ordered]@{ packageCount = $paths.Count; failures = [object[]] $failures.ToArray() })
}

function Invoke-MarkdownLinkCheck([object] $Inventory) {
	# There is no markdown entry class: .md spans the skill, plan, and doc classes, and doc also holds
	# .txt, so this check selects by extension across every entry.
	$paths = Get-ChangedPath $Inventory { param($entry) $entry.path.ToLowerInvariant().EndsWith('.md') }
	if ($paths.Count -eq 0) { return New-CheckRow 'markdown-links' $false 'skipped' $null }
	$linkCount = 0
	$failures = [Collections.Generic.List[object]]::new()
	foreach ($path in $paths) {
		$count = 0
		foreach ($failure in (Get-MarkdownLinkFailure $path ([ref] $count))) { $failures.Add($failure) }
		$linkCount += $count
	}
	$status = if ($failures.Count -gt 0) { 'fail' } else { 'pass' }
	return New-CheckRow 'markdown-links' $true $status ([ordered]@{ linkCount = $linkCount; failures = [object[]] $failures.ToArray() })
}

function Get-LineLengthFailure([string] $Path) {
	$failures = [Collections.Generic.List[object]]::new()
	$markdown = $Path.ToLowerInvariant().EndsWith('.md')
	$fenced = $false
	$number = 0
	foreach ($line in ((Get-HeadText $Path) -split "`r`n|`n|`r")) {
		$number++
		if ($markdown) {
			# The Get-HeadingSlug fence toggle: a fenced code line must stay copyable as one line, and a
			# table row cannot wrap without breaking the table, and the Plan scheduler reads the line-1
			# metadata marker as one line.
			if ($line -match '^\s*(?:```|~~~)') { $fenced = -not $fenced; continue }
			if ($fenced -or $line -match '^\s*\|') { continue }
			if ($number -eq 1 -and $line.StartsWith('<!-- broken-engine-plan/v2 ', [StringComparison]::Ordinal)) { continue }
		}
		if ($line.Length -gt $script:MaximumLineLength) { $failures.Add([ordered]@{ path = $Path; line = $number; length = $line.Length }) }
	}
	return , $failures
}

function Invoke-LineLengthCheck([object] $Inventory) {
	$paths = Get-ChangedPath $Inventory {
		param($entry)
		$path = $entry.path.ToLowerInvariant()
		$path.EndsWith('.md') -or $path -match '^documents/[^/]+\.txt$'
	}
	if ($paths.Count -eq 0) { return New-CheckRow 'line-length' $false 'skipped' $null }
	$failures = [Collections.Generic.List[object]]::new()
	foreach ($path in $paths) {
		foreach ($failure in (Get-LineLengthFailure $path)) { $failures.Add($failure) }
	}
	$status = if ($failures.Count -gt 0) { 'fail' } else { 'pass' }
	return New-CheckRow 'line-length' $true $status ([ordered]@{ fileCount = $paths.Count; limit = $script:MaximumLineLength; failures = [object[]] $failures.ToArray() })
}

# Root and Prefix name the repository the Git command runs in and the prefix its reported paths gain.
function Add-WhitespaceFailure([string[]] $Arguments, [int] $CleanExit, [int] $FindingsExit, [Collections.Generic.List[object]] $Failures, [string] $Root = $script:Root, [string] $Prefix = '') {
	$run = Invoke-StaticCheckProcess 'git' (@('-C', $Root, '--no-pager', '-c', 'core.quotePath=false') + $Arguments) $Root
	if ($run.ExitCode -ne $CleanExit -and $run.ExitCode -ne $FindingsExit) { throw "git $($Arguments -join ' ') failed with exit $($run.ExitCode): $($run.Stderr.Trim())" }
	# Each finding is one `<path>:<line>: <problem>.` line followed by the offending `+` lines.
	foreach ($line in ($run.Stdout -split "`n")) {
		if ($line.StartsWith('+') -or $line.TrimEnd("`r") -cnotmatch '^(.+):(\d+): (.+?)\.?$') { continue }
		$Failures.Add([ordered]@{ path = $Prefix + $Matches[1]; line = [int] $Matches[2]; problem = $Matches[3] })
	}
}

function Test-SpaceIndentedLine([string] $Text) {
	# The style-rule-1 candidate pattern and its block-comment exception (Find-SessionCandidates.ps1); a
	# tab-then-space aligned line starts with a tab and stays clear.
	return $Text -cmatch '^ +[^ ]' -and $Text -cnotmatch '^ +\*(?:\s|/|$)'
}

function Get-AddedLine([string[]] $DiffArguments, [string[]] $Paths, [string] $Root = $script:Root) {
	# Each added line of the diff over Paths, with its new-side path and line number. -M pairs a rename
	# only when Paths holds both of its paths.
	$diff = Invoke-StaticCheckGit (@('-c', 'core.quotePath=false', 'diff', '-U0', '-M', '--no-color', '--no-ext-diff') + $DiffArguments + @('--') + $Paths) -Root $Root
	$added = [Collections.Generic.List[object]]::new()
	$path = $null
	$number = 0
	$inHunk = $false
	foreach ($line in ($diff -split "`n")) {
		$line = $line.TrimEnd("`r")
		if ($line.StartsWith('diff --git ')) { $path = $null; $inHunk = $false; continue }
		if (-not $inHunk -and $line.StartsWith('+++ ')) { $path = if ($line -ceq '+++ /dev/null') { $null } else { $line.Substring(6).TrimEnd("`t") }; continue }
		if ($line -cmatch '^@@ -\d+(?:,\d+)? \+(\d+)(?:,\d+)? @@') { $inHunk = $true; $number = [int] $Matches[1]; continue }
		# With -U0 a hunk holds no context lines, and only an added line advances the new-side number.
		if (-not $inHunk -or -not $line.StartsWith('+')) { continue }
		if ($null -ne $path) { $added.Add([pscustomobject] @{ Path = $path; Line = $number; Text = $line.Substring(1) }) }
		$number++
	}
	return , $added
}

function Get-AddedLineRoute([object] $Inventory, [Collections.Generic.List[string]] $Paths) {
	# Splits Paths into the untracked ones and the engine and per-private-project diff pathspecs, a rename's
	# old side included. -M pairs a rename only when the pathspec holds both of its paths.
	$entries = @{}
	foreach ($entry in $Inventory.entries) { if ($entry.status -cne 'D') { $entries[$entry.path] = $entry } }
	# Untracked paths exist only against the working tree; a commit-valued head has none.
	$untracked = @(if ([string]::IsNullOrEmpty($script:HeadSha)) { $script:UntrackedPaths })
	$route = [pscustomobject] @{
		Untracked = [Collections.Generic.List[string]]::new()
		Pathspec = [Collections.Generic.List[string]]::new()
		PrivatePathspecs = [ordered]@{}
	}
	foreach ($path in $Paths) {
		if ($untracked -ccontains $path) { $route.Untracked.Add($path); continue }
		$sidePaths = @($path)
		if ($null -ne $entries[$path].oldPath) { $sidePaths += $entries[$path].oldPath }
		foreach ($sidePath in $sidePaths) {
			$proj = Find-PrivateProjectForPath $sidePath
			if ($null -ne $proj) {
				if (-not $route.PrivatePathspecs.Contains($proj.Name)) { $route.PrivatePathspecs[$proj.Name] = [Collections.Generic.List[string]]::new() }
				$route.PrivatePathspecs[$proj.Name].Add($sidePath.Substring($proj.Prefix.Length))
			}
			else { $route.Pathspec.Add($sidePath) }
		}
	}
	return $route
}

function Add-AddedGlslIndentFailure([string[]] $DiffArguments, [string[]] $Paths, [Collections.Generic.List[object]] $Failures, [string] $Root = $script:Root, [string] $Prefix = '') {
	foreach ($added in (Get-AddedLine $DiffArguments $Paths $Root)) {
		if (Test-SpaceIndentedLine $added.Text) { $Failures.Add([ordered]@{ path = $Prefix + $added.Path; line = $added.Line; problem = 'indent with spaces' }) }
	}
}

function Invoke-FileHygieneCheck([object] $Inventory) {
	$failures = [Collections.Generic.List[object]]::new()
	$diffArguments = @($Inventory.baselineSha)
	if (-not [string]::IsNullOrEmpty($script:HeadSha)) { $diffArguments += $script:HeadSha }
	# Untracked paths exist only against the working tree; a commit-valued head has none.
	$untracked = @(if ([string]::IsNullOrEmpty($script:HeadSha)) { $script:UntrackedPaths })

	# Whitespace errors on added lines; -M keeps a renamed file's unchanged lines from counting as added.
	Add-WhitespaceFailure (@('diff', '--check', '-M', '--no-color') + $diffArguments) 0 2 $failures
	$privateDiffArguments = @{}
	foreach ($proj in $script:PrivateProjects.get_Values()) {
		$pArgs = @($proj.BaselineSha)
		if (-not [string]::IsNullOrEmpty($proj.HeadSha)) { $pArgs += $proj.HeadSha }
		$privateDiffArguments[$proj.Name] = $pArgs
		Add-WhitespaceFailure (@('diff', '--check', '-M', '--no-color') + $pArgs) 0 2 $failures $proj.Root $proj.Prefix
	}
	$nullDevice = if ($IsWindows) { 'NUL' } else { '/dev/null' }
	foreach ($path in $untracked) {
		$proj = Find-PrivateProjectForPath $path
		if ($null -ne $proj) { Add-WhitespaceFailure @('diff', '--no-index', '--check', '--no-color', '--', $nullDevice, $path.Substring($proj.Prefix.Length)) 1 3 $failures $proj.Root $proj.Prefix }
		else { Add-WhitespaceFailure @('diff', '--no-index', '--check', '--no-color', '--', $nullDevice, $path) 1 3 $failures }
	}

	$entries = @{}
	foreach ($entry in $Inventory.entries) { if ($entry.status -cne 'D') { $entries[$entry.path] = $entry } }

	# GLSL indentation on added lines.
	$glslRoute = Get-AddedLineRoute $Inventory (Get-ChangedPath $Inventory { param($entry) $entry.class -cin @('glsl', 'dual-language-header') })
	# An empty pathspec would diff every path.
	if ($glslRoute.Pathspec.Count -gt 0) { Add-AddedGlslIndentFailure $diffArguments ([string[]] $glslRoute.Pathspec) $failures }
	foreach ($pName in $glslRoute.PrivatePathspecs.get_Keys()) {
		$proj = $script:PrivateProjects[$pName]
		Add-AddedGlslIndentFailure $privateDiffArguments[$pName] ([string[]] $glslRoute.PrivatePathspecs[$pName]) $failures $proj.Root $proj.Prefix
	}

	# File-level byte checks: gitlinks and symlinks carry no file bytes, and binary is Git's own decision.
	$bytePaths = Get-ChangedPath $Inventory { param($entry) $entry.class -cne 'binary' -and $entry.current.mode -cin @('100644', '100755') }
	foreach ($path in $bytePaths) {
		$entry = $entries[$path]
		# Plain assignments: an `if` expression would unroll the byte[] into the pipeline.
		$head = $null
		$headProj = Find-PrivateProjectForPath $path
		if ([string]::IsNullOrEmpty($script:HeadSha)) { $head = [IO.File]::ReadAllBytes((Join-Path $script:Root ($path -replace '/', [IO.Path]::DirectorySeparatorChar))) }
		elseif ($null -ne $headProj) { $head = Invoke-StaticCheckGit @('cat-file', 'blob', "$($headProj.HeadSha):$($path.Substring($headProj.Prefix.Length))") -RawStdout -Root $headProj.Root }
		else { $head = Invoke-StaticCheckGit @('cat-file', 'blob', "$($script:HeadSha):$path") -RawStdout }
		$baseline = $null
		if ($null -ne $entry.baseline) {
			$baselinePath = if ($null -ne $entry.oldPath) { $entry.oldPath } else { $path }
			$baseProj = Find-PrivateProjectForPath $baselinePath
			if ($null -ne $baseProj) { $baseline = Invoke-StaticCheckGit @('cat-file', 'blob', "$($baseProj.BaselineSha):$($baselinePath.Substring($baseProj.Prefix.Length))") -RawStdout -Root $baseProj.Root }
			else { $baseline = Invoke-StaticCheckGit @('cat-file', 'blob', "$($Inventory.baselineSha):$baselinePath") -RawStdout }
		}
		$text = $null
		try { $text = Get-AgentNormalizedText $head }
		catch { $failures.Add([ordered]@{ path = $path; line = $null; problem = 'invalid UTF-8' }) }
		$headBom = $head.Length -ge 3 -and $head[0] -eq 0xEF -and $head[1] -eq 0xBB -and $head[2] -eq 0xBF
		$baselineBom = $null -ne $baseline -and $baseline.Length -ge 3 -and $baseline[0] -eq 0xEF -and $baseline[1] -eq 0xBB -and $baseline[2] -eq 0xBF
		if ($headBom -and -not $baselineBom) { $failures.Add([ordered]@{ path = $path; line = $null; problem = 'added BOM' }) }
		# A file whose baseline side also lacked a final newline keeps that state.
		$baselineFinal = $null -eq $baseline -or ($baseline.Length -gt 0 -and $baseline[$baseline.Length - 1] -eq 0x0A)
		if ($head.Length -gt 0 -and $head[$head.Length - 1] -ne 0x0A -and $baselineFinal) { $failures.Add([ordered]@{ path = $path; line = $null; problem = 'no newline at end of file' }) }
		if ($null -eq $text -or -not $glslRoute.Untracked.Contains($path)) { continue }
		$number = 0
		foreach ($line in ($text -split "`n")) {
			$number++
			if (Test-SpaceIndentedLine $line) { $failures.Add([ordered]@{ path = $path; line = $number; problem = 'indent with spaces' }) }
		}
	}

	$detail = [ordered]@{ fileCount = $bytePaths.Count; failures = [object[]] $failures.ToArray() }
	if ($failures.Count -gt 0) { return New-CheckRow 'file-hygiene' $true 'fail' $detail }
	if ($bytePaths.Count -eq 0) { return New-CheckRow 'file-hygiene' $false 'skipped' $null }
	return New-CheckRow 'file-hygiene' $true 'pass' $detail
}

function Test-InstructionProsePath([string] $Path) {
	# Ordinal, case-sensitive matches, so no private project path is in the set.
	return $Path -ceq 'AGENTS.md' -or $Path -cmatch '^\.(?:agents|claude)/.+\.md$' -or $Path -cmatch '^\.codex/agents/.+\.toml$'
}

function Measure-InstructionTokenCount([byte[]] $Bytes) {
	# Measure-Tokens.ps1's whole-file measure, or null for bytes that are not valid UTF-8, which
	# `file-hygiene` reports for a head side.
	try { return Measure-AgentTokenCount (Get-AgentNormalizedText $Bytes) }
	catch { return $null }
}

function Invoke-InstructionSizeCheck([object] $Inventory) {
	# Report only: a deletion counts against the sum, and a side outside the set or absent measures 0.
	$files = [Collections.Generic.List[object]]::new()
	$selectedCount = 0
	$netTokens = [int64] 0
	foreach ($entry in $Inventory.entries) {
		if (-not (Test-InstructionProsePath $entry.path) -and -not (Test-InstructionProsePath $entry.oldPath)) { continue }
		$selectedCount++
		$baselinePath = if ($null -ne $entry.oldPath) { $entry.oldPath } else { $entry.path }
		$baselineTokens = [int64] 0
		if ($null -ne $entry.baseline -and (Test-InstructionProsePath $baselinePath)) {
			$baselineTokens = Measure-InstructionTokenCount (Invoke-StaticCheckGit @('cat-file', 'blob', "$($Inventory.baselineSha):$baselinePath") -RawStdout)
		}
		$headTokens = [int64] 0
		if ($entry.status -cne 'D' -and (Test-InstructionProsePath $entry.path)) {
			# Plain assignments: an `if` expression would unroll the byte[] into the pipeline.
			$head = $null
			if ([string]::IsNullOrEmpty($script:HeadSha)) { $head = [IO.File]::ReadAllBytes((Join-Path $script:Root ($entry.path -replace '/', [IO.Path]::DirectorySeparatorChar))) }
			else { $head = Invoke-StaticCheckGit @('cat-file', 'blob', "$($script:HeadSha):$($entry.path)") -RawStdout }
			$headTokens = Measure-InstructionTokenCount $head
		}
		if ($null -eq $baselineTokens -or $null -eq $headTokens) { continue }
		$netTokens += $headTokens - $baselineTokens
		$files.Add([ordered]@{ path = $entry.path; baselineTokens = $baselineTokens; headTokens = $headTokens })
	}
	if ($selectedCount -eq 0) { return New-CheckRow 'instruction-size' $false 'skipped' $null }
	return New-CheckRow 'instruction-size' $true 'pass' ([ordered]@{ netTokens = $netTokens; files = [object[]] $files.ToArray() })
}

function Invoke-ModelNameCheck([object] $Inventory) {
	$paths = Get-ChangedPath $Inventory { param($entry) Test-InstructionProsePath $entry.path }
	if ($paths.Count -eq 0) { return New-CheckRow 'model-names' $false 'skipped' $null }
	# Test-InstructionProsePath holds no private project path, so private project pathspecs stay empty.
	$route = Get-AddedLineRoute $Inventory $paths
	$added = [Collections.Generic.List[object]]::new()
	# Every line of an untracked path is added.
	foreach ($path in $route.Untracked) {
		$number = 0
		foreach ($line in ((Get-HeadText $path) -split "`r`n|`n|`r")) {
			$number++
			$added.Add([pscustomobject] @{ Path = $path; Line = $number; Text = $line })
		}
	}
	$diffArguments = @($Inventory.baselineSha)
	if (-not [string]::IsNullOrEmpty($script:HeadSha)) { $diffArguments += $script:HeadSha }
	# An empty pathspec would diff every path.
	if ($route.Pathspec.Count -gt 0) { $added.AddRange((Get-AddedLine $diffArguments ([string[]] $route.Pathspec))) }
	$failures = [Collections.Generic.List[object]]::new()
	foreach ($line in $added) {
		# A role definition's model setting names a model by design.
		if ($line.Path -cmatch '^\.(?:agents|claude|codex)/agents/' -and $line.Text -cmatch '^\s*model\s*[:=]') { continue }
		foreach ($match in $script:ModelNamePattern.Matches($line.Text)) { $failures.Add([ordered]@{ path = $line.Path; line = $line.Line; term = $match.Value }) }
	}
	$status = if ($failures.Count -gt 0) { 'fail' } else { 'pass' }
	return New-CheckRow 'model-names' $true $status ([ordered]@{ failures = [object[]] $failures.ToArray() })
}

function Invoke-CommentValueCheck([object] $Inventory) {
	$paths = Get-ChangedPath $Inventory { param($entry) $entry.class -cin @('cpp', 'dual-language-header', 'glsl') }
	if ($paths.Count -eq 0) { return New-CheckRow 'comment-values' $false 'skipped' $null }
	$route = Get-AddedLineRoute $Inventory $paths
	$added = [Collections.Generic.List[object]]::new()
	# Every line of an untracked path is added.
	foreach ($path in $route.Untracked) {
		$number = 0
		foreach ($line in ((Get-HeadText $path) -split "`r`n|`n|`r")) {
			$number++
			$added.Add([pscustomobject] @{ Path = $path; Line = $number; Text = $line })
		}
	}
	$diffArguments = @($Inventory.baselineSha)
	if (-not [string]::IsNullOrEmpty($script:HeadSha)) { $diffArguments += $script:HeadSha }
	# An empty pathspec would diff every path.
	if ($route.Pathspec.Count -gt 0) { $added.AddRange((Get-AddedLine $diffArguments ([string[]] $route.Pathspec))) }
	foreach ($pName in $route.PrivatePathspecs.get_Keys()) {
		$proj = $script:PrivateProjects[$pName]
		$pArgs = @($proj.BaselineSha)
		if (-not [string]::IsNullOrEmpty($proj.HeadSha)) { $pArgs += $proj.HeadSha }
		foreach ($line in (Get-AddedLine $pArgs ([string[]] $route.PrivatePathspecs[$pName]) $proj.Root)) {
			$added.Add([pscustomobject] @{ Path = $proj.Prefix + $line.Path; Line = $line.Line; Text = $line.Text })
		}
	}
	$failures = [Collections.Generic.List[object]]::new()
	foreach ($line in $added) {
		# The token pattern keeps a `//` inside a literal out of the comment group.
		foreach ($token in [regex]::Matches($line.Text, $script:CppTokenPattern)) {
			if (-not $token.Groups['comment'].Success -or -not $token.Value.StartsWith('//')) { continue }
			foreach ($match in $script:CommentValuePattern.Matches($token.Value)) { $failures.Add([ordered]@{ path = $line.Path; line = $line.Line; term = $match.Value }) }
		}
	}
	$status = if ($failures.Count -gt 0) { 'fail' } else { 'pass' }
	return New-CheckRow 'comment-values' $true $status ([ordered]@{ failures = [object[]] $failures.ToArray() })
}

function Split-WorkflowIncidentsRow([string] $Line) {
	$trimmed = $Line.Trim()
	if ($trimmed.Length -lt 2 -or -not $trimmed.StartsWith('|') -or -not $trimmed.EndsWith('|')) { return $null }
	$rawCells = $trimmed.Substring(1, $trimmed.Length - 2).Split('|')
	$cells = [string[]]::new($rawCells.Length)
	for ($c = 0; $c -lt $rawCells.Length; $c++) { $cells[$c] = $rawCells[$c].Trim() }
	return , $cells
}

function Invoke-WorkflowIncidentsCheck([object] $Inventory) {
	$paths = Get-ChangedPath $Inventory { param($entry) $entry.path -ceq $script:WorkflowIncidentsPath }
	if ($paths.Count -eq 0) { return New-CheckRow 'workflow-incidents' $false 'skipped' $null }
	$lines = @((Get-HeadText $script:WorkflowIncidentsPath) -split "`r`n|`n|`r")
	$failures = [Collections.Generic.List[object]]::new()
	$rowCount = 0

	$entriesIndex = -1
	for ($i = 0; $i -lt $lines.Length; $i++) {
		if ($lines[$i] -cmatch '^## Entries$') { $entriesIndex = $i; break }
	}
	if ($entriesIndex -lt 0) {
		$failures.Add([ordered]@{ path = $script:WorkflowIncidentsPath; line = $null; problem = 'missing ## Entries heading' })
		return New-CheckRow 'workflow-incidents' $true 'fail' ([ordered]@{ rowCount = 0; failures = [object[]] $failures.ToArray() })
	}

	$headerIndex = $entriesIndex + 1
	while ($headerIndex -lt $lines.Length -and [string]::IsNullOrWhiteSpace($lines[$headerIndex])) { $headerIndex++ }
	if ($headerIndex -ge $lines.Length) {
		$failures.Add([ordered]@{ path = $script:WorkflowIncidentsPath; line = ($entriesIndex + 1); problem = 'missing entries table header' })
		return New-CheckRow 'workflow-incidents' $true 'fail' ([ordered]@{ rowCount = 0; failures = [object[]] $failures.ToArray() })
	}

	$expectedHeaders = @('Owner', 'Symptom', 'Date', 'Session branch', 'Evidence')
	$headerCells = Split-WorkflowIncidentsRow $lines[$headerIndex]
	$headerValid = $null -ne $headerCells -and $headerCells.Length -eq 5
	if ($headerValid) {
		for ($c = 0; $c -lt 5; $c++) {
			if ($headerCells[$c] -cne $expectedHeaders[$c]) { $headerValid = $false; break }
		}
	}
	if (-not $headerValid) {
		$failures.Add([ordered]@{ path = $script:WorkflowIncidentsPath; line = ($headerIndex + 1); problem = 'unexpected entries table header' })
		return New-CheckRow 'workflow-incidents' $true 'fail' ([ordered]@{ rowCount = 0; failures = [object[]] $failures.ToArray() })
	}

	$sepIndex = $headerIndex + 1
	if ($sepIndex -ge $lines.Length) {
		$failures.Add([ordered]@{ path = $script:WorkflowIncidentsPath; line = ($headerIndex + 1); problem = 'missing entries table separator' })
		return New-CheckRow 'workflow-incidents' $true 'fail' ([ordered]@{ rowCount = 0; failures = [object[]] $failures.ToArray() })
	}
	$sepCells = Split-WorkflowIncidentsRow $lines[$sepIndex]
	$sepValid = $null -ne $sepCells -and $sepCells.Length -eq 5
	if ($sepValid) {
		foreach ($cell in $sepCells) {
			if ($cell -cnotmatch '^:?-+:?$') { $sepValid = $false; break }
		}
	}
	if (-not $sepValid) {
		$failures.Add([ordered]@{ path = $script:WorkflowIncidentsPath; line = ($sepIndex + 1); problem = 'unexpected entries table separator' })
		return New-CheckRow 'workflow-incidents' $true 'fail' ([ordered]@{ rowCount = 0; failures = [object[]] $failures.ToArray() })
	}

	$seen = [Collections.Generic.Dictionary[string, int]]::new([StringComparer]::Ordinal)
	for ($i = $sepIndex + 1; $i -lt $lines.Length; $i++) {
		$line = $lines[$i]
		if ($line -cmatch '^## ') { break }
		if ($line -notmatch '^\s*\|') { continue }
		$number = $i + 1
		$rowCount++
		$cells = Split-WorkflowIncidentsRow $line
		if ($null -eq $cells -or $cells.Length -ne 5) {
			$failures.Add([ordered]@{ path = $script:WorkflowIncidentsPath; line = $number; problem = 'expected 5 table cells' })
			continue
		}
		$owner = $cells[0]
		$symptom = $cells[1]
		$branch = $cells[3]
		$ownerKey = $owner.Trim().Trim('`').Trim().ToLowerInvariant()
		$symptomKey = ($symptom.Trim() -replace '\s+', ' ').ToLowerInvariant()
		$branchKey = $branch.Trim().Trim('`').Trim().ToLowerInvariant()
		$key = "$ownerKey`0$symptomKey`0$branchKey"
		if ($seen.ContainsKey($key)) {
			$failures.Add([ordered]@{ path = $script:WorkflowIncidentsPath; line = $number; firstLine = $seen[$key]; owner = $owner; symptom = $symptom; sessionBranch = $branch })
		}
		else {
			$seen[$key] = $number
		}
	}

	$status = if ($failures.Count -gt 0) { 'fail' } else { 'pass' }
	return New-CheckRow 'workflow-incidents' $true $status ([ordered]@{ rowCount = $rowCount; failures = [object[]] $failures.ToArray() })
}

function Test-VcxprojAffinityTriggerPath([string] $Path, [string[]] $GameProjects) {
	if ([string]::IsNullOrEmpty($Path)) { return $false }
	$sweepPaths = @(
		'.agents/skills/update-vcxproj/scripts/Invoke-VcxprojPairCheck.ps1',
		'.agents/scripts/SourceAffinity.psm1',
		'.agents/scripts/AgentScriptCommon.psm1'
	)
	if ($sweepPaths -icontains $Path) { return $true }
	$lower = $Path.ToLowerInvariant()
	$isCppSource = $lower.EndsWith('.h') -or $lower.EndsWith('.cpp')
	if ($isCppSource) {
		foreach ($prefix in @('Engine/Source/', 'Engine/Data/Shaders/', 'Common/')) {
			if ($Path.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) { return $true }
		}
	}
	foreach ($name in $GameProjects) {
		$projectBase = "Projects/$name/Platforms/VisualStudio2026/"
		if ($Path -ieq "$projectBase$name.vcxproj" -or
			$Path -ieq "$projectBase$name.vcxproj.filters" -or
			$Path -ieq "$projectBase${name}Server.vcxproj" -or
			$Path -ieq "$projectBase${name}Server.vcxproj.filters") {
			return $true
		}
		if ($isCppSource -and $Path.StartsWith("Projects/$name/", [StringComparison]::OrdinalIgnoreCase)) {
			return $true
		}
	}
	return $false
}

function Convert-ToNonNegativeInt([object] $Value) {
	if ($null -eq $Value) { return $null }
	if ($Value -is [int] -or $Value -is [long] -or $Value -is [int16] -or $Value -is [byte]) {
		if ($Value -ge 0 -and $Value -le [int]::MaxValue) {
			return [int] $Value
		}
	}
	return $null
}

function Get-BaselineGameProjects() {
	$names = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
	$projectDirs = @((Invoke-StaticCheckGit @('ls-tree', '-d', '--name-only', '-z', $Baseline, 'Projects/')) -split "`0" |
		Where-Object { -not [string]::IsNullOrEmpty($_) -and $_.StartsWith('Projects/', [StringComparison]::OrdinalIgnoreCase) } |
		ForEach-Object { $_.Substring('Projects/'.Length) })
	if ($projectDirs.Count -gt 0) {
		$candidatePaths = [Collections.Generic.List[string]]::new()
		foreach ($name in $projectDirs) {
			$candidatePaths.Add("Projects/$name/Platforms/VisualStudio2026/$name.vcxproj")
			$candidatePaths.Add("Projects/$name/Platforms/VisualStudio2026/${name}Server.vcxproj")
		}
		$present = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
		foreach ($line in ((Invoke-StaticCheckGit (@('ls-tree', '-r', '--name-only', '-z', $Baseline, '--') + $candidatePaths.ToArray())) -split "`0")) {
			if (-not [string]::IsNullOrEmpty($line)) { [void] $present.Add($line) }
		}
		foreach ($name in $projectDirs) {
			if ($present.Contains("Projects/$name/Platforms/VisualStudio2026/$name.vcxproj") -and
				$present.Contains("Projects/$name/Platforms/VisualStudio2026/${name}Server.vcxproj")) {
				[void] $names.Add($name)
			}
		}
	}
	foreach ($proj in $script:PrivateProjects.get_Values()) {
		if ([string]::IsNullOrWhiteSpace($proj.BaselineSha)) { continue }
		$projPresent = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
		$clientRel = "Platforms/VisualStudio2026/$($proj.Name).vcxproj"
		$serverRel = "Platforms/VisualStudio2026/$($proj.Name)Server.vcxproj"
		foreach ($line in ((Invoke-StaticCheckGit @('ls-tree', '-r', '--name-only', '-z', $proj.BaselineSha, '--', $clientRel, $serverRel) -Root $proj.Root) -split "`0")) {
			if (-not [string]::IsNullOrEmpty($line)) { [void] $projPresent.Add($line) }
		}
		if ($projPresent.Contains($clientRel) -and $projPresent.Contains($serverRel)) {
			[void] $names.Add($proj.Name)
		}
	}
	return @($names)
}

function Invoke-VcxprojAffinityCheck([object] $Inventory) {
	$triggerSet = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
	if ([IO.Directory]::Exists((Join-Path $script:Root 'Projects'))) {
		foreach ($name in @(Get-AgentGameProjects $script:Root)) { [void] $triggerSet.Add($name) }
	}
	foreach ($name in @(Get-BaselineGameProjects)) { [void] $triggerSet.Add($name) }
	[string[]] $gameProjects = @($triggerSet)
	if ($gameProjects.Count -eq 0) { return New-CheckRow 'vcxproj-affinity' $false 'skipped' $null }
	$triggered = $false
	foreach ($entry in $Inventory.entries) {
		if ((Test-VcxprojAffinityTriggerPath $entry.path $gameProjects) -or
			(Test-VcxprojAffinityTriggerPath $entry.oldPath $gameProjects)) {
			$triggered = $true
			break
		}
	}
	if (-not $triggered) { return New-CheckRow 'vcxproj-affinity' $false 'skipped' $null }

	$run = Invoke-StaticCheckProcess (Get-StaticCheckShell) @(
		'-NoProfile', '-NonInteractive', '-File', $script:VcxprojPairCheckScript,
		'-RepositoryRoot', $script:Root, '-AllGameProjects'
	) $script:Root

	$parsed = $null
	if (-not [string]::IsNullOrWhiteSpace($run.Stdout)) {
		try { $parsed = $run.Stdout | ConvertFrom-Json -Depth 16 }
		catch { $parsed = $null }
	}
	$hasStructure = $null -ne $parsed -and
		$null -ne $parsed.PSObject.Properties['pairs'] -and
		$null -ne $parsed.pairs -and
		$null -ne $parsed.pairs.PSObject.Properties['totalCount'] -and
		$null -ne $parsed.PSObject.Properties['violations'] -and
		$null -ne $parsed.violations -and
		$null -ne $parsed.violations.PSObject.Properties['totalCount'] -and
		$null -ne $parsed.violations.PSObject.Properties['omittedCount'] -and
		$null -ne $parsed.violations.PSObject.Properties['items']

	$pairCount = $null
	$violationTotalCount = $null
	$violationOmittedCount = $null
	if ($hasStructure) {
		$pairCount = Convert-ToNonNegativeInt $parsed.pairs.totalCount
		$violationTotalCount = Convert-ToNonNegativeInt $parsed.violations.totalCount
		$violationOmittedCount = Convert-ToNonNegativeInt $parsed.violations.omittedCount
	}
	$hasValidCounts = $null -ne $pairCount -and $null -ne $violationTotalCount -and $null -ne $violationOmittedCount

	$items = [object[]] @()
	if ($hasStructure -and $null -ne $parsed.violations.items) {
		$items = [object[]] @($parsed.violations.items)
	}

	if (($run.ExitCode -eq 0 -or $run.ExitCode -eq 2) -and $hasValidCounts) {
		$status = if ($run.ExitCode -eq 0) { 'pass' } else { 'fail' }
		return New-CheckRow 'vcxproj-affinity' $true $status ([ordered]@{
			pairCount = $pairCount
			violationTotalCount = $violationTotalCount
			violationOmittedCount = $violationOmittedCount
			failures = $items
		})
	}

	$hasStructuredError = ($run.ExitCode -ne 0 -and $run.ExitCode -ne 2) -and
		$null -ne $parsed -and
		$null -ne $parsed.PSObject.Properties['code'] -and
		-not [string]::IsNullOrWhiteSpace([string] $parsed.code)
	$blockedCode = if ($hasStructuredError) { [string] $parsed.code } else { 'unparseable-output' }
	$blockedMessage = if ($hasStructuredError -and $null -ne $parsed.PSObject.Properties['message'] -and -not [string]::IsNullOrWhiteSpace([string] $parsed.message)) {
		[string] $parsed.message
	}
	elseif (-not $hasValidCounts -and $hasStructure) {
		'Invoke-VcxprojPairCheck.ps1 returned invalid count values.'
	}
	elseif (-not [string]::IsNullOrWhiteSpace($run.Stderr)) {
		$run.Stderr.Trim()
	}
	else {
		'Invoke-VcxprojPairCheck.ps1 returned unparseable output.'
	}
	$blockedDetail = [ordered]@{
		pairCount = if ($null -ne $pairCount) { $pairCount } else { 0 }
		violationTotalCount = if ($null -ne $violationTotalCount) { $violationTotalCount } else { 0 }
		violationOmittedCount = if ($null -ne $violationOmittedCount) { $violationOmittedCount } else { 0 }
		failures = $items
		exitCode = $run.ExitCode
		code = $blockedCode
		message = $blockedMessage
	}
	return New-CheckRow 'vcxproj-affinity' $true 'blocked' $blockedDetail
}

function Read-StrictJsonObject([Text.Json.JsonElement] $Element, [string[]] $ExpectedKeys) {
	if ($Element.ValueKind -ne [Text.Json.JsonValueKind]::Object) { return $null }
	$allowed = [Collections.Generic.HashSet[string]]::new($ExpectedKeys, [StringComparer]::Ordinal)
	$props = [Collections.Generic.Dictionary[string, Text.Json.JsonElement]]::new([StringComparer]::Ordinal)
	foreach ($prop in $Element.EnumerateObject()) {
		if (-not $allowed.Contains($prop.Name) -or $props.ContainsKey($prop.Name)) { return $null }
		$props.Add($prop.Name, $prop.Value)
	}
	if ($props.Count -ne $allowed.Count) { return $null }
	return , $props
}

function Read-NonNegativeJsonInt64([Text.Json.JsonElement] $Element) {
	if ($Element.ValueKind -ne [Text.Json.JsonValueKind]::Number) { return $null }
	[int64] $value = 0
	if (-not $Element.TryGetInt64([ref] $value) -or $value -lt 0) { return $null }
	return $value
}

function Invoke-ReviewRoundScenarioCheck([object] $Inventory) {
	$triggered = $false
	foreach ($entry in $Inventory.entries) {
		if ((Test-AgentReviewRoundScenarioTriggerPath $entry.path) -or
			(Test-AgentReviewRoundScenarioTriggerPath $entry.oldPath)) {
			$triggered = $true
			break
		}
	}
	if (-not $triggered) { return New-CheckRow 'review-round-scenarios' $false 'skipped' $null }

	$cases = @(Get-ChildItem -LiteralPath (Split-Path $script:ScenarioCommonScript) -File |
		Where-Object { $_.Extension -ieq '.ps1' -and $_.Name -ine 'ScenarioCommon.ps1' } | Sort-Object Name)
	$failures = [Collections.Generic.List[object]]::new()
	# One suite run at a time across the repository's runner runs under the same Windows account (the mutex name
	# carries the account SID and the Git common-directory hash), so concurrent runs do not load the host together.
	$commonDir = (Invoke-StaticCheckGit @('rev-parse', '--path-format=absolute', '--git-common-dir')).Trim()
	$repoIdentity = Get-AgentWorktreeCliRepositoryIdentity $commonDir
	$lockName = "$($repoIdentity.MutexName)_ReviewRoundScenarios"
	$lock = [Threading.Mutex]::new($false, $lockName)
	$lockHeld = $false
	try {
		# The wait shares the cases' deadline, so the runner still reports inside the host's foreground limit.
		$remaining = [math]::Max(0, $script:ReviewRoundScenarioDeadlineSeconds * 1000 - $script:RunClock.ElapsedMilliseconds)
		try { $lockHeld = $lock.WaitOne([int] $remaining) } catch [Threading.AbandonedMutexException] { $lockHeld = $true }
		if (-not $lockHeld) {
			$failures.Add([ordered]@{ lock = $lockName; message = "Another session's review-round scenario run held the lock until the deadline; rerun the static checks." })
			return New-CheckRow 'review-round-scenarios' $true 'blocked' ([ordered]@{ caseCount = $cases.Count; passCount = 0; failures = [object[]] $failures.ToArray() })
		}
		$scratch = Join-Path $script:Root "Temp/review-round-scenarios-$([guid]::NewGuid().ToString('N'))"
		try { [void] [IO.Directory]::CreateDirectory($scratch) }
		catch {
			$failures.Add([ordered]@{ path = $scratch; message = $_.Exception.Message })
			return New-CheckRow 'review-round-scenarios' $true 'blocked' ([ordered]@{ caseCount = $cases.Count; passCount = 0; failures = [object[]] $failures.ToArray() })
		}
		$runs = [Collections.Generic.List[object]]::new()
		$selfTestProcess = $null
		$selfTestStdoutStream = $null
		$canonicalClaimOwner = $null
		$canonicalClaimDeadlineUtc = $null
		$bootstrapLock = $null
		$bootstrapLockHeld = $false
		$status = 'pass'
		$caseCount = $cases.Count
		$passCount = 0
		try {
			# Cap concurrent scenario processes so Windows Git/process I/O stays inside the shared deadline.
			$active = [Collections.Generic.List[object]]::new()
			$nextIndex = 0
			while ($nextIndex -lt $cases.Count -or $active.Count -gt 0) {
				$remainingMs = $script:ReviewRoundScenarioDeadlineSeconds * 1000 - $script:RunClock.ElapsedMilliseconds
				if ($remainingMs -le 0) {
					foreach ($run in $active) {
						if ($run.Process.HasExited) {
							$run.Process.WaitForExit()
							continue
						}
						$run.TimedOut = $true
						$run.Process.Kill($true)
						$run.Process.WaitForExit()
					}
					$active.Clear()
					while ($nextIndex -lt $cases.Count) {
						$runs.Add([pscustomobject] @{ Name = $cases[$nextIndex].Name; Process = $null; Stdout = $null; Stderr = $null; TimedOut = $true })
						$nextIndex++
					}
					break
				}
				while ($active.Count -lt $script:ReviewRoundScenarioMaxConcurrency -and $nextIndex -lt $cases.Count) {
					$case = $cases[$nextIndex++]
					$directory = Join-Path $scratch $case.BaseName
					[void] [IO.Directory]::CreateDirectory($directory)
					$stdout = Join-Path $directory 'stdout.txt'
					$stderr = Join-Path $directory 'stderr.txt'
					# Start-Process joins ArgumentList with spaces, so each path is quoted here.
					$process = Start-Process (Get-StaticCheckShell) -PassThru -NoNewWindow -WorkingDirectory $script:Root `
						-Environment @{ GIT_OPTIONAL_LOCKS = '0' } -RedirectStandardOutput $stdout -RedirectStandardError $stderr `
						-ArgumentList @('-NoProfile', '-NonInteractive', '-File', "`"$($case.FullName)`"", '-ScratchRoot', "`"$directory`"")
					$run = [pscustomobject] @{ Name = $case.Name; Process = $process; Stdout = $stdout; Stderr = $stderr; TimedOut = $false }
					$runs.Add($run)
					$active.Add($run)
				}
				for ($i = $active.Count - 1; $i -ge 0; $i--) {
					if ($active[$i].Process.HasExited) {
						$active[$i].Process.WaitForExit()
						$active.RemoveAt($i)
					}
				}
				if ($active.Count -gt 0 -and ($active.Count -ge $script:ReviewRoundScenarioMaxConcurrency -or $nextIndex -ge $cases.Count)) {
					Start-Sleep -Milliseconds ([int] [math]::Min(100, $remainingMs))
				}
			}
			# A case that exits non-zero or is stopped is blocked whatever FAIL lines it printed.
			foreach ($run in $runs) {
				$lines = @(if ($null -ne $run.Stdout -and (Test-Path -LiteralPath $run.Stdout)) { Get-Content -LiteralPath $run.Stdout })
				$passCount += @($lines | Where-Object { $_.StartsWith('PASS:') }).Count
				$failLines = @($lines | Where-Object { $_.StartsWith('FAIL:') })
				foreach ($line in $failLines) { $failures.Add([ordered]@{ caseFile = $run.Name; assertion = $line.Substring('FAIL:'.Length).Trim() }) }
				if ($run.TimedOut -or ($null -ne $run.Process -and $run.Process.ExitCode -ne 0)) {
					$exitCode = if ($run.TimedOut) { 'timeout' } else { $run.Process.ExitCode }
					$headings = @($lines | Where-Object { $_.StartsWith('## ') -or $_.StartsWith('### ') })
					$stderrLines = @(if ($null -ne $run.Stderr -and (Test-Path -LiteralPath $run.Stderr)) { Get-Content -LiteralPath $run.Stderr | Where-Object { $_.Trim().Length -gt 0 } })
					$failures.Add([ordered]@{
						caseFile = $run.Name
						exitCode = $exitCode
						lastStep = if ($headings.Count -gt 0) { $headings[-1].Trim() } else { $null }
						lastStderr = if ($stderrLines.Count -gt 0) { $stderrLines[-1].Trim() } else { $null }
					})
					$status = 'blocked'
				}
				elseif ($failLines.Count -gt 0 -and $status -cne 'blocked') { $status = 'fail' }
			}

			try {
				$selfTestScratch = Join-Path $scratch 'worktreecli-self-test'
				$startSelfTest = {
					param([string] $Executable)
					$start = [Diagnostics.ProcessStartInfo]::new()
					$start.FileName = $Executable
					$start.WorkingDirectory = $script:Root
					$start.UseShellExecute = $false
					$start.CreateNoWindow = $true
					$start.RedirectStandardOutput = $true
					$start.RedirectStandardError = $true
					$start.StandardErrorEncoding = $script:Utf8
					$start.Environment['GIT_OPTIONAL_LOCKS'] = '0'
					[void] $start.ArgumentList.Add('self-test')
					[void] $start.ArgumentList.Add('--scratch-root')
					[void] $start.ArgumentList.Add($selfTestScratch)
					$proc = [Diagnostics.Process]::new()
					$proc.StartInfo = $start
					try {
						if (-not $proc.Start()) { throw "Could not start $Executable self-test." }
					}
					catch {
						$proc.Dispose()
						throw
					}
					return $proc
				}

				$candidate = Join-Path $script:Root 'Temp\AgentToolsCandidate\WorktreeCli.exe'
				if (Test-Path -LiteralPath $candidate -PathType Leaf) {
					$remainingMs = [int] ($script:ReviewRoundScenarioDeadlineSeconds * 1000 - $script:RunClock.ElapsedMilliseconds)
					if ($remainingMs -le 0) {
						$failures.Add([ordered]@{ runner = 'worktreecli-self-test'; exitCode = 'timeout'; message = 'Review-round scenario deadline expired before WorktreeCli self-test could start.' })
						$status = 'blocked'
					}
					else {
						$selfTestProcess = & $startSelfTest $candidate
					}
				}
				else {
					$remainingMs = [int] ($script:ReviewRoundScenarioDeadlineSeconds * 1000 - $script:RunClock.ElapsedMilliseconds)
					if ($remainingMs -le 0) {
						$failures.Add([ordered]@{ runner = 'worktreecli-self-test'; exitCode = 'timeout'; message = 'Review-round scenario deadline expired before WorktreeCli self-test could start.' })
						$status = 'blocked'
					}
					else {
						$canonicalClaimDeadlineUtc = $script:RunStartUtc.AddSeconds($script:ReviewRoundScenarioDeadlineSeconds)
						if (-not (Get-Command Register-WorktreeCliSession -ErrorAction SilentlyContinue)) {
							Import-Module (Join-Path $PSScriptRoot 'WorktreeCliSessionExclusion.psm1') -Force -DisableNameChecking
						}
						$claimOwner = [guid]::NewGuid().ToString()
						try {
							Register-WorktreeCliSession -RepositoryRoot $script:Root -Identity $repoIdentity -Owner $claimOwner -Label 'static-checks self-test' -Worktree $script:Root -DeadlineUtc $canonicalClaimDeadlineUtc | Out-Null
							$canonicalClaimOwner = $claimOwner
						}
						catch [TimeoutException] {
							$failures.Add([ordered]@{ runner = 'worktreecli-self-test'; exitCode = 'timeout'; message = $_.Exception.Message })
							$status = 'blocked'
						}

						if ($null -ne $canonicalClaimOwner) {
							# Hold the bootstrap mutex across canonical lookup, launch, and process exit so
							# Bootstrap-AgentTools.ps1 cannot move WorktreeCli.exe aside before Start() maps it
							# or while the self-test reopens its own executable path for nested launches.
							$bootstrapLockName = "$($repoIdentity.MutexName)_AgentToolsBootstrap"
							$bootstrapLock = [Threading.Mutex]::new($false, $bootstrapLockName)
							$remainingMs = [int] [math]::Max(0, $script:ReviewRoundScenarioDeadlineSeconds * 1000 - $script:RunClock.ElapsedMilliseconds)
							try { $bootstrapLockHeld = $bootstrapLock.WaitOne($remainingMs) } catch [Threading.AbandonedMutexException] { $bootstrapLockHeld = $true }
							if (-not $bootstrapLockHeld) {
								$failures.Add([ordered]@{ runner = 'worktreecli-self-test'; exitCode = 'timeout'; message = 'Review-round scenario deadline expired waiting for the AgentTools bootstrap mutex.' })
								$status = 'blocked'
							}
							else {
								$canonical = Join-Path $script:Root 'Tools\WorktreeCli\Platforms\VisualStudio2026\Output\WorktreeCli.exe'
								if (-not (Test-Path -LiteralPath $canonical -PathType Leaf)) {
									$failures.Add([ordered]@{ runner = 'worktreecli-self-test'; message = 'WorktreeCli.exe not found in Temp\AgentToolsCandidate or Tools\WorktreeCli\Platforms\VisualStudio2026\Output.' })
									$status = 'blocked'
								}
								else {
									$remainingMs = [int] ($script:ReviewRoundScenarioDeadlineSeconds * 1000 - $script:RunClock.ElapsedMilliseconds)
									if ($remainingMs -le 0) {
										$failures.Add([ordered]@{ runner = 'worktreecli-self-test'; exitCode = 'timeout'; message = 'Review-round scenario deadline expired before WorktreeCli self-test could start.' })
										$status = 'blocked'
									}
									else {
										$selfTestProcess = & $startSelfTest $canonical
									}
								}
							}
						}
					}
				}

				if ($null -ne $selfTestProcess) {
					$selfTestStdoutStream = [IO.MemoryStream]::new()
					$stdoutTask = $selfTestProcess.StandardOutput.BaseStream.CopyToAsync($selfTestStdoutStream)
					$stderrTask = $selfTestProcess.StandardError.ReadToEndAsync()
					$remainingMs = [int] [math]::Max(0, $script:ReviewRoundScenarioDeadlineSeconds * 1000 - $script:RunClock.ElapsedMilliseconds)
					if (-not $selfTestProcess.WaitForExit($remainingMs)) {
						$selfTestProcess.Kill($true)
						$selfTestProcess.WaitForExit()
						try { [void] $stdoutTask.GetAwaiter().GetResult() } catch { }
						try { [void] $stderrTask.GetAwaiter().GetResult() } catch { }
						$failures.Add([ordered]@{ runner = 'worktreecli-self-test'; exitCode = 'timeout'; message = 'WorktreeCli self-test exceeded the review-round scenario deadline.' })
						$status = 'blocked'
					}
					else {
						$selfTestProcess.WaitForExit()
						[void] $stdoutTask.GetAwaiter().GetResult()
						$selfStdoutBytes = $selfTestStdoutStream.ToArray()
						$selfStderr = $stderrTask.GetAwaiter().GetResult()
						$selfExitCode = $selfTestProcess.ExitCode
						$selfStderrLines = @($selfStderr -split "`r?`n" | Where-Object { $_.Trim().Length -gt 0 })
						$selfLastStderr = if ($selfStderrLines.Count -gt 0) { $selfStderrLines[-1].Trim() } else { $null }
						if ($selfExitCode -notin @(0, 2)) {
							$failures.Add([ordered]@{ runner = 'worktreecli-self-test'; exitCode = $selfExitCode; lastStderr = $selfLastStderr; message = "WorktreeCli self-test exited with code $selfExitCode." })
							$status = 'blocked'
						}
						else {
							$valid = $false
							$expectedStatus = if ($selfExitCode -eq 0) { 'pass' } else { 'fail' }
							$selfCaseCount = 0
							$selfPassCount = 0
							$parsedFailures = [Collections.Generic.List[object]]::new()
							$doc = $null
							$strictUtf8 = [Text.UTF8Encoding]::new($false, $true)
							try {
								$selfStdout = $strictUtf8.GetString($selfStdoutBytes)
								$doc = [Text.Json.JsonDocument]::Parse($selfStdout)
								$rootProps = Read-StrictJsonObject $doc.RootElement @('schemaVersion', 'status', 'caseCount', 'passCount', 'failCount', 'durationMs', 'workers', 'failures')
								if ($null -ne $rootProps) {
									$schemaElem = $rootProps['schemaVersion']
									$statusElem = $rootProps['status']
									$caseVal = Read-NonNegativeJsonInt64 $rootProps['caseCount']
									$passVal = Read-NonNegativeJsonInt64 $rootProps['passCount']
									$failVal = Read-NonNegativeJsonInt64 $rootProps['failCount']
									$durationVal = Read-NonNegativeJsonInt64 $rootProps['durationMs']
									$workersVal = Read-NonNegativeJsonInt64 $rootProps['workers']
									$failuresElem = $rootProps['failures']
									if ($schemaElem.ValueKind -eq [Text.Json.JsonValueKind]::String -and $schemaElem.GetString() -ceq 'broken-engine-self-test/v1' -and
										$statusElem.ValueKind -eq [Text.Json.JsonValueKind]::String -and $statusElem.GetString() -ceq $expectedStatus -and
										$null -ne $caseVal -and $caseVal -ge 1 -and $caseVal -le [int]::MaxValue -and
										$null -ne $passVal -and $passVal -le $caseVal -and
										$null -ne $failVal -and $failVal -le $caseVal -and
										$null -ne $durationVal -and
										$null -ne $workersVal -and $workersVal -ge 1 -and $workersVal -le $caseVal -and
										$failuresElem.ValueKind -eq [Text.Json.JsonValueKind]::Array -and
										($passVal + $failVal) -eq $caseVal -and
										$failuresElem.GetArrayLength() -eq $failVal -and
										(($selfExitCode -eq 0 -and $failVal -eq 0) -or
											($selfExitCode -eq 2 -and $failVal -gt 0))) {
										$valid = $true
										foreach ($item in $failuresElem.EnumerateArray()) {
											$itemProps = Read-StrictJsonObject $item @('name', 'message')
											if ($null -eq $itemProps) {
												$valid = $false
												break
											}
											$nameElem = $itemProps['name']
											$msgElem = $itemProps['message']
											if ($nameElem.ValueKind -ne [Text.Json.JsonValueKind]::String -or
												$msgElem.ValueKind -ne [Text.Json.JsonValueKind]::String) {
												$valid = $false
												break
											}
											$nameText = $nameElem.GetString()
											$msgText = $msgElem.GetString()
											if ([string]::IsNullOrWhiteSpace($nameText) -or [string]::IsNullOrWhiteSpace($msgText)) {
												$valid = $false
												break
											}
											$parsedFailures.Add([ordered]@{
												runner = 'worktreecli-self-test'
												name = $nameText
												message = $msgText
											})
										}
										if ($valid) {
											$selfCaseCount = [int] $caseVal
											$selfPassCount = [int] $passVal
										}
									}
								}
							}
							catch {
								$valid = $false
							}
							finally {
								if ($null -ne $doc) { $doc.Dispose() }
							}
							if (-not $valid) {
								$failures.Add([ordered]@{ runner = 'worktreecli-self-test'; exitCode = $selfExitCode; lastStderr = $selfLastStderr; message = 'WorktreeCli self-test returned malformed or unexpected JSON output.' })
								$status = 'blocked'
							}
							else {
								$caseCount += $selfCaseCount
								$passCount += $selfPassCount
								foreach ($item in $parsedFailures) { $failures.Add($item) }
								if ($selfExitCode -eq 2 -and $status -cne 'blocked') { $status = 'fail' }
							}
						}
					}
				}
			}
			catch {
				$failures.Add([ordered]@{ runner = 'worktreecli-self-test'; message = $_.Exception.Message })
				$status = 'blocked'
			}
		}
		finally {
			# A case left running by an exception above would hold files in the scratch directory.
			foreach ($run in $runs) {
				if ($null -eq $run.Process -or $run.Process.HasExited) { continue }
				$run.Process.Kill($true)
				$run.Process.WaitForExit()
			}
			if ($null -ne $selfTestProcess) {
				try {
					if (-not $selfTestProcess.HasExited) {
						$selfTestProcess.Kill($true)
						$selfTestProcess.WaitForExit()
					}
				}
				catch { }
				$selfTestProcess.Dispose()
			}
			if ($null -ne $selfTestStdoutStream) { $selfTestStdoutStream.Dispose() }
			if ($null -ne $bootstrapLock) {
				try {
					if ($bootstrapLockHeld) { $bootstrapLock.ReleaseMutex() }
				}
				finally {
					$bootstrapLock.Dispose()
				}
			}
			if ($null -ne $canonicalClaimOwner) {
				try { Unregister-WorktreeCliSession -RepositoryRoot $script:Root -Identity $repoIdentity -Owner $canonicalClaimOwner -DeadlineUtc $canonicalClaimDeadlineUtc }
				catch {
					$failures.Add([ordered]@{ runner = 'worktreecli-self-test'; message = $_.Exception.Message })
					$status = 'blocked'
				}
			}
			# A scratch directory that cannot be removed is a run that could not complete, so the row reports blocked.
			try { Remove-Item -LiteralPath $scratch -Recurse -Force }
			catch {
				$failures.Add([ordered]@{ path = $scratch; message = $_.Exception.Message })
				$status = 'blocked'
			}
		}
		return New-CheckRow 'review-round-scenarios' $true $status ([ordered]@{ caseCount = $caseCount; passCount = $passCount; failures = [object[]] $failures.ToArray() })
	}
	finally {
		if ($lockHeld) { $lock.ReleaseMutex() }
		$lock.Dispose()
	}
}

function Invoke-SessionContextCheck([object] $Inventory) {
	# The two files the writer reads, and the writer itself.
	$sources = @('.agents/references/change-workflow.md', '.agents/references/risk-tiers.md', '.agents/scripts/Write-SessionWorkflowContext.ps1')
	$triggered = $false
	foreach ($entry in $Inventory.entries) {
		if ($sources -ccontains $entry.path -or $sources -ccontains $entry.oldPath) {
			$triggered = $true
			break
		}
	}
	if (-not $triggered) { return New-CheckRow 'session-context' $false 'skipped' $null }
	# The writer checks every part on every run, whatever -Part asks for, and owns the budget and the marker
	# count, so this row copies neither.
	$run = Invoke-StaticCheckProcess (Get-StaticCheckShell) @('-NoProfile', '-NonInteractive', '-File', $script:SessionContextScript, '-Part', '1') $script:Root
	$status = switch ($run.ExitCode) { 0 { 'pass' } 2 { 'fail' } default { 'blocked' } }
	return New-CheckRow 'session-context' $true $status ([ordered]@{ exitCode = $run.ExitCode; message = $run.Stderr.Trim() })
}

function Test-RoleParityPath([string] $Path) {
	if ([string]::IsNullOrEmpty($Path)) { return $false }
	return $Path.StartsWith('.agents/agents/', [StringComparison]::Ordinal) -or
		$Path.StartsWith('.claude/agents/', [StringComparison]::Ordinal) -or
		$Path.StartsWith('.codex/agents/', [StringComparison]::Ordinal)
}

function ConvertFrom-RoleYamlScalar([string] $Value) {
	if ($Value.StartsWith("'", [StringComparison]::Ordinal)) {
		if ($Value.Length -lt 2 -or -not $Value.EndsWith("'", [StringComparison]::Ordinal)) { return $null }
		$inner = $Value.Substring(1, $Value.Length - 2)
		if (($inner.Replace("''", '')).Contains("'")) { return $null }
		return $inner.Replace("''", "'")
	}
	if (-not $Value.StartsWith('"', [StringComparison]::Ordinal)) { return $Value }
	if ($Value.Length -lt 2 -or -not $Value.EndsWith('"', [StringComparison]::Ordinal)) { return $null }
	$inner = $Value.Substring(1, $Value.Length - 2)
	$builder = [Text.StringBuilder]::new($inner.Length)
	for ($i = 0; $i -lt $inner.Length; $i++) {
		$ch = $inner[$i]
		if ($ch -eq '"') { return $null }
		if ($ch -ne '\') {
			[void] $builder.Append($ch)
			continue
		}
		if ($i + 1 -ge $inner.Length) { return $null }
		$i++
		switch -CaseSensitive ([string] $inner[$i]) {
			'0' { [void] $builder.Append([char] 0) }
			'a' { [void] $builder.Append("`a") }
			'b' { [void] $builder.Append("`b") }
			't' { [void] $builder.Append("`t") }
			"`t" { [void] $builder.Append("`t") }
			'n' { [void] $builder.Append("`n") }
			'v' { [void] $builder.Append("`v") }
			'f' { [void] $builder.Append("`f") }
			'r' { [void] $builder.Append("`r") }
			'e' { [void] $builder.Append("`e") }
			' ' { [void] $builder.Append(' ') }
			'"' { [void] $builder.Append('"') }
			'/' { [void] $builder.Append('/') }
			'\' { [void] $builder.Append('\') }
			'N' { [void] $builder.Append([char] 0x0085) }
			'_' { [void] $builder.Append([char] 0x00A0) }
			'L' { [void] $builder.Append([char] 0x2028) }
			'P' { [void] $builder.Append([char] 0x2029) }
			'x' {
				if ($i + 2 -ge $inner.Length) { return $null }
				$hex = $inner.Substring($i + 1, 2)
				if ($hex -cnotmatch '^[0-9A-Fa-f]{2}\z') { return $null }
				[void] $builder.Append([char] [Convert]::ToUInt32($hex, 16))
				$i += 2
			}
			'u' {
				if ($i + 4 -ge $inner.Length) { return $null }
				$hex = $inner.Substring($i + 1, 4)
				if ($hex -cnotmatch '^[0-9A-Fa-f]{4}\z') { return $null }
				$codePoint = [Convert]::ToUInt32($hex, 16)
				if ($codePoint -ge 0xD800u -and $codePoint -le 0xDFFFu) { return $null }
				[void] $builder.Append([char]::ConvertFromUtf32([int] $codePoint))
				$i += 4
			}
			'U' {
				if ($i + 8 -ge $inner.Length) { return $null }
				$hex = $inner.Substring($i + 1, 8)
				if ($hex -cnotmatch '^[0-9A-Fa-f]{8}\z') { return $null }
				$codePoint = [Convert]::ToUInt32($hex, 16)
				if ($codePoint -gt 0x10FFFFu -or ($codePoint -ge 0xD800u -and $codePoint -le 0xDFFFu)) { return $null }
				[void] $builder.Append([char]::ConvertFromUtf32([int] $codePoint))
				$i += 8
			}
			default { return $null }
		}
	}
	return $builder.ToString()
}

function ConvertFrom-RoleMarkdown([string] $Text) {
	$lines = ($Text -replace "`r`n?", "`n") -split "`n"
	if ($lines.Count -lt 3 -or $lines[0].Trim() -cne '---') { return $null }
	$closing = -1
	for ($index = 1; $index -lt $lines.Count; $index++) {
		if ($lines[$index].Trim() -ceq '---') { $closing = $index; break }
	}
	if ($closing -lt 0) { return $null }
	$fields = @{}
	for ($index = 1; $index -lt $closing; $index++) {
		if ($lines[$index] -cmatch '^([A-Za-z0-9_-]+):\s*(.*)$') {
			$decoded = ConvertFrom-RoleYamlScalar ($Matches[2].Trim())
			if ($null -eq $decoded) { return $null }
			$fields[$Matches[1]] = $decoded
		}
	}
	if (-not $fields.ContainsKey('name') -or -not $fields.ContainsKey('description')) { return $null }
	$bodyLines = if ($closing + 1 -lt $lines.Count) { $lines[($closing + 1)..($lines.Count - 1)] } else { @() }
	$body = (($bodyLines -join ' ').Trim() -replace '\s+', ' ')
	return [ordered]@{ name = $fields['name']; description = $fields['description']; body = $body }
}

function ConvertFrom-RoleToml([string] $Text) {
	$fields = ConvertFrom-AgentTomlBasicStrings $Text
	if (-not $fields.ContainsKey('name') -or -not $fields.ContainsKey('description') -or -not $fields.ContainsKey('developer_instructions')) { return $null }
	$body = $fields['developer_instructions'].Value -replace 'Never dispatch another agent; return delegated work to the caller\.', ''
	$body = ($body.Trim() -replace '\s+', ' ')
	return [ordered]@{ name = $fields['name'].Value; description = $fields['description'].Value; body = $body }
}

function Invoke-RoleParityCheck([object] $Inventory) {
	# Inspect entries directly (including D deletions and R rename endpoints) because Get-ChangedPath skips D.
	$triggered = $false
	foreach ($entry in $Inventory.entries) {
		if ((Test-RoleParityPath $entry.path) -or (Test-RoleParityPath $entry.oldPath)) {
			$triggered = $true
			break
		}
	}
	if (-not $triggered) { return New-CheckRow 'role-parity' $false 'skipped' $null }

	$hosts = @(
		[ordered]@{ name = 'agents'; dir = '.agents/agents'; ext = '.md'; kind = 'markdown' }
		[ordered]@{ name = 'claude'; dir = '.claude/agents'; ext = '.md'; kind = 'markdown' }
		[ordered]@{ name = 'codex'; dir = '.codex/agents'; ext = '.toml'; kind = 'toml' }
	)
	$presentByHost = @{}
	foreach ($hostSpec in $hosts) {
		$presentByHost[$hostSpec.name] = [Collections.Generic.HashSet[string]]::new([string[]] @())
	}
	$roleSet = [Collections.Generic.HashSet[string]]::new([string[]] @())

	if ([string]::IsNullOrEmpty($script:HeadSha)) {
		foreach ($hostSpec in $hosts) {
			$directory = Join-Path $script:Root ($hostSpec.dir -replace '/', [IO.Path]::DirectorySeparatorChar)
			if (-not (Test-Path -LiteralPath $directory -PathType Container)) { continue }
			foreach ($file in (Get-ChildItem -LiteralPath $directory -File)) {
				if ($file.Extension -ine $hostSpec.ext) { continue }
				[void] $presentByHost[$hostSpec.name].Add($file.BaseName)
				[void] $roleSet.Add($file.BaseName)
			}
		}
	}
	else {
		# Asking for any path fills the cached head path set this enumeration then reads.
		[void] (Test-HeadPath '.agents/agents')
		foreach ($path in $script:HeadPaths) {
			foreach ($hostSpec in $hosts) {
				$prefix = "$($hostSpec.dir)/"
				if (-not $path.StartsWith($prefix, [StringComparison]::Ordinal)) { continue }
				$leaf = $path.Substring($prefix.Length)
				if ($leaf.Contains('/') -or -not $leaf.EndsWith($hostSpec.ext, [StringComparison]::OrdinalIgnoreCase)) { continue }
				$roleName = $leaf.Substring(0, $leaf.Length - $hostSpec.ext.Length)
				if ([string]::IsNullOrEmpty($roleName)) { continue }
				[void] $presentByHost[$hostSpec.name].Add($roleName)
				[void] $roleSet.Add($roleName)
			}
		}
	}

	$roleNames = @($roleSet | Sort-Object)
	$failures = [Collections.Generic.List[object]]::new()
	foreach ($roleName in $roleNames) {
		$parsed = [Collections.Generic.List[object]]::new()
		foreach ($hostSpec in $hosts) {
			$path = "$($hostSpec.dir)/$roleName$($hostSpec.ext)"
			if (-not $presentByHost[$hostSpec.name].Contains($roleName)) {
				$failures.Add([ordered]@{ role = $roleName; host = $hostSpec.name; path = $path; field = 'file'; message = "Role '$roleName' is missing '$path'." })
				continue
			}
			$text = Get-HeadText $path
			$info = if ($hostSpec.kind -ceq 'markdown') { ConvertFrom-RoleMarkdown $text } else { ConvertFrom-RoleToml $text }
			if ($null -eq $info) {
				$failures.Add([ordered]@{ role = $roleName; host = $hostSpec.name; path = $path; field = 'parse'; message = "Could not parse role '$roleName' from '$path'." })
				continue
			}
			$parsed.Add([ordered]@{ host = $hostSpec.name; path = $path; info = $info })
		}
		if ($parsed.Count -lt 2) { continue }
		foreach ($field in @('name', 'description', 'body')) {
			$expected = $parsed[0].info[$field]
			$mismatched = [Collections.Generic.List[string]]::new()
			for ($index = 1; $index -lt $parsed.Count; $index++) {
				if ($parsed[$index].info[$field] -cne $expected) {
					$mismatched.Add($parsed[$index].path)
				}
			}
			if ($mismatched.Count -gt 0) {
				$failures.Add([ordered]@{
					role = $roleName
					field = $field
					reference = $parsed[0].path
					mismatched = [string[]] $mismatched.ToArray()
					message = "Role '$roleName' differs on '$field' between '$($parsed[0].path)' and $($mismatched -join ', ')."
				})
			}
		}
	}

	$status = if ($failures.Count -eq 0) { 'pass' } else { 'fail' }
	return New-CheckRow 'role-parity' $true $status ([ordered]@{ roleCount = $roleNames.Count; failureCount = $failures.Count; failures = [object[]] $failures.ToArray() })
}

try {
	$script:Root = Get-AgentCanonicalPath $RepositoryRoot
	if (-not (Test-Path -LiteralPath $script:Root -PathType Container)) {
		Complete-StaticChecks 2 'blocked' 'static-checks.repository-root-invalid' "-RepositoryRoot must be an existing directory: '$RepositoryRoot'."
	}
	$script:SessionContextScript = Join-Path $script:Root '.agents/scripts/Write-SessionWorkflowContext.ps1'
	foreach ($composed in @($script:InventoryModule, $script:ValidateSkillScript, $script:VcxprojPairCheckScript, $script:ScenarioCommonScript, $script:SessionContextScript)) {
		if (-not (Test-Path -LiteralPath $composed -PathType Leaf)) {
			Complete-StaticChecks 2 'blocked' 'static-checks.script-missing' "A composed script is missing: '$composed'."
		}
	}
	Import-Module $script:InventoryModule -Force
	$inventory = Get-InventoryDocument
	$script:HeadSha = if ([string]::IsNullOrWhiteSpace($inventory.headSha)) { '' } else { $inventory.headSha }
	$script:PrivateProjects = [ordered]@{}
	if ($null -ne $inventory.privateProjects) {
		foreach ($repo in @(Get-AgentPrivateProjectRepositories $script:Root)) {
			if ($inventory.privateProjects.Contains($repo.Name)) {
				$entry = $inventory.privateProjects[$repo.Name]
				$script:PrivateProjects[$repo.Name] = @{
					Name = $repo.Name
					Prefix = $repo.Prefix
					Root = $repo.Root
					BaselineSha = $entry.baselineSha
					HeadSha = if ([string]::IsNullOrWhiteSpace($entry.headSha)) { '' } else { $entry.headSha }
					HeadPaths = $null
				}
			}
		}
	}

	# Every row is always present, triggered or not.
	$checks = @(
		(Invoke-ValidateSkillCheck $inventory)
		(Invoke-MarkdownLinkCheck $inventory)
		(Invoke-FileHygieneCheck $inventory)
		(Invoke-LineLengthCheck $inventory)
		(Invoke-InstructionSizeCheck $inventory)
		(Invoke-ModelNameCheck $inventory)
		(Invoke-WorkflowIncidentsCheck $inventory)
		(Invoke-CommentValueCheck $inventory)
		(Invoke-VcxprojAffinityCheck $inventory)
		(Invoke-ReviewRoundScenarioCheck $inventory)
		(Invoke-SessionContextCheck $inventory)
		(Invoke-RoleParityCheck $inventory)
	)
	$result.checks = [object[]] $checks
	$triggeredStatuses = @($checks | Where-Object { $_.triggered } | ForEach-Object { $_.status })
	if ($triggeredStatuses -ccontains 'blocked') {
		Complete-StaticChecks 2 'blocked' 'static-checks.blocked' 'A triggered static check could not run to a result.'
	}
	if ($triggeredStatuses -ccontains 'fail') {
		Complete-StaticChecks 1 'fail' 'static-checks.failed' 'A triggered static check reported findings.'
	}
	Complete-StaticChecks 0 'pass' 'ok' "Ran $($triggeredStatuses.Count) triggered static check(s); all passed."
}
catch {
	Complete-StaticChecks 1 'error' 'internal.error' $_.Exception.Message
}
