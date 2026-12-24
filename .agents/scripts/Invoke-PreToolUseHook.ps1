# PreToolUse hook for the Claude Code Bash, PowerShell, Write, Edit,
# NotebookEdit, and Agent tools, registered in .claude/settings.json, and for
# the Antigravity CLI run_command, write_file, and edit_file tools, registered
# in .agents/hooks.json. Reads the hook JSON from stdin and blocks the shell
# forms, out-of-worktree file writes, and incomplete Agent delegation briefs
# the repository rules forbid:
#   - directory change: cd, chdir, pushd, popd, Set-Location, sl,
#     Push-Location, or Pop-Location as a command word;
#   - -ExecutionPolicy Bypass, including the -ep and -ex... abbreviations;
#   - a .ps1 or .psm1 path rooted under the input cwd but outside <cwd>/Temp/;
#   - git stash bare, pop, save, clear, push without both -u and -m, or apply
#     without a hexadecimal SHA;
#   - sed -i/--in-place or perl -i on a file outside Temp/;
#   - a deletion whose targets are computed rather than written literally:
#     rm, rmdir, Remove-Item and its aliases, git rm, or git clean with a
#     wildcard, a [...] pair (allowed in a -LiteralPath value or a quoted Bash
#     rm argument), -Include/-Exclude/-Filter, a variable or substitution,
#     Bash brace expansion, a PowerShell (...) or splat argument, or pipeline
#     input; git clean without an exact path; find -delete or -exec rm; xargs rm;
#   - shell sleep or polling waits: sleep, Start-Sleep, or
#     [System.Threading.Thread]::Sleep / [Threading.Thread]::Sleep;
#   - Invoke-NextPlanClaim.ps1 without a numeric tool_input.timeout >= 600000
#     ms on Claude Code Bash/PowerShell;
#   - PowerShell outer-shell (Claude Code PowerShell and Antigravity CLI
#     run_command) pwsh/powershell -Command/-c with a double-quoted argument
#     containing an unescaped $, subexpression, or $true/$false/$null;
#   - Claude Code main session (no agent_id) only: git diff, unless it has an
#     option Get-ElementViolation exempts, it is piped, or the command redirects
#     standard output;
#   - out-of-worktree file writes: Claude Code subagent (non-empty agent_id)
#     Write/Edit/NotebookEdit calls and Antigravity CLI write_file/edit_file
#     calls targeting a path outside cwd (Antigravity CLI also allows writes
#     under ~/.gemini/antigravity-cli/brain);
#   - incomplete delegation task briefs: Claude Code Agent calls whose
#     tool_input.subagent_type is a lowercase role with a file at
#     .claude/agents/<subagent_type>.md and whose tool_input.prompt lacks a
#     line starting with any of the four core labels (Role:, Objective:,
#     Scope:, Governing paths:).
# Each command is tokenized per shell, so quoted text, here-strings, and heredoc
# bodies never count as commands; the script-path, deletion, claim-timeout, and
# double-quoted -Command checks still read quoted arguments. A command inside a
# quoted string (bash -c '...', pwsh -Command '...') or inside a script the
# command runs is not parsed as shell commands: the hook backs up the prose
# rules rather than replacing them.
# Exit codes:
#   0 - allowed, including every non-inspected tool
#   1 - an unexpected script error on Claude Code input; one stderr line
#       carries the error, and Claude Code still runs the call
#   2 - blocked; one stderr line names the rule and the correct form
# Antigravity CLI input (a toolCall property) always exits 0; a block is
# {"decision":"deny","reason":...} on stdout, the reason naming the rule.
# Input that is not JSON, and an unexpected error on Antigravity CLI input,
# exit 0 with the same stderr line.

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:Utf8 = [Text.UTF8Encoding]::new($false)
$script:DirectoryCommands = @('cd', 'chdir', 'pushd', 'popd', 'set-location', 'sl', 'push-location', 'pop-location')
$script:DeletionCommands = @('rm', 'rmdir', 'remove-item', 'ri', 'del', 'erase', 'rd')
$script:SleepCommands = @('sleep', 'start-sleep')
$script:ClaudeAgentsDirectory = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) '.claude\agents'
$script:TaskBriefCoreLabels = @('Role:', 'Objective:', 'Scope:', 'Governing paths:')
$script:RootedPattern = '^(?:[A-Za-z]:[\\/]|[\\/]|~(?:[\\/]|$))'
$script:ScriptPathPattern = [regex]::new('(?i)(?:^|(?<=[\s''"&=(,;|]))((?:[a-z]:[\\/]|~[\\/]|[\\/])[^\s''"<>|;&()]*\.psm?1)(?=$|[\s''",;)|&])')
$script:Messages = @{
	DirectoryChange = 'do not change the working directory (cd, Set-Location, Push-Location, or their aliases); run every command from the worktree root and address files by path.'
	ExecutionPolicy = 'never use -ExecutionPolicy Bypass; run a repository script as pwsh -NoProfile -NonInteractive -File <repo-relative script path> [arguments].'
	AbsoluteScriptPath = 'never run a repository script by absolute path; use pwsh -NoProfile -NonInteractive -File <repo-relative script path> [arguments] from the worktree root.'
	Stash = 'the git stash stack is shared by every worktree; use only git stash push -u -m <unique-tag>, git stash list, git stash apply <sha>, and git stash drop.'
	InPlaceEdit = 'do not edit files in place with sed or perl outside Temp/; change tracked files with the host Edit tool.'
	ComputedDeletion = 'delete only by exact literal paths, never by wildcard, pattern filter, pipeline, find, xargs, variable, or substitution; name each path literally (in PowerShell, -LiteralPath ''<path>''); a directory may be deleted recursively.'
	SleepPolling = 'do not use sleep, Start-Sleep, [Threading.Thread]::Sleep, or shell polling loops; use reactive wakeup, background-task notifications, or host wait/scheduling tools instead.'
	ClaimTimeout = 'Invoke-NextPlanClaim.ps1 requires a timeout parameter of at least 600000 ms.'
	DoubleQuotedCommand = 'do not pass a double-quoted -Command string with unescaped $ to pwsh or powershell from a PowerShell shell; use single-quoted -Command ''...''.'
	PatchDiff = 'the main session does not print a patch; use git diff --stat, take the content from the worker''s handoff, or ask a locator for one row per fact.'
	WriteBoundary = 'do not write or edit files outside the active session worktree.'
	IncompleteTaskBrief = 'every delegation task brief requires {0} (see .agents/references/subagent-reporting.md ## Task brief).'
}

