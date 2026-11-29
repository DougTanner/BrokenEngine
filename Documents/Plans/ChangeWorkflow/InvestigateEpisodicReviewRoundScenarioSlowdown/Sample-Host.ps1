param([Parameter(Mandatory)][string] $OutputPath, [Parameter(Mandatory)][string] $StopFile, [int] $IntervalSeconds = 5, [int] $MaxSeconds = 3000)
# Host sampler run beside a suite run: whole-system CPU, pwsh/git counts, busiest non-suite processes, and every
# static-checks runner or review-round case process whose command line does not name this worktree (foreign).
# Run from the worktree root, whose directory name identifies this worktree's processes.
$ErrorActionPreference = 'Stop'
$own = [regex]::Escape((Split-Path -Leaf (Get-Location).Path))
$logical = [Environment]::ProcessorCount
$clock = [Diagnostics.Stopwatch]::StartNew()
$prevCpu = @{}
$procs = Get-Process
# Keyed by ID and start time, so a process that reuses an exited process's ID starts from zero.
foreach ($p in $procs) { $prevCpu["$($p.Id)@$($p.StartTime.Ticks)"] = $p.CPU }
$prevTotal = ($procs | Measure-Object CPU -Sum).Sum
$tick = [Diagnostics.Stopwatch]::StartNew()
Add-Content -LiteralPath $OutputPath -Value "# start $(Get-Date -Format o) logical=$logical"
while (-not (Test-Path -LiteralPath $StopFile) -and $clock.Elapsed.TotalSeconds -lt $MaxSeconds) {
	Start-Sleep -Seconds $IntervalSeconds
	$sec = $tick.Elapsed.TotalSeconds; $tick.Restart()
	$procs = Get-Process
	$total = ($procs | Measure-Object CPU -Sum).Sum
	$top = @($procs | ForEach-Object { $k = "$($_.Id)@$($_.StartTime.Ticks)"; $d = $_.CPU - $prevCpu[$k]; $prevCpu[$k] = $_.CPU; [pscustomobject] @{ N = $_.Name; D = $d } } |
		Where-Object { $_.N -notin @('git', 'pwsh', 'conhost', 'sh') } | Sort-Object D -Descending | Select-Object -First 4 |
		ForEach-Object { "$($_.N)=$([math]::Round($_.D / $sec * 100))%" }) -join ' '
	$suite = @(Get-CimInstance Win32_Process -Filter "Name='pwsh.exe'" | Where-Object { $_.CommandLine -match 'Invoke-StaticChecks|ReviewRoundScenarios[\\/]' })
	$foreign = @($suite | Where-Object { $_.CommandLine -notmatch $own } | ForEach-Object {
		$m = [regex]::Match($_.CommandLine, '([0-9a-f]{8})-[0-9a-f-]{27}')
		$tag = if ($m.Success) { $m.Groups[1].Value } else { 'other' }
		$kind = if ($_.CommandLine -match 'Invoke-StaticChecks') { 'runner' } else { [regex]::Match($_.CommandLine, '(\w+)\.ps1').Groups[1].Value }
		"${tag}:$kind" } | Group-Object | ForEach-Object { "$($_.Name)x$($_.Count)" }) -join ','
	$ownCount = @($suite | Where-Object { $_.CommandLine -match $own }).Count
	Add-Content -LiteralPath $OutputPath -Value ("{0:n0}`tsysCpuPct={1:n1}`tpwshAll={2}`tgitAll={3}`townSuite={4}`tforeign=[{5}]`ttopOther={6}" -f `
		$clock.Elapsed.TotalSeconds, (($total - $prevTotal) / $sec / $logical * 100), @($procs | Where-Object Name -eq 'pwsh').Count,
		@($procs | Where-Object Name -eq 'git').Count, $ownCount, $foreign, $top)
	$prevTotal = $total
}
Add-Content -LiteralPath $OutputPath -Value "# end $(Get-Date -Format o)"
