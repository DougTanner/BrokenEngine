# Regression test for the exit-code watcher's sidecar publication in
# Invoke-AgentHarnessProcessCheck.ps1 and its readers. Each case registers a child process, holds the
# bound sidecar open the way the sidecar readers open it across the child's exit, and requires the
# final exit record to reach the reader in time: a Check started right after the exit, a Check
# started once its wait budget has passed, and the launcher's Wait-ExitSidecar with no Check at all.
# Scratch state lives under the system temp directory and is removed in finally.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:ProcessCheckPath = Join-Path $PSScriptRoot 'Invoke-AgentHarnessProcessCheck.ps1'
$script:LaunchPath = Join-Path $PSScriptRoot 'Invoke-HarnessLaunch.ps1'
$script:Role = 'client'
$script:GameName = 'ExitSidecarPublishTest'
$script:ScratchRoot = Join-Path ([IO.Path]::GetTempPath()) "ExitSidecarPublishTest_$([Guid]::NewGuid().ToString('N'))"
$script:Failures = [Collections.Generic.List[string]]::new()
$script:CaseName = ''

# The test takes its timing budgets, and Wait-ExitSidecar itself, from the scripts under test.
function Get-ScriptDefinitionText([string] $Path, [string[]] $FunctionNames, [string[]] $VariableNames) {
	$tokens = $null
	$errors = $null
	$ast = [Management.Automation.Language.Parser]::ParseFile($Path, [ref]$tokens, [ref]$errors)
	if (@($errors).Count -gt 0) { throw "Could not parse '$Path': $($errors[0].Message)" }
	$texts = @()
	foreach ($name in $VariableNames) {
		$assignments = @($ast.EndBlock.Statements | Where-Object {
			$_ -is [Management.Automation.Language.AssignmentStatementAst] -and
			$_.Left -is [Management.Automation.Language.VariableExpressionAst] -and
			$_.Left.VariablePath.UserPath -ceq $name })
		if ($assignments.Count -ne 1) { throw "Expected one top-level assignment of `$$name in '$Path', found $($assignments.Count)." }
		$texts += $assignments[0].Extent.Text
	}
	foreach ($name in $FunctionNames) {
		$functions = @($ast.EndBlock.Statements | Where-Object {
			$_ -is [Management.Automation.Language.FunctionDefinitionAst] -and $_.Name -ceq $name })
		if ($functions.Count -ne 1) { throw "Expected one top-level function $name in '$Path', found $($functions.Count)." }
		$texts += $functions[0].Extent.Text
	}
	return $texts -join "`n"
}

. ([scriptblock]::Create((Get-ScriptDefinitionText $script:ProcessCheckPath @() @('ExitCodeWaitSeconds'))))
. ([scriptblock]::Create((Get-ScriptDefinitionText $script:LaunchPath @('ConvertTo-TimestampText', 'Wait-ExitSidecar') @(
	'ExitSidecarWaitSeconds', 'ExitSidecarPollMilliseconds', 'ExitSchemaVersion'))))

function Assert-Case([bool] $Condition, [string] $Message) {
	if (-not $Condition) { $script:Failures.Add("$($script:CaseName): $Message") }
}

function Invoke-ProcessCheck([string[]] $Arguments) {
	$raw = @(& ([Environment]::ProcessPath) -NoProfile -NonInteractive -File $script:ProcessCheckPath @Arguments)
	$exitCode = $LASTEXITCODE
	return [pscustomobject]@{ ExitCode = $exitCode; Payload = (($raw -join "`n") | ConvertFrom-Json -Depth 32) }
}

# A child that exits with code 0 once a line arrives on its standard input.
function Start-SignalChild {
	$info = [Diagnostics.ProcessStartInfo]::new([Environment]::ProcessPath)
	foreach ($argument in @('-NoProfile', '-NonInteractive', '-Command', '[void][Console]::In.ReadLine(); exit 0')) { $info.ArgumentList.Add($argument) }
	$info.UseShellExecute = $false
	$info.RedirectStandardInput = $true
	$info.CreateNoWindow = $true
	return [Diagnostics.Process]::Start($info)
}

# Baselines and registers a fresh child in its own state directory and requires the watcher bound.
function New-BoundCase([string] $Name) {
	$directory = Join-Path $script:ScratchRoot $Name
	[IO.Directory]::CreateDirectory($directory) | Out-Null
	$statePath = Join-Path $directory 'process-check.json'
	$baseline = Invoke-ProcessCheck @('-Action', 'Baseline', '-StatePath', $statePath, '-Role', $script:Role,
		'-GameName', $script:GameName, '-ConfiguredAppDataRoot', $directory)
	if ($baseline.ExitCode -ne 0) { throw "Baseline failed with exit $($baseline.ExitCode)." }
	$child = Start-SignalChild
	$case = [pscustomobject]@{
		StatePath = $statePath
		Child = $child
		StartTimeUtc = $child.StartTime.ToUniversalTime().ToString('o')
		SidecarPath = Join-Path $directory "$($script:Role)-$($child.Id)-exit.json"
	}
	$register = Invoke-ProcessCheck @('-Action', 'Register', '-StatePath', $statePath, '-Role', $script:Role,
		'-ProcessId', "$($child.Id)", '-StartTimeUtc', $case.StartTimeUtc)
	if ($register.ExitCode -ne 0 -or -not [bool]$register.Payload.watcherBound) {
		Stop-Case $case
		throw "Register did not bind the watcher (exit $($register.ExitCode))."
	}
	return $case
}

function Stop-Case($Case) {
	if (-not $Case.Child.HasExited) { $Case.Child.Kill() }
	$Case.Child.Dispose()
}