function Write-Stderr([string] $Message) {
	$stderr = [Console]::OpenStandardError()
	$bytes = $script:Utf8.GetBytes($Message)
	$stderr.Write($bytes, 0, $bytes.Length)
	$stderr.Flush()
}

function Get-WordsFrom($Words, [int] $Start) {
	return , $Words.GetRange($Start, $Words.Count - $Start)
}

function Test-AbsoluteScriptPath([string] $Text, [string] $CwdPath) {
	$candidates = [System.Collections.Generic.List[string]]::new()
	if ($Text -match '(?i)\.psm?1$') { $candidates.Add($Text) }
	foreach ($match in $script:ScriptPathPattern.Matches($Text)) { $candidates.Add($match.Groups[1].Value) }
	foreach ($match in [regex]::Matches($Text, "(?i)'([^']+\.psm?1)'")) { $candidates.Add($match.Groups[1].Value) }
	foreach ($candidate in $candidates) {
		if ($candidate -notmatch $script:RootedPattern) { continue }
		$path = ConvertTo-ComparablePath $candidate $CwdPath
		if ((Test-UnderDirectory $path $CwdPath) -and -not (Test-UnderDirectory $path "$CwdPath/Temp")) { return $true }
	}
	return $false
}

function Test-ExecutionPolicyBypass($Words) {
	for ($j = 0; $j -lt $Words.Count; $j++) {
		if ($Words[$j].Value -notmatch '^-([A-Za-z]+)(?::(.*))?$') { continue }
		$parameter = $Matches[1].ToLowerInvariant()
		$setting = $Matches[2]
		if ($parameter -ne 'ep' -and ($parameter.Length -lt 2 -or -not 'executionpolicy'.StartsWith($parameter))) { continue }
		if ($null -eq $setting -and $j + 1 -lt $Words.Count) { $setting = $Words[$j + 1].Value }
		if ($setting -eq 'bypass') { return $true }
	}
	return $false
}

