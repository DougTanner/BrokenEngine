# Claude Code SubagentStop hook, registered in .claude/settings.json. Sends a
# subagent back when its final message lacks the shared handoff form of
# .agents/references/subagent-handoff.md ## Handoffs or is at least
# $script:HandoffCharacterCap characters long. An agent type that section
# exempts from the form skips the form checks but still gets the length check.
# The form needs a line that is exactly Status: PASS, Status: NEEDS_ACTION, or
# Status: BLOCKED; a line starting with each of Findings:, Changed files:,
# Decisive checks:, Build required:, Evidence:, and Residuals:; and none of
# those field lines after the Residuals: line. The length check counts the
# whole message and, for a non-exempt type, runs only once the form passes. A
# stop the input marks as a repeat (stop_hook_active) is allowed, so a subagent
# is sent back at most once.
# Exit codes:
#   0 - allowed, including input that cannot be parsed and any unexpected
#       script error
#   2 - blocked; one stderr line names the missing or misplaced field, or the
#       over-cap length

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:Utf8 = [Text.UTF8Encoding]::new($false)
# Agent types exempt from the form checks; their messages get only the length check.
$script:ExemptAgentTypes = @('locator')
$script:FieldNames = @('Findings', 'Changed files', 'Decisive checks', 'Build required', 'Evidence', 'Residuals')
# Owns the handoff character cap; .agents/references/subagent-handoff.md ## Handoffs cites this variable.
$script:HandoffCharacterCap = 4000

function Write-Stderr([string] $Message) {
	$stderr = [Console]::OpenStandardError()
	$bytes = $script:Utf8.GetBytes($Message)
	$stderr.Write($bytes, 0, $bytes.Length)
	$stderr.Flush()
}

function Get-HandoffProblem([string] $Message) {
	$Lines = $Message -split "`r?`n"
	if (@($Lines | Where-Object { $_.TrimEnd() -cmatch '^Status: (PASS|NEEDS_ACTION|BLOCKED)$' }).Count -eq 0) {
		return 'has no line that is exactly Status: PASS, Status: NEEDS_ACTION, or Status: BLOCKED'
	}
	foreach ($field in $script:FieldNames) {
		if (@($Lines | Where-Object { $_.StartsWith("${field}:", [StringComparison]::Ordinal) }).Count -eq 0) {
			return "has no $field`: field line"
		}
	}
	$residualsIndex = 0
	while (-not $Lines[$residualsIndex].StartsWith('Residuals:', [StringComparison]::Ordinal)) { $residualsIndex++ }
	for ($j = $residualsIndex + 1; $j -lt $Lines.Count; $j++) {
		foreach ($field in $script:FieldNames) {
			if ($Lines[$j].StartsWith("${field}:", [StringComparison]::Ordinal)) { return "has its $field`: field line after Residuals:, which stays last" }
		}
	}
	if ($Message.Length -ge $script:HandoffCharacterCap) {
		return "is $($Message.Length) characters, at least the $($script:HandoffCharacterCap)-character cap; shorten the fields that push it over, or, when your skill lets you write a file, move them to a file under the overflow rule in .agents/references/subagent-handoff.md ## Handoffs"
	}
	return $null
}

try {
	$reader = [IO.StreamReader]::new([Console]::OpenStandardInput(), $script:Utf8)
	$hook = $reader.ReadToEnd() | ConvertFrom-Json
	if ($hook.stop_hook_active) { exit 0 }
	if ($script:ExemptAgentTypes -ccontains $hook.agent_type) {
		$length = ([string]$hook.last_assistant_message).Length
		if ($length -ge $script:HandoffCharacterCap) {
			Write-Stderr "Invoke-SubagentStopHook: your final message is $length characters, at least the $($script:HandoffCharacterCap)-character cap; shorten it, or move the excess to a Temp/ file cited under Evidence by the overflow rule in .agents/references/subagent-handoff.md ## Handoffs.`n"
			exit 2
		}
		exit 0
	}
	$problem = Get-HandoffProblem ([string]$hook.last_assistant_message)
	if ($problem) {
		Write-Stderr "Invoke-SubagentStopHook: your final message $problem; end with the shared handoff form in .agents/references/subagent-handoff.md ## Handoffs as your final answer.`n"
		exit 2
	}
}
catch {
	# Fail open: a hook bug must never trap a subagent; the prose rule still applies.
}
exit 0
