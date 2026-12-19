<#
.SYNOPSIS
	Run one routed review task ($routes, read-only sandbox) or opt-in write-capable worker task
	($workerRoutes, workspace-write sandbox) on Codex headless in a worktree from a non-Codex host
	and capture its result.

	-Skill and optional -Mode select one entry from $routes (review precedence) or $workerRoutes
	(implementer -> regular), which fixes the $presets model/effort pair. Unrouted skills or modes
	fail before spawning Codex. -CheckModels checks the presets' models instead of launching;
	-ListRoutes prints each routed review <skill>[:<mode>] from $routes ($workerRoutes excluded)
	without launching.

.NOTES
	Auth/billing: Codex uses ChatGPT sign-in by default -> ChatGPT subscription quota, NOT metered
	OpenAI API credits (verify with `codex login status`). The wrapper refuses an inherited
	OPENAI_API_KEY so the child cannot bill the API instead.
	Runs use the standard service tier. $serviceTier below switches them to Codex's fast tier
	(~1.5x speed for ~2.5x subscription credit burn); if the model does not advertise that tier
	Codex warns and runs standard.

	One-call contract: a launch call (-Skill [-Mode]/-Worktree/-PromptFile/-OutFile, optional
	-SharedPromptFile) resolves the route via Resolve-CodexRoute ($routes takes precedence over
	$workerRoutes), validates the resolved role's .codex/agents/<role>.toml developer_instructions
	(reviewer.toml for $routes, implementer.toml for $workerRoutes), starts Codex detached (passing
	--sandbox read-only for $routes or --sandbox workspace-write for $workerRoutes and -c
	developer_instructions=<toml-value>), then waits up to -WaitBudgetSeconds (default 540; 0 waits
	without a deadline until the run exits) and returns a single-line JSON receipt naming the run
	identifier and its status. With -SharedPromptFile the prompt is that file's bytes, two line
	feeds, then -PromptFile's bytes, joined once at launch. Review routes ($routes) append
	$promptEnding to stdin; worker routes ($workerRoutes) send the prompt bytes unmodified. A
	completed receipt is followed by the line `--- findings ---` and then the output body. Worker
	routes emit outFile bytes verbatim; review routes compact unambiguous shared-handoff results
	that pass (`PASS` verdict, `Status` `PASS`) or request changes (`CHANGES-REQUIRED` verdict,
	`Status` `NEEDS_ACTION`) via Format-CodexStdout: a `Launcher note:` line opens the body and
	names the sections left out, empty ones marked; `Findings` and `Residuals` are left out for
	either verdict, only when both are empty; and `Decisive checks` is kept for `next-plan-review`,
	non-`pass` `next-plan-checkpoint-review`, and deferred `verify-acceptance`. The full handoff
	always stays verbatim at `outFile` to consult or forward; read a dropped section there, such as a
	`Decisive checks` row, when a kept row cites it.
	Every other review run (blocked, incomplete, not a shared
	handoff, or whose verdict and `Status` disagree) gets the out-file's bytes verbatim. Completed
	review stdout always ends with a trailing newline (appended on stdout when `outFile` lacks one)
	while `outFile` itself stays verbatim on disk. If a non-zero budget expires with the run still alive
	the receipt reports running, and one further -Wait <run identifier> call resumes the wait after
	the launching call exits. Both calls must be in a host context where the worker survives the
	launching call and the run records are visible.

	Stall timeout: each codex exec attempt enforces a stderr-inactivity bound ($stallTimeoutSeconds,
	600 s). If stderr produces no bytes for that duration, Invoke-CodexAttempt terminates the codex
	process tree and fails the run with a stall reason (appending the last `ERROR:` stderr line,
	falling back to the last non-empty stderr line, capped at 200 characters, when present).

	Receipt fields: schemaVersion (broken-engine-codex-run/v2); status (completed, malformed,
	failed, or running); runId; skill (routed skill name, null when unavailable or incompatible);
	mode (optional sub-mode, null when omitted, unavailable, or incompatible); noRetry (true when
	launched with -NoRetry or on a $workerRoutes route); outFile (absolute out-file path, null when
	unavailable or incompatible); exitCode (Codex's exit code, null while running, unavailable, or
	incompatible); retried (true when a second attempt ran); reason (null, or the malformed or
	failed cause).

	Shape check and retry: for review routes ($routes), a Codex exit of 0 whose result does not end
	in the verdict line $promptEnding mandates is malformed. The detached run then feeds the same
	unchanged prompt to Codex a second time, publishing the first attempt's bytes to the <out>
	sibling ending in -attempt1. Only the final attempt's bytes reach <out>. A receipt reports
	retried, and status malformed when the final attempt still lacks that line; a malformed receipt
	carries no separator and no result, so drafting notes never reach the caller. -NoRetry makes a
	review run perform exactly one attempt. Worker routes ($workerRoutes) always run a single
	attempt (noRetry: true) and skip $promptEnding and verdict checking; on exit 0, InternalRun
	reads the staging file once and marks the run malformed if the file is missing/unreadable,
	empty/whitespace-only, or fails to publish. Before emitting a completed receipt, Wait-Run reads
	outFile once and instead emits a failed receipt (without `--- findings ---`) if outFile is
	missing/unreadable (any route) or empty/whitespace-only (worker routes).

	Exit codes (launch and -Wait calls; -ListRoutes and -CheckModels below): 0 for every wait whatever
	its status; 126 if an inherited OPENAI_API_KEY is refused, 127 if the codex CLI is not found, 1 for
	an unrouted -Skill/-Mode, a launch brief (the -PromptFile bytes, or the -SharedPromptFile join)
	that has no line starting with `Role:` or no line starting with `Governing paths:`, or any other
	script error. None of these retry. When the codex CLI itself
	exits non-zero, or when the detached run ends without publishing a result, the failed receipt's
	reason carries the last `ERROR:` stderr line (falling back to the last non-empty stderr line)
	capped at 200 characters, with the full stderr retained as <runId>.stderr.txt beside the run
	records; when stderr is empty it stays `codex exited <n>` or `detached run ended without
	publishing a result; exit code unavailable`. How the caller reports a non-zero exit or a failed or
	malformed status is `.agents/references/codex-bridge.md`, `## Rules` (or `## Write-capable workers`
	for worker routes).

	-ListRoutes prints one `<skill>[:<mode>]` line per $routes entry sorted ordinally ($workerRoutes
	excluded) and exits 0 in any environment.

	-CheckModels runs one bounded-timeout `codex app-server --stdio` JSON-RPC session querying
	`model/list` (`includeHidden: true`, paging `nextCursor`, treating `hidden: false` as listed)
	and `account/rateLimits/read`, and prints one compact JSON receipt: schemaVersion
	(broken-engine-codex-models/v1); status (pass, blocked, or error); checks, one row per slug with
	slug, newest, and reason (null when it passes); message (null, or the error cause). A slug is
	blocked when the catalog lacks it, or when a listed (`hidden: false`) slug of the same
	gpt-<version>-<family> carries a numerically higher version; hidden entries never block. An
	exhausted usage limit or any probe failure fails closed with status error (exit 1). Exit 0
	pass, 2 blocked, 1 error.
