# Origin-filtered inbound-reference sweep for one skill name over the fixed root
# set (excluding the skill's own directory, non-AGENTS.md planning trees, and
# non-reference lines). The validating agent decides which hits are invocation
# requirements and which are user-typed examples.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $SkillName
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:RepoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\..'))
$script:MaximumTextLength = 160
$script:MaximumMessageLength = 256

# The documented root set. Each file is attributed to the first root it
# matches, so per-root counts never double-count a file.
$script:SweepRoots = @(
	[ordered]@{ name = 'AGENTS.md'; prefix = $null }
	[ordered]@{ name = '.agents/skills/'; prefix = '.agents/skills/' }
	[ordered]@{ name = '.agents/references/'; prefix = '.agents/references/' }
	[ordered]@{ name = 'Documents/'; prefix = 'Documents/' }
	[ordered]@{ name = '.claude/agents/'; prefix = '.claude/agents/' }
	[ordered]@{ name = '.codex/agents/'; prefix = '.codex/agents/' }
	[ordered]@{ name = '.agents/agents/'; prefix = '.agents/agents/' }
)

# Every root starts at zero so even an early failure envelope reports a count per
# documented root.
$script:InitialRootHitCounts = [ordered]@{}
foreach ($sweepRoot in $script:SweepRoots) { $script:InitialRootHitCounts[$sweepRoot.name] = 0 }

$result = [ordered]@{
	schemaVersion = 'broken-engine-skill-inbound-references/v2'
	status = 'error'
	code = 'internal.error'
	message = 'Inbound reference sweep did not run.'
	skillName = $SkillName
	roots = @($script:SweepRoots | ForEach-Object { $_.name })
	rootHitCounts = $script:InitialRootHitCounts
	totalHits = 0
	records = @()
}

function Complete-InboundSweep([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message)
{
	$result.status = $Status
	$result.code = $Code
	$result.message = if ($Message.Length -gt $script:MaximumMessageLength) { $Message.Substring(0, $script:MaximumMessageLength) } else { $Message }
	$json = $result | ConvertTo-Json -Depth 32 -Compress
	[Console]::Out.Write($json)
	exit $ExitCode
}

function Get-SweepRootName([string] $RelativePath)
{
	foreach ($root in $script:SweepRoots)
	{
		if ($null -eq $root.prefix)
		{
			if ([IO.Path]::GetFileName($RelativePath) -ceq 'AGENTS.md') { return $root.name }
			continue
		}

		if ($RelativePath.StartsWith($root.prefix, [StringComparison]::Ordinal)) { return $root.name }
	}

	return $null
}

try
{
	if ([string]::IsNullOrWhiteSpace($SkillName) -or $SkillName -cmatch '\s')
	{
		Complete-InboundSweep 1 'error' 'inbound-references.invalid-skill-name' "SkillName must be a single non-blank token: '$SkillName'."
	}

	# git grep --untracked searches tracked and untracked, non-ignored files on
	# disk and does not descend into the .claude/skills symlink, so no hit is
	# reported twice.
	$pathspecs = @($script:SweepRoots | ForEach-Object { if ($null -eq $_.prefix) { ':(glob)**/AGENTS.md' } else { $_.prefix } })
	$hits = @(& git -C $script:RepoRoot grep -z -n -I -F --untracked --no-column --no-color --no-recurse-submodules -e $SkillName -- @pathspecs)
	if ($LASTEXITCODE -gt 1)
	{
		Complete-InboundSweep 1 'error' 'inbound-references.git-failed' 'git grep failed in the repository root.'
	}

	$selfPrefix = ".agents/skills/$SkillName/"
	$escapedSkillName = [regex]::Escape($SkillName)
	$skillRefSuffix = '(?![A-Za-z0-9_-]|\.[A-Za-z0-9])'
	$skillRefPattern = if ($SkillName.Contains('-'))
	{
		'(?:^|[^A-Za-z0-9_.-])' + $escapedSkillName + $skillRefSuffix
	}
	else
	{
		'(?:(?:[/$]|Skill:\s*|nextAction:\s*)' + $escapedSkillName + $skillRefSuffix + '|([`''"])' + $escapedSkillName + '\1)'
	}

	$records = [Collections.Generic.List[object]]::new()
	foreach ($hit in $hits)
	{
		$fields = $hit.Split([char]0, 3)
		$relative = $fields[0]
		if ($relative.StartsWith($selfPrefix, [StringComparison]::Ordinal)) { continue }

		$rootName = Get-SweepRootName $relative
		if ($null -eq $rootName) { continue }

		if (
			$rootName -ceq 'Documents/' -and (
				$relative.StartsWith('Documents/Plans/', [StringComparison]::Ordinal) -or
				$relative.StartsWith('Documents/Features/', [StringComparison]::Ordinal) -or
				$relative.StartsWith('Documents/Investigations/', [StringComparison]::Ordinal)
			)
		)
		{
			continue
		}

		if ($fields[2] -cnotmatch $skillRefPattern) { continue }

		$result.rootHitCounts[$rootName] = $result.rootHitCounts[$rootName] + 1
		$text = $fields[2].Trim()
		if ($text.Length -gt $script:MaximumTextLength) { $text = $text.Substring(0, $script:MaximumTextLength) }
		$records.Add([ordered]@{ path = $relative; line = [int] $fields[1]; text = $text })
	}

	$result.records = @($records)
	$result.totalHits = $records.Count
	Complete-InboundSweep 0 'pass' 'ok' "Swept $($result.roots.Count) roots for '$SkillName': $($result.totalHits) hits."
}
catch
{
	Complete-InboundSweep 1 'error' 'internal.error' $_.Exception.Message
}