function Get-GitSubcommandIndex($Arguments) {
	for ($j = 0; $j -lt $Arguments.Count; $j++) {
		$value = $Arguments[$j].Value
		if (@('-C', '-c', '--git-dir', '--work-tree', '--namespace', '--config-env') -ccontains $value) { $j++ }
		elseif (-not $value.StartsWith('-')) { return $j }
	}
	return -1
}

function Test-UnsafeStash($Arguments) {
	if ($Arguments.Count -eq 0) { return $true }
	$subcommand = 'push'
	$options = @($Arguments | ForEach-Object Value)
	if (-not $options[0].StartsWith('-')) {
		$subcommand = $options[0].ToLowerInvariant()
		$options = @($options | Select-Object -Skip 1)
	}
	if (@('pop', 'save', 'clear') -contains $subcommand) { return $true }
	if ($subcommand -eq 'push') {
		$untracked = ($options -ccontains '-u') -or ($options -contains '--include-untracked')
		$message = @($options | Where-Object { $_ -cmatch '^-m' -or $_ -match '^--message(=|$)' }).Count -gt 0
		return -not ($untracked -and $message)
	}
	if ($subcommand -eq 'apply') { return @($options | Where-Object { $_ -match '^[0-9a-f]{7,40}$' }).Count -eq 0 }
	return $false
}

function Test-InPlaceEdit([string] $Name, $Arguments, [string] $CwdPath) {
	$inPlace = $false
	$hasScript = $false
	$files = [System.Collections.Generic.List[string]]::new()
	for ($j = 0; $j -lt $Arguments.Count; $j++) {
		$value = $Arguments[$j].Value
		if ($Name -eq 'sed') {
			if ($value -cmatch '^-[Enrsuz]*i' -or $value -match '^--in-place(=|$)') { $inPlace = $true; continue }
			if (@('-e', '-f', '--expression', '--file') -ccontains $value) { $hasScript = $true; $j++; continue }
			if ($value -match '^--(expression|file)=') { $hasScript = $true; continue }
		}
		else {
			if ($value -cmatch '^-[aclnpsuwTtUWX0-9]*i') { $inPlace = $true; continue }
			if ($value -cmatch '^-[A-Za-z]*[eE]$') { $hasScript = $true; $j++; continue }
		}
		if ($value.StartsWith('-') -and $value.Length -gt 1) { continue }
		$files.Add($value)
	}
	if (-not $inPlace) { return $false }
	if (-not $hasScript -and $files.Count -gt 0) { $files.RemoveAt(0) }
	foreach ($file in $files) {
		if (-not (Test-UnderDirectory (ConvertTo-ComparablePath $file $CwdPath) "$CwdPath/Temp")) { return $true }
	}
	return $false
}

function Test-GitCleanPath($Arguments) {
	for ($j = 0; $j -lt $Arguments.Count; $j++) {
		$value = $Arguments[$j].Value
		if ($value -eq '--') { return $j + 1 -lt $Arguments.Count }
		if ($value -ceq '-e' -or $value -eq '--exclude') { $j++ }
		elseif (-not $value.StartsWith('-')) { return $true }
	}
	return $false
}

