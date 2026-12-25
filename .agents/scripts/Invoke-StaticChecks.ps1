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
# `.agents/agents/`, `.claude/agents/`, or `.codex/agents/` file. `workflow-incidents` triggers when any
# entry under `Documents/Investigations/ChangeWorkflow/WorkflowIncidents/` or any private project's
# `Projects/<Project>/Documents/Investigations/ChangeWorkflow/WorkflowIncidents/` changes (additions,
# modifications, deletions, or renames), validating every head-side file under each triggered directory as a
# `<hash16>.json` object with exact non-empty single-line fields `{ owner, symptom, date, sessionBranch,
# evidence }`, matching the normalized `(owner, symptom, sessionBranch)` SHA-256 prefix with no duplicate
# keys per store.
# `comment-values` fails on a `//` comment in an added line of a changed `cpp`, `dual-language-header`, or
# `glsl` entry that copies a `k`-prefixed constant's value (`CommentValuePattern`), splitting each line
# with AgentScriptCommon's C++ token pattern so a `//` inside a literal is not a comment.
# `vcxproj-affinity` runs the project-pair validator (`-AllGameProjects`) when a discovered game project's
# `.vcxproj`/`.vcxproj.filters`, a `.h`/`.cpp` under a discovered game project, `Engine/Source/`,
# `Engine/Data/Shaders/`, or `Common/`, or the validator/affinity/discovery scripts change.
# `worktreecli-self-test` runs `WorktreeCli.exe self-test` (resolved candidate-first from
# `Temp\AgentToolsCandidate\WorktreeCli.exe`, then canonical
# `Tools\WorktreeCli\Platforms\VisualStudio2026\Output\WorktreeCli.exe` under a transient WorktreeCli
# operation claim and the repository's AgentTools bootstrap mutex both held from canonical lookup
# through process exit) with one scratch directory under the worktree's `Temp/` as its scratch root, when a
# path under `Tools/WorktreeCli/` or `Tools/ToolCommon/`, or `Common/ProcessPriority.h`, changes; a self-test
# still running `WorktreeCliSelfTestDeadlineSeconds` after the run started is stopped and blocks the row, so
# the run reports inside the host's foreground limit. The row runs under a lock that the runner's runs share
# across the repository's worktrees under the same Windows account (the mutex name carries the account SID and
# the Git common-directory hash): while another such run holds it, the row waits inside that same deadline,
# and reports `blocked` with no self-test started only when the deadline passes during the wait. Exit 0 with
# valid `broken-engine-self-test/v1` JSON reports `pass` and exit 2 reports `fail`, adding `name` and
# `message` entries; timeout, missing binary, malformed or inconsistent JSON, or any other non-zero exit
# reports `blocked` with an entry carrying `message` and, when available, `exitCode` and `lastStderr`. A
# canonical claim release or scratch removal that fails afterward turns either result into `blocked`, adding
# an entry carrying `message`.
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
# from refreshing the index); `worktreecli-self-test` writes its scratch directory under `Temp/` (which it
# removes) and, on canonical `WorktreeCli.exe` fallback, updates its transient claim in the
# `LOCALAPPDATA\BrokenEngineLocks` ledger, so under a read-only sandbox it reports `blocked`. Stdout carries
# compact UTF-8 plain text: one single-line verdict (`<STATUS> <code>: <message> [triggered (<count>): <names or none>]`,
# or `<STATUS> <code>: <message>` on setup failure or internal error, with `\r`/`\n` escaped in `<message>`),
# report-only `instruction-size` `netTokens` summary and per-file token deltas when triggered, and, for
# failing or blocked checks only, a uniform `<name> (<status>):` header followed by every populated scalar
# detail field (including `line-length`'s enforced `limit`) and failure detail lines. The run passes (exit 0)
# when no triggered check fails or is blocked, including when none triggers; otherwise it exits 2 if any
# triggered check is blocked, else 1. A setup failure (invalid root, missing composed script, unavailable
# inventory) exits 2 with status `BLOCKED`, and an unexpected error exits 1 with status `ERROR`. `-RepositoryRoot` defaults to the
# checkout root containing this script (`$PSScriptRoot\..\..`). `-Head <commit>` selects the changed
# files from a committed head instead of the working tree, and `-IncludeUntracked` adds the untracked
# files when checking the working tree. `markdown-links`, `file-hygiene`, `line-length`,
# `instruction-size`, `model-names`, `workflow-incidents`, `comment-values`, and `role-parity` read content
# from that commit; `validate-skill`, `vcxproj-affinity`, `worktreecli-self-test`, and `session-context`
# run against the working tree.
# Every Git read of a Projects/<Name>/ private-project entry runs in that session clone, against the inventory's
# `privateProjects.<Name>` baseline and head.
# In-process callers import .agents/scripts/StaticChecks.psm1 and call Invoke-StaticChecks and
# Format-StaticChecksOutput directly without writing stdout/stderr or calling exit.
[CmdletBinding()]
param(
	[string] $RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..')),
	[Parameter(Mandatory)][string] $Baseline,
	[string] $Head,
	[switch] $IncludeUntracked
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:MaximumMessageLength = 256
$script:Utf8 = [Text.UTF8Encoding]::new($false)

function Write-StaticChecksStdout([string] $Text) {
	$stream = [Console]::OpenStandardOutput()
	$bytes = $script:Utf8.GetBytes($Text)
	$stream.Write($bytes, 0, $bytes.Length)
	$stream.Flush()
}

try {
	Import-Module (Join-Path $PSScriptRoot 'StaticChecks.psm1') -Force
	$invokeParams = @{
		RepositoryRoot = $RepositoryRoot
		Baseline = $Baseline
	}
	if ($PSBoundParameters.ContainsKey('Head')) { $invokeParams.Head = $Head }
	if ($IncludeUntracked) { $invokeParams.IncludeUntracked = $true }
	$result = Invoke-StaticChecks @invokeParams
	Write-StaticChecksStdout (Format-StaticChecksOutput $result)
	exit $result.exitCode
}
catch {
	$message = if ($null -eq $_.Exception.Message) { '' } else { $_.Exception.Message.Replace("`r", '\r').Replace("`n", '\n') }
	if ($message.Length -gt $script:MaximumMessageLength) { $message = $message.Substring(0, $script:MaximumMessageLength) }
	Write-StaticChecksStdout "ERROR internal.error: $message`n"
	exit 1
}
