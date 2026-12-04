# Regression test for Invoke-StaticChecks.ps1's review-round-scenarios row: a blocked case's failure entry
# carries `lastStep`, the last heading line the case printed, and `lastStderr`, its last non-empty stderr line,
# each null when the case printed none; plus WorktreeCli self-test integration (fail/blocked precedence,
# malformed JSON, missing binary, candidate-first vs canonical fallback, and trigger paths). A scratch Git
# repository under the system temp directory holds a copy of the runner, the files it imports or checks for,
# and stub cases/binaries added after its baseline commit; the scratch repository is removed in finally. The
# timeout branch adds the same entry and is not run here.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:ScratchRoot = Join-Path ([IO.Path]::GetTempPath()) "InvokeStaticChecksTest_$([Guid]::NewGuid().ToString('N'))"
$script:Utf8 = [Text.UTF8Encoding]::new($false)
$script:RepositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$script:CopiedFiles = @(
	'.agents/scripts/Invoke-StaticChecks.ps1',
	'.agents/scripts/AgentScriptCommon.psm1',
	'.agents/scripts/WorktreeCliSessionExclusion.psm1',
	'.agents/scripts/SessionChangeInventory.psm1',
	'.agents/scripts/SourceAffinity.psm1',
	'.agents/scripts/Write-SessionWorkflowContext.ps1',
	'.agents/scripts/ReviewRoundScenarios/ScenarioCommon.ps1',
	'.agents/skills/external-skill-creator/scripts/Validate-Skill.ps1',
	'.agents/skills/update-vcxproj/scripts/Invoke-VcxprojPairCheck.ps1'
)
$script:CandidateRel = 'Temp/AgentToolsCandidate/WorktreeCli.exe'
$script:CanonicalRel = 'Tools/WorktreeCli/Platforms/VisualStudio2026/Output/WorktreeCli.exe'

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

function Remove-ScratchFile([string] $Path) {
	$full = Join-Path $script:ScratchRoot $Path
	if (Test-Path -LiteralPath $full) { Remove-Item -LiteralPath $full -Force }
}

function Invoke-ScratchGit([string[]] $Arguments) {
	$out = & git -C $script:ScratchRoot @Arguments
	if ($LASTEXITCODE -ne 0) { throw "git $($Arguments -join ' ') exited $LASTEXITCODE." }
	return $out
}

function Build-StubWorktreeCli([string] $OutputExe) {
	$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
	if (-not (Test-Path -LiteralPath $csc -PathType Leaf)) { throw "Required C# compiler not found: '$csc'." }
	$sourcePath = "$OutputExe.cs"
	$source = @'
using System;
using System.IO;
using System.Reflection;
using System.Text;
using System.Threading;

class Program {
	static int Main(string[] args) {
		string basePath = Assembly.GetExecutingAssembly().Location;
		string localAppData = Environment.GetEnvironmentVariable("LOCALAPPDATA") ?? "";
		string lockDir = Path.Combine(localAppData, "BrokenEngineLocks");
		string observed = "none";
		if (Directory.Exists(lockDir)) {
			string[] ledgers = Directory.GetFiles(lockDir, "worktreecli-sessions-*.json");
			if (ledgers.Length > 0) {
				observed = File.ReadAllText(ledgers[0], Encoding.UTF8);
			}
		}
		File.WriteAllText(basePath + ".ledger-observed.txt", observed, Encoding.UTF8);
		string holdPath = basePath + ".hold.txt";
		if (File.Exists(holdPath)) {
			File.WriteAllText(basePath + ".started.txt", "started", Encoding.UTF8);
			string releasePath = basePath + ".release.txt";
			DateTime deadline = DateTime.UtcNow.AddSeconds(15);
			while (!File.Exists(releasePath) && DateTime.UtcNow < deadline) {
				Thread.Sleep(25);
			}
		}
		string[] lines = File.ReadAllLines(basePath + ".response.txt", Encoding.UTF8);
		int code = int.Parse(lines[0].Trim());
		string rawStdoutPath = basePath + ".stdout.bin";
		if (File.Exists(rawStdoutPath)) {
			byte[] raw = File.ReadAllBytes(rawStdoutPath);
			using (Stream stdout = Console.OpenStandardOutput()) {
				stdout.Write(raw, 0, raw.Length);
				stdout.Flush();
			}
		}
		else if (lines.Length > 1) {
			Console.Out.Write(string.Join("\n", lines, 1, lines.Length - 1));
		}
		string stderrPath = basePath + ".stderr.txt";
		if (File.Exists(stderrPath)) {
			Console.Error.Write(File.ReadAllText(stderrPath, Encoding.UTF8));
		}
		return code;
	}
}
'@
	[void] [IO.Directory]::CreateDirectory((Split-Path $OutputExe))
	[IO.File]::WriteAllText($sourcePath, $source, $script:Utf8)
	$out = & $csc /nologo /optimize+ /out:$OutputExe $sourcePath 2>&1
	if ($LASTEXITCODE -ne 0) { throw "csc.exe failed ($LASTEXITCODE): $($out -join "`n")" }
}

function Set-StubWorktreeCli([string] $StubTemplateExe, [string] $RelativeExePath, [int] $ExitCode, [string] $Stdout = '', [string] $Stderr = $null, [byte[]] $StdoutBytes = $null) {
	$target = Join-Path $script:ScratchRoot ($RelativeExePath -replace '/', [IO.Path]::DirectorySeparatorChar)
	[void] [IO.Directory]::CreateDirectory((Split-Path $target))
	Copy-Item -LiteralPath $StubTemplateExe -Destination $target -Force
	[IO.File]::WriteAllText("$target.response.txt", "$ExitCode`n$Stdout", $script:Utf8)
	$rawStdoutPath = "$target.stdout.bin"
	if ($null -ne $StdoutBytes) { [IO.File]::WriteAllBytes($rawStdoutPath, $StdoutBytes) }
	elseif (Test-Path -LiteralPath $rawStdoutPath) { Remove-Item -LiteralPath $rawStdoutPath -Force }
	$stderrPath = "$target.stderr.txt"
	if ($null -ne $Stderr) { [IO.File]::WriteAllText($stderrPath, $Stderr, $script:Utf8) }
	elseif (Test-Path -LiteralPath $stderrPath) { Remove-Item -LiteralPath $stderrPath -Force }
}

function Remove-StubWorktreeCli([string] $RelativeExePath) {
	$target = Join-Path $script:ScratchRoot ($RelativeExePath -replace '/', [IO.Path]::DirectorySeparatorChar)
	foreach ($path in @($target, "$target.response.txt", "$target.stdout.bin", "$target.stderr.txt", "$target.ledger-observed.txt", "$target.hold.txt", "$target.started.txt", "$target.release.txt")) {
		if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Force }
	}
}

