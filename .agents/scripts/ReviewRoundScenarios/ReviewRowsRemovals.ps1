# Review rows for comment-text-only edits, removed paths, and phase interleaving: what Get-ChangeWorkflowSteps.ps1
# prints for each round and how the -Landing inventory reads it. Each headed case creates its own scratch repositories.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')

# The comment-only probe: repoCodeReview on a -Since run from a closed round over a.cpp after writing Text.
function New-CommentProbe([string] $Name, [string] $Before) {
	$repo = New-Case $Name @{ 'a.cpp' = $Before }
	$base = (git -C $repo rev-parse HEAD).Trim()
	Write-Text "$repo/a.cpp" ($Before + "int Extra = 0;`n")
	$s = Start-Round $repo $base 2
	[void] (Close-Round $repo $s.Sha ($s.Template -replace '<severity>', 'none'))
	return [pscustomobject] @{ Repo = $repo; Base = $base; Since = $s.Sha; Prefix = ($Before + "int Extra = 0;`n") }
}
function Test-CommentProbe([object] $Probe, [string] $Text) {
	Write-Text "$($Probe.Repo)/a.cpp" $Text
	$v = pwsh -NoProfile -NonInteractive -Command "Import-Module $(ConvertTo-Literal $inventoryModule); (Get-SessionChangeInventory -RepositoryRoot $(ConvertTo-Literal $Probe.Repo) -Baseline $($Probe.Base) -Since $($Probe.Since) -IncludeUntracked).triggers.repoCodeReview"
	return "$v".Trim()
}
$cpp = "// Adds.`nint Add(int a, int b) { return a + b; }`n"
$cppEdited = "// Adds.`nint Add(int a, int b) { return a + b + 0; }`n"

'# Comment-text-only predicate'

'## COH202 an unchanged splice joining two slashes'
$p = New-CommentProbe 'coh202' "/\`n/ note /*`nint Value = 1;`n// */`n"
$red = Test-CommentProbe $p ("/\`n/ note /*`nint Value = 2;`n// */`n" + "int Extra = 0;`n")
"repoCodeReview: initializer-change=$red"
Assert ($red -eq 'True') 'changing the live initializer the splice exposes owes /repo-code-review'

'## ADV012 an unchanged splice joining R to a raw string'
$p = New-CommentProbe 'adv012' "const char* Text = R\`n`"d(a`" /* x */ `")d`";`n"
$red = Test-CommentProbe $p ("const char* Text = R\`n`"d(a`" /* y */ `")d`";`n" + "int Extra = 0;`n")
"repoCodeReview: raw-payload-change=$red"
Assert ($red -eq 'True') 'changing raw-string payload owes /repo-code-review'

'## C++23 whitespace splice inside the changed comment (P2223R2)'
$p = New-CommentProbe 'wsplice' "/* note * `n/ int Leak = 1; /* tail */`n"
$red = Test-CommentProbe $p ("/* note *\ `n/ int Leak = 1; /* tail */`n" + "int Extra = 0;`n")
"repoCodeReview: backslash-space-newline=$red"
Assert ($red -eq 'True') 'a changed block comment holding *\<space><LF>/ owes /repo-code-review'

'# Removed paths in a round scope'

# Rounds 1 (code) and 2 (words) over a.cpp and b.cpp close clean; then Change runs and the rounds run to done.
function Invoke-RemovalCase([string] $Name, [scriptblock] $Change) {
	$repo = New-Case $Name @{ 'a.cpp' = "// Adds.`nint Add(int a, int b) { return a + b; }`n"; 'b.cpp' = "// Subtracts.`nint Sub(int a, int b) { return a - b; }`n" }
	$base = (git -C $repo rev-parse HEAD).Trim()
	Write-Text "$repo/a.cpp" "// Adds.`nint Add(int a, int b) { return a + b + 0; }`n"
	Write-Text "$repo/b.cpp" "// Subtracts.`nint Sub(int a, int b) { return a - b - 0; }`n"
	for ($i = 1; $i -le 2; $i++) { $si = Start-Round $repo $base 2; [void] (Close-Round $repo $si.Sha ($si.Template -replace '<severity>', 'none')) }
	& $Change $repo
	$rows = [Collections.Generic.List[string]]::new()
	$last = ''
	for ($i = 3; $i -le 7; $i++) {
		$si = Start-Round $repo $base 2
		if ($null -eq $si.Sha) { $last = ($si.Text -split "`n" | Select-Object -Last 1); break }
		foreach ($row in (Get-ReviewRows $si.Text)) { $rows.Add("round ${i}: $($row -replace '; Head .*$', '')") }
		[void] (Close-Round $repo $si.Sha ($si.Template -replace '<severity>', 'none'))
	}
	return [pscustomobject] @{ Rows = $rows; Last = $last }
}