function Test-ComputedTarget($Arguments, [bool] $IsBash, [bool] $IsGit) {
	$literalNext = $false
	foreach ($word in $Arguments) {
		$isLiteral = $literalNext
		$literalNext = $false
		if (-not $IsBash -and -not $IsGit -and $word.Raw -match '^-([A-Za-z]+)(:?)') {
			$parameter = $Matches[1].ToLowerInvariant()
			if ($parameter.Length -ge 2 -and ('include'.StartsWith($parameter) -or 'exclude'.StartsWith($parameter) -or 'filter'.StartsWith($parameter))) { return $true }
			$isLiteralPath = $parameter -eq 'lp' -or $parameter -eq 'pspath' -or 'literalpath'.StartsWith($parameter)
			if ($Matches[2]) { $isLiteral = $isLiteralPath } else { $literalNext = $isLiteralPath }
		}
		elseif ($isLiteral -and $word.Raw.EndsWith(',')) { $literalNext = $true }
		if ($word.Value.IndexOfAny([char[]]'*?') -ge 0) { return $true }
		# Bash rm reads [...] inside quotes literally; PowerShell -Path and Git pathspecs expand it even quoted.
		$bracketText = if ($IsBash -and -not $IsGit) { $word.View } elseif ($isLiteral) { '' } else { $word.Value }
		if ($bracketText -match '\[[^\]]*\]') { return $true }
		if ($word.HasVariable -or $word.HasSubstitution) { return $true }
		if ($IsBash -and $word.View -match '\{[^{}]*(,|\.\.)[^{}]*\}') { return $true }
		if (-not $IsBash -and $word.IsSplat) { return $true }
	}
	return $false
}

function Test-ComputedDeletion($Element, $Arguments, [bool] $IsBash) {
	$name = $Element.Name
	if ($name -eq 'find') {
		for ($j = 0; $j -lt $Arguments.Count; $j++) {
			$value = $Arguments[$j].Value
			if ($value -ceq '-delete') { return $true }
			if (@('-exec', '-execdir', '-ok', '-okdir') -ccontains $value -and $j + 1 -lt $Arguments.Count -and
				$script:DeletionCommands -contains $Arguments[$j + 1].Value) { return $true }
		}
		return $false
	}
	if ($name -eq 'xargs') {
		for ($j = 0; $j -lt $Arguments.Count; $j++) {
			$value = $Arguments[$j].Value
			if ($script:DeletionCommands -contains $value) { return $true }
			if ($value -eq 'git' -and $j + 1 -lt $Arguments.Count -and @('rm', 'clean') -contains $Arguments[$j + 1].Value) { return $true }
		}
		return $false
	}
	$isGit = $name -eq 'git'
	if ($isGit) {
		$index = Get-GitSubcommandIndex $Arguments
		if ($index -lt 0 -or @('rm', 'clean') -notcontains $Arguments[$index].Value) { return $false }
		$subcommand = $Arguments[$index].Value
		$Arguments = Get-WordsFrom $Arguments ($index + 1)
		if ($subcommand -eq 'clean' -and -not (Test-GitCleanPath $Arguments)) { return $true }
	}
	elseif ($script:DeletionCommands -notcontains $name) { return $false }
	if ($Element.PrecededBy -eq '|' -or $Element.FollowedBy -eq '(') { return $true }
	return Test-ComputedTarget $Arguments $IsBash $isGit
}

function Test-SleepCommand($Element) {
	return ($script:SleepCommands -contains $Element.Name) -or ($Element.Name -match '^\[(?:system\.)?threading\.thread\]::sleep$')
}

