# Regression test for the public subagent `SKILL.md` section check (header exemption (2)), the main-owned reference
# check (header exemption (3)), and brief path pairing that no `Baseline:` line text affects (case (h)) in
# .agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1.
# Writes synthetic Claude and native `agy` JSONL fixtures under the system temp directory, removes them in finally,
# and takes section ranges from the live `SKILL.md` headings.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:ProjectionPath = Join-Path $PSScriptRoot 'Get-TranscriptProjection.ps1'
$script:SkillsRoot = Join-Path $PSScriptRoot '..\..'
$script:RepoRoot = ([IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\..')) -replace '\\', '/').TrimEnd('/')
$script:Utf8 = [Text.UTF8Encoding]::new($false)
$script:CaseCount = 0

function Assert-ArrayEqual([string[]] $Actual, [string[]] $Expected, [string] $Message) {
	$actualList = @($Actual)
	$expectedList = @($Expected)
	if ($actualList.Count -ne $expectedList.Count) {
		throw "Assertion failed: $Message (expected count $($expectedList.Count), got $($actualList.Count): [$($actualList -join ' | ')])"
	}
	for ($i = 0; $i -lt $expectedList.Count; $i++) {
		if ($actualList[$i] -cne $expectedList[$i]) {
			throw "Assertion failed: $Message at index $i (expected '$($expectedList[$i])', got '$($actualList[$i])')"
		}
	}
}

function Get-SkillPath([string] $Skill) {
	return "$script:RepoRoot/.agents/skills/$Skill/SKILL.md"
}

function Get-SkillSection([string] $Skill, [string] $Title) {
	$path = Join-Path $script:SkillsRoot "$Skill\SKILL.md"
	$doc = ConvertFrom-Markdown -Path $path
	$headings = @($doc.Tokens | Where-Object {
		$_ -is [Markdig.Syntax.HeadingBlock] -and $_.Level -eq 2 -and $_.Column -eq 0 -and $_.HeaderChar -eq [char] '#'
	} | ForEach-Object { $_.Line + 1 })
	$lines = [IO.File]::ReadAllLines($path)
	for ($i = 0; $i -lt $headings.Count; $i++) {
		if ($lines[$headings[$i] - 1] -ceq "## $Title") {
			$end = if ($i + 1 -lt $headings.Count) { $headings[$i + 1] - 1 } else { $lines.Count }
			return @{ Start = $headings[$i]; End = $end }
		}
	}
	throw "Fixture setup: $Skill has no ## $Title heading"
}

function Get-UseRow([int] $Line, [string] $Name, $InputObject) {
	$summary = ($InputObject | ConvertTo-Json -Compress -Depth 100) -replace '\s+', ' '
	return '{0} use {1} {2}' -f $Line, $Name, $summary.Substring(0, [Math]::Min(160, $summary.Length))
}

# Claude records: each call returns the record and its expected `use`/`result` row.
function New-ClaudeRead([string] $Id, [string] $Path, $Offset, $Limit) {
	$toolInput = [ordered]@{ file_path = $Path }
	if ($null -ne $Offset) { $toolInput.offset = $Offset }
	if ($null -ne $Limit) { $toolInput.limit = $Limit }
	return @{ Name = 'Read'; Id = $Id; Input = $toolInput }
}

function New-ClaudeBrief([string] $Id, [string] $Role, [string] $Skill) {
	$toolInput = [ordered]@{ description = 'fixture'; prompt = "Role: $Role`nSkill: $Skill`nGoverning paths: AGENTS.md" }
	return @{ Name = 'Agent'; Id = $Id; Input = $toolInput }
}

# Writes one assistant record per call, followed by a successful text result record for each `Read`.
function Invoke-ClaudeFixture([string] $Name, [object[]] $Calls) {
	$records = [Collections.Generic.List[string]]::new()
	$expectedRows = [Collections.Generic.List[string]]::new()
	$callLines = @{}
	foreach ($call in $Calls) {
		$records.Add(([ordered]@{
			type = 'assistant'
			cwd = $script:RepoRoot
			message = [ordered]@{ role = 'assistant'; content = @([ordered]@{ type = 'tool_use'; id = $call.Id; name = $call.Name; input = $call.Input }) }
		} | ConvertTo-Json -Compress -Depth 100))
		$callLines[$call.Id] = $records.Count
		$expectedRows.Add((Get-UseRow $records.Count $call.Name $call.Input))
		if ($call.Name -ceq 'Read') {
			$records.Add(([ordered]@{
				type = 'user'
				cwd = $script:RepoRoot
				message = [ordered]@{ role = 'user'; content = @([ordered]@{ type = 'tool_result'; tool_use_id = $call.Id; content = 'fixture text' }) }
			} | ConvertTo-Json -Compress -Depth 100))
			$expectedRows.Add(('{0} result {1} len {2}' -f $records.Count, $call.Id, ('fixture text' | ConvertTo-Json -Compress).Length))
		}
	}
	$rows = Invoke-Projection $Name $records
	return @{ Rows = $rows; Lines = $callLines; StreamRows = $expectedRows; LineCount = $records.Count }
}

function Invoke-Projection([string] $Name, [Collections.Generic.List[string]] $Records) {
	$tempFile = Join-Path ([IO.Path]::GetTempPath()) ("GetTranscriptProjectionTest_$([Guid]::NewGuid().ToString('N')).jsonl")
	try {
		[IO.File]::WriteAllText($tempFile, (($Records -join "`n") + "`n"), $script:Utf8)
		$raw = @(& pwsh -NoProfile -NonInteractive -File $script:ProjectionPath -TranscriptPath $tempFile)
		if ($LASTEXITCODE -ne 0) { throw "Assertion failed: ${Name}: projection exit code $LASTEXITCODE" }
		$script:CaseCount++
		return , [string[]] $raw
	}
	finally {
		if (Test-Path -LiteralPath $tempFile) {
			Remove-Item -LiteralPath $tempFile -Force
		}
	}
}

function Get-MatchRows([string[]] $Rows) {
	return , [string[]] @($Rows | Where-Object { $_ -cmatch '^\d+ match ' })
}

$agentHarness = Get-SkillPath 'agent-harness'
$reduceFile = Get-SkillPath 'reduce-file'
$prepareChange = Get-SkillPath 'prepare-change'
$ahInputs = Get-SkillSection 'agent-harness' 'Inputs'
$ahHandoff = Get-SkillSection 'agent-harness' 'Handoff'
$rfHandoff = Get-SkillSection 'reduce-file' 'Handoff'
$pcInputs = Get-SkillSection 'prepare-change' 'Inputs'
$pcHandoff = Get-SkillSection 'prepare-change' 'Handoff'

# (a) Card check (2) fixture, Claude control case: a 1-100 read before the brief is reported; complete row list.
$r = Invoke-ClaudeFixture 'check-2' @(
	(New-ClaudeRead 'toolu_r1' $agentHarness 1 100),
	(New-ClaudeBrief 'toolu_a1' 'runner' '/agent-harness')
)
$expected = @($r.StreamRows) + @(
	('{0} match {1} read-at {2}' -f $r.Lines['toolu_a1'], $agentHarness, $r.Lines['toolu_r1']),
	('checkpoint-span start=1 end={0} exclude=none exclude-id=none' -f $r.LineCount)
)
Assert-ArrayEqual $r.Rows $expected 'check-2: complete rows'

# (b) Same-path control: repeated in-section reads, including a reduce-file `## Handoff` read spanning its fenced line.
$r = Invoke-ClaudeFixture 'section-reads' @(
	(New-ClaudeRead 'toolu_r1' $agentHarness $ahInputs.Start ($ahInputs.End - $ahInputs.Start + 1)),
	(New-ClaudeRead 'toolu_r2' $agentHarness $ahHandoff.Start ($ahHandoff.End - $ahHandoff.Start + 1)),
	(New-ClaudeRead 'toolu_r3' $agentHarness $ahInputs.Start ($ahInputs.End - $ahInputs.Start + 1)),
	(New-ClaudeRead 'toolu_r4' $reduceFile $rfHandoff.Start ($rfHandoff.End - $rfHandoff.Start + 1)),
	(New-ClaudeBrief 'toolu_a1' 'runner' '/agent-harness'),
	(New-ClaudeBrief 'toolu_a2' 'implementer' 'reduce-file')
)
Assert-ArrayEqual (Get-MatchRows $r.Rows) @() 'section-reads: match rows'

# (c) General-rule cases: each yields exactly one row at its brief.
$generalCases = @(
	@{ Name = 'heading-crossing-range'; Path = $prepareChange; Skill = '/prepare-change'; Offset = $pcInputs.Start; Limit = ($pcHandoff.Start + 58 - $pcInputs.Start + 1); After = $false },
	@{ Name = 'unranged'; Path = $agentHarness; Skill = '/agent-harness'; Offset = $null; Limit = $null; After = $false },
	@{ Name = 'small-crossing'; Path = $agentHarness; Skill = '/agent-harness'; Offset = ($ahInputs.Start - 10); Limit = 30; After = $false },
	@{ Name = 'whole-after-brief'; Path = $agentHarness; Skill = '/agent-harness'; Offset = 1; Limit = 2000; After = $true },
	@{ Name = 'agents-path-skill'; Path = $agentHarness; Skill = '`.agents/skills/agent-harness/SKILL.md`'; Offset = $null; Limit = $null; After = $false },
	@{ Name = 'claude-alias-skill'; Path = $agentHarness; Skill = '.claude/skills/agent-harness/SKILL.md'; Offset = $null; Limit = $null; After = $false }
)
foreach ($case in $generalCases) {
	$read = New-ClaudeRead 'toolu_r1' $case.Path $case.Offset $case.Limit
	$brief = New-ClaudeBrief 'toolu_a1' 'runner' $case.Skill
	$calls = if ($case.After) { @($brief, $read) } else { @($read, $brief) }
	$r = Invoke-ClaudeFixture $case.Name $calls
	Assert-ArrayEqual (Get-MatchRows $r.Rows) @(('{0} match {1} read-at {2}' -f $r.Lines['toolu_a1'], $case.Path, $r.Lines['toolu_r1'])) "$($case.Name): match rows"
}

# (d) A whole read whose skill no brief in the span names yields no row.
$r = Invoke-ClaudeFixture 'unnamed-skill' @(
	(New-ClaudeRead 'toolu_r1' $agentHarness $null $null),
	(New-ClaudeBrief 'toolu_a1' 'builder' '/compile')
)
Assert-ArrayEqual (Get-MatchRows $r.Rows) @() 'unnamed-skill: match rows'

# (e) The only naming brief follows a checkpoint dispatch, in the next span: no row; the span ends before the dispatch.
$r = Invoke-ClaudeFixture 'cross-checkpoint' @(
	(New-ClaudeRead 'toolu_r1' $reduceFile $null $null),
	(New-ClaudeBrief 'toolu_c1' 'reviewer' '/next-plan-checkpoint-review'),
	(New-ClaudeBrief 'toolu_a1' 'implementer' '/reduce-file')
)
Assert-ArrayEqual (Get-MatchRows $r.Rows) @() 'cross-checkpoint: match rows'
Assert-ArrayEqual @($r.Rows | Where-Object { $_ -clike 'checkpoint-span *' }) @(('checkpoint-span start=1 end={0} exclude=none exclude-id=none' -f ($r.Lines['toolu_c1'] - 1))) 'cross-checkpoint: checkpoint-span'

# (f) Native `agy` control case: an in-section `read_file` yields no row, a heading-crossing one yields one row at the
# `invoke_subagent` brief; no worktree root is resolved, so the skill is identified by path suffix. Complete row list.
$agyRecords = [Collections.Generic.List[string]]::new()
$agyExpected = [Collections.Generic.List[string]]::new()
$agyCalls = @(
	@{ Name = 'read_file'; Args = [ordered]@{ Path = $agentHarness; StartLine = $ahInputs.Start; EndLine = $ahInputs.End } },
	@{ Name = 'read_file'; Args = [ordered]@{ Path = $agentHarness; StartLine = ($ahInputs.Start + 1); EndLine = ($ahHandoff.Start + 1) } },
	@{ Name = 'invoke_subagent'; Args = [ordered]@{ Role = 'runner'; Prompt = "Role: runner`nSkill: agent-harness`nGoverning paths: AGENTS.md" } }
)
$agyLines = @()
$step = 0
foreach ($call in $agyCalls) {
	$agyRecords.Add(([ordered]@{ type = 'PLANNER_RESPONSE'; step_index = $step; tool_calls = @([ordered]@{ name = $call.Name; args = $call.Args }) } | ConvertTo-Json -Compress -Depth 100))
	$agyLines += $agyRecords.Count
	$agyExpected.Add((Get-UseRow $agyRecords.Count $call.Name $call.Args))
	if ($call.Name -ceq 'read_file') {
		$agyRecords.Add(([ordered]@{ type = 'GENERIC'; step_index = ($step + 1); content = 'fixture text' } | ConvertTo-Json -Compress -Depth 100))
		$agyExpected.Add(('{0} result step-{1}-0 len {2}' -f $agyRecords.Count, $step, 'fixture text'.Length))
	}
	$step += 2
}
$rows = Invoke-Projection 'agy' $agyRecords
$expected = @($agyExpected) + @(
	('{0} match {1} read-at {2}' -f $agyLines[2], $agentHarness, $agyLines[1]),
	('checkpoint-span start=1 end={0} exclude=none exclude-id=none' -f $agyRecords.Count)
)
Assert-ArrayEqual $rows $expected 'agy: complete rows'

# (g) Native `agy` main-owned reference case: a whole `read_file` of a main-owned reference listed in a brief whose
# `Baseline:` line carries no worktree path yields no `match` row; the reference is identified by path ending.
$agyRecords = [Collections.Generic.List[string]]::new()
$agyRecords.Add(([ordered]@{ type = 'PLANNER_RESPONSE'; step_index = 0; tool_calls = @([ordered]@{ name = 'read_file'; args = [ordered]@{ Path = "$script:RepoRoot/.agents/references/authority-order.md" } }) } | ConvertTo-Json -Compress -Depth 100))
$agyRecords.Add(([ordered]@{ type = 'GENERIC'; step_index = 1; content = 'fixture text' } | ConvertTo-Json -Compress -Depth 100))
$prompt = "Role: planner`nSkill: prepare-change`nGoverning paths: .agents/references/authority-order.md`nBaseline: 0123456789abcdef0123456789abcdef01234567"
$agyRecords.Add(([ordered]@{ type = 'PLANNER_RESPONSE'; step_index = 2; tool_calls = @([ordered]@{ name = 'invoke_subagent'; args = [ordered]@{ Role = 'planner'; Prompt = $prompt } }) } | ConvertTo-Json -Compress -Depth 100))
$rows = Invoke-Projection 'agy-workflow-ref' $agyRecords
Assert-ArrayEqual (Get-MatchRows $rows) @() 'agy-workflow-ref: match rows'

# (h) Native `agy` `Baseline:` case: a whole `read_file` in another checkout than the brief's `Baseline:` worktree path,
# which a `C++ notes` label follows, pairs with the brief's relative path by path ending: exactly one `match` row.
$otherRead = 'D:/other/Engine/Source/Other.cpp'
$agyRecords = [Collections.Generic.List[string]]::new()
$agyRecords.Add(([ordered]@{ type = 'PLANNER_RESPONSE'; step_index = 0; tool_calls = @([ordered]@{ name = 'read_file'; args = [ordered]@{ Path = $otherRead } }) } | ConvertTo-Json -Compress -Depth 100))
$agyRecords.Add(([ordered]@{ type = 'GENERIC'; step_index = 1; content = 'fixture text' } | ConvertTo-Json -Compress -Depth 100))
$prompt = "Role: planner`nSkill: prepare-change`nGoverning paths: Engine/Source/Other.cpp`nBaseline: 0123456789abcdef0123456789abcdef01234567; worktree: C:/Users/x/wt; C++ notes: keep"
$agyRecords.Add(([ordered]@{ type = 'PLANNER_RESPONSE'; step_index = 2; tool_calls = @([ordered]@{ name = 'invoke_subagent'; args = [ordered]@{ Role = 'planner'; Prompt = $prompt } }) } | ConvertTo-Json -Compress -Depth 100))
$rows = Invoke-Projection 'agy-baseline-label' $agyRecords
Assert-ArrayEqual (Get-MatchRows $rows) @(('3 match {0} read-at 1' -f $otherRead)) 'agy-baseline-label: match rows'

# (i) Native `agy` `/plan-alternatives` split regression: a whole `read_file` of `.agents/references/plan-alternatives.md`
# listed in a brief yields no `match` row (exemption (3)), while a whole `read_file` of `plan-alternatives/SKILL.md`
# before a `/plan-alternatives` brief still produces one `match` row at that brief (exemption (2)).
$agyRecords = [Collections.Generic.List[string]]::new()
$agyRecords.Add(([ordered]@{ type = 'PLANNER_RESPONSE'; step_index = 0; tool_calls = @([ordered]@{ name = 'read_file'; args = [ordered]@{ Path = "$script:RepoRoot/.agents/references/plan-alternatives.md" } }) } | ConvertTo-Json -Compress -Depth 100))
$agyRecords.Add(([ordered]@{ type = 'GENERIC'; step_index = 1; content = 'fixture text' } | ConvertTo-Json -Compress -Depth 100))
$prompt = "Role: planner`nSkill: prepare-change`nGoverning paths: .agents/references/plan-alternatives.md`nBaseline: 0123456789abcdef0123456789abcdef01234567"
$agyRecords.Add(([ordered]@{ type = 'PLANNER_RESPONSE'; step_index = 2; tool_calls = @([ordered]@{ name = 'invoke_subagent'; args = [ordered]@{ Role = 'planner'; Prompt = $prompt } }) } | ConvertTo-Json -Compress -Depth 100))
$rows = Invoke-Projection 'agy-plan-alternatives-ref' $agyRecords
Assert-ArrayEqual (Get-MatchRows $rows) @() 'agy-plan-alternatives-ref: match rows'

$planAlternatives = Get-SkillPath 'plan-alternatives'
$agyRecords = [Collections.Generic.List[string]]::new()
$agyRecords.Add(([ordered]@{ type = 'PLANNER_RESPONSE'; step_index = 0; tool_calls = @([ordered]@{ name = 'read_file'; args = [ordered]@{ Path = $planAlternatives } }) } | ConvertTo-Json -Compress -Depth 100))
$agyRecords.Add(([ordered]@{ type = 'GENERIC'; step_index = 1; content = 'fixture text' } | ConvertTo-Json -Compress -Depth 100))
$prompt = "Role: researcher`nSkill: /plan-alternatives`nGoverning paths: AGENTS.md`nBaseline: 0123456789abcdef0123456789abcdef01234567"
$agyRecords.Add(([ordered]@{ type = 'PLANNER_RESPONSE'; step_index = 2; tool_calls = @([ordered]@{ name = 'invoke_subagent'; args = [ordered]@{ Role = 'researcher'; Prompt = $prompt } }) } | ConvertTo-Json -Compress -Depth 100))
$rows = Invoke-Projection 'agy-plan-alternatives-skill' $agyRecords
Assert-ArrayEqual (Get-MatchRows $rows) @(('3 match {0} read-at 1' -f $planAlternatives)) 'agy-plan-alternatives-skill: match rows'

Write-Output "PASS: Test-GetTranscriptProjection.ps1 ($script:CaseCount/$script:CaseCount cases)"
exit 0
