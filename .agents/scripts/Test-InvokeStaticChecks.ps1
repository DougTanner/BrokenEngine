# Regression test for Invoke-StaticChecks.ps1's review-round-scenarios row: a blocked case's failure entry
# carries `lastStep`, the last heading line the case printed, and `lastStderr`, its last non-empty stderr line,
# each null when the case printed none. A scratch Git repository under the system temp directory holds a copy of
# the runner, the files it imports or checks for, and two stub cases added after its baseline commit; the
# scratch repository is removed in finally. The timeout branch adds the same entry and is not run here.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:ScratchRoot = Join-Path ([IO.Path]::GetTempPath()) "InvokeStaticChecksTest_$([Guid]::NewGuid().ToString('N'))"
$script:Utf8 = [Text.UTF8Encoding]::new($false)
$script:RepositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$script:CopiedFiles = @(
	'.agents/scripts/Invoke-StaticChecks.ps1',
	'.agents/scripts/AgentScriptCommon.psm1',
	'.agents/scripts/SessionChangeInventory.psm1',
	'.agents/scripts/SourceAffinity.psm1',
	'.agents/scripts/Write-SessionWorkflowContext.ps1',
	'.agents/scripts/ReviewRoundScenarios/ScenarioCommon.ps1',
	'.agents/skills/external-skill-creator/scripts/Validate-Skill.ps1',
	'.agents/skills/update-vcxproj/scripts/Invoke-VcxprojPairCheck.ps1'
)

function Assert-Equal($Actual, $Expected, [string] $Message) {
	if ($Actual -cne $Expected) {
		throw "Assertion failed: $Message (expected '$Expected', got '$Actual')"
	}
}

function Assert-NullField($Entry, [string] $Name, [string] $Message) {
	if (-not ($Entry.PSObject.Properties.Name -ccontains $Name)) { throw "Assertion failed: $Message (field $Name missing)" }
	if ($null -ne $Entry.$Name) { throw "Assertion failed: $Message (expected null, got '$($Entry.$Name)')" }
}

function Write-ScratchFile([string] $Path, [string] $Text) {
	$full = Join-Path $script:ScratchRoot $Path
	[void] [IO.Directory]::CreateDirectory((Split-Path $full))
	[IO.File]::WriteAllText($full, $Text, $script:Utf8)
}

function Invoke-ScratchGit([string[]] $Arguments) {
	$out = & git -C $script:ScratchRoot @Arguments
	if ($LASTEXITCODE -ne 0) { throw "git $($Arguments -join ' ') exited $LASTEXITCODE." }
	return $out
}

try {
	[void] [IO.Directory]::CreateDirectory($script:ScratchRoot)
	Invoke-ScratchGit @('init', '-q', '-b', 'main') | Out-Null
	Invoke-ScratchGit @('config', 'user.name', 'scratch') | Out-Null
	Invoke-ScratchGit @('config', 'user.email', 'scratch@example.invalid') | Out-Null
	Invoke-ScratchGit @('config', 'core.autocrlf', 'false') | Out-Null
	Write-ScratchFile '.gitignore' "Temp/`n"
	foreach ($path in $script:CopiedFiles) {
		Write-ScratchFile $path ([IO.File]::ReadAllText((Join-Path $script:RepositoryRoot $path), $script:Utf8))
	}
	Invoke-ScratchGit @('add', '-A') | Out-Null
	Invoke-ScratchGit @('commit', '-q', '-m', 'baseline') | Out-Null
	$baseline = "$(Invoke-ScratchGit @('rev-parse', 'HEAD'))".Trim()

	# One case prints an earlier and a later heading, then a plain line, writes two stderr lines followed by blank
	# ones, and exits non-zero; the other prints nothing and exits non-zero.
	Write-ScratchFile '.agents/scripts/ReviewRoundScenarios/HeadingCase.ps1' ((@(
		'param([string] $ScratchRoot)',
		"'## case earlier heading'",
		"'### step later heading (exit 0)'",
		"'plain output line'",
		"[Console]::Error.WriteLine('first error line')",
		"[Console]::Error.WriteLine('  last error line  ')",
		"[Console]::Error.WriteLine('')",
		"[Console]::Error.WriteLine('   ')",
		'exit 3'
	) -join "`n") + "`n")
	Write-ScratchFile '.agents/scripts/ReviewRoundScenarios/SilentCase.ps1' "param([string] `$ScratchRoot)`nexit 4`n"

	$runner = Join-Path $script:ScratchRoot '.agents/scripts/Invoke-StaticChecks.ps1'
	$raw = & ([Environment]::ProcessPath) -NoProfile -NonInteractive -File $runner -RepositoryRoot $script:ScratchRoot -Baseline $baseline -IncludeUntracked
	$exitCode = $LASTEXITCODE
	$doc = ($raw -join "`n") | ConvertFrom-Json -Depth 32

	Assert-Equal $exitCode 2 'runner exit code'
	Assert-Equal $doc.schemaVersion 'broken-engine-static-checks/v13' 'schemaVersion'
	$rows = @($doc.checks | Where-Object { $_.name -ceq 'review-round-scenarios' })
	Assert-Equal $rows.Count 1 'review-round-scenarios row count'
	Assert-Equal $rows[0].status 'blocked' 'review-round-scenarios status'
	$entries = @($rows[0].detail.failures)
	Assert-Equal $entries.Count 2 'failure entry count'

	$heading = @($entries | Where-Object { $_.caseFile -ceq 'HeadingCase.ps1' })
	Assert-Equal $heading.Count 1 'HeadingCase entry count'
	Assert-Equal $heading[0].exitCode 3 'HeadingCase exitCode'
	Assert-Equal $heading[0].lastStep '### step later heading (exit 0)' 'HeadingCase lastStep'
	Assert-Equal $heading[0].lastStderr 'last error line' 'HeadingCase lastStderr'

	$silent = @($entries | Where-Object { $_.caseFile -ceq 'SilentCase.ps1' })
	Assert-Equal $silent.Count 1 'SilentCase entry count'
	Assert-Equal $silent[0].exitCode 4 'SilentCase exitCode'
	Assert-NullField $silent[0] 'lastStep' 'SilentCase lastStep'
	Assert-NullField $silent[0] 'lastStderr' 'SilentCase lastStderr'
}
finally {
	if (Test-Path -LiteralPath $script:ScratchRoot) { Remove-Item -LiteralPath $script:ScratchRoot -Recurse -Force }
}

Write-Output 'PASS: Test-InvokeStaticChecks.ps1'