#>
[CmdletBinding(DefaultParameterSetName = 'Launch')]
param(
	[Parameter(Mandatory, ParameterSetName = 'Launch')]
	[Parameter(Mandatory, ParameterSetName = 'InternalRun')]
	[string] $Skill,                                      # routed review skill from $routes or worker route from $workerRoutes

	[Parameter(ParameterSetName = 'Launch')]
	[Parameter(ParameterSetName = 'InternalRun')]
	[string] $Mode = '',                                  # optional sub-mode for multi-mode entries in $routes or $workerRoutes

	[Parameter(Mandatory, ParameterSetName = 'Launch')]
	[Parameter(Mandatory, ParameterSetName = 'InternalRun')]
	[string] $Worktree,                                   # session worktree checkout Codex runs in (codex -C)

	[Parameter(Mandatory, ParameterSetName = 'Launch')]
	[Parameter(Mandatory, ParameterSetName = 'InternalRun')]
	[string] $PromptFile,                                 # file holding the caller-written prompt (fed on stdin)

	[Parameter(ParameterSetName = 'Launch')]
	[string] $SharedPromptFile = '',                      # optional round-shared brief sent before -PromptFile; joined at launch

	[Parameter(Mandatory, ParameterSetName = 'Launch')]
	[Parameter(Mandatory, ParameterSetName = 'InternalRun')]
	[string] $OutFile,                                    # Codex writes its final message here, complete or not at all

	[Parameter(ParameterSetName = 'Launch')]
	[Parameter(ParameterSetName = 'InternalRun')]
	[switch] $NoRetry,                                    # spend no in-process retry: exactly one Codex attempt

	[Parameter(Mandatory, ParameterSetName = 'InternalRun')]
	[ValidateSet('plan', 'regular')]
	[string] $Agent,                                      # $presets entry resolved from $routes or $workerRoutes; internal only

	[Parameter(Mandatory, ParameterSetName = 'Wait')]
	[string] $Wait,                                       # run identifier from a running receipt

	[Parameter(ParameterSetName = 'Launch')]
	[Parameter(ParameterSetName = 'Wait')]
	[ValidateRange(0, [int]::MaxValue)]
	[int] $WaitBudgetSeconds = 540,                       # wait deadline in seconds (540 stays 60s under a 600s cap; 0 waits without a deadline)

	[Parameter(Mandatory, ParameterSetName = 'CheckModels')]
	[switch] $CheckModels,                                # check the $presets models; never launches

	[Parameter(Mandatory, ParameterSetName = 'ListRoutes')]
	[switch] $ListRoutes,                                 # print routed skill[:mode] keys; never launches

	[Parameter(Mandatory, ParameterSetName = 'InternalRun')]
	[string] $InternalRunId                               # detached-run mode: launched by this script, never by a caller
)

$ErrorActionPreference = 'Stop'

$runSchemaVersion = 'broken-engine-codex-run/v2'

$waitSleepSeconds = 5

# Calibrated above observed healthy mid-run stderr silence gaps; an attempt silent on stderr this long is killed.
$stallTimeoutSeconds = 600

# 'default' or 'fast'. Fast is disabled for now; set 'fast' to re-enable it (see .NOTES for the cost).
$serviceTier = 'default'

# Appended to every review launch's prompt ($routes only; skipped for $workerRoutes), so the
# caller's brief never carries it and a native fallback reviewer, which can write Temp/, gets that
# brief unchanged.
$promptEnding = @'
This run is `read-only` and cannot write the worktree's `Temp/` or `$env:TEMP`, so keep your
handoff within the `.agents/references/subagent-handoff.md` `## Handoffs` shared character cap
without `Temp/` overflow writes; the launcher captures your full output. End with `PASS`,
`CHANGES-REQUIRED: <n>`, or `BLOCKED: <reason>` as the last non-empty line after the complete
handoff or lens output, including any required `Status`.
'@

# The only presets: $routes and $workerRoutes map each routed skill/mode to one, and -CheckModels checks their models.
$presets = @{
	plan = @{ Model = 'gpt-6.3-astra'; Effort = 'xhigh' }
	regular = @{ Model = 'gpt-6.3-astra'; Effort = 'medium' }
}

# Exact case-sensitive (Skill[:Mode]) -> $presets agent routing table for non-Codex review dispatch.
$routes = [Collections.Hashtable]::new([StringComparer]::Ordinal)
# Plan reviews
$routes['plan-audit'] = 'plan'
$routes['plan-simplicity-review'] = 'plan'
# Code and every other review
$routes['repo-code-review'] = 'regular'
$routes['glsl-review'] = 'regular'
$routes['adversarial-review'] = 'regular'
$routes['external-architecture-review'] = 'regular'
$routes['external-deep-analysis'] = 'regular'
$routes['external-refactor-clean'] = 'regular'
$routes['coherence-review:coherence'] = 'regular'
$routes['progressive-disclosure-review'] = 'regular'
$routes['external-skill-creator:validate'] = 'regular'
$routes['verify-acceptance'] = 'regular'
$routes['next-plan-review'] = 'regular'
$routes['next-plan-checkpoint-review'] = 'regular'
$routes['session-audit'] = 'regular'

# Exact case-sensitive (Skill[:Mode]) -> $presets agent routing table for opt-in write-capable workers (excluded from -ListRoutes).
$workerRoutes = [Collections.Hashtable]::new([StringComparer]::Ordinal)
$workerRoutes['implementer'] = 'regular'

if ($PSCmdlet.ParameterSetName -ceq 'ListRoutes')
{
	[string[]] $keys = @($routes.Keys)
	[Array]::Sort($keys, [StringComparer]::Ordinal)
	foreach ($key in $keys)
	{
		Write-Output $key
	}
	exit 0
}

function Resolve-CodexRoute([string] $SkillName, [string] $ModeName)
{
	$routeKey = if ([string]::IsNullOrWhiteSpace($ModeName)) { $SkillName } else { "${SkillName}:${ModeName}" }
	if ((-not $routes.ContainsKey($routeKey)) -and $workerRoutes.ContainsKey($routeKey))
	{
		return @{
			Key = $routeKey
			IsWorkerRoute = $true
			Agent = $workerRoutes[$routeKey]
			Sandbox = 'workspace-write'
			Role = 'implementer'
		}
	}
	return @{
		Key = $routeKey
		IsWorkerRoute = $false
		Agent = $routes[$routeKey]
		Sandbox = 'read-only'
		Role = 'reviewer'
	}
}

# Run records outlive the launching shell, so they live outside the repository.
$recordDirectory = Join-Path ([System.IO.Path]::GetTempPath()) 'broken-engine-codex-run'
$temporaryDirectory = [System.IO.Path]::GetTempPath()

function Write-Receipt([hashtable] $Fields)
{
	Write-Output ([ordered]@{
		schemaVersion = $runSchemaVersion
		status = $Fields.status
		runId = $Fields.runId
		skill = $Fields.skill
		mode = $Fields.mode
		noRetry = [bool] $Fields.noRetry
		outFile = $Fields.outFile
		exitCode = $Fields.exitCode
		# An unset field means no second attempt is known of, which is what every non-done receipt reports.
		retried = [bool] $Fields.retried
		reason = $Fields.reason
	} | ConvertTo-Json -Depth 4 -Compress)
}

function Get-RunRecordPath([string] $RunId)
{
	return (Join-Path $recordDirectory "$RunId.run.json")
}

function Get-DoneRecordPath([string] $RunId)
{
	return (Join-Path $recordDirectory "$RunId.done.json")
}

function Get-StderrRecordPath([string] $RunId)
{
	return (Join-Path $recordDirectory "$RunId.stderr.txt")
}

function Get-StderrTail([string] $StderrPath)
{
	$nonEmpty = @(@(Get-Content -LiteralPath $StderrPath -ErrorAction SilentlyContinue) -match '\S')
	if ($nonEmpty.Count -eq 0)
	{
		return $null
	}

	$errorLines = @($nonEmpty -cmatch '^\s*ERROR:')
	$tail = if ($errorLines.Count -gt 0) { $errorLines[-1] } else { $nonEmpty[-1] }
	$tail = $tail.Trim()
	if ($tail.Length -gt 200)
	{
		$tail = $tail.Substring(0, 200)
	}
	return $tail
}

# The one output contract shared by every run: the mandated final verdict line. Nothing
# else about the result is judged here, so caller judgment stays the backstop for what this accepts.
function Get-CodexVerdictLine([string] $Text)
{
	$lines = @($Text -split "`r?`n" | ForEach-Object { $_.Trim() })
	$lastIndex = $lines.Count - 1
	while (($lastIndex -ge 0) -and ($lines[$lastIndex] -eq ''))
	{
		$lastIndex--
	}

	if ($lastIndex -lt 0)
	{
		return $null
	}

	# Models sometimes bold the verdict; the match stays case-sensitive because the tokens are
	# uppercase contract vocabulary while leaked drafting notes are ordinary prose.
	$candidate = $lines[$lastIndex] -replace '^\*\*', '' -replace '\*\*$', ''
	if ($candidate -cmatch '^(?:PASS|CHANGES-REQUIRED:[ \t]*\d+|BLOCKED:[ \t]*\S.*)$')
	{
		return $candidate
	}

	return $null
}