function Invoke-StaticChecksRunner([string] $Baseline) {
	$runner = Join-Path $script:ScratchRoot '.agents/scripts/Invoke-StaticChecks.ps1'
	$raw = & ([Environment]::ProcessPath) -NoProfile -NonInteractive -File $runner -RepositoryRoot $script:ScratchRoot -Baseline $Baseline -IncludeUntracked
	$exitCode = $LASTEXITCODE
	$doc = ($raw -join "`n") | ConvertFrom-Json -Depth 32
	$rows = @($doc.checks | Where-Object { $_.name -ceq 'review-round-scenarios' })
	Assert-Equal $rows.Count 1 'review-round-scenarios row count'
	return [pscustomobject]@{ ExitCode = $exitCode; Doc = $doc; Row = $rows[0] }
}

function New-SelfTestJson([string] $Status, [int] $CaseCount, [int] $PassCount, [int] $FailCount, [object[]] $Failures = @()) {
	return ([ordered]@{
		schemaVersion = 'broken-engine-self-test/v1'
		status = $Status
		caseCount = $CaseCount
		passCount = $PassCount
		failCount = $FailCount
		durationMs = 5
		workers = 1
		failures = $Failures
	} | ConvertTo-Json -Depth 16 -Compress)
}

$script:OriginalLocalAppData = $env:LOCALAPPDATA
try {
	[void] [IO.Directory]::CreateDirectory($script:ScratchRoot)
	$script:ScratchLocalAppData = Join-Path $script:ScratchRoot 'Temp\localappdata'
	[void] [IO.Directory]::CreateDirectory($script:ScratchLocalAppData)
	$env:LOCALAPPDATA = $script:ScratchLocalAppData
	Invoke-ScratchGit @('init', '-q', '-b', 'main') | Out-Null
	Invoke-ScratchGit @('config', 'user.name', 'scratch') | Out-Null
	Invoke-ScratchGit @('config', 'user.email', 'scratch@example.invalid') | Out-Null
	Invoke-ScratchGit @('config', 'core.autocrlf', 'false') | Out-Null
	Write-ScratchFile '.gitignore' "Temp/`nTools/WorktreeCli/Platforms/VisualStudio2026/Output/`n"
	foreach ($path in $script:CopiedFiles) {
		Write-ScratchFile $path ([IO.File]::ReadAllText((Join-Path $script:RepositoryRoot $path), $script:Utf8))
	}
	Invoke-ScratchGit @('add', '-A') | Out-Null
	Invoke-ScratchGit @('commit', '-q', '-m', 'baseline') | Out-Null
	$baseline = "$(Invoke-ScratchGit @('rev-parse', 'HEAD'))".Trim()

	$stubTemplate = Join-Path $script:ScratchRoot 'Temp\stub-template\WorktreeCliStub.exe'
	Build-StubWorktreeCli $stubTemplate

	# 1. Existing two-case blocked baseline with a passing WorktreeCli.exe staged at canonical output.
	Set-StubWorktreeCli $stubTemplate $script:CanonicalRel 0 (New-SelfTestJson 'pass' 2 2 0)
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

	$run = Invoke-StaticChecksRunner $baseline
	Assert-Equal $run.ExitCode 2 'runner exit code'
	Assert-Equal $run.Doc.schemaVersion 'broken-engine-static-checks/v13' 'schemaVersion'
	Assert-Equal $run.Row.status 'blocked' 'review-round-scenarios status'
	Assert-Equal $run.Row.detail.caseCount 4 'two-case blocked baseline caseCount (2 PS + 2 C++)'
	Assert-Equal $run.Row.detail.passCount 2 'two-case blocked baseline passCount (0 PS + 2 C++)'
	$entries = @($run.Row.detail.failures)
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

	# 2. Precedence: blocked PowerShell cases + failing WorktreeCli self-test (exit 2) must stay blocked.
	$selfFailJson = New-SelfTestJson 'fail' 2 1 1 @([ordered]@{ name = 'SelfFailCase'; message = 'expected 1 got 2' })
	Set-StubWorktreeCli $stubTemplate $script:CanonicalRel 2 $selfFailJson
	$run = Invoke-StaticChecksRunner $baseline
	Assert-Equal $run.ExitCode 2 'blocked PS + failing C++ exit code'
	Assert-Equal $run.Row.status 'blocked' 'blocked PS + failing C++ stays blocked'
	Assert-Equal $run.Row.detail.caseCount 4 'blocked PS + failing C++ caseCount'
	Assert-Equal $run.Row.detail.passCount 1 'blocked PS + failing C++ passCount'
	Assert-Equal (@($run.Row.detail.failures).Count) 3 'blocked PS + failing C++ failure count'

	# 3. Passing PowerShell case + failing WorktreeCli self-test (exit 2) -> fail (runner exit 1).
	Remove-ScratchFile '.agents/scripts/ReviewRoundScenarios/HeadingCase.ps1'
	Remove-ScratchFile '.agents/scripts/ReviewRoundScenarios/SilentCase.ps1'
	Write-ScratchFile '.agents/scripts/ReviewRoundScenarios/PassCase.ps1' "param([string] `$ScratchRoot)`n'PASS: ok'`nexit 0`n"
	$run = Invoke-StaticChecksRunner $baseline
	Assert-Equal $run.ExitCode 1 'passing PS + failing C++ exit code'
	Assert-Equal $run.Row.status 'fail' 'passing PS + failing C++ status'
	Assert-Equal $run.Row.detail.caseCount 3 'passing PS + failing C++ caseCount'
	Assert-Equal $run.Row.detail.passCount 2 'passing PS + failing C++ passCount'
	Assert-Equal (@($run.Row.detail.failures).Count) 1 'passing PS + failing C++ failure count'

	# 4. Precedence: failing PowerShell case + blocked WorktreeCli self-test (exit 1) -> blocked (runner exit 2).
	Write-ScratchFile '.agents/scripts/ReviewRoundScenarios/FailCase.ps1' "param([string] `$ScratchRoot)`n'FAIL: ps assertion'`nexit 0`n"
	Set-StubWorktreeCli $stubTemplate $script:CanonicalRel 1 '' 'usage error'
	$run = Invoke-StaticChecksRunner $baseline
	Assert-Equal $run.ExitCode 2 'failing PS + exit-1 C++ exit code'
	Assert-Equal $run.Row.status 'blocked' 'failing PS + exit-1 C++ status'
	Assert-Equal (@($run.Row.detail.failures).Count) 2 'failing PS + exit-1 C++ failure count'

	# 5. Malformed, inconsistent, or invalid-UTF-8 JSON from WorktreeCli self-test -> blocked (runner exit 2).
	Remove-ScratchFile '.agents/scripts/ReviewRoundScenarios/FailCase.ps1'
	$utf8Prefix = $script:Utf8.GetBytes('{"schemaVersion":"broken-engine-self-test/v1","status":"fail","caseCount":2,"passCount":1,"failCount":1,"durationMs":5,"workers":1,"failures":[{"name":"BadUtf8","message":"')
	$utf8Suffix = $script:Utf8.GetBytes('"}]}')
	$invalidUtf8Bytes = [byte[]]($utf8Prefix + [byte[]]@(0xFF) + $utf8Suffix)
	$malformedJsonCases = @(
		[ordered]@{ Label = 'malformed JSON'; ExitCode = 0; Stdout = '{not-valid-json' }
		[ordered]@{ Label = 'top-level array JSON'; ExitCode = 0; Stdout = ('[' + (New-SelfTestJson 'pass' 2 2 0) + ']') }
		[ordered]@{ Label = 'zero-case JSON'; ExitCode = 0; Stdout = (New-SelfTestJson 'pass' 0 0 0) }
		[ordered]@{ Label = 'pass-with-failCount JSON'; ExitCode = 0; Stdout = (New-SelfTestJson 'pass' 2 1 1 @([ordered]@{ name = 'BogusFail'; message = 'should not pass' })) }
		[ordered]@{ Label = 'fail-with-empty-failures JSON'; ExitCode = 2; Stdout = (New-SelfTestJson 'fail' 2 1 1 @()) }
		[ordered]@{ Label = 'missing durationMs JSON'; ExitCode = 0; Stdout = ([ordered]@{ schemaVersion = 'broken-engine-self-test/v1'; status = 'pass'; caseCount = 2; passCount = 2; failCount = 0; workers = 1; failures = @() } | ConvertTo-Json -Depth 16 -Compress) }
		[ordered]@{ Label = 'missing workers JSON'; ExitCode = 0; Stdout = ([ordered]@{ schemaVersion = 'broken-engine-self-test/v1'; status = 'pass'; caseCount = 2; passCount = 2; failCount = 0; durationMs = 5; failures = @() } | ConvertTo-Json -Depth 16 -Compress) }
		[ordered]@{ Label = 'null failure item JSON'; ExitCode = 2; Stdout = (New-SelfTestJson 'fail' 2 1 1 @($null)) }
		[ordered]@{ Label = 'missing-message failure item JSON'; ExitCode = 2; Stdout = (New-SelfTestJson 'fail' 2 1 1 @([ordered]@{ name = 'OnlyName' })) }
		[ordered]@{ Label = 'empty-name failure item JSON'; ExitCode = 2; Stdout = (New-SelfTestJson 'fail' 2 1 1 @([ordered]@{ name = ''; message = 'empty name' })) }
		[ordered]@{ Label = 'comment JSON'; ExitCode = 0; Stdout = '{ /* comment */ "schemaVersion":"broken-engine-self-test/v1","status":"pass","caseCount":2,"passCount":2,"failCount":0,"durationMs":5,"workers":1,"failures":[]}' }
		[ordered]@{ Label = 'trailing-comma JSON'; ExitCode = 0; Stdout = '{"schemaVersion":"broken-engine-self-test/v1","status":"pass","caseCount":2,"passCount":2,"failCount":0,"durationMs":5,"workers":1,"failures":[],}' }
		[ordered]@{ Label = 'wrong-case SchemaVersion JSON'; ExitCode = 0; Stdout = '{"SchemaVersion":"broken-engine-self-test/v1","status":"pass","caseCount":2,"passCount":2,"failCount":0,"durationMs":5,"workers":1,"failures":[]}' }
		[ordered]@{ Label = 'extra-key JSON'; ExitCode = 0; Stdout = '{"schemaVersion":"broken-engine-self-test/v1","status":"pass","caseCount":2,"passCount":2,"failCount":0,"durationMs":5,"workers":1,"failures":[],"extra":1}' }
		[ordered]@{ Label = 'duplicate-key JSON'; ExitCode = 0; Stdout = '{"schemaVersion":"broken-engine-self-test/v1","status":"pass","caseCount":2,"passCount":2,"failCount":0,"durationMs":5,"workers":1,"workers":1,"failures":[]}' }
		[ordered]@{ Label = 'workers-zero JSON'; ExitCode = 0; Stdout = '{"schemaVersion":"broken-engine-self-test/v1","status":"pass","caseCount":2,"passCount":2,"failCount":0,"durationMs":5,"workers":0,"failures":[]}' }
		[ordered]@{ Label = 'workers-exceeds-cases JSON'; ExitCode = 0; Stdout = '{"schemaVersion":"broken-engine-self-test/v1","status":"pass","caseCount":2,"passCount":2,"failCount":0,"durationMs":5,"workers":3,"failures":[]}' }
		[ordered]@{ Label = 'failure-item extra-key JSON'; ExitCode = 2; Stdout = (New-SelfTestJson 'fail' 2 1 1 @([ordered]@{ name = 'Case'; message = 'failed'; extra = 'x' })) }
		[ordered]@{ Label = 'invalid-UTF8 JSON'; ExitCode = 2; StdoutBytes = $invalidUtf8Bytes }
	)
	foreach ($case in $malformedJsonCases) {
		if ($case.Contains('StdoutBytes')) {
			Set-StubWorktreeCli $stubTemplate $script:CanonicalRel $case.ExitCode -StdoutBytes $case.StdoutBytes
		}
		else {
			Set-StubWorktreeCli $stubTemplate $script:CanonicalRel $case.ExitCode $case.Stdout
		}
		$run = Invoke-StaticChecksRunner $baseline
		Assert-Equal $run.ExitCode 2 "$($case.Label) exit code"
		Assert-Equal $run.Row.status 'blocked' "$($case.Label) status"
		Assert-Equal (@($run.Row.detail.failures).Count) 1 "$($case.Label) failure count"
	}

	# 6. Missing WorktreeCli.exe binary -> blocked (runner exit 2).
	Remove-StubWorktreeCli $script:CanonicalRel
	Remove-StubWorktreeCli $script:CandidateRel
	$run = Invoke-StaticChecksRunner $baseline
	Assert-Equal $run.ExitCode 2 'missing binary exit code'
	Assert-Equal $run.Row.status 'blocked' 'missing binary status'
	Assert-Equal (@($run.Row.detail.failures).Count) 1 'missing binary failure count'

	# 7. Candidate-first vs canonical fallback (and transient operation claim on canonical fallback only).
	Set-StubWorktreeCli $stubTemplate $script:CanonicalRel 0 (New-SelfTestJson 'pass' 3 3 0)
	Set-StubWorktreeCli $stubTemplate $script:CandidateRel 0 (New-SelfTestJson 'pass' 5 5 0)
	$run = Invoke-StaticChecksRunner $baseline
	Assert-Equal $run.ExitCode 0 'candidate-first exit code'
	Assert-Equal $run.Row.status 'pass' 'candidate-first status'
	Assert-Equal $run.Row.detail.caseCount 6 'candidate-first caseCount (1 PS + 5 candidate C++)'
	Assert-Equal $run.Row.detail.passCount 6 'candidate-first passCount (1 PS + 5 candidate C++)'
	Assert-Equal (@($run.Row.detail.failures).Count) 0 'candidate-first failure count'
	$candidateObservedPath = (Join-Path $script:ScratchRoot ($script:CandidateRel -replace '/', [IO.Path]::DirectorySeparatorChar)) + '.ledger-observed.txt'
	$candidateObserved = [IO.File]::ReadAllText($candidateObservedPath, $script:Utf8)
	if ($candidateObserved -ne 'none') {
		$candidateLedger = $candidateObserved | ConvertFrom-Json -Depth 16
		Assert-Equal (@($candidateLedger.sessions).Count) 0 'candidate-first holds no transient claim'
	}

	Remove-StubWorktreeCli $script:CandidateRel
	$run = Invoke-StaticChecksRunner $baseline
	Assert-Equal $run.ExitCode 0 'canonical-fallback exit code'
	Assert-Equal $run.Row.status 'pass' 'canonical-fallback status'
	Assert-Equal $run.Row.detail.caseCount 4 'canonical-fallback caseCount (1 PS + 3 canonical C++)'
	Assert-Equal $run.Row.detail.passCount 4 'canonical-fallback passCount (1 PS + 3 canonical C++)'
	Assert-Equal (@($run.Row.detail.failures).Count) 0 'canonical-fallback failure count'
	$canonicalObservedPath = (Join-Path $script:ScratchRoot ($script:CanonicalRel -replace '/', [IO.Path]::DirectorySeparatorChar)) + '.ledger-observed.txt'
	$canonicalObserved = [IO.File]::ReadAllText($canonicalObservedPath, $script:Utf8)
	if ($canonicalObserved -eq 'none') { throw 'Assertion failed: canonical fallback did not hold a WorktreeCli exclusion claim during execution' }
	$canonicalLedger = $canonicalObserved | ConvertFrom-Json -Depth 16
	$matchingClaims = @($canonicalLedger.sessions | Where-Object { $_.label -ceq 'static-checks self-test' })
	Assert-Equal $matchingClaims.Count 1 'canonical fallback holds static-checks self-test transient claim while running'
	$ledgerFiles = @(Get-ChildItem -LiteralPath (Join-Path $script:ScratchLocalAppData 'BrokenEngineLocks') -Filter 'worktreecli-sessions-*.json' -File)
	Assert-Equal $ledgerFiles.Count 1 'canonical fallback created one scratch ledger'
	$postLedger = ([IO.File]::ReadAllText($ledgerFiles[0].FullName, $script:Utf8)) | ConvertFrom-Json -Depth 16
	Assert-Equal (@($postLedger.sessions).Count) 0 'canonical fallback released transient claim after process exit'

	# 8. Common/ProcessPriority.h triggers review-round-scenarios on its own.
	Remove-ScratchFile '.agents/scripts/ReviewRoundScenarios/PassCase.ps1'
	Write-ScratchFile 'Common/ProcessPriority.h' "#pragma once`n"
	$run = Invoke-StaticChecksRunner $baseline
	Assert-Equal $run.ExitCode 0 'ProcessPriority.h trigger exit code'
	Assert-Equal $run.Row.triggered $true 'ProcessPriority.h triggers review-round-scenarios'
	Assert-Equal $run.Row.status 'pass' 'ProcessPriority.h trigger status'
	Assert-Equal $run.Row.detail.caseCount 3 'ProcessPriority.h trigger caseCount (0 PS + 3 canonical C++)'

	# 9. Canonical lookup/launch serializes with the repository's AgentTools bootstrap mutex.
	Import-Module (Join-Path $script:RepositoryRoot '.agents/scripts/AgentScriptCommon.psm1') -Force
	$scratchCommonDir = "$(Invoke-ScratchGit @('rev-parse', '--path-format=absolute', '--git-common-dir'))".Trim()
	$bootstrapMutexName = "$((Get-AgentWorktreeCliRepositoryIdentity $scratchCommonDir).MutexName)_AgentToolsBootstrap"
	$bootstrapMutex = [Threading.Mutex]::new($false, $bootstrapMutexName)
	$bootstrapHeld = $false
	$asyncProc = $null
	try {
		try { $bootstrapHeld = $bootstrapMutex.WaitOne(5000) } catch [Threading.AbandonedMutexException] { $bootstrapHeld = $true }
		Assert-Equal $bootstrapHeld $true 'test acquired scratch AgentTools bootstrap mutex'
		# Remove canonical WorktreeCli.exe to simulate Bootstrap-AgentTools.ps1 moving it aside mid-replacement.
		Remove-StubWorktreeCli $script:CanonicalRel
		$runner = Join-Path $script:ScratchRoot '.agents/scripts/Invoke-StaticChecks.ps1'
		$start = [Diagnostics.ProcessStartInfo]::new()
		$start.FileName = [Environment]::ProcessPath
		$start.WorkingDirectory = $script:ScratchRoot
		$start.UseShellExecute = $false
		$start.CreateNoWindow = $true
		$start.RedirectStandardOutput = $true
		$start.RedirectStandardError = $true
		$start.StandardOutputEncoding = $script:Utf8
		$start.StandardErrorEncoding = $script:Utf8
		foreach ($arg in @('-NoProfile', '-NonInteractive', '-File', $runner, '-RepositoryRoot', $script:ScratchRoot, '-Baseline', $baseline, '-IncludeUntracked')) {
			[void] $start.ArgumentList.Add($arg)
		}
		$asyncProc = [Diagnostics.Process]::new()
		$asyncProc.StartInfo = $start
		if (-not $asyncProc.Start()) { throw 'Could not start async Invoke-StaticChecks.ps1 process.' }
		$stdoutTask = $asyncProc.StandardOutput.ReadToEndAsync()
		$stderrTask = $asyncProc.StandardError.ReadToEndAsync()

		# Wait until the runner has registered its transient claim and is blocked on the bootstrap mutex.
		$claimSeen = $false
		$waitDeadline = [DateTime]::UtcNow.AddSeconds(15)
		while ([DateTime]::UtcNow -lt $waitDeadline) {
			if ($asyncProc.HasExited) { break }
			$ledgers = @(Get-ChildItem -LiteralPath (Join-Path $script:ScratchLocalAppData 'BrokenEngineLocks') -Filter 'worktreecli-sessions-*.json' -File -ErrorAction SilentlyContinue)
			if ($ledgers.Count -gt 0) {
				try {
					$ledgerDoc = ([IO.File]::ReadAllText($ledgers[0].FullName, $script:Utf8)) | ConvertFrom-Json -Depth 16
					if (@($ledgerDoc.sessions | Where-Object { $_.label -ceq 'static-checks self-test' }).Count -gt 0) {
						$claimSeen = $true
						break
					}
				}
				catch { }
			}
			Start-Sleep -Milliseconds 50
		}
		Assert-Equal $claimSeen $true 'canonical fallback registered claim while bootstrap mutex held'
		Start-Sleep -Milliseconds 250
		Assert-Equal $asyncProc.HasExited $false 'canonical fallback waited on bootstrap mutex instead of failing on missing binary'

		# Restore canonical WorktreeCli.exe before releasing the bootstrap mutex.
		Set-StubWorktreeCli $stubTemplate $script:CanonicalRel 0 (New-SelfTestJson 'pass' 3 3 0)
		$bootstrapMutex.ReleaseMutex()
		$bootstrapHeld = $false

		Assert-Equal ($asyncProc.WaitForExit(30000)) $true 'canonical fallback completed after bootstrap mutex release'
		$asyncProc.WaitForExit()
		$asyncStdout = $stdoutTask.GetAwaiter().GetResult()
		$asyncDoc = $asyncStdout | ConvertFrom-Json -Depth 32
		$asyncRows = @($asyncDoc.checks | Where-Object { $_.name -ceq 'review-round-scenarios' })
		Assert-Equal $asyncProc.ExitCode 0 'bootstrap-serialized canonical fallback exit code'
		Assert-Equal $asyncRows.Count 1 'bootstrap-serialized review-round-scenarios row count'
		Assert-Equal $asyncRows[0].status 'pass' 'bootstrap-serialized canonical fallback status'
		Assert-Equal $asyncRows[0].detail.caseCount 3 'bootstrap-serialized canonical fallback caseCount'
		Assert-Equal (@($asyncRows[0].detail.failures).Count) 0 'bootstrap-serialized canonical fallback failure count'
	}
	finally {
		if ($null -ne $asyncProc) {
			try {
				if (-not $asyncProc.HasExited) {
					$asyncProc.Kill($true)
					$asyncProc.WaitForExit()
				}
			}
			catch { }
			$asyncProc.Dispose()
		}
		if ($bootstrapHeld) { $bootstrapMutex.ReleaseMutex() }
		$bootstrapMutex.Dispose()
	}

	# 10. Bootstrap mutex stays held while canonical WorktreeCli.exe is running and releases on exit (ADV009).
	$canonicalTarget = Join-Path $script:ScratchRoot ($script:CanonicalRel -replace '/', [IO.Path]::DirectorySeparatorChar)
	$holdFile = "$canonicalTarget.hold.txt"
	$startedFile = "$canonicalTarget.started.txt"
	$releaseFile = "$canonicalTarget.release.txt"
	foreach ($path in @($holdFile, $startedFile, $releaseFile)) {
		if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Force }
	}
	[IO.File]::WriteAllText($holdFile, 'hold', $script:Utf8)
	$probeMutex = [Threading.Mutex]::new($false, $bootstrapMutexName)
	$probeHeld = $false
	$holdProc = $null
	try {
		$runner = Join-Path $script:ScratchRoot '.agents/scripts/Invoke-StaticChecks.ps1'
		$start = [Diagnostics.ProcessStartInfo]::new()
		$start.FileName = [Environment]::ProcessPath
		$start.WorkingDirectory = $script:ScratchRoot
		$start.UseShellExecute = $false
		$start.CreateNoWindow = $true
		$start.RedirectStandardOutput = $true
		$start.RedirectStandardError = $true
		$start.StandardOutputEncoding = $script:Utf8
		$start.StandardErrorEncoding = $script:Utf8
		foreach ($arg in @('-NoProfile', '-NonInteractive', '-File', $runner, '-RepositoryRoot', $script:ScratchRoot, '-Baseline', $baseline, '-IncludeUntracked')) {
			[void] $start.ArgumentList.Add($arg)
		}
		$holdProc = [Diagnostics.Process]::new()
		$holdProc.StartInfo = $start
		if (-not $holdProc.Start()) { throw 'Could not start ADV009 Invoke-StaticChecks.ps1 process.' }
		$holdStdoutTask = $holdProc.StandardOutput.ReadToEndAsync()
		$holdStderrTask = $holdProc.StandardError.ReadToEndAsync()

		$waitDeadline = [DateTime]::UtcNow.AddSeconds(15)
		while (-not (Test-Path -LiteralPath $startedFile) -and -not $holdProc.HasExited -and [DateTime]::UtcNow -lt $waitDeadline) {
			Start-Sleep -Milliseconds 25
		}
		Assert-Equal (Test-Path -LiteralPath $startedFile) $true 'canonical stub started and is holding'
		Assert-Equal $holdProc.HasExited $false 'runner still active while canonical stub holds'
		try { $probeHeld = $probeMutex.WaitOne(0) } catch [Threading.AbandonedMutexException] { $probeHeld = $true }
		Assert-Equal $probeHeld $false 'bootstrap mutex remains held while canonical self-test runs'

		[IO.File]::WriteAllText($releaseFile, 'release', $script:Utf8)
		Assert-Equal ($holdProc.WaitForExit(30000)) $true 'runner completed after canonical stub release'
		$holdProc.WaitForExit()
		$holdStdout = $holdStdoutTask.GetAwaiter().GetResult()
		$holdDoc = $holdStdout | ConvertFrom-Json -Depth 32
		$holdRows = @($holdDoc.checks | Where-Object { $_.name -ceq 'review-round-scenarios' })
		Assert-Equal $holdProc.ExitCode 0 'ADV009 runner exit code'
		Assert-Equal $holdRows[0].status 'pass' 'ADV009 review-round-scenarios status'

		try { $probeHeld = $probeMutex.WaitOne(1000) } catch [Threading.AbandonedMutexException] { $probeHeld = $true }
		Assert-Equal $probeHeld $true 'bootstrap mutex released after canonical self-test exit'
	}
	finally {
		foreach ($path in @($holdFile, $startedFile, $releaseFile)) {
			if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Force }
		}
		if ($null -ne $holdProc) {
			try {
				if (-not $holdProc.HasExited) {
					$holdProc.Kill($true)
					$holdProc.WaitForExit()
				}
			}
			catch { }
			$holdProc.Dispose()
		}
		if ($probeHeld) { $probeMutex.ReleaseMutex() }
		$probeMutex.Dispose()
	}

	# 11. Unregister-WorktreeCliSession honors -WaitSeconds under ledger mutex contention (COH302).
	Import-Module (Join-Path $script:ScratchRoot '.agents/scripts/WorktreeCliSessionExclusion.psm1') -Force
	$waitOwner = [guid]::NewGuid().ToString()
	$reg = Register-WorktreeCliSession -RepositoryRoot $script:ScratchRoot -Owner $waitOwner -Label 'wait-seconds-test' -Worktree $script:ScratchRoot -WaitSeconds 5
	$ledgerMutexName = $reg.Identity.MutexName
	$holderProc = $null
	$holderScriptPath = Join-Path $script:ScratchRoot 'Temp\ledger-holder.ps1'
	$holderReady = Join-Path $script:ScratchRoot 'Temp\ledger-holder-ready.txt'
	$holderRelease = Join-Path $script:ScratchRoot 'Temp\ledger-holder-release.txt'
	foreach ($path in @($holderScriptPath, $holderReady, $holderRelease)) {
		if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Force }
	}
	try {
		$holderSource = @'
param(
	[Parameter(Mandatory)][string] $MutexName,
	[Parameter(Mandatory)][string] $ReadyPath,
	[Parameter(Mandatory)][string] $ReleasePath
)
$m = [Threading.Mutex]::new($false, $MutexName)
$held = $false
try {
	try { $held = $m.WaitOne(5000) } catch [Threading.AbandonedMutexException] { $held = $true }
	if (-not $held) { exit 2 }
	[IO.File]::WriteAllText($ReadyPath, 'ready')
	$deadline = [DateTime]::UtcNow.AddSeconds(15)
	while (-not (Test-Path -LiteralPath $ReleasePath) -and [DateTime]::UtcNow -lt $deadline) { Start-Sleep -Milliseconds 25 }
}
finally {
	if ($held) { $m.ReleaseMutex() }
	$m.Dispose()
}
'@
		[IO.File]::WriteAllText($holderScriptPath, $holderSource, $script:Utf8)
		$holderStart = [Diagnostics.ProcessStartInfo]::new()
		$holderStart.FileName = [Environment]::ProcessPath
		$holderStart.WorkingDirectory = $script:ScratchRoot
		$holderStart.UseShellExecute = $false
		$holderStart.CreateNoWindow = $true
		foreach ($arg in @('-NoProfile', '-NonInteractive', '-File', $holderScriptPath, '-MutexName', $ledgerMutexName, '-ReadyPath', $holderReady, '-ReleasePath', $holderRelease)) {
			[void] $holderStart.ArgumentList.Add($arg)
		}
		$holderProc = [Diagnostics.Process]::new()
		$holderProc.StartInfo = $holderStart
		if (-not $holderProc.Start()) { throw 'Could not start ledger mutex holder process.' }
		$waitDeadline = [DateTime]::UtcNow.AddSeconds(10)
		while (-not (Test-Path -LiteralPath $holderReady) -and -not $holderProc.HasExited -and [DateTime]::UtcNow -lt $waitDeadline) {
			Start-Sleep -Milliseconds 25
		}
		Assert-Equal (Test-Path -LiteralPath $holderReady) $true 'ledger mutex holder process acquired mutex'

		$timer = [Diagnostics.Stopwatch]::StartNew()
		$timedOut = $false
		try {
			Unregister-WorktreeCliSession -RepositoryRoot $script:ScratchRoot -Owner $waitOwner -WaitSeconds 0
		}
		catch [TimeoutException] {
			if ($_.Exception.Message -like '*Timed out waiting for WorktreeCli session ledger mutex*') { $timedOut = $true }
			else { throw }
		}
		$timer.Stop()
		Assert-Equal $timedOut $true 'Unregister-WorktreeCliSession -WaitSeconds 0 timed out under contention'
		if ($timer.Elapsed.TotalSeconds -ge 5.0) {
			throw "Assertion failed: Unregister-WorktreeCliSession -WaitSeconds 0 took $($timer.Elapsed.TotalSeconds)s (expected < 5s)"
		}

		# Subsecond -DeadlineUtc under contention exercises the bounded wait (< 1.0s) and writes no claim.
		$subsecondOwner = [guid]::NewGuid().ToString()
		$subTimer = [Diagnostics.Stopwatch]::StartNew()
		$subsecondDeadlineUtc = [DateTime]::UtcNow.AddMilliseconds(250)
		$subTimedOut = $false
		try {
			Register-WorktreeCliSession -RepositoryRoot $script:ScratchRoot -Identity $reg.Identity -Owner $subsecondOwner -Label 'subsecond-deadline-test' -Worktree $script:ScratchRoot -DeadlineUtc $subsecondDeadlineUtc | Out-Null
		}
		catch [TimeoutException] {
			$subTimedOut = $true
		}
		$subTimer.Stop()
		Assert-Equal $subTimedOut $true 'Register-WorktreeCliSession subsecond -DeadlineUtc threw TimeoutException under contention'
		if ($subTimer.ElapsedMilliseconds -lt 150) {
			throw "Assertion failed: Register-WorktreeCliSession subsecond -DeadlineUtc returned too early ($($subTimer.ElapsedMilliseconds)ms, expected >= 150ms)"
		}
		if ($subTimer.Elapsed.TotalSeconds -ge 1.0) {
			throw "Assertion failed: Register-WorktreeCliSession subsecond -DeadlineUtc took $($subTimer.Elapsed.TotalSeconds)s (expected < 1.0s)"
		}

		[IO.File]::WriteAllText($holderRelease, 'release', $script:Utf8)
		Assert-Equal ($holderProc.WaitForExit(10000)) $true 'ledger mutex holder exited after release'

		$ledgerAfterContention = ([IO.File]::ReadAllText($reg.Identity.LedgerPath, $script:Utf8)) | ConvertFrom-Json -Depth 16
		Assert-Equal (@($ledgerAfterContention.sessions | Where-Object { $_.owner -eq $subsecondOwner }).Count) 0 'subsecond -DeadlineUtc left no claim in ledger'

		# Already-elapsed -DeadlineUtc on an uncontended mutex throws TimeoutException without writing a claim.
		$elapsedOwner = [guid]::NewGuid().ToString()
		$elapsedTimedOut = $false
		try {
			Register-WorktreeCliSession -RepositoryRoot $script:ScratchRoot -Identity $reg.Identity -Owner $elapsedOwner -Label 'elapsed-deadline-test' -Worktree $script:ScratchRoot -DeadlineUtc ([DateTime]::UtcNow.AddMilliseconds(-50)) | Out-Null
		}
		catch [TimeoutException] {
			$elapsedTimedOut = $true
		}
		Assert-Equal $elapsedTimedOut $true 'Register-WorktreeCliSession already-elapsed -DeadlineUtc threw TimeoutException on uncontended mutex'
		$ledgerAfterElapsed = ([IO.File]::ReadAllText($reg.Identity.LedgerPath, $script:Utf8)) | ConvertFrom-Json -Depth 16
		Assert-Equal (@($ledgerAfterElapsed.sessions | Where-Object { $_.owner -eq $elapsedOwner }).Count) 0 'already-elapsed -DeadlineUtc wrote no claim to ledger'

		# Write-WorktreeCliLedger discards its staged temp file without publishing when the deadline expires before publication.
		$stagedOwner = [guid]::NewGuid().ToString()
		$stagedDeadlineUtc = [DateTime]::UtcNow.AddMilliseconds(150)
		$stagedClaim = [pscustomobject]@{
			owner = $stagedOwner; pid = $PID; processStartUtc = [Diagnostics.Process]::GetProcessById($PID).StartTime.ToUniversalTime().ToString('O')
			repository = $reg.Identity.Repository; worktree = $script:ScratchRoot
		}
		$stagedClaim | Add-Member -MemberType ScriptProperty -Name 'label' -Value ({
			while ([DateTime]::UtcNow -lt $stagedDeadlineUtc) { Start-Sleep -Milliseconds 15 }
			return 'staged-expired-test'
		}.GetNewClosure())
		$stagedLedger = [pscustomobject]@{
			version = $ledgerAfterElapsed.version
			repository = $ledgerAfterElapsed.repository
			sessions = @($ledgerAfterElapsed.sessions) + $stagedClaim
		}
		$ledgerDir = Split-Path -Parent $reg.Identity.LedgerPath
		$tmpWatcher = [IO.FileSystemWatcher]::new($ledgerDir, '*.tmp')
		$tmpWatcher.NotifyFilter = [IO.NotifyFilters]::FileName
		$createdSourceId = "WorktreeCliTmpCreated_$([guid]::NewGuid().ToString('N'))"
		$deletedSourceId = "WorktreeCliTmpDeleted_$([guid]::NewGuid().ToString('N'))"
		$writeExpired = $false
		$createdEvents = @()
		$deletedEvents = @()
		try {
			Register-ObjectEvent -InputObject $tmpWatcher -EventName Created -SourceIdentifier $createdSourceId | Out-Null
			Register-ObjectEvent -InputObject $tmpWatcher -EventName Deleted -SourceIdentifier $deletedSourceId | Out-Null
			$tmpWatcher.EnableRaisingEvents = $true
			try {
				& (Get-Module WorktreeCliSessionExclusion) {
					param($id, $led, $dl)
					Write-WorktreeCliLedger $id $led $dl
				} $reg.Identity $stagedLedger $stagedDeadlineUtc
			}
			catch [TimeoutException] {
				$writeExpired = $true
			}
			$eventDeadline = [DateTime]::UtcNow.AddMilliseconds(500)
			while ($true) {
				$createdEvents = @(Get-Event -SourceIdentifier $createdSourceId -ErrorAction SilentlyContinue)
				$deletedEvents = @(Get-Event -SourceIdentifier $deletedSourceId -ErrorAction SilentlyContinue)
				if (($createdEvents.Count -gt 0 -and $deletedEvents.Count -gt 0) -or [DateTime]::UtcNow -ge $eventDeadline) { break }
				Start-Sleep -Milliseconds 15
			}
		}
		finally {
			$tmpWatcher.EnableRaisingEvents = $false
			Unregister-Event -SourceIdentifier $createdSourceId -ErrorAction SilentlyContinue
			Unregister-Event -SourceIdentifier $deletedSourceId -ErrorAction SilentlyContinue
			$createdEvents = @(Get-Event -SourceIdentifier $createdSourceId -ErrorAction SilentlyContinue)
			$deletedEvents = @(Get-Event -SourceIdentifier $deletedSourceId -ErrorAction SilentlyContinue)
			Remove-Event -SourceIdentifier $createdSourceId -ErrorAction SilentlyContinue
			Remove-Event -SourceIdentifier $deletedSourceId -ErrorAction SilentlyContinue
			$tmpWatcher.Dispose()
		}
		Assert-Equal $writeExpired $true 'Write-WorktreeCliLedger threw TimeoutException when deadline expired during staging'
		Assert-Equal ($createdEvents.Count -ge 1) $true 'Write-WorktreeCliLedger staged a .tmp file before expiry check'
		Assert-Equal ($deletedEvents.Count -ge 1) $true 'Write-WorktreeCliLedger deleted its staged .tmp file on expiry'
		Assert-Equal (@(Get-ChildItem -LiteralPath $ledgerDir -Filter '*.tmp' -File).Count) 0 'Write-WorktreeCliLedger left no staged temp file on expiry'
		$ledgerAfterStaged = ([IO.File]::ReadAllText($reg.Identity.LedgerPath, $script:Utf8)) | ConvertFrom-Json -Depth 16
		Assert-Equal (@($ledgerAfterStaged.sessions | Where-Object { $_.owner -eq $stagedOwner }).Count) 0 'Write-WorktreeCliLedger did not publish expired staged write'

		# -DeadlineUtc without -Identity is rejected by both Register-WorktreeCliSession and Unregister-WorktreeCliSession.
		$regMissingIdentity = $false
		try {
			Register-WorktreeCliSession -RepositoryRoot $script:ScratchRoot -Owner ([guid]::NewGuid().ToString()) -Label 'missing-identity' -Worktree $script:ScratchRoot -DeadlineUtc ([DateTime]::UtcNow.AddSeconds(5)) | Out-Null
		}
		catch [ArgumentException] {
			$regMissingIdentity = $true
		}
		Assert-Equal $regMissingIdentity $true 'Register-WorktreeCliSession rejected -DeadlineUtc without -Identity'

		$unregMissingIdentity = $false
		try {
			Unregister-WorktreeCliSession -RepositoryRoot $script:ScratchRoot -Owner $waitOwner -DeadlineUtc ([DateTime]::UtcNow.AddSeconds(5))
		}
		catch [ArgumentException] {
			$unregMissingIdentity = $true
		}
		Assert-Equal $unregMissingIdentity $true 'Unregister-WorktreeCliSession rejected -DeadlineUtc without -Identity'

		# Wait-WorktreeCliSharedQuiescence -WaitSeconds 0 and uncontended elapsed-deadline Unregister-WorktreeCliSession succeed.
		$quiescenceWithSelf = Wait-WorktreeCliSharedQuiescence -RepositoryRoot $script:ScratchRoot -CooperatingSessionOwner $waitOwner -WaitSeconds 0
		Assert-Equal $quiescenceWithSelf.disposition 'quiescent' 'Wait-WorktreeCliSharedQuiescence -WaitSeconds 0 succeeded with cooperating owner'

		Unregister-WorktreeCliSession -RepositoryRoot $script:ScratchRoot -Identity $reg.Identity -Owner $waitOwner -DeadlineUtc ([DateTime]::UtcNow.AddMilliseconds(-50))
		$ledgerAfterUnregister = ([IO.File]::ReadAllText($reg.Identity.LedgerPath, $script:Utf8)) | ConvertFrom-Json -Depth 16
		Assert-Equal (@($ledgerAfterUnregister.sessions).Count) 0 'Unregister-WorktreeCliSession with elapsed -DeadlineUtc succeeded on uncontended mutex'

		$quiescenceEmpty = Wait-WorktreeCliSharedQuiescence -RepositoryRoot $script:ScratchRoot -WaitSeconds 0
		Assert-Equal $quiescenceEmpty.disposition 'quiescent' 'Wait-WorktreeCliSharedQuiescence -WaitSeconds 0 succeeded on empty ledger'
	}
	finally {
		foreach ($path in @($holderScriptPath, $holderReady, $holderRelease)) {
			if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Force }
		}
		if ($null -ne $holderProc) {
			try {
				if (-not $holderProc.HasExited) {
					$holderProc.Kill($true)
					$holderProc.WaitForExit()
				}
			}
			catch { }
			$holderProc.Dispose()
		}
	}

	# 12. Canonical fallback succeeds under GIT_TRACE=1 (ADV011).
	$originalGitTrace = $env:GIT_TRACE
	try {
		$env:GIT_TRACE = '1'
		$run = Invoke-StaticChecksRunner $baseline
		Assert-Equal $run.ExitCode 0 'GIT_TRACE=1 canonical-fallback exit code'
		Assert-Equal $run.Row.status 'pass' 'GIT_TRACE=1 canonical-fallback status'
		Assert-Equal $run.Row.detail.caseCount 3 'GIT_TRACE=1 canonical-fallback caseCount'
		Assert-Equal $run.Row.detail.passCount 3 'GIT_TRACE=1 canonical-fallback passCount'
		Assert-Equal (@($run.Row.detail.failures).Count) 0 'GIT_TRACE=1 canonical-fallback failure count'
	}
	finally {
		if ($null -eq $originalGitTrace) { Remove-Item Env:GIT_TRACE -ErrorAction SilentlyContinue }
		else { $env:GIT_TRACE = $originalGitTrace }
	}
}
finally {
	$env:LOCALAPPDATA = $script:OriginalLocalAppData
	if (Test-Path -LiteralPath $script:ScratchRoot) { Remove-Item -LiteralPath $script:ScratchRoot -Recurse -Force }
}

Write-Output 'PASS: Test-InvokeStaticChecks.ps1'
