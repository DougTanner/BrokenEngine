# Review rows for carried retests, acceptance rounds, and check passes: what Get-ChangeWorkflowSteps.ps1 prints for each
# round after a close owes a retest. Each headed case creates its own scratch repositories.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')

$cpp = "// Adds.`nint Add(int a, int b) { return a + b; }`n"
$cppEdited = "// Adds.`nint Add(int a, int b) { return a + b + 0; }`n"

'# Carried retest scopes rebuilt from diffs (no stored scope)'

'## ADV018 a main-added /adversarial-review retest keeps the file the finding arose in'
$repo = New-Case 'adv018' @{ 'a.cpp' = $cpp; 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/a.cpp" $cppEdited
$s1 = Start-Round $repo $base 2
"round 1 owes $(Get-Owed $s1.Text); $(Get-Phase $repo $s1.Sha)"
[void] (Close-Round $repo $s1.Sha ($s1.Template -replace '<severity>', 'none'))
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$s2 = Start-Round $repo $base 2
"round 2 owes $(Get-Owed $s2.Text); $(Get-Phase $repo $s2.Sha)"
"close 2 (+/adversarial-review=High): $((Close-Round $repo $s2.Sha ((Set-Result $s2.Template @{}) + ',/adversarial-review=High')).Text)"
Write-Text "$repo/doc.md" "# Doc`n`nOne, fixed.`n"
$s3 = Start-Round $repo $base 2
$adv = @(Get-ReviewRows $s3.Text | Where-Object { $_ -match '/adversarial-review' })
"round 3 adversarial row: $($adv -join ' | ')"
Assert (@($adv).Count -eq 1 -and ($adv[0] -match 'a\.cpp' -or $adv[0] -match 'every changed artifact type')) 'ADV018: the retest scope includes a.cpp, where the session-wide review ran'

'## ADV022 a close-added High /adversarial-review is retested over the whole session change'
# Tier 2: round 1 adds /adversarial-review=none (session-wide), round 2 adds /adversarial-review=High on a.cpp, a fix
# edits doc.md only. The retest row must read the first-pass scope, which holds a.cpp.
$repo = New-Case 'adv022' @{ 'a.cpp' = $cpp; 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/a.cpp" $cppEdited
$s1 = Start-Round $repo $base 2
[void] (Close-Round $repo $s1.Sha (($s1.Template -replace '<severity>', 'none') + ',/adversarial-review=none'))
$s2 = Start-Round $repo $base 2
"round 2 owes $(Get-Owed $s2.Text)"
[void] (Close-Round $repo $s2.Sha (($s2.Template -replace '<severity>', 'none') + ',/adversarial-review=High'))
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$s3 = Start-Round $repo $base 2
$adv = @(Get-ReviewRows $s3.Text | Where-Object { $_ -match '/adversarial-review' }) -join ''
"round 3 adversarial row: $($adv -replace '; Head .*$', '')"
Assert ($adv -match 'reviewer /adversarial-review: every changed artifact type') 'ADV022: the retest prints the first-pass scope'

'## ADV017/COH302 Tier 1: a combined retest runs again the carried validator its High result covered'
$repo = New-Case 'adv017' @{ '.agents/skills/demo/SKILL.md' = "# Demo`n`nRuns tool.ps1.`n"; '.agents/scripts/tool.ps1' = "'one'`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/.agents/skills/demo/SKILL.md" "# Demo`n`nRuns tool.ps1 with a flag.`n"
$s1 = Start-Round $repo $base 1 @('-Landing')
"round 1 rows: $((Get-ReviewRows $s1.Text) -join ' | ')"
"close 1: $((Close-Round $repo $s1.Sha (Set-Result $s1.Template @{ '/coherence-review' = 'High' })).Text)"
Write-Text "$repo/.agents/scripts/tool.ps1" "param([switch] `$Flag)`n'one'`n"
$s2 = Start-Round $repo $base 1 @('-Landing')
"round 2 rows: $((Get-ReviewRows $s2.Text) -join ' | ')"
Assert ($s1.Code -eq 0 -and $s2.Code -eq 0 -and $null -ne $s1.Sha -and $null -ne $s2.Sha -and $s1.Text -match 'carries: /external-skill-creator' -and $s2.Text -match '/external-skill-creator') 'ADV017: the validator carried by round 1, whose result was High, runs again in round 2'

'## COH401/VS010 a combined round''s High close owes only the checks that round carried'
# Tier 1, README only, -Landing: round 1 is combined and carries no check. Its High close must not make round 2 carry
# /external-skill-creator (no skill package exists) or /progressive-disclosure-review (no instruction doc changed).
$repo = New-Case 'coh401' @{ 'README.md' = "# Readme`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/README.md" "# Readme`n`nOne, edited.`n"
$s1 = Start-Round $repo $base 1 @('-Landing')
"round 1: $(@(Get-ReviewRows $s1.Text) -join ' || ')"
[void] (Close-Round $repo $s1.Sha (Set-Result $s1.Template @{ '/coherence-review' = 'High' }))
Write-Text "$repo/README.md" "# Readme`n`nOne, fixed.`n"
$s2 = Start-Round $repo $base 1 @('-Landing')
"round 2: $(@(Get-ReviewRows $s2.Text) -join ' || ')"
Assert ($null -ne $s2.Sha -and $s2.Text -notmatch '/external-skill-creator|/progressive-disclosure-review') 'COH401/VS010: round 2 carries no check round 1 did not carry'
if ($null -ne $s2.Sha) { [void] (Close-Round $repo $s2.Sha ($s2.Template -replace '<severity>', 'none')) }
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $base, '-Tier', '1', '-Landing')
Assert ($r.Text -match 'Review rounds: done') 'the clean round-2 close finishes the loop'

'## COH402/ADV021 Tier 1: a combined retest reads the whole session change for every check it carries'
# Round 1 (code) clears coherence over A.md; round 2 (words) closes progressive disclosure High on A.md; a fix edits
# B.md only. The combined round 3 carries the progressive-disclosure retest; no row may narrow it to B.md.
$repo = New-Case 'adv021' @{ 'a.cpp' = $cpp; '.agents/references/A.md' = "# A`n`nOne.`n"; '.agents/references/B.md' = "# B`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/a.cpp" $cppEdited
Write-Text "$repo/.agents/references/A.md" "# A`n`nOne, edited.`n"
$rows = [Collections.Generic.List[string]]::new()
$s1 = Start-Round $repo $base 1 @('-Landing')
foreach ($row in (Get-ReviewRows $s1.Text)) { $rows.Add("round 1: $($row -replace '; Head .*$', '')") }
[void] (Close-Round $repo $s1.Sha ($s1.Template -replace '<severity>', 'none'))
$s2 = Start-Round $repo $base 1 @('-Landing')
foreach ($row in (Get-ReviewRows $s2.Text)) { $rows.Add("round 2: $($row -replace '; Head .*$', '')") }
[void] (Close-Round $repo $s2.Sha (Set-Result $s2.Template @{ '/progressive-disclosure-review' = 'High' }))
Write-Text "$repo/.agents/references/B.md" "# B`n`nOne, edited.`n"
$s3 = Start-Round $repo $base 1 @('-Landing')
foreach ($row in (Get-ReviewRows $s3.Text)) { $rows.Add("round 3: $($row -replace '; Head .*$', '')") }
$rows
$combined = @($rows | Where-Object { $_ -match '^round 3: .*/coherence-review combined mode' }) -join ''
Assert ($combined -match 'also carries: .*?/progressive-disclosure-review') 'control: round 3 is combined and carries the /progressive-disclosure-review retest'
Assert (@($rows | Where-Object { $_ -match 'whole files' }).Count -eq 0) 'COH402/ADV021: no row narrows its scope to the files since a since point'
Assert ($combined -match 'combined mode: changed non-C\+\+ artifacts') 'COH402/ADV021: the combined row prints the first-pass scope'

'## COH502 three High combined closes that carried skill validation, the package restored to baseline'
$repo = New-Case 'coh502' @{ 'README.md' = "# Readme`n`nOne.`n"; '.agents/skills/demo/SKILL.md' = "---`nname: demo`n---`n`n# Demo`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/README.md" "# Readme`n`nOne, edited.`n"
Write-Text "$repo/.agents/skills/demo/SKILL.md" "---`nname: demo`n---`n`n# Demo, edited`n"
$s1 = Start-Round $repo $base 1 @('-Landing')
"round 1: $(@(Get-ReviewRows $s1.Text) -join ' || ')"
Assert ($s1.Text -match 'carries: /external-skill-creator validate mode \(Path \.agents/skills/demo/SKILL\.md\)') 'control: round 1 is combined and carries /external-skill-creator for the demo package'
[void] (Close-Round $repo $s1.Sha (Set-Result $s1.Template @{ '/coherence-review' = 'High' }))
$s = Start-Round $repo $base 1 @('-Landing')
[void] (Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/coherence-review' = 'High' }))
$s = Start-Round $repo $base 1 @('-Landing')
$c = Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/coherence-review' = 'High' })
Show 'close round 3' $c
Assert ($s.Text -match 'carries: /external-skill-creator' -and $c.Text -match '/external-diagnose-bug: .*/coherence-review \(3 in a row\)') 'control: the third High close names /coherence-review in the diagnosis row'
Assert ($c.Text -notmatch '/external-diagnose-bug: .*/external-skill-creator') 'COH502: the carried /external-skill-creator takes no High count from the copied /coherence-review result'
Write-Text "$repo/.agents/skills/demo/SKILL.md" "---`nname: demo`n---`n`n# Demo`n"
Write-Text "$repo/README.md" "# Readme`n`nOne, fixed.`n"
$s2 = Start-Round $repo $base 1 @('-Landing')
"round 4: $(@(Get-ReviewRows $s2.Text) -join ' || ')"
Assert ($null -ne $s2.Sha -and $s2.Text -notmatch '/external-skill-creator') 'COH502: with the package restored no row carries skill validation'
$c2 = Close-Round $repo $s2.Sha ($s2.Template -replace '<severity>', 'none')
Show 'close round 4' $c2
Assert ($c2.Code -eq 0 -and $c2.Text -match 'closed: done' -and $c2.Text -notmatch '/external-diagnose-bug') 'COH502: round 4 closes clean and its close output prints no diagnosis row'
Write-Text "$repo/README.md" "# Readme`n`nOne, fixed again.`n"
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $base, '-Tier', '1', '-Landing')
Assert ($r.Code -eq 0 -and $r.Text -match '-StartRound' -and $r.Text -notmatch '/external-diagnose-bug') 'COH502: a later default run prints the prepare rows and no diagnosis row for the restored package'

'## two changed skill packages print one /external-skill-creator row each'
$repo = New-Case 'twopackages' @{ '.agents/skills/one/SKILL.md' = "---`nname: one`n---`n`n# One`n"; '.agents/skills/two/SKILL.md' = "---`nname: two`n---`n`n# Two`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/.agents/skills/one/SKILL.md" "---`nname: one`n---`n`n# One, edited`n"
New-Item -ItemType Directory -Force "$repo/.agents/skills/two/scripts" | Out-Null
Write-Text "$repo/.agents/skills/two/scripts/run.ps1" "'two'`n"
$s = Start-Round $repo $base 2 @('-Landing')
$skillRows = @(Get-ReviewRows $s.Text | Where-Object { $_ -match '/external-skill-creator' } | ForEach-Object { $_ -replace '; Head .*$', '' })
"skill rows: $($skillRows -join ' || ')"
Assert ($skillRows.Count -eq 2 -and $skillRows[0] -match 'Path \.agents/skills/one/SKILL\.md$' -and $skillRows[1] -match 'Path \.agents/skills/two/SKILL\.md$') 'each changed package prints its own row naming its SKILL.md'
Assert (@([regex]::Matches($s.Template, '/external-skill-creator=')).Count -eq 1) 'the close row holds one /external-skill-creator result'

'## COH502 sibling a Tier-2 skill package validated clean, then restored to baseline'
foreach ($restore in $true, $false) {
	$repo = New-Case "coh502s-$restore" @{ 'README.md' = "# Readme`n`nOne.`n"; '.agents/skills/demo/SKILL.md' = "---`nname: demo`n---`n`n# Demo`n" }
	$base = (git -C $repo rev-parse HEAD).Trim()
	Write-Text "$repo/.agents/skills/demo/SKILL.md" "---`nname: demo`n---`n`n# Demo, edited`n"
	Write-Text "$repo/README.md" "# Readme`n`nOne, edited.`n"
	$s1 = Start-Round $repo $base 2 @('-Landing')
	$severity = if ($restore) { @{ '/coherence-review' = 'High' } } else { @{ '/external-skill-creator' = 'High' } }
	[void] (Close-Round $repo $s1.Sha (Set-Result $s1.Template $severity))
	if ($restore) { Write-Text "$repo/.agents/skills/demo/SKILL.md" "---`nname: demo`n---`n`n# Demo`n" }
	Write-Text "$repo/README.md" "# Readme`n`nOne, fixed.`n"
	$s2 = Start-Round $repo $base 2 @('-Landing')
	"round 2 (restored=$restore): $(@(Get-ReviewRows $s2.Text | ForEach-Object { $_ -replace '; Head .*$', '' }) -join ' || ')"
	if ($restore) { Assert ($null -ne $s2.Sha -and $s2.Text -notmatch '/external-skill-creator') 'COH502 sibling: a package validated clean and then restored owes no skill validation' }
	else { Assert (@(Get-ReviewRows $s2.Text | Where-Object { $_ -match '/external-skill-creator' }).Count -gt 0)'control: a package still changed in the session keeps its validation owed after a High' }
}

'# Acceptance rounds and check passes'

'## COH304: acceptance waits for /agent-harness, and rule 6: one acceptance round after every other key is clear; a High result retests'
$repo = New-Case 'coh304' @{ 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$startOf = { param([string] $Text) @($Text -split "`n" | Where-Object { $_ -match '^- main -StartRound:' }) -join '' }
$p1 = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $base, '-Tier', '2', '-HarnessChecks')
"preview 1: $(& $startOf $p1.Text)"
$seq = @()
$s = Start-Round $repo $base 2
$seq += "1:$(Get-Owed $s.Text)"
[void] (Close-Round $repo $s.Sha ($s.Template -replace '<severity>', 'none'))
$p2 = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $base, '-Tier', '2', '-HarnessChecks')
"preview 2: $(& $startOf $p2.Text)"
$s = Start-Round $repo $base 2
$seq += "2:$(Get-Owed $s.Text)"
[void] (Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/verify-acceptance' = 'High' }))
Write-Text "$repo/doc.md" "# Doc`n`nOne, fixed.`n"
for ($n = 3; $n -le 6; $n++) {
	$s = Start-Round $repo $base 2
	if ($null -eq $s.Sha) { $seq += "${n}:done"; break }
	$seq += "${n}:$(Get-Owed $s.Text)"
	[void] (Close-Round $repo $s.Sha ($s.Template -replace '<severity>', 'none'))
}
"sequence: $($seq -join ' | ')"
Assert ($p1.Code -eq 0 -and (& $startOf $p1.Text) -ne '' -and (& $startOf $p1.Text) -notmatch '/agent-harness') 'control: a code round''s -StartRound row does not wait for /agent-harness'
Assert ((& $startOf $p2.Text) -match 'after .*/agent-harness') 'COH304: the -StartRound row of an acceptance round waits for /agent-harness'
Assert (($seq -join ' | ') -ceq '1:/coherence-review | 2:/verify-acceptance | 3:/coherence-review | 4:/verify-acceptance | 5:done') 'rule 6: acceptance runs after the other keys clear, and its High result retests it after the fix round'
$repo = New-Case 'coh304t1' @{ 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$p = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $base, '-Tier', '1', '-HarnessChecks')
"tier 1 preview: $(& $startOf $p.Text)"
Assert ((& $startOf $p.Text) -match 'after .*/agent-harness') 'COH304: the -StartRound row of a combined round carrying /verify-acceptance waits for /agent-harness'

'## Check-kind round: a check pass that closes High re-enters the loop with the right keys and scopes'
$repo = New-Case 'checkhigh' @{ 'a.cpp' = $cpp; 'b.cpp' = "int Use() { return Add(1, 2); }`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/a.cpp" $cppEdited
$seq = @()
$s = Start-Round $repo $base 2 @('-Landing')
$seq += "1 $(Get-Phase $repo $s.Sha) $((git -C $repo log -1 --format=%B $s.Sha | Select-String '^Kind:') -join ''): $((Get-ReviewRows $s.Text | ForEach-Object { $_ -replace '; Head .*$', '' }) -join ' / ')"
[void] (Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/repo-code-review' = 'Medium' }))
Write-Text "$repo/b.cpp" "int Use() { return Add(1, 3); }`n"
$s = Start-Round $repo $base 2 @('-Landing')
$kind2 = "$((git -C $repo log -1 --format=%B $s.Sha | Select-String '^Kind:') -join '')"
$seq += "2 ${kind2}: $((Get-ReviewRows $s.Text | ForEach-Object { $_ -replace '; Head .*$', '' }) -join ' / ')"
[void] (Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/repo-code-review' = 'High' }))
$s = Start-Round $repo $base 2 @('-Landing')
$kind3 = "$((git -C $repo log -1 --format=%B $s.Sha | Select-String '^Kind:') -join '')"
$rows3 = @(Get-ReviewRows $s.Text | ForEach-Object { $_ -replace '; Head .*$', '' })
$seq += "3 ${kind3}: $($rows3 -join ' / ')"
$seq
Assert ($kind2 -ceq 'Kind: check' -and $kind3 -ceq 'Kind: ordinary') 'the fix round after a Medium close is a check pass; the round after its High is ordinary'
Assert (@($rows3 | Where-Object { $_ -match '/repo-code-review: changed C\+\+(;|$)' }).Count -eq 1 -and @($rows3 | Where-Object { $_ -match '/comment-review' }).Count -eq 0) 'the unchanged-tree retest prints /repo-code-review with the first-pass scope and still withholds /comment-review'

'## COH404/VS011/PD009/ADV023 comment-review step 1 keeps a present Coretide source and drops a deletion'
# A Coretide x.cpp edit and an engine b.cpp deletion; step 1 keeps the C++ and GLSL entries the inventory at the round
# Head does not list as deleted.
$repo = New-Case 'coh404' @{ 'b.cpp' = $cpp; 'doc.md' = "# Doc`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
$bare = Join-Path $ScratchRoot 'coh404-coretide.git'
git init -q --bare -b main $bare
$seed = "$bare-seed"
git clone -q $bare $seed 2>$null
git -C $seed config user.name scratch; git -C $seed config user.email scratch@example.invalid
Write-Text "$seed/x.cpp" $cpp
git -C $seed add -A; git -C $seed commit -q -m seed; git -C $seed push -q origin main 2>$null
$clone = "$repo/Projects/Coretide"
git clone -q $bare $clone 2>$null
git -C $clone config user.name scratch; git -C $clone config user.email scratch@example.invalid
Write-Text "$clone/x.cpp" $cppEdited
Remove-Item -LiteralPath "$repo/b.cpp"
$s1 = Start-Round $repo $base 2
$head = $s1.Sha
$entries = pwsh -NoProfile -NonInteractive -Command "Import-Module $(ConvertTo-Literal $inventoryModule); (Get-SessionChangeInventory -RepositoryRoot $(ConvertTo-Literal $repo) -Baseline $base -Head $head).entries | ForEach-Object { `"`$(`$_.status) `$(`$_.class) `$(`$_.path)`" }"
"inventory at Head: $($entries -join ' | ')"
$kept = @(foreach ($line in $entries) {
	$status, $class, $path = $line -split ' ', 3
	if ($class -cnotin @('cpp', 'dual-language-header', 'glsl')) { continue }
	if ($status -cne 'D') { $path }
})
"step 1 keeps: $($kept -join ', ')"
Assert ($kept -ccontains 'Projects/Coretide/x.cpp') 'COH404/VS011/PD009/ADV023: the present Coretide source survives step 1'
Assert ($kept -cnotcontains 'b.cpp') 'the deleted engine source is not handed to the scanner'