function Test-CodexSectionEmpty([hashtable] $Section)
{
	$inlineValue = $Section.InlineValue.Trim()
	$bodyLines = @($Section.Lines | Select-Object -Skip 1 | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' })
	if ($bodyLines.Count -eq 0)
	{
		return (($inlineValue -eq '') -or ($inlineValue -ieq 'none'))
	}
	if (($inlineValue -eq '') -and ($bodyLines.Count -eq 1))
	{
		return (($bodyLines[0] -ieq '- none') -or ($bodyLines[0] -ieq 'none'))
	}
	return $false
}

function Format-CodexStdout([string] $Content, [string] $Skill)
{
	$verdict = Get-CodexVerdictLine $Content
	if ($verdict -ceq 'PASS')
	{
		$expectedStatus = 'PASS'
	}
	elseif ($verdict -cmatch '^CHANGES-REQUIRED:')
	{
		$expectedStatus = 'NEEDS_ACTION'
	}
	else
	{
		return $Content
	}

	$lines = @($Content -split "`r?`n")
	$verdictLineIndex = $lines.Count - 1
	while (($verdictLineIndex -ge 0) -and ($lines[$verdictLineIndex].Trim() -eq ''))
	{
		$verdictLineIndex--
	}

	$sharedHeaders = @('Status', 'Findings', 'Changed files', 'Decisive checks', 'Build required', 'Evidence', 'Residuals')
	$droppableHeaders = @('Findings', 'Changed files', 'Decisive checks', 'Build required', 'Evidence', 'Residuals')
	$sharedHeaderPattern = '^(Status|Findings|Changed files|Decisive checks|Build required|Evidence|Residuals):(.*)$'
	$postDropExtensionPattern = '^(Run checkpoint|Context-efficiency verdict|Scope|API verification requests|External claim verification requests|Sibling review required|Criteria|Timeline|Root cause|Assessment|Observed usage):(.*)$'

	$sections = [System.Collections.Generic.List[hashtable]]::new()
	$sharedCounts = @{}
	foreach ($header in $sharedHeaders)
	{
		$sharedCounts[$header] = 0
	}

	$outerOpenIndex = -1
	$outerCloseIndex = -1
	for ($i = 0; $i -lt $verdictLineIndex; $i++)
	{
		if ($lines[$i] -cmatch $sharedHeaderPattern)
		{
			break
		}
		if ($lines[$i] -match '^\s*(`{3,})[^`]*$')
		{
			$outerOpenIndex = $i
			$outerFenceLength = $Matches[1].Length
			$lastBodyIndex = $verdictLineIndex - 1
			while (($lastBodyIndex -gt $outerOpenIndex) -and ($lines[$lastBodyIndex].Trim() -eq ''))
			{
				$lastBodyIndex--
			}
			if (($lastBodyIndex -le $outerOpenIndex) -or ($lines[$lastBodyIndex] -notmatch '^\s*(`{3,})\s*$') -or ($Matches[1].Length -lt $outerFenceLength))
			{
				return $Content
			}
			for ($k = $outerOpenIndex + 1; $k -lt $lastBodyIndex; $k++)
			{
				if (($lines[$k] -match '^\s*(`{3,})\s*$') -and ($Matches[1].Length -ge $outerFenceLength))
				{
					return $Content
				}
			}
			$outerCloseIndex = $lastBodyIndex
			break
		}
	}

	$currentSection = $null
	$seenDroppable = $false
	$innerFenceLength = 0

	for ($i = 0; $i -lt $verdictLineIndex; $i++)
	{
		# Outer wrapper delimiters were validated above and never enter section bodies.
		if (($i -eq $outerOpenIndex) -or ($i -eq $outerCloseIndex))
		{
			if ($innerFenceLength -gt 0)
			{
				return $Content
			}
			$currentSection = $null
			continue
		}

		$line = $lines[$i]

		# Inner fenced code blocks stay opaque continuation lines of the active section.
		if ($innerFenceLength -gt 0)
		{
			$currentSection.Lines.Add($line)
			if (($line -match '^\s*(`{3,})\s*$') -and ($Matches[1].Length -ge $innerFenceLength))
			{
				$innerFenceLength = 0
			}
			continue
		}

		if ($line -match '^\s*(`{3,})[^`]*$')
		{
			if ($null -eq $currentSection)
			{
				return $Content
			}
			$innerFenceLength = $Matches[1].Length
			$currentSection.Lines.Add($line)
			continue
		}

		$startsSection = $false
		$isShared = $false
		$sectionName = ''
		$inlineValue = ''

		if ($line -cmatch $sharedHeaderPattern)
		{
			$startsSection = $true
			$isShared = $true
			$sectionName = $Matches[1]
			$inlineValue = $Matches[2]
			$sharedCounts[$sectionName]++
			if ($droppableHeaders -ccontains $sectionName)
			{
				$seenDroppable = $true
			}
		}
		elseif ($line -imatch $postDropExtensionPattern)
		{
			$startsSection = $true
			$sectionName = $Matches[1]
			$inlineValue = $Matches[2]
		}
		elseif ($line -match '^#{2,3}\s+')
		{
			$startsSection = $true
		}
		elseif ((-not $seenDroppable) -and ($line -match '^([A-Za-z][A-Za-z0-9 _/-]*):(.*)$'))
		{
			$startsSection = $true
			$sectionName = $Matches[1]
			$inlineValue = $Matches[2]
		}
		elseif ($null -eq $currentSection)
		{
			if ($line.Trim() -eq '')
			{
				if ((-not $seenDroppable) -and ($sections.Count -gt 0))
				{
					$sections[$sections.Count - 1].Lines.Add($line)
				}
				continue
			}
			$startsSection = $true
		}

		if ($startsSection)
		{
			$currentSection = @{
				Name = $sectionName
				IsShared = $isShared
				InlineValue = $inlineValue
				BeforeDroppable = (-not $seenDroppable)
				Lines = [System.Collections.Generic.List[string]]::new()
			}
			$sections.Add($currentSection)
		}

		$currentSection.Lines.Add($line)
	}

	if ($innerFenceLength -gt 0)
	{
		return $Content
	}

	foreach ($header in $sharedHeaders)
	{
		if ($sharedCounts[$header] -ne 1)
		{
			return $Content
		}
	}

	$sharedByName = @{}
	$contextVerdictSection = $null
	$criteriaSection = $null
	foreach ($section in $sections)
	{
		if ($section.IsShared)
		{
			$sharedByName[$section.Name] = $section
		}
		elseif ($section.Name -ieq 'Context-efficiency verdict')
		{
			$contextVerdictSection = $section
		}
		elseif ($section.Name -ieq 'Criteria')
		{
			$criteriaSection = $section
		}
	}

	$statusSection = $sharedByName['Status']
	$statusBody = @($statusSection.Lines | Select-Object -Skip 1 | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' })
	if (($statusSection.InlineValue.Trim() -cne $expectedStatus) -or ($statusBody.Count -gt 0))
	{
		return $Content
	}

	$keepDecisiveChecks = $false
	if ($Skill -ceq 'next-plan-review')
	{
		$keepDecisiveChecks = $true
	}
	elseif ($Skill -ceq 'next-plan-checkpoint-review')
	{
		if ($null -eq $contextVerdictSection)
		{
			$keepDecisiveChecks = $true
		}
		else
		{
			$verdictBody = @($contextVerdictSection.Lines | Select-Object -Skip 1 | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne '' })
			if (($contextVerdictSection.InlineValue.Trim() -cne 'pass') -or ($verdictBody.Count -gt 0))
			{
				$keepDecisiveChecks = $true
			}
		}
	}
	elseif ($Skill -ceq 'verify-acceptance')
	{
		if ($null -ne $criteriaSection)
		{
			$criteriaText = [string]::Join("`n", $criteriaSection.Lines)
			if ($criteriaText -imatch '\bdeferred\b')
			{
				$keepDecisiveChecks = $true
			}
		}
	}

	$omitFindingsAndResiduals = (Test-CodexSectionEmpty $sharedByName['Findings']) -and (Test-CodexSectionEmpty $sharedByName['Residuals'])

	$keepSection = [bool[]]::new($sections.Count)
	$droppedNames = [System.Collections.Generic.List[string]]::new()
	for ($s = 0; $s -lt $sections.Count; $s++)
	{
		$section = $sections[$s]
		$keep = $true
		if ($section.IsShared)
		{
			if ($section.Name -cin @('Changed files', 'Build required', 'Evidence'))
			{
				$keep = $false
			}
			elseif (($section.Name -ceq 'Decisive checks') -and (-not $keepDecisiveChecks))
			{
				$keep = $false
			}
			elseif (($section.Name -cin @('Findings', 'Residuals')) -and $omitFindingsAndResiduals)
			{
				$keep = $false
			}
		}
		$keepSection[$s] = $keep
		if (-not $keep)
		{
			$droppedNames.Add($section.Name + $(if (Test-CodexSectionEmpty $section) { ' (empty)' } else { '' }))
		}
	}

	$keptLines = [System.Collections.Generic.List[string]]::new()
	$keptLines.Add("Launcher note: this review run is complete. Sections left out here: $($droppedNames -join ', '). The full result is in the receipt's outFile.")
	for ($s = 0; $s -lt $sections.Count; $s++)
	{
		if (-not $keepSection[$s])
		{
			continue
		}

		$section = $sections[$s]
		$endIndex = $section.Lines.Count - 1
		$preserveTrailingBlanks = $section.BeforeDroppable -and (($s + 1) -lt $sections.Count) -and $keepSection[$s + 1]
		if (-not $preserveTrailingBlanks)
		{
			while (($endIndex -ge 0) -and ($section.Lines[$endIndex].Trim() -eq ''))
			{
				$endIndex--
			}
		}
		for ($j = 0; $j -le $endIndex; $j++)
		{
			$keptLines.Add($section.Lines[$j])
		}
	}

	$keptLines.Add($lines[$verdictLineIndex].Trim())
	$newline = if ($Content.Contains("`r`n")) { "`r`n" } else { "`n" }
	$trailingNewline = if ($Content.EndsWith("`n")) { $newline } else { '' }
	return ([string]::Join($newline, $keptLines) + $trailingNewline)
}

# Malformed evidence lands beside the result the caller asked for: Temp/foo-out.md -> Temp/foo-out-attempt1.md.
function Get-FirstAttemptOutFilePath([string] $OutFile)
{
	$stem = [System.IO.Path]::GetFileNameWithoutExtension($OutFile)
	$extension = [System.IO.Path]::GetExtension($OutFile)
	return (Join-Path ([System.IO.Path]::GetDirectoryName($OutFile)) "$stem-attempt1$extension")
}

# A same-directory rename is atomic, so a poller never reads a half-written result file.
function Publish-OutputFile([string] $StagingPath, [string] $DestinationPath, [string] $PendingPath)
{
	Copy-Item -LiteralPath $StagingPath -Destination $PendingPath -Force
	Move-Item -LiteralPath $PendingPath -Destination $DestinationPath -Force
}

# Reads developer_instructions from <Worktree>/.codex/agents/<Role>.toml as a TOML basic string token
# (including surrounding double quotes) suitable for codex exec -c developer_instructions=<toml-value>.
function Get-RoleDeveloperInstructions(
	[string] $WorktreePath,
	[ValidateSet('reviewer', 'implementer')][string] $Role = 'reviewer'
)
{
	$rolePath = Join-Path $WorktreePath ".codex\agents\$Role.toml"
	if (-not [System.IO.File]::Exists($rolePath))
	{
		throw "$Role role file not found: $rolePath"
	}

	if (-not (Get-Command ConvertFrom-AgentTomlBasicStrings -ErrorAction SilentlyContinue))
	{
		Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1') -Force
	}

	$content = [System.IO.File]::ReadAllText($rolePath, [System.Text.UTF8Encoding]::new($false, $true))
	$fields = ConvertFrom-AgentTomlBasicStrings $content
	if (-not $fields.ContainsKey('developer_instructions'))
	{
		throw "developer_instructions TOML basic string not found in $rolePath"
	}

	$entry = $fields['developer_instructions']
	if ([string]::IsNullOrWhiteSpace($entry.Value))
	{
		throw "developer_instructions is empty in $rolePath"
	}

	return $entry.Raw
}

# For review routes, both attempts are this same call on the same unchanged prompt file; only the
# staging path differs. Codex's own console chatter is discarded, because anything this function
# writes to the pipeline would be captured by the caller's assignment alongside the exit code it
# actually returns; its stderr instead streams to the run's retained stderr file so a failure or
# stall reason can quote it.
function Invoke-CodexAttempt([string] $StagingPath)
{
	$roleDeveloperInstructions = Get-RoleDeveloperInstructions $Worktree $route.Role
	$promptBytes = [System.IO.File]::ReadAllBytes($PromptFile)
	$utf8 = [System.Text.UTF8Encoding]::new($false)
	if (-not $route.IsWorkerRoute)
	{
		$promptBytes = [byte[]] ($promptBytes + $utf8.GetBytes("`n`n$promptEnding`n"))
	}

	$start = [System.Diagnostics.ProcessStartInfo]::new()
	$start.FileName = $codex.Source
	$start.WorkingDirectory = $Worktree
	$start.UseShellExecute = $false
	$start.RedirectStandardInput = $true
	$start.RedirectStandardOutput = $true
	$start.RedirectStandardError = $true
	$start.StandardInputEncoding = $utf8
	$start.StandardOutputEncoding = $utf8
	$start.StandardErrorEncoding = $utf8
	$sandbox = $route.Sandbox
	$arguments = Get-AgentCodexExecArguments `
		-Sandbox $sandbox `
		-Worktree $Worktree `
		-Model $presets[$Agent].Model `
		-Effort $presets[$Agent].Effort `
		-OutFile $StagingPath `
		-ServiceTier $serviceTier `
		-ConfigOverrides @("developer_instructions=$roleDeveloperInstructions")
	foreach ($argument in $arguments)
	{
		[void] $start.ArgumentList.Add($argument)
	}

	$process = [System.Diagnostics.Process]::new()
	$process.StartInfo = $start
	$stderrFileStream = [System.IO.FileStream]::new(
		$stderrOutput,
		[System.IO.FileMode]::Create,
		[System.IO.FileAccess]::Write,
		[System.IO.FileShare]::Read
	)

	$processStarted = $false
	$stalled = $false
	$attemptExitCode = 1
	$stdinClosed = $false
	$stdinTask = $null
	$stdoutTask = $null
	$stderrReadTask = $null
	$exitTask = $null

	try
	{
		if (-not $process.Start())
		{
			throw "could not start $($codex.Source)"
		}
		$processStarted = $true

		$stdoutTask = $process.StandardOutput.BaseStream.CopyToAsync([System.IO.Stream]::Null)
		$stderrBuffer = [byte[]]::new(8192)
		$stderrReadTask = $process.StandardError.BaseStream.ReadAsync($stderrBuffer, 0, $stderrBuffer.Length)
		$stdinTask = $process.StandardInput.BaseStream.WriteAsync($promptBytes, 0, $promptBytes.Length)
		$exitTask = $process.WaitForExitAsync()
		$lastActivity = [System.Diagnostics.Stopwatch]::StartNew()

		while ($true)
		{
			if ((-not $stdinClosed) -and $stdinTask.IsCompleted)
			{
				if ($stdinTask.IsFaulted)
				{
					$null = $stdinTask.Exception
				}
				try
				{
					$process.StandardInput.BaseStream.Close()
				}
				catch
				{
				}
				$stdinClosed = $true
			}

			while (($null -ne $stderrReadTask) -and $stderrReadTask.IsCompleted)
			{
				try
				{
					$bytesRead = $stderrReadTask.GetAwaiter().GetResult()
				}
				catch
				{
					$stderrReadTask = $null
					break
				}
				if ($bytesRead -le 0)
				{
					$stderrReadTask = $null
					break
				}
				$stderrFileStream.Write($stderrBuffer, 0, $bytesRead)
				$stderrFileStream.Flush()
				$lastActivity.Restart()
				$stderrReadTask = $process.StandardError.BaseStream.ReadAsync($stderrBuffer, 0, $stderrBuffer.Length)
			}

			if ($process.HasExited)
			{
				break
			}

			if ($lastActivity.Elapsed.TotalSeconds -ge $stallTimeoutSeconds)
			{
				$stalled = $true
				break
			}

			$waitTasks = [System.Collections.Generic.List[System.Threading.Tasks.Task]]::new()
			[void] $waitTasks.Add($exitTask)
			if ($null -ne $stderrReadTask)
			{
				[void] $waitTasks.Add($stderrReadTask)
			}
			if (-not $stdinClosed)
			{
				[void] $waitTasks.Add($stdinTask)
			}
			$null = [System.Threading.Tasks.Task]::WaitAny($waitTasks.ToArray(), 200)
		}

		if ($stalled)
		{
			try
			{
				$process.Kill($true)
			}
			catch
			{
			}
			$null = $process.WaitForExit(5000)
		}
		else
		{
			$process.WaitForExit()
			$attemptExitCode = [int] $process.ExitCode
		}

		$drainTimeoutMs = if ($stalled) { 500 } else { 5000 }
		$drainDeadline = [System.Diagnostics.Stopwatch]::StartNew()
		while (($null -ne $stderrReadTask) -and ($drainDeadline.ElapsedMilliseconds -lt $drainTimeoutMs))
		{
			if (-not $stderrReadTask.IsCompleted)
			{
				$remainingMs = [Math]::Max(1, [int]($drainTimeoutMs - $drainDeadline.ElapsedMilliseconds))
				try
				{
					if (-not $stderrReadTask.Wait($remainingMs))
					{
						break
					}
				}
				catch
				{
					$stderrReadTask = $null
					break
				}
			}
			try
			{
				$bytesRead = $stderrReadTask.GetAwaiter().GetResult()
			}
			catch
			{
				$stderrReadTask = $null
				break
			}
			if ($bytesRead -le 0)
			{
				$stderrReadTask = $null
				break
			}
			$stderrFileStream.Write($stderrBuffer, 0, $bytesRead)
			$stderrReadTask = $process.StandardError.BaseStream.ReadAsync($stderrBuffer, 0, $stderrBuffer.Length)
		}

		if ((-not $stalled) -and ($null -ne $stdoutTask))
		{
			try
			{
				$null = $stdoutTask.Wait(5000)
			}
			catch
			{
			}
		}
	}
	finally
	{
		if ($processStarted -and (-not $process.HasExited))
		{
			try
			{
				$process.Kill($true)
			}
			catch
			{
			}
		}
		if ($processStarted -and (-not $stdinClosed))
		{
			try
			{
				$process.StandardInput.BaseStream.Close()
			}
			catch
			{
			}
		}
		if ($processStarted)
		{
			foreach ($stream in @($process.StandardOutput, $process.StandardError))
			{
				try
				{
					$stream.Close()
				}
				catch
				{
				}
			}
		}
		try
		{
			$stderrFileStream.Flush()
		}
		catch
		{
		}
		$stderrFileStream.Dispose()

		$observeFault = [System.Delegate]::CreateDelegate(
			[System.Func[System.Threading.Tasks.Task, System.AggregateException]],
			[System.Threading.Tasks.Task].GetProperty('Exception').GetGetMethod()
		)
		$observeOptions = [System.Threading.Tasks.TaskContinuationOptions]::OnlyOnFaulted -bor
			[System.Threading.Tasks.TaskContinuationOptions]::ExecuteSynchronously
		foreach ($task in @($stdinTask, $stdoutTask, $stderrReadTask, $exitTask))
		{
			if ($null -ne $task)
			{
				$null = $task.ContinueWith($observeFault, $observeOptions)
			}
		}
		$process.Dispose()
	}

	if ($stalled)
	{
		$stallReason = "codex stalled: no stderr activity for $stallTimeoutSeconds seconds"
		$tail = Get-StderrTail $stderrOutput
		if ($null -ne $tail)
		{
			$stallReason = "${stallReason}: $tail"
		}
		throw $stallReason
	}

	return $attemptExitCode
}

# Shared by both entry paths: the launch waits on the run it just started, -Wait resumes that same wait.
function Wait-Run([string] $RunId)
{
	$runPath = Get-RunRecordPath $RunId
	$donePath = Get-DoneRecordPath $RunId
	$deadline = if ($WaitBudgetSeconds -eq 0) { $null } else { (Get-Date).AddSeconds($WaitBudgetSeconds) }

	while ($true)
	{
		# Completion keys on the done record, never on the out-file, which appears just before it.
		if (Test-Path -LiteralPath $donePath -PathType Leaf)
		{
			$done = Get-Content -LiteralPath $donePath -Raw | ConvertFrom-Json
			if ($done.schemaVersion -cne $runSchemaVersion)
			{
				Write-Receipt @{ status = 'failed'; runId = $RunId; skill = $null; mode = $null; noRetry = $false; outFile = $null; exitCode = $null; reason = "incompatible run record schema version; expected $runSchemaVersion" }
				return
			}
			$retried = [bool] $done.retried
			# Records survive the wait so a repeated wait on a terminal run keeps answering the same way.
			if ($done.exitCode -eq 0)
			{
				if ($done.malformed)
				{
					# Drafting notes never enter the caller's context, so the paths are the whole answer.
					Write-Receipt @{ status = 'malformed'; runId = $RunId; skill = $done.skill; mode = $done.mode; noRetry = [bool] $done.noRetry; outFile = $done.outFile; exitCode = 0; retried = $retried; reason = $done.reason }
				}
				else
				{
					$doneRoute = Resolve-CodexRoute ([string] $done.skill) ([string] $done.mode)
					$content = $null
					try
					{
						$content = [System.IO.File]::ReadAllText([string] $done.outFile, [System.Text.UTF8Encoding]::new($false))
					}
					catch
					{
						Write-Receipt @{ status = 'failed'; runId = $RunId; skill = $done.skill; mode = $done.mode; noRetry = [bool] $done.noRetry; outFile = $done.outFile; exitCode = 0; retried = $retried; reason = "output file unreadable or missing: $($done.outFile)" }
						return
					}
					if ($doneRoute.IsWorkerRoute -and [string]::IsNullOrWhiteSpace($content))
					{
						Write-Receipt @{ status = 'failed'; runId = $RunId; skill = $done.skill; mode = $done.mode; noRetry = [bool] $done.noRetry; outFile = $done.outFile; exitCode = 0; retried = $retried; reason = "worker output file is empty: $($done.outFile)" }
						return
					}
					Write-Receipt @{ status = 'completed'; runId = $RunId; skill = $done.skill; mode = $done.mode; noRetry = [bool] $done.noRetry; outFile = $done.outFile; exitCode = 0; retried = $retried; reason = $null }
					# The result rides this call's own stdout, so a successful run needs no separate read.
					Write-Output '--- findings ---'
					if ($doneRoute.IsWorkerRoute)
					{
						[Console]::Out.Write($content)
					}
					else
					{
						# Guarantee a single trailing newline on review stdout without doubling one or altering outFile on disk.
						$formatted = Format-CodexStdout $content ([string] $done.skill)
						if (($formatted.Length -gt 0) -and (-not $formatted.EndsWith("`n")))
						{
							$formatted += if ($formatted.Contains("`r`n")) { "`r`n" } else { "`n" }
						}
						[Console]::Out.Write($formatted)
					}
				}
			}
			else
			{
				Write-Receipt @{ status = 'failed'; runId = $RunId; skill = $done.skill; mode = $done.mode; noRetry = [bool] $done.noRetry; outFile = $done.outFile; exitCode = $done.exitCode; retried = $retried; reason = $done.reason }
			}
			return
		}

		if (-not (Test-Path -LiteralPath $runPath -PathType Leaf))
		{
			Write-Receipt @{ status = 'failed'; runId = $RunId; skill = $null; mode = $null; noRetry = $false; outFile = $null; exitCode = $null; reason = 'unavailable: no run record for that identifier (never launched, or its records were swept)' }
			return
		}

		$run = Get-Content -LiteralPath $runPath -Raw | ConvertFrom-Json
		if ($run.schemaVersion -cne $runSchemaVersion)
		{
			Write-Receipt @{ status = 'failed'; runId = $RunId; skill = $null; mode = $null; noRetry = $false; outFile = $null; exitCode = $null; reason = "incompatible run record schema version; expected $runSchemaVersion" }
			return
		}
		$alive = $false
		try
		{
			$process = Get-Process -Id $run.processId -ErrorAction SilentlyContinue
			# Start time distinguishes the launched run from an unrelated process that reused its id.
			$alive = ($null -ne $process) -and ($process.StartTime.ToUniversalTime().Ticks -eq $run.processStartTicks)
		}
		catch
		{
			$alive = $false
		}

		if (-not $alive)
		{
			# The worker may have published its result and exited since the first check.
			if (Test-Path -LiteralPath $donePath -PathType Leaf)
			{
				continue
			}

			$reason = 'detached run ended without publishing a result; exit code unavailable'
			$tail = Get-StderrTail (Get-StderrRecordPath $RunId)
			if ($null -ne $tail)
			{
				$reason = "${reason}: $tail"
			}

			Write-Receipt @{ status = 'failed'; runId = $RunId; skill = $run.skill; mode = $run.mode; noRetry = [bool] $run.noRetry; outFile = $run.outFile; exitCode = $null; reason = $reason }
			return
		}

		if (($null -ne $deadline) -and ((Get-Date) -ge $deadline))
		{
			# The run outlives this call, so its identifier is what the caller resumes with.
			Write-Receipt @{ status = 'running'; runId = $RunId; skill = $run.skill; mode = $run.mode; noRetry = [bool] $run.noRetry; outFile = $run.outFile; exitCode = $null; reason = $null }
			return
		}

		# The last sleep is clamped to what is left, so the call never returns past the budget.
		$sleepSeconds = if ($null -eq $deadline)
		{
			$waitSleepSeconds
		}
		else
		{
			[Math]::Max(0.0, [Math]::Min([double]$waitSleepSeconds, ($deadline - (Get-Date)).TotalSeconds))
		}
		Start-Sleep -Milliseconds ([int]($sleepSeconds * 1000))
	}
}