# Signals the child, waits for its exit, and returns the OS-recorded exit time in UTC.
function Exit-Child($Case) {
	$Case.Child.StandardInput.WriteLine()
	$Case.Child.StandardInput.Close()
	if (-not $Case.Child.WaitForExit(10000)) { throw 'The child did not exit after its signal.' }
	if ($Case.Child.ExitCode -ne 0) { throw "The child exited with $($Case.Child.ExitCode), not 0." }
	return $Case.Child.ExitTime.ToUniversalTime()
}

function Open-SidecarHold($Case) {
	return [IO.File]::Open($Case.SidecarPath, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
}

function Get-CheckExitCodeText($Check) {
	$findings = @($Check.Payload.findings | Where-Object { $_.role -ceq $script:Role })
	if ($findings.Count -ne 1) { return "($($findings.Count) findings)" }
	if ($null -eq $findings[0].exitCode) { return 'null' }
	return [string]$findings[0].exitCode
}

function Assert-FinalSidecar($Case, [string] $When) {
	$sidecar = Get-Content -LiteralPath $Case.SidecarPath -Raw | ConvertFrom-Json -Depth 32
	$exitCodeText = 'null'
	if ($null -ne $sidecar -and $null -ne $sidecar.exitCode) { $exitCodeText = [string]$sidecar.exitCode }
	Assert-Case ($null -ne $sidecar -and [int]$sidecar.processId -eq $Case.Child.Id -and
		(ConvertTo-TimestampText $sidecar.startTimeUtc) -ceq $Case.StartTimeUtc -and $exitCodeText -ceq '0') `
		"$When the sidecar holds exitCode $exitCodeText instead of the matching final record with exitCode 0"
}

function Assert-NoTemporarySidecar($Case) {
	Assert-Case (-not (Test-Path -LiteralPath "$($Case.SidecarPath).tmp")) 'a *-exit.json.tmp file was left beside the sidecar'
}

function Invoke-Case([string] $Name, [scriptblock] $Body) {
	$script:CaseName = $Name
	$before = $script:Failures.Count
	try { & $Body }
	catch { $script:Failures.Add("${Name}: $($_.Exception.Message)") }
	$verdict = 'ok'
	if ($script:Failures.Count -ne $before) { $verdict = 'failed' }
	Write-Output "${Name}: $verdict"
}

try {
	Invoke-Case 'T1 waiting Check' {
		$case = New-BoundCase 'T1'
		try {
			$hold = Open-SidecarHold $case
			try {
				$exitUtc = Exit-Child $case
				$check = Invoke-ProcessCheck @('-Action', 'Check', '-StatePath', $case.StatePath)
				$elapsed = ([datetime]::UtcNow - $exitUtc).TotalSeconds
				$exitCodeText = Get-CheckExitCodeText $check
				Assert-Case ($exitCodeText -ceq '0') "Check reported exitCode $exitCodeText, not 0"
				Assert-Case ($elapsed -lt $ExitCodeWaitSeconds) "Check finished $([Math]::Round($elapsed, 2))s after the exit, not within ${ExitCodeWaitSeconds}s"
				Assert-NoTemporarySidecar $case
			}
			finally { $hold.Dispose() }
		}
		finally { Stop-Case $case }
	}

	Invoke-Case 'T2 delayed Check' {
		$case = New-BoundCase 'T2'
		try {
			$hold = Open-SidecarHold $case
			try {
				$exitUtc = Exit-Child $case
				$remaining = ($exitUtc.AddSeconds($ExitCodeWaitSeconds) - [datetime]::UtcNow).TotalMilliseconds
				if ($remaining -gt 0) { Start-Sleep -Milliseconds ([int][Math]::Ceiling($remaining)) }
				Assert-FinalSidecar $case 'Before Check,'
				$checkStartUtc = [datetime]::UtcNow
				$check = Invoke-ProcessCheck @('-Action', 'Check', '-StatePath', $case.StatePath)
				$elapsed = ([datetime]::UtcNow - $checkStartUtc).TotalSeconds
				$exitCodeText = Get-CheckExitCodeText $check
				Assert-Case ($exitCodeText -ceq '0') "Check reported exitCode $exitCodeText, not 0"
				Assert-Case ($elapsed -lt $ExitCodeWaitSeconds) "Check took $([Math]::Round($elapsed, 2))s, waiting out its ${ExitCodeWaitSeconds}s budget"
			}
			finally { $hold.Dispose() }
		}
		finally { Stop-Case $case }
	}

	Invoke-Case 'T3 launcher Wait-ExitSidecar' {
		$case = New-BoundCase 'T3'
		try {
			$hold = Open-SidecarHold $case
			try {
				$exitUtc = Exit-Child $case
				Wait-ExitSidecar $case.StatePath $script:Role $case.Child.Id $case.StartTimeUtc
				$elapsed = ([datetime]::UtcNow - $exitUtc).TotalSeconds
				Assert-Case ($elapsed -lt $ExitSidecarWaitSeconds) "Wait-ExitSidecar returned $([Math]::Round($elapsed, 2))s after the exit, not within ${ExitSidecarWaitSeconds}s"
				Assert-FinalSidecar $case 'After the wait,'
				Assert-NoTemporarySidecar $case
			}
			finally { $hold.Dispose() }
		}
		finally { Stop-Case $case }
	}
}
finally {
	if (Test-Path -LiteralPath $script:ScratchRoot) { Remove-Item -LiteralPath $script:ScratchRoot -Recurse -Force }
}

if ($script:Failures.Count -gt 0) {
	foreach ($failure in $script:Failures) { Write-Output "FAIL: $failure" }
	exit 1
}
Write-Output 'PASS: Test-ExitSidecarPublish.ps1 (3/3 cases)'
exit 0