function Test-ClaimInvocation($Element, $Arguments) {
	if ($Element.Name -match '(?:^|[\\/])invoke-nextplanclaim\.ps1$') { return $true }
	if ($Element.Name -ne 'pwsh' -and $Element.Name -ne 'powershell') { return $false }
	for ($j = 0; $j -lt $Arguments.Count; $j++) {
		$word = $Arguments[$j]
		if ($word.Raw -match '^-([A-Za-z]+)(?:(:)|$)') {
			$parameter = $Matches[1].ToLowerInvariant()
			$hasColon = [bool] $Matches[2]
			if ('file'.StartsWith($parameter)) {
				$target = ''
				if ($hasColon) { $target = $word.Value.Substring($word.Value.IndexOf(':') + 1) }
				elseif ($j + 1 -lt $Arguments.Count) { $target = $Arguments[$j + 1].Value }
				return $target -match '(?:^|[\\/])invoke-nextplanclaim\.ps1$'
			}
			if ($parameter -eq 'c' -or ($parameter.Length -ge 4 -and 'command'.StartsWith($parameter))) {
				if ($hasColon -and $word.Value.Substring($word.Value.IndexOf(':') + 1) -match 'invoke-nextplanclaim\.ps1') { return $true }
				for ($k = $j + 1; $k -lt $Arguments.Count; $k++) {
					if ($Arguments[$k].Value -match 'invoke-nextplanclaim\.ps1') { return $true }
				}
				return $false
			}
			continue
		}
		if ($word.Value -match '\.ps1$') { return $word.Value -match '(?:^|[\\/])invoke-nextplanclaim\.ps1$' }
	}
	return $false
}

function Test-DoubleQuotedPwshCommand($Element, $Arguments) {
	if ($Element.Name -ne 'pwsh' -and $Element.Name -ne 'powershell') { return $false }
	for ($j = 0; $j -lt $Arguments.Count; $j++) {
		$word = $Arguments[$j]
		if ($word.Raw -notmatch '^-([A-Za-z]+)(?:(:)|$)') {
			if ($word.Value -match '\.ps1$') { return $false }
			continue
		}
		$parameter = $Matches[1].ToLowerInvariant()
		if ('file'.StartsWith($parameter)) { return $false }
		if ($parameter -ne 'c' -and ($parameter.Length -lt 4 -or -not 'command'.StartsWith($parameter))) { continue }
		if ($Matches[2]) {
			if ($word.Raw -match '^-[A-Za-z]+:"') {
				return $word.HasVariable -or $word.HasSubstitution -or ($word.View -match '\$(?:true|false|null)\b')
			}
			return $false
		}
		if ($j + 1 -ge $Arguments.Count) { return $false }
		$next = $Arguments[$j + 1]
		return $next.Raw.StartsWith('"') -and ($next.HasVariable -or $next.HasSubstitution -or ($next.View -match '\$(?:true|false|null)\b'))
	}
	return $false
}

function Get-OptionalProperty($Object, [string] $Name) {
	if ($null -eq $Object) { return $null }
	$prop = $Object.PSObject.Properties[$Name]
	if ($null -eq $prop) { return $null }
	return $prop.Value
}

function Test-AllowedWritePath([string] $TargetPath, [string] $CwdPath, [bool] $IsAntigravity) {
	if ([string]::IsNullOrWhiteSpace($CwdPath)) { return $true }
	$cwdComparable = ConvertTo-ComparablePath $CwdPath $CwdPath
	$targetComparable = ConvertTo-ComparablePath $TargetPath $cwdComparable
	if (Test-UnderDirectory $targetComparable $cwdComparable) { return $true }
	if ($IsAntigravity) {
		$brainComparable = ConvertTo-ComparablePath '~/.gemini/antigravity-cli/brain' $cwdComparable
		if (Test-UnderDirectory $targetComparable $brainComparable) { return $true }
	}
	return $false
}

function Get-AgentBriefViolation($ToolInput) {
	$subagentType = Get-OptionalProperty $ToolInput 'subagent_type'
	if ($subagentType -isnot [string] -or $subagentType -cnotmatch '^[a-z][a-z0-9-]*\z') { return $null }
	if (-not (Test-Path -LiteralPath (Join-Path $script:ClaudeAgentsDirectory "$subagentType.md") -PathType Leaf)) { return $null }
	$prompt = Get-OptionalProperty $ToolInput 'prompt'
	$lines = if ($prompt -is [string]) { @($prompt -split '\r?\n') } else { @() }
	$missing = [System.Collections.Generic.List[string]]::new()
	foreach ($label in $script:TaskBriefCoreLabels) {
		if (-not ($lines -like "$label*")) { $missing.Add($label) }
	}
	if ($missing.Count -eq 0) { return $null }
	return $script:Messages.IncompleteTaskBrief -f ($missing -join ', ')
}