if ($PSCmdlet.ParameterSetName -ceq 'Wait')
{
	Wait-Run $Wait
	exit 0
}

if ($PSCmdlet.ParameterSetName -ceq 'CheckModels')
{
	Set-StrictMode -Version Latest

	function Get-JsonPropertyValue($Object, [string] $Name)
	{
		if ($null -eq $Object)
		{
			return $null
		}
		$property = $Object.PSObject.Properties[$Name]
		if ($null -eq $property)
		{
			return $null
		}
		return $property.Value
	}

	$result = [ordered]@{
		schemaVersion = 'broken-engine-codex-models/v1'
		status = 'error'
		checks = @()
		message = $null
	}

	$exitCode = 1
	try
	{
		Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1') -Force
		$codex = Get-Command codex -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
		if (-not $codex)
		{
			throw 'codex CLI not found on PATH'
		}

		$utf8 = [System.Text.UTF8Encoding]::new($false)
		$start = [System.Diagnostics.ProcessStartInfo]::new()
		$start.FileName = $codex.Source
		$start.WorkingDirectory = $PSScriptRoot
		$start.UseShellExecute = $false
		$start.RedirectStandardInput = $true
		$start.RedirectStandardOutput = $true
		$start.RedirectStandardError = $true
		$start.StandardInputEncoding = $utf8
		$start.StandardOutputEncoding = $utf8
		$start.StandardErrorEncoding = $utf8
		[void] $start.ArgumentList.Add('app-server')
		[void] $start.ArgumentList.Add('--stdio')

		$process = [System.Diagnostics.Process]::new()
		$process.StartInfo = $start
		$processStarted = $false
		$stderrTask = $null
		$readState = @{ Task = $null }
		$sessionTimeoutMs = 20000
		$catalog = [System.Collections.Generic.List[object]]::new()
		$rateLimitsResult = $null
		$rateLimits = $null

		try
		{
			if (-not $process.Start())
			{
				throw "could not start $($codex.Source)"
			}
			$processStarted = $true

			$stderrTask = $process.StandardError.BaseStream.CopyToAsync([System.IO.Stream]::Null)
			$sessionDeadline = [System.Diagnostics.Stopwatch]::StartNew()

			function Send-AppServerMessage([hashtable] $Payload)
			{
				$json = $Payload | ConvertTo-Json -Depth 8 -Compress
				$process.StandardInput.WriteLine($json)
				$process.StandardInput.Flush()
			}

			function Read-AppServerResponse([int] $ExpectedId, [string] $Method)
			{
				while ($true)
				{
					$remainingMs = $sessionTimeoutMs - [int] $sessionDeadline.ElapsedMilliseconds
					if ($remainingMs -le 0)
					{
						throw "codex app-server timed out after $($sessionTimeoutMs / 1000)s waiting for $Method"
					}

					$readState.Task = $process.StandardOutput.ReadLineAsync()
					if (-not $readState.Task.Wait($remainingMs))
					{
						throw "codex app-server timed out after $($sessionTimeoutMs / 1000)s waiting for $Method"
					}

					$line = $readState.Task.GetAwaiter().GetResult()
					$readState.Task = $null
					if ($null -eq $line)
					{
						$null = $process.WaitForExit(200)
						$exitNote = if ($process.HasExited -and ($process.ExitCode -ne 0)) { " (exit $($process.ExitCode))" } else { '' }
						throw "codex app-server closed stdout before answering $Method$exitNote"
					}
					if ([string]::IsNullOrWhiteSpace($line))
					{
						continue
					}

					$message = $line | ConvertFrom-Json
					if (-not ($message -is [System.Management.Automation.PSCustomObject]))
					{
						continue
					}

					$idProperty = $message.PSObject.Properties['id']
					if (($null -eq $idProperty) -or ($null -eq $idProperty.Value))
					{
						continue
					}
					if ((-not (($idProperty.Value -is [int]) -or ($idProperty.Value -is [long]))) -or ([long] $idProperty.Value -ne $ExpectedId))
					{
						continue
					}

					$errorProperty = $message.PSObject.Properties['error']
					if (($null -ne $errorProperty) -and ($null -ne $errorProperty.Value))
					{
						$errorMessage = Get-JsonPropertyValue $errorProperty.Value 'message'
						if (-not [string]::IsNullOrWhiteSpace([string] $errorMessage))
						{
							throw "codex app-server $Method error: $errorMessage"
						}
						throw "codex app-server $Method returned JSON-RPC error"
					}

					$resultProperty = $message.PSObject.Properties['result']
					if (($null -eq $resultProperty) -or ($null -eq $resultProperty.Value) -or ($resultProperty.Value -isnot [System.Management.Automation.PSCustomObject]))
					{
						throw "codex app-server $Method returned missing or non-object result"
					}

					return $resultProperty.Value
				}
			}

			$nextId = 1
			Send-AppServerMessage @{
				id = $nextId
				method = 'initialize'
				params = @{
					clientInfo = @{
						name = 'broken_engine_check_models'
						version = '1.0'
					}
				}
			}
			$null = Read-AppServerResponse $nextId 'initialize'
			$nextId++

			Send-AppServerMessage @{
				method = 'initialized'
				params = @{}
			}

			$cursor = $null
			while ($true)
			{
				$listParams = @{ includeHidden = $true }
				if (-not [string]::IsNullOrEmpty($cursor))
				{
					$listParams['cursor'] = $cursor
				}
				Send-AppServerMessage @{
					id = $nextId
					method = 'model/list'
					params = $listParams
				}
				$listResult = Read-AppServerResponse $nextId 'model/list'
				$nextId++

				$dataProperty = $listResult.PSObject.Properties['data']
				if (($null -eq $dataProperty) -or ($null -eq $dataProperty.Value) -or ($dataProperty.Value -isnot [System.Array]))
				{
					throw 'codex app-server model/list returned missing or non-array result.data'
				}
				foreach ($entry in $dataProperty.Value)
				{
					[void] $catalog.Add($entry)
				}

				$nextCursor = Get-JsonPropertyValue $listResult 'nextCursor'
				if ([string]::IsNullOrEmpty([string] $nextCursor))
				{
					break
				}
				$cursor = [string] $nextCursor
			}

			Send-AppServerMessage @{
				id = $nextId
				method = 'account/rateLimits/read'
				params = @{}
			}
			$rateLimitsResult = Read-AppServerResponse $nextId 'account/rateLimits/read'
			$nextId++

			$rateLimitsProperty = $rateLimitsResult.PSObject.Properties['rateLimits']
			if (($null -eq $rateLimitsProperty) -or ($null -eq $rateLimitsProperty.Value) -or ($rateLimitsProperty.Value -isnot [System.Management.Automation.PSCustomObject]))
			{
				throw 'codex app-server account/rateLimits/read returned missing or non-object result.rateLimits'
			}
			$rateLimits = $rateLimitsProperty.Value
		}
		finally
		{
			if ($processStarted -and (-not $process.HasExited))
			{
				try
				{
					$process.Kill($true)
				}
				catch
				{
				}
			}
			if ($processStarted)
			{
				foreach ($stream in @($process.StandardInput, $process.StandardOutput, $process.StandardError))
				{
					try
					{
						$stream.Close()
					}
					catch
					{
					}
				}
			}

			$observeFault = [System.Delegate]::CreateDelegate(
				[System.Func[System.Threading.Tasks.Task, System.AggregateException]],
				[System.Threading.Tasks.Task].GetProperty('Exception').GetGetMethod()
			)
			$observeOptions = [System.Threading.Tasks.TaskContinuationOptions]::OnlyOnFaulted -bor
				[System.Threading.Tasks.TaskContinuationOptions]::ExecuteSynchronously
			foreach ($task in @($stderrTask, $readState.Task))
			{
				if ($null -ne $task)
				{
					$null = $task.ContinueWith($observeFault, $observeOptions)
				}
			}
			$process.Dispose()
		}

		$blocked = $false
		foreach ($slug in @($presets.Values | ForEach-Object { $_.Model } | Sort-Object -Unique))
		{
			$reason = $null
			if (-not @($catalog | Where-Object { (Get-JsonPropertyValue $_ 'model') -ceq $slug }))
			{
				$reason = 'absent from the catalog'
			}

			$newest = $slug
			$pinned = Get-AgentModelFamily $slug
			if ($null -ne $pinned)
			{
				$newestVersion = $pinned.Version
				foreach ($entry in @($catalog | Where-Object {
					$hidden = Get-JsonPropertyValue $_ 'hidden'
					($hidden -is [bool]) -and (-not $hidden)
				}))
				{
					$entrySlug = Get-JsonPropertyValue $entry 'model'
					if ($entrySlug -isnot [string])
					{
						continue
					}
					$candidate = Get-AgentModelFamily $entrySlug
					if (($null -ne $candidate) -and ($candidate.Family -ceq $pinned.Family) -and ((Compare-AgentModelVersion $candidate.Version $newestVersion) -gt 0))
					{
						$newest = $entrySlug
						$newestVersion = $candidate.Version
					}
				}

				if (($null -eq $reason) -and ($newest -cne $slug))
				{
					$reason = 'a newer listed version exists'
				}
			}

			$blocked = $blocked -or ($null -ne $reason)
			$result.checks += [ordered]@{ slug = $slug; newest = $newest; reason = $reason }
		}

		$ordinaryUsageAllowed = Get-JsonPropertyValue $rateLimitsResult 'ordinaryUsageAllowed'
		$reachedType = Get-JsonPropertyValue $rateLimits 'rateLimitReachedType'
		$primary = Get-JsonPropertyValue $rateLimits 'primary'
		$secondary = Get-JsonPropertyValue $rateLimits 'secondary'
		$primaryUsedPercent = Get-JsonPropertyValue $primary 'usedPercent'
		$secondaryUsedPercent = Get-JsonPropertyValue $secondary 'usedPercent'
		$credits = Get-JsonPropertyValue $rateLimits 'credits'
		$hasCreditsValue = Get-JsonPropertyValue $credits 'hasCredits'
		$unlimitedValue = Get-JsonPropertyValue $credits 'unlimited'
		$hasCredits = ($hasCreditsValue -is [bool]) -and $hasCreditsValue
		$unlimited = ($unlimitedValue -is [bool]) -and $unlimitedValue

		$usageLimitExhausted = (-not [string]::IsNullOrWhiteSpace([string] $reachedType)) -or (
			(-not ($hasCredits -or $unlimited)) -and (
				(($ordinaryUsageAllowed -is [bool]) -and (-not $ordinaryUsageAllowed)) -or
				(($null -ne $primaryUsedPercent) -and ([double] $primaryUsedPercent -ge 100)) -or
				(($null -ne $secondaryUsedPercent) -and ([double] $secondaryUsedPercent -ge 100))
			)
		)

		if ($usageLimitExhausted)
		{
			$resetsAt = $null
			if (($null -ne $secondaryUsedPercent) -and ([double] $secondaryUsedPercent -ge 100))
			{
				$resetsAt = Get-JsonPropertyValue $secondary 'resetsAt'
			}
			if (($null -eq $resetsAt) -and ($null -ne $primaryUsedPercent) -and ([double] $primaryUsedPercent -ge 100))
			{
				$resetsAt = Get-JsonPropertyValue $primary 'resetsAt'
			}
			if ($null -eq $resetsAt)
			{
				$resetsAt = Get-JsonPropertyValue $rateLimits 'resetsAt'
			}
			if ($null -eq $resetsAt)
			{
				$resetsAt = Get-JsonPropertyValue $primary 'resetsAt'
			}
			if ($null -eq $resetsAt)
			{
				$resetsAt = Get-JsonPropertyValue $secondary 'resetsAt'
			}

			$details = [System.Collections.Generic.List[string]]::new()
			if (-not [string]::IsNullOrWhiteSpace([string] $reachedType))
			{
				[void] $details.Add([string] $reachedType)
			}
			if ($null -ne $resetsAt)
			{
				if (($resetsAt -is [int]) -or ($resetsAt -is [long]))
				{
					$resetUtc = [System.DateTimeOffset]::FromUnixTimeSeconds([long] $resetsAt).ToString('u')
					[void] $details.Add("resetsAt=$resetUtc")
				}
				elseif (-not [string]::IsNullOrWhiteSpace([string] $resetsAt))
				{
					[void] $details.Add("resetsAt=$resetsAt")
				}
			}

			$detailSuffix = if ($details.Count -gt 0) { " ($($details -join ', '))" } else { '' }
			$result.status = 'error'
			$result.message = "Codex account usage limit is exhausted$detailSuffix"
			$exitCode = 1
		}
		else
		{
			$result.status = if ($blocked) { 'blocked' } else { 'pass' }
			$exitCode = if ($blocked) { 2 } else { 0 }
		}
	}
	catch
	{
		$result.status = 'error'
		$result.message = $_.Exception.Message
		$exitCode = 1
	}

	[Console]::Out.Write(($result | ConvertTo-Json -Depth 8 -Compress))
	exit $exitCode
}