'## a deletion-only words round prints the /comment-review row'
$r = Invoke-RemovalCase 'item4-delete' { param($Repo) Remove-Item -LiteralPath "$Repo/b.cpp" }
$r.Rows; $r.Last
Assert (@($r.Rows | Where-Object { $_ -match '/comment-review: changed C\+\+ and GLSL$' }).Count -eq 1) 'the round after the deletion prints /comment-review with the first-pass scope'
Assert (@($r.Rows | Where-Object { $_ -match '/repo-code-review: changed C\+\+(;|$)' }).Count -eq 1) 'the /repo-code-review retest prints the first-pass scope'
Assert ($r.Last -match '^Review rounds: done at round') 'the loop finishes'

'## added in round 1, deleted in round 3: listed nowhere, dependents still reviewed'
$repo = New-Case 'addremove' @{ 'a.cpp' = $cpp; 'b.cpp' = "int Use() { return Add(1, 2); }`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/x.cpp" "// Extra.`nint Extra() { return 1; }`n"
$rows = @()
for ($n = 1; $n -le 6; $n++) {
	if ($n -eq 3) { Remove-Item -LiteralPath "$repo/x.cpp"; Write-Text "$repo/b.cpp" "int Use() { return Add(2, 2); }`n" }
	$s = Start-Round $repo $base 2 @('-Landing')
	if ($null -eq $s.Sha) { $rows += "round ${n}: $(($s.Text -split "`n" | Select-Object -Last 1))"; break }
	foreach ($row in (Get-ReviewRows $s.Text)) { $rows += "round ${n}: $($row -replace '; Head .*$', '')" }
	[void] (Close-Round $repo $s.Sha ($s.Template -replace '<severity>', 'none'))
}
$rows
$after = @($rows | Where-Object { $_ -match '^round [3-6]: ' })
Assert (@($after | Where-Object { $_ -match 'x\.cpp' }).Count -eq 0) 'x.cpp is listed under neither whole files nor removed after its deletion'
Assert (@($after | Where-Object { $_ -match '/repo-code-review: changed C\+\+(;|$)' }).Count -eq 1 -and @($after | Where-Object { $_ -match '/comment-review: changed C\+\+ and GLSL$' }).Count -eq 1) 'the dependent b.cpp change still schedules /repo-code-review and /comment-review with the first-pass scope'

'## COH305/COH306: a deletion-only first pass prints /comment-review and landing names the same handoff'
$repo = New-Case 'coh306' @{ 'a.cpp' = $cpp; 'b.cpp' = "// Subtracts.`nint Sub(int a, int b) { return a - b; }`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
git -C $repo switch -q -c session
Remove-Item -LiteralPath "$repo/b.cpp"
$rows = @()
for ($n = 1; $n -le 5; $n++) {
	$s = Start-Round $repo $base 2 @('-Landing')
	if ($null -eq $s.Sha) { $rows += "round ${n}: $(($s.Text -split "`n" | Select-Object -Last 1))"; break }
	foreach ($row in (Get-ReviewRows $s.Text)) { $rows += "round ${n}: $($row -replace '; Head .*$', '')" }
	[void] (Close-Round $repo $s.Sha ($s.Template -replace '<severity>', 'none'))
}
$rows
git -C $repo add -A; git -C $repo commit -q -m session
$j = Invoke-Landing $repo $base
$skeleton = @($j.landing.acceptanceSkeleton | ForEach-Object { $_.check })
"landing: skeleton=$($skeleton -join ', ')"
Assert (@($rows | Where-Object { $_ -match '/comment-review: changed C\+\+ and GLSL' }).Count -eq 1) 'COH305: the deletion-only first pass prints the /comment-review row'
Assert ($j.status -eq 'pass' -and $skeleton -ccontains '/comment-review') 'COH306: landing passes and its skeleton names the /comment-review handoff the planner printed'

'# Phase interleaving (B and W baselines, withheld words, combined counted as W)'

'## ADV016/COH301 Tier 1: the words retest after a High code-round close keeps the withheld /comment-review owed'
$repo = New-Case 'adv016' @{ 'a.cpp' = $cpp; 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/a.cpp" $cppEdited
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$s1 = Start-Round $repo $base 1 @('-Landing')
"round 1 owes $(Get-Owed $s1.Text); $(Get-Phase $repo $s1.Sha)"
"close 1: $((Close-Round $repo $s1.Sha (Set-Result $s1.Template @{ '/coherence-review' = 'High' })).Text)"
Write-Text "$repo/doc.md" "# Doc`n`nOne, fixed.`n"
$s2 = Start-Round $repo $base 1 @('-Landing')
"round 2 owes $(Get-Owed $s2.Text); $(Get-Phase $repo $s2.Sha)"
$owedComment = (Get-Owed $s2.Text) -match '/comment-review'
if ($null -ne $s2.Sha) {
	[void] (Close-Round $repo $s2.Sha ($s2.Template -replace '<severity>', 'none'))
	$s3 = Start-Round $repo $base 1 @('-Landing')
	"round 3 owes $(Get-Owed $s3.Text); last line: $(($s3.Text -split "`n" | Select-Object -Last 1))"
	if ((Get-Owed $s3.Text) -match '/comment-review') { $owedComment = $true }
}
Assert $owedComment 'ADV016: /comment-review on a.cpp (never run) is printed before the loop reports done'

'## COH303 a source deletion after a words round still prints /update-claude-docs'
$repo = New-Case 'coh303' @{ 'a.cpp' = $cpp; 'b.cpp' = "// Subtracts.`nint Sub(int a, int b) { return a - b; }`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/a.cpp" $cppEdited
$sync = $false
$rows = @()
for ($n = 1; $n -le 6; $n++) {
	if ($n -eq 3) { Remove-Item -LiteralPath "$repo/b.cpp" }
	$preview = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $base, '-Tier', '2', '-Landing')
	if ($n -ge 3 -and $preview.Text -match '/update-claude-docs') { $sync = $true }
	$s = Start-Round $repo $base 2 @('-Landing')
	if ($null -eq $s.Sha) { $rows += "round ${n}: $(($s.Text -split "`n" | Select-Object -Last 1))"; break }
	$rows += "round ${n}: owes $(Get-Owed $s.Text); $(Get-Phase $repo $s.Sha)"
	[void] (Close-Round $repo $s.Sha ($s.Template -replace '<severity>', 'none'))
}
$rows
Assert $sync 'COH303: a default run after the deletion prints /update-claude-docs before the loop is done'

'## COH501 a landing-mode Tier-1 combined round, then a run without -Landing owes /verify-acceptance'
$repo = New-Case 'coh501' @{ 'README.md' = "# Readme`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/README.md" "# Readme`n`nOne, edited.`n"
$s1 = Start-Round $repo $base 1 @('-Landing')
"round 1: $(@(Get-ReviewRows $s1.Text) -join ' || ')"
[void] (Close-Round $repo $s1.Sha ($s1.Template -replace '<severity>', 'none'))
$landing = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $base, '-Tier', '1', '-Landing')
Assert ($landing.Text -match 'Review rounds: done') 'control: the -Landing run is done after the clean combined round'
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $base, '-Tier', '1')
Show 'default run without -Landing' $r
$s2 = Start-Round $repo $base 1
"round 2: $(@(Get-ReviewRows $s2.Text) -join ' || ')"
Assert ($r.Text -match '-StartRound' -and $r.Text -notmatch 'Review rounds: done' -and (Get-ReviewRows $s2.Text) -match 'reviewer /verify-acceptance') 'COH501: without -Landing the stage owes the /verify-acceptance round the landing-mode round did not carry'
if ($null -ne $s2.Sha) { [void] (Close-Round $repo $s2.Sha ($s2.Template -replace '<severity>', 'none')) }
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $base, '-Tier', '1')
Assert ($r.Text -match 'Review rounds: done') 'control: the closed acceptance round finishes the loop'