function Get-ElementViolation($Element, [bool] $IsBash, [string] $CwdPath, [bool] $RequireClaimTimeout, [bool] $RefusePatchDiff) {
	foreach ($word in $Element.Words) {
		if (Test-AbsoluteScriptPath $word.Value $CwdPath) { return $script:Messages.AbsoluteScriptPath }
	}
	if ($Element.CommandIndex -lt 0) { return $null }
	$name = $Element.Name
	$arguments = Get-WordsFrom $Element.Words ($Element.CommandIndex + 1)
	if ($script:DirectoryCommands -contains $name) { return $script:Messages.DirectoryChange }
	if (Test-SleepCommand $Element) { return $script:Messages.SleepPolling }
	if (Test-ExecutionPolicyBypass $arguments) { return $script:Messages.ExecutionPolicy }
	if ($RequireClaimTimeout -and (Test-ClaimInvocation $Element $arguments)) { return $script:Messages.ClaimTimeout }
	if (-not $IsBash -and (Test-DoubleQuotedPwshCommand $Element $arguments)) { return $script:Messages.DoubleQuotedCommand }
	if ($name -eq 'git') {
		$index = Get-GitSubcommandIndex $arguments
		if ($index -ge 0 -and $arguments[$index].Value -eq 'stash' -and (Test-UnsafeStash (Get-WordsFrom $arguments ($index + 1)))) {
			return $script:Messages.Stash
		}
		if ($RefusePatchDiff -and $index -ge 0 -and $arguments[$index].Value -eq 'diff' -and $Element.FollowedBy -ne '|' -and
			@((Get-WordsFrom $arguments ($index + 1)) | Where-Object { $_.Value -cmatch '^--(?:stat|shortstat|numstat|name-only|name-status|quiet|check|output)(?:=|$)' }).Count -eq 0) {
			return $script:Messages.PatchDiff
		}
	}
	if (($name -eq 'sed' -or $name -eq 'perl') -and (Test-InPlaceEdit $name $arguments $CwdPath)) { return $script:Messages.InPlaceEdit }
	if (Test-ComputedDeletion $Element $arguments $IsBash) { return $script:Messages.ComputedDeletion }
	return $null
}

function Get-ShellRuleViolation([string] $Command, [bool] $IsBash, [string] $Cwd, [bool] $RequireClaimTimeout, [bool] $IsMainSession) {
	$tokenLists = (Get-ShellTokenLists $Command $IsBash).TokenLists
	$cwdPath = ConvertTo-ComparablePath $Cwd $Cwd
	for ($j = 0; $j -lt $tokenLists.Count; $j++) {
		$elements = Get-ShellElements $tokenLists[$j] $IsBash
		# Operator tokens are plain strings, on which strict mode throws for RedirectOperator.
		$refusePatchDiff = $IsMainSession -and
			@($tokenLists[$j] | Where-Object { $_ -isnot [string] -and $_.RedirectOperator -match '^[1*&]?>' }).Count -eq 0
		foreach ($element in $elements) {
			$message = Get-ElementViolation $element $IsBash $cwdPath $RequireClaimTimeout $refusePatchDiff
			if ($message) { return $message }
		}
	}
	return $null
}