$route = Resolve-CodexRoute $Skill $Mode
$effectiveNoRetry = $route.IsWorkerRoute -or [bool] $NoRetry

if ($PSCmdlet.ParameterSetName -ceq 'Launch')
{
	if ($Skill.Contains(':') -or ($PSBoundParameters.ContainsKey('Mode') -and [string]::IsNullOrWhiteSpace($Mode)) -or ($null -eq $route.Agent))
	{
		Write-Error "unrouted skill or mode '$($route.Key)'; run -ListRoutes on $PSCommandPath" -ErrorAction Continue
		exit 1
	}

	$Agent = $route.Agent
}

# Only the modes that start Codex refuse the key; a wait, route listing, or model check runs in any environment.
if ($null -ne [Environment]::GetEnvironmentVariable('OPENAI_API_KEY', 'Process'))
{
	Write-Error 'refusing to launch Codex with inherited OPENAI_API_KEY' -ErrorAction Continue
	exit 126
}

$codex = Get-Command codex -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $codex)
{
	Write-Error 'codex CLI not found on PATH' -ErrorAction Continue
	exit 127
}

$modeValue = if ([string]::IsNullOrWhiteSpace($Mode)) { $null } else { $Mode }

if ($PSCmdlet.ParameterSetName -ceq 'Launch')
{
	# Every host shell call starts in a fresh working directory, so the detached run only ever sees absolute paths.
	$absoluteWorktree = [System.IO.Path]::GetFullPath($Worktree)
	$absolutePrompt = [System.IO.Path]::GetFullPath($PromptFile)
	$absoluteOutput = [System.IO.Path]::GetFullPath($OutFile)
	try
	{
		$null = Get-RoleDeveloperInstructions $absoluteWorktree $route.Role
	}
	catch
	{
		Write-Error $_.Exception.Message -ErrorAction Continue
		exit 1
	}
	$promptBytes = [System.IO.File]::ReadAllBytes($absolutePrompt)
	if (-not [string]::IsNullOrEmpty($SharedPromptFile))
	{
		# Joined once here so the detached run, its retry included, reads one unchanged prompt file.
		$sharedBytes = [System.IO.File]::ReadAllBytes([System.IO.Path]::GetFullPath($SharedPromptFile))
		$promptBytes = [byte[]] ($sharedBytes + [byte[]] (10, 10) + $promptBytes)
	}
	# Checked as sent across the joined brief bytes, so with -SharedPromptFile either file may supply Role: or Governing paths:.
	$briefLines = [System.Text.Encoding]::UTF8.GetString($promptBytes) -split '\r?\n'
	if (-not ($briefLines -like 'Role:*') -or -not ($briefLines -like 'Governing paths:*'))
	{
		Write-Error 'refusing a launch brief that has no line starting with Role: or no line starting with Governing paths:' -ErrorAction Continue
		exit 1
	}
	$runId = [guid]::NewGuid().ToString('N')
	$detachedPrompt = Join-Path $temporaryDirectory "broken-engine-codex-run-$runId.prompt.md"

	New-Item -ItemType Directory -Path $recordDirectory -Force | Out-Null
	# Records are kept for repeat waits, so a launch is what bounds the directory.
	Get-ChildItem -LiteralPath $recordDirectory -File -ErrorAction SilentlyContinue |
		Where-Object { $_.LastWriteTimeUtc -lt (Get-Date).ToUniversalTime().AddDays(-7) } |
		Remove-Item -Force -ErrorAction SilentlyContinue

	# The publishing rename needs the destination directory, and failing here beats failing after Codex ran.
	$outputParent = [System.IO.Path]::GetDirectoryName($absoluteOutput)
	New-Item -ItemType Directory -Path $outputParent -Force | Out-Null

	# The prompt is copied because the detached run outlives the caller that wrote it.
	[System.IO.File]::WriteAllBytes($detachedPrompt, $promptBytes)

	$start = [System.Diagnostics.ProcessStartInfo]::new((Get-Process -Id $PID).Path)
	# Shell execution keeps the worker from holding the caller's capture pipes open.
	$start.UseShellExecute = $true
	$start.WindowStyle = [System.Diagnostics.ProcessWindowStyle]::Hidden
	$start.WorkingDirectory = $ExecutionContext.SessionState.Path.CurrentFileSystemLocation.ProviderPath
	foreach ($argument in @('-NoProfile', '-NonInteractive', '-File', $PSCommandPath,
		'-InternalRunId', $runId, '-Skill', $Skill, '-Worktree', $absoluteWorktree, '-PromptFile', $detachedPrompt,
		'-OutFile', $absoluteOutput, '-Agent', $Agent))
	{
		$start.ArgumentList.Add($argument)
	}
	if ($null -ne $modeValue)
	{
		$start.ArgumentList.Add('-Mode')
		$start.ArgumentList.Add($modeValue)
	}
	if ($NoRetry)
	{
		$start.ArgumentList.Add('-NoRetry')
	}
	$detached = [System.Diagnostics.Process]::Start($start)
	try
	{
		# The launch handle identifies this worker even if it has already exited.
		[ordered]@{
			schemaVersion = $runSchemaVersion
			runId = $runId
			processId = $detached.Id
			processStartTicks = $detached.StartTime.ToUniversalTime().Ticks
			outFile = $absoluteOutput
			skill = $Skill
			mode = $modeValue
			noRetry = $effectiveNoRetry
		} | ConvertTo-Json -Depth 4 -Compress | Set-Content -LiteralPath (Get-RunRecordPath $runId) -Encoding utf8NoBOM
	}
	finally
	{
		$detached.Dispose()
	}

	Wait-Run $runId
	exit 0
}

# Detached-run mode: the caller is already gone, so the result reaches it only through the records below.
$stagingOutput = Join-Path $temporaryDirectory "broken-engine-codex-run-$InternalRunId.output.md"
$retryStagingOutput = Join-Path $temporaryDirectory "broken-engine-codex-run-$InternalRunId.output-retry.md"
$pendingOutput = Join-Path ([System.IO.Path]::GetDirectoryName($OutFile)) "$InternalRunId.partial.md"
# Retained beside the run records: both attempts truncate and rewrite it, so it always holds the
# stderr of the attempt whose exit code is reported.
$stderrOutput = Get-StderrRecordPath $InternalRunId
$exitCode = 1
$reason = $null
$retried = $false
$malformed = $false
$firstAttemptOutFile = $null

try
{
	Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1')
	$exitCode = Invoke-CodexAttempt $stagingOutput
	$finalStaging = $stagingOutput
	if ($exitCode -eq 0)
	{
		if ($route.IsWorkerRoute)
		{
			$stagingReadable = $false
			$stagingContent = $null
			try
			{
				$stagingContent = [System.IO.File]::ReadAllText($finalStaging, [System.Text.UTF8Encoding]::new($false))
				$stagingReadable = $true
			}
			catch
			{
				$malformed = $true
				$reason = 'malformed: codex exited 0 without writing an output file'
			}

			if ($stagingReadable)
			{
				if ([string]::IsNullOrWhiteSpace($stagingContent))
				{
					$malformed = $true
					$reason = 'malformed: worker produced empty output'
				}

				try
				{
					Publish-OutputFile $finalStaging $OutFile $pendingOutput
				}
				catch
				{
					$malformed = $true
					$reason = 'malformed: failed to publish worker output file'
				}
			}
		}
		else
		{
			$malformed = -not (Get-CodexVerdictLine ([string](Get-Content -LiteralPath $stagingOutput -Raw -ErrorAction SilentlyContinue)))
			if ($malformed -and (-not $effectiveNoRetry))
			{
				# The first attempt's bytes are the only evidence of what went wrong, so they are kept
				# beside the result before the second attempt takes over the caller's out-file. An
				# attempt whose file cannot be read or copied is malformed with no evidence to keep,
				# and losing that evidence must never cost the retry the malformed result has earned.
				if (Test-Path -LiteralPath $stagingOutput -PathType Leaf)
				{
					try
					{
						$firstAttemptOutFile = Get-FirstAttemptOutFilePath $OutFile
						Publish-OutputFile $stagingOutput $firstAttemptOutFile $pendingOutput
					}
					catch
					{
						$firstAttemptOutFile = $null
					}
				}

				$retried = $true
				# $PromptFile is untouched between the attempts, which is what makes the retry identical.
				$exitCode = Invoke-CodexAttempt $retryStagingOutput
				$finalStaging = $retryStagingOutput
				$malformed = ($exitCode -eq 0) -and (-not (Get-CodexVerdictLine ([string](Get-Content -LiteralPath $retryStagingOutput -Raw -ErrorAction SilentlyContinue))))
			}

			if ($exitCode -eq 0)
			{
				# A final attempt that wrote no file is already malformed, and has no bytes to publish.
				if (Test-Path -LiteralPath $finalStaging -PathType Leaf)
				{
					try
					{
						Publish-OutputFile $finalStaging $OutFile $pendingOutput
					}
					catch
					{
						# Bytes that cannot reach the out-file leave it carrying no verdict line either way,
						# so an unpublishable result is the same malformed answer as one never written.
						$malformed = $true
					}
				}

				if ($malformed)
				{
					# The evidence path is named only when a first-attempt file was actually retained.
					$reason = if ($null -ne $firstAttemptOutFile) { "malformed: no final verdict line after one identical retry; the first attempt's result is at $firstAttemptOutFile" } else { 'malformed: the result carries no final verdict line' }
				}
			}
		}
	}

	if ($exitCode -ne 0)
	{
		# The CLI's own error text is the only diagnosis a caller gets, but the receipt is read into
		# a parent session's context, so only the last ERROR: line (or last non-empty line) survives,
		# capped in length.
		$reason = "codex exited $exitCode"
		$tail = Get-StderrTail $stderrOutput
		if ($null -ne $tail)
		{
			$reason = "${reason}: $tail"
		}
	}
}
catch
{
	$exitCode = 1
	$malformed = $false
	$reason = $_.Exception.Message
}
finally
{
	Remove-Item -LiteralPath $PromptFile, $stagingOutput, $retryStagingOutput, $pendingOutput -Force -ErrorAction SilentlyContinue
	# A poll reads the done record the moment it exists, so it appears whole through a same-directory rename.
	$pendingDoneRecord = Join-Path $recordDirectory "$InternalRunId.done.partial.json"
	[ordered]@{
		schemaVersion = $runSchemaVersion
		skill = $Skill
		mode = $modeValue
		noRetry = $effectiveNoRetry
		exitCode = $exitCode
		reason = $reason
		outFile = $OutFile
		retried = $retried
		malformed = $malformed
		firstAttemptOutFile = $firstAttemptOutFile
	} | ConvertTo-Json -Depth 4 -Compress | Set-Content -LiteralPath $pendingDoneRecord -Encoding utf8NoBOM
	Move-Item -LiteralPath $pendingDoneRecord -Destination (Get-DoneRecordPath $InternalRunId) -Force
}

exit $exitCode