# Claude Code shows a hook's stderr only after a non-zero exit, and exit 1
# still runs the call; nothing documents what Antigravity CLI does on exit 1,
# so its input and anything that fails before the input form is known exit 0.
$errorExitCode = 0
try {
	$reader = [IO.StreamReader]::new([Console]::OpenStandardInput(), $script:Utf8)
	$hook = $reader.ReadToEnd() | ConvertFrom-Json
	# A property test, not a read: strict mode throws on a missing property, and
	# the fail-open catch would then allow every Claude Code command.
	$isAntigravity = [bool] $hook.PSObject.Properties['toolCall']
	if (-not $isAntigravity) { $errorExitCode = 1 }
	Import-Module (Join-Path $PSScriptRoot 'AgentShellLexer.psm1')
	$cwd = Get-OptionalProperty $hook 'cwd'
	$cwdText = if ($cwd -is [string]) { $cwd } else { '' }
	$message = $null
	if ($isAntigravity) {
		$toolCall = Get-OptionalProperty $hook 'toolCall'
		$toolName = Get-OptionalProperty $toolCall 'name'
		$toolArgs = Get-OptionalProperty $toolCall 'args'
		if ($toolName -ceq 'run_command') {
			$command = Get-OptionalProperty $toolArgs 'CommandLine'
			if ($command -isnot [string]) { exit 0 }
			# Antigravity CLI runs run_command in PowerShell 7.
			$message = Get-ShellRuleViolation $command $false $cwdText $false $false
		}
		elseif (@('write_file', 'edit_file') -ccontains $toolName) {
			$targetPath = Get-OptionalProperty $toolArgs 'Path'
			if ($targetPath -is [string] -and -not [string]::IsNullOrWhiteSpace($targetPath) -and -not (Test-AllowedWritePath $targetPath $cwdText $true)) {
				$message = $script:Messages.WriteBoundary
			}
		}
		else { exit 0 }
		if ($message) {
			$stdout = [Console]::OpenStandardOutput()
			$bytes = $script:Utf8.GetBytes((ConvertTo-Json -Compress ([ordered]@{ decision = 'deny'; reason = "Invoke-PreToolUseHook: $message" })))
			$stdout.Write($bytes, 0, $bytes.Length)
			$stdout.Flush()
		}
		exit 0
	}
	$toolName = Get-OptionalProperty $hook 'tool_name'
	$toolInput = Get-OptionalProperty $hook 'tool_input'
	$agentId = Get-OptionalProperty $hook 'agent_id'
	$isMainSession = $agentId -isnot [string] -or [string]::IsNullOrWhiteSpace($agentId)
	if (@('Bash', 'PowerShell') -ccontains $toolName) {
		$command = Get-OptionalProperty $toolInput 'command'
		if ($command -isnot [string]) { exit 0 }
		$timeout = Get-OptionalProperty $toolInput 'timeout'
		$hasValidTimeout = ($timeout -is [int] -or $timeout -is [long] -or $timeout -is [double] -or $timeout -is [decimal]) -and $timeout -ge 600000
		$message = Get-ShellRuleViolation $command ($toolName -eq 'Bash') $cwdText (-not $hasValidTimeout) $isMainSession
	}
	elseif (@('Write', 'Edit', 'NotebookEdit') -ccontains $toolName) {
		if ($isMainSession) { exit 0 }
		$pathProperty = if ($toolName -ceq 'NotebookEdit') { 'notebook_path' } else { 'file_path' }
		$targetPath = Get-OptionalProperty $toolInput $pathProperty
		if ($targetPath -is [string] -and -not [string]::IsNullOrWhiteSpace($targetPath) -and -not (Test-AllowedWritePath $targetPath $cwdText $false)) {
			$message = $script:Messages.WriteBoundary
		}
	}
	elseif ($toolName -ceq 'Agent') {
		$message = Get-AgentBriefViolation $toolInput
	}
	else { exit 0 }
	if ($message) {
		Write-Stderr "Invoke-PreToolUseHook: $message`n"
		exit 2
	}
}
catch {
	# Fail open: a hook bug must never block shell use; the prose rules still apply.
	Write-Stderr "Invoke-PreToolUseHook: $(($_.Exception.Message -replace '\s+', ' ').Trim())`n"
	exit $errorExitCode
}
exit 0
