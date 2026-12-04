# Review rows and round results: what Get-ChangeWorkflowSteps.ps1 prints for each round, how its closes route the
# next round, which review-round chains read, and which owed retests later routing keeps. Each headed case creates its
# own scratch repositories.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')

function Get-Chain([string] $Repo) {
	$text = pwsh -NoProfile -NonInteractive -Command "Import-Module $(ConvertTo-Literal $inventoryModule); `$s = Get-ReviewRoundState -RepositoryRoot $(ConvertTo-Literal $Repo) -ChainOnly; `"`$(`$s.Readable)`""
	# $null when the child printed neither True nor False, so a failed read is not taken for an unreadable chain.
	$value = "$text".Trim()
	if ($value -eq 'True') { return $true }
	if ($value -eq 'False') { return $false }
	return $null
}

'# Close routing and chain reads'

'## ADV009/COH09 diagnosis at the third and every later consecutive Critical or High close of one key'
$repo = New-Case 'adv009' @{ 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$diag = @()
$ordered = @()
$closeTexts = @()
$followUpLines = @()
for ($i = 1; $i -le 4; $i++) {
	$s = Start-Round $repo $base 2
	$c = Close-Round $repo $s.Sha '/coherence-review=High'
	$closeTexts += $c.Text
	$diag += ($c.Text -match '/external-diagnose-bug: .*/coherence-review')
	$lines = @($c.Text -split "`n")
	$diagAt = [array]::FindIndex([string[]] $lines, [Predicate[string]] { param($l) $l -match '^- implementer /external-diagnose-bug:' })
	$fixAt = [array]::FindIndex([string[]] $lines, [Predicate[string]] { param($l) $l -match '^- implementer /resolve-findings:.*; after /external-diagnose-bug$' })
	$ordered += ($diagAt -ge 0 -and $fixAt -gt $diagAt)
	$followUpLines += (@($lines | Where-Object { $_ -match '^- implementer /create-follow-up-plans:' }) -join '')
}
"diagnosis per close: $($diag -join ' '); diagnosis before /resolve-findings: $($ordered -join ' ')"
Assert ($null -ne $s.Sha -and $c.Code -eq 0 -and -not $diag[0] -and -not $diag[1] -and $diag[2] -and $diag[3]) 'diagnosis row at the third and fourth closes, not the first two'
Assert ($ordered[2] -and $ordered[3]) 'the diagnosis row prints before the /resolve-findings row, which waits for it'
Assert ($followUpLines[0] -ceq "- implementer /create-follow-up-plans: whatever round 1's review handoffs report that .agents/references/change-workflow.md Step 8 Leftovers sends to /create-follow-up-plans; skipped when none") 'round 1 pre-trigger /create-follow-up-plans matches exact baseline'
Assert ($followUpLines[1] -ceq "- implementer /create-follow-up-plans: whatever round 2's review handoffs report that .agents/references/change-workflow.md Step 8 Leftovers sends to /create-follow-up-plans; skipped when none") 'round 2 pre-trigger /create-follow-up-plans matches exact baseline'
Assert ($closeTexts[2] -match '; diagnosis trigger #1 \(assess deferrals\)' -and $closeTexts[2] -notmatch 'favor wrap-up') 'round 3 close emits diagnosis trigger #1 (assess deferrals) without favor wrap-up'
Assert ($followUpLines[2] -match 'Step 8 Leftovers \(auto-pull-in halted\)' -and $followUpLines[2] -match ', plus diagnosis deferrals; skipped when none; after /external-diagnose-bug$') 'round 3 /create-follow-up-plans halts auto-pull-in, adds diagnosis deferrals, and waits for /external-diagnose-bug'
Assert ($closeTexts[3] -match '; diagnosis trigger #2 \(favor wrap-up\)') 'round 4 close emits diagnosis trigger #2 (favor wrap-up)'
Assert ($followUpLines[3] -match 'Step 8 Leftovers \(auto-pull-in halted\)' -and $followUpLines[3] -match ', plus diagnosis deferrals; skipped when none; after /external-diagnose-bug$') 'round 4 /create-follow-up-plans halts auto-pull-in, adds diagnosis deferrals, and waits for /external-diagnose-bug'
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $base, '-Tier', '2')
Assert ($r.Code -eq 0 -and $r.Text -match '-StartRound' -and $r.Text -match '/external-diagnose-bug: .*/coherence-review \(4 in a row\); diagnosis trigger #2 \(favor wrap-up\)') 'a default run after the fourth close repeats the diagnosis row with trigger #2 (favor wrap-up)'
Assert ($c.Text -match 'the failed retest its latest round''s result' -and $c.Text -notmatch 're-raised') 'the diagnosis row asks for the failed retest, not a re-raised finding'
Assert ($c.Text -match '(?m)^- main Get-ChangeWorkflowSteps\.ps1: .*adding -HarnessChecks when an accepted finding''s remedy is a harness check') 'the rerun row adds -HarnessChecks for a harness-check remedy'
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $base, '-Tier', '2', '-HarnessChecks', '-Landing')
Assert ($r.Code -eq 0 -and $r.Text -match '(?m)^- runner /agent-harness: .*each harness check an accepted review finding names as its remedy') 'that run''s /agent-harness row takes the harness checks accepted findings name'
$runnerRow = @($r.Text -split "`n" | Where-Object { $_ -match '^- runner /agent-harness: ' }) -join ''
Assert ($r.Text -match '-StartRound' -and $r.Text -notmatch 'Review rounds: done' -and $runnerRow -match 'a check marked before the first edit runs only its edited-tree part, taking its unedited-tree result from the brief' -and $runnerRow -match 'one observing only the unedited tree \(a pre-change red run or baseline run\) does not run again' -and $runnerRow -notmatch 'including those marked before the first edit' -and $runnerRow -match '; before /finalize-changes(; after [^;]*)?$') 'the prepare-row /agent-harness row with -Landing runs only a marked check''s edited-tree part and does not rerun an unedited-tree-only check'

'## diagnosis trigger persistence across clean closes, sweep rounds, distinct keys, and same-round multi-key increment'
$repo = New-Case 'diagchain' @{ 'a.cpp' = "// Adds.`nint Add(int a, int b) { return a + b; }`n"; 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
for ($i = 1; $i -le 3; $i++) {
	$s = Start-Round $repo $base 2
	$cTrig1 = Close-Round $repo $s.Sha '/coherence-review=High'
}
Assert ($cTrig1.Code -eq 0 -and $cTrig1.Text -match '; diagnosis trigger #1 \(assess deferrals\)') 'key A 3-round High streak produces trigger #1'
$s = Start-Round $repo $base 2
$cClean1 = Close-Round $repo $s.Sha '/coherence-review=none'
$fuClean1 = @($cClean1.Text -split "`n" | Where-Object { $_ -match '^- implementer /create-follow-up-plans:' }) -join ''
Assert ($cClean1.Code -eq 0 -and $cClean1.Text -notmatch '/external-diagnose-bug' -and $fuClean1 -match 'Step 8 Leftovers \(auto-pull-in halted\)' -and $fuClean1 -notmatch 'plus diagnosis deferrals' -and $fuClean1 -notmatch 'after /external-diagnose-bug') 'clean close after trigger #1 keeps auto-pull-in halted without diagnosis row or deferrals'
# Give key B (/repo-code-review) a live 2-round High streak before the sweep round (rounds 5-6).
Write-Text "$repo/a.cpp" "// Adds.`nint Add(int a, int b) { return a + b + 0; }`n"
for ($i = 1; $i -le 2; $i++) {
	$s = Start-Round $repo $base 2
	$cPreSweep = Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/repo-code-review' = 'High' })
	Assert ($cPreSweep.Code -eq 0 -and $cPreSweep.Text -notmatch '/external-diagnose-bug') "pre-sweep key B High close $i does not trigger diagnosis"
}
# Append a closed sweep round (round 7) preserving DiagnosisTriggers == 1 while resetting key B's live streak.
$tip = Get-RefTip $repo
$tree = (git -C $repo rev-parse "$tip^{tree}").Trim()
$msgFile = Join-Path $ScratchRoot 'sweep-msg.txt'
Write-Text $msgFile "Review round 7`n`nRound: 7`nBaseline: $base`nPhase: sweep`nKind: ordinary`n"
$sweepSnap = (git -C $repo commit-tree $tree -p $tip -F $msgFile).Trim()
Write-Text $msgFile "Review round 7 closed`n`nCloses: 7`nNext: done`n"
$sweepClose = (git -C $repo commit-tree $tree -p $sweepSnap -F $msgFile).Trim()
git -C $repo update-ref refs/worktree/review-rounds $sweepClose
Assert ((Get-Chain $repo) -eq $true) 'appended sweep round reads as a valid chain'
# Key B needs three fresh High closes after the sweep round to trigger again (rounds 8-10).
Write-Text "$repo/a.cpp" "// Adds.`nint Add(int a, int b) { return a + b + 1; }`n"
$s = Start-Round $repo $base 2
$cPostSweep1 = Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/repo-code-review' = 'High' })
$fuPostSweep1 = @($cPostSweep1.Text -split "`n" | Where-Object { $_ -match '^- implementer /create-follow-up-plans:' }) -join ''
Assert ($cPostSweep1.Code -eq 0 -and $cPostSweep1.Text -notmatch '/external-diagnose-bug' -and $fuPostSweep1 -match 'Step 8 Leftovers \(auto-pull-in halted\)' -and $fuPostSweep1 -notmatch 'plus diagnosis deferrals') 'first post-sweep High close on key B proves sweep reset its live streak while preserving auto-pull-in halted'
$s = Start-Round $repo $base 2
$cPostSweep2 = Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/repo-code-review' = 'High' })
Assert ($cPostSweep2.Code -eq 0 -and $cPostSweep2.Text -notmatch '/external-diagnose-bug') 'second post-sweep High close on key B still does not trigger diagnosis'
$s = Start-Round $repo $base 2
$cTrig2 = Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/repo-code-review' = 'High' })
Assert ($cTrig2.Code -eq 0 -and $cTrig2.Text -match '/external-diagnose-bug: .*/repo-code-review \(3 in a row\); diagnosis trigger #2 \(favor wrap-up\)') 'third fresh post-sweep High close on key B produces diagnosis trigger #2 (favor wrap-up)'
$s = Start-Round $repo $base 2
$cPostSweepClean = Close-Round $repo $s.Sha (Set-Result $s.Template @{})
$fuPostSweep = @($cPostSweepClean.Text -split "`n" | Where-Object { $_ -match '^- implementer /create-follow-up-plans:' }) -join ''
Assert ($cPostSweepClean.Code -eq 0 -and $cPostSweepClean.Text -notmatch '/external-diagnose-bug' -and $fuPostSweep -match 'Step 8 Leftovers \(auto-pull-in halted\)' -and $fuPostSweep -notmatch 'plus diagnosis deferrals') 'clean close after sweep round preserves auto-pull-in halted'
# Two keys hitting 3 in a row in the same closed round count as one trigger (#1, not #2).
$repo2 = New-Case 'diagmulti' @{ 'AGENTS.md' = "# Rules`n`nOne.`n" }
$base2 = (git -C $repo2 rev-parse HEAD).Trim()
Write-Text "$repo2/AGENTS.md" "# Rules`n`nOne, edited.`n"
for ($i = 1; $i -le 3; $i++) {
	$s2 = Start-Round $repo2 $base2 2
	$cMulti = Close-Round $repo2 $s2.Sha (Set-Result $s2.Template @{ '/coherence-review' = 'High'; '/progressive-disclosure-review' = 'High' })
}
Assert ($cMulti.Code -eq 0 -and $cMulti.Text -match '/coherence-review \(3 in a row\)' -and $cMulti.Text -match '/progressive-disclosure-review \(3 in a row\)' -and $cMulti.Text -match '; diagnosis trigger #1 \(assess deferrals\)' -and $cMulti.Text -notmatch 'diagnosis trigger #2') 'two keys hitting 3 in a row in the same round count as one trigger (#1)'

'## three consecutive Critical or High closes from three different keys'
$repo = New-Case 'diagkeys' @{ 'a.cpp' = "// Adds.`nint Add(int a, int b) { return a + b; }`n"; 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/a.cpp" "// Adds.`nint Add(int a, int b) { return a + b + 0; }`n"
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$closes = @()
$s = Start-Round $repo $base 2
$closes += Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/repo-code-review' = 'High' })
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited again.`n"
$s = Start-Round $repo $base 2
$closes += Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/coherence-review' = 'High' })
$s = Start-Round $repo $base 2
$closes += Close-Round $repo $s.Sha ((Set-Result $s.Template @{}) + ',/adversarial-review=High')
"closes: $(@($closes | ForEach-Object { "$($_.Code) $(($_.Text -split "`n")[0])" }) -join ' | ')"
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $base, '-Tier', '2')
Assert (@($closes | Where-Object { $_.Code -eq 0 -and $_.Text -match 'closed: repeat' }).Count -eq 3) 'control: each of the three rounds closes repeat'
Assert (@($closes | Where-Object { $_.Text -match '/external-diagnose-bug' }).Count -eq 0 -and $r.Code -eq 0 -and $r.Text -notmatch '/external-diagnose-bug') 'no close and no default run after them prints a diagnosis row'

'## ADV008 uppercase baseline'
$repo = New-Case 'adv008' @{ 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$s = Start-Round $repo $base.ToUpperInvariant() 2
"start exit $($s.Code)"
Assert ($s.Code -eq 0 -and (Get-Chain $repo)) 'a round started with an uppercase -Baseline reads'
Assert ((git -C $repo log -1 --format=%B (Get-RefTip $repo) | Out-String) -cmatch "(?m)^Baseline: $base") 'its message records the lowercase resolved baseline'

'## COH01 a pending code retest is not replaced by a words round'
$repo = New-Case 'coh01' @{ 'a.cpp' = "// Adds.`nint Add(int a, int b) { return a + b; }`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/a.cpp" "// Adds.`nint Add(int a, int b) { return a + b + 0; }`n"
$s = Start-Round $repo $base 2
"round 1 owes $(Get-Owed $s.Text)"
[void] (Close-Round $repo $s.Sha (($s.Template) -replace '/repo-code-review=<severity>', '/repo-code-review=High' -replace '<severity>', 'none'))
$s2 = Start-Round $repo $base 2
"round 2 owes $(Get-Owed $s2.Text)"
Assert ($s2.Text -match 'fresh reviewer /repo-code-review' -and $s2.Text -notmatch 'mechanic /comment-review') 'after a High code close and no edit, round 2 retests /repo-code-review and withholds /comment-review'

'## COH05 an added /adversarial-review High is retested'
$repo = New-Case 'coh05' @{ 'doc.md' = "# Doc`n`nOne.`n`nTwo.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n`nTwo.`n"
$s = Start-Round $repo $base 2
[void] (Close-Round $repo $s.Sha '/coherence-review=none,/adversarial-review=High')
$s2 = Start-Round $repo $base 2
"no-edit round owes $(Get-Owed $s2.Text)"
Assert ($s2.Text -match 'reviewer /adversarial-review') 'no edit: the repeat round prints /adversarial-review'
[void] (Close-Round $repo $s2.Sha ($s2.Template -replace '/adversarial-review=<severity>', '/adversarial-review=High' -replace '<severity>', 'none'))
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n`nTwo, edited.`n"
$s3 = Start-Round $repo $base 2
"edited round owes $(Get-Owed $s3.Text)"
Assert ($s3.Text -match 'reviewer /adversarial-review') 'with a doc edit: the next round prints /adversarial-review'

'## ADV004/COH02 a line splice in changed comment text keeps the code review'
$repo = New-Case 'adv004' @{ 'a.cpp' = "/* note`ntail */`nint Add(int a, int b) { return a + b; }`n// plain`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/a.cpp" "/* note`ntail */`nint Add(int a, int b) { return a + b + 0; }`n// plain`n"
$s = Start-Round $repo $base 2
[void] (Close-Round $repo $s.Sha ($s.Template -replace '<severity>', 'none'))
$since = $s.Sha
$probe = { param([string] $Text)
	Write-Text "$repo/a.cpp" $Text
	$v = pwsh -NoProfile -NonInteractive -Command "Import-Module $(ConvertTo-Literal $inventoryModule); (Get-SessionChangeInventory -RepositoryRoot $(ConvertTo-Literal $repo) -Baseline $base -Since $since -IncludeUntracked).triggers.repoCodeReview"
	return "$v".Trim()
}
$plain = & $probe "/* note`ntail */`nint Add(int a, int b) { return a + b + 0; }`n// plain, edited`n"
$splice = & $probe "/* note *\`n/ int Leak = 1; /* tail */`nint Add(int a, int b) { return a + b + 0; }`n// plain`n"
$lineSplice = & $probe "/* note`ntail */`nint Add(int a, int b) { return a + b + 0; }`n// plain \`n"
"repoCodeReview: plain=$plain splice=$splice lineSplice=$lineSplice"
Assert ($plain -eq 'False') 'control: a plain comment edit is comment-text-only'
Assert ($splice -eq 'True') 'a block comment edit holding *\<LF>/ owes /repo-code-review'
Assert ($lineSplice -eq 'True') 'a line comment edit ending in a backslash owes /repo-code-review'

'## ADV003 a malformed close does not read'
$repo = New-Case 'adv003' @{ 'doc.md' = "# Doc`n`nOne.`n"; 'other.md' = "# Other`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$s = Start-Round $repo $base 2
$snapTree = (git -C $repo rev-parse "$($s.Sha)^{tree}").Trim()
$otherTree = (git -C $repo rev-parse "$base^{tree}").Trim()
$forge = { param([string] $Tree, [string] $Message)
	$file = Join-Path $ScratchRoot 'forged.txt'
	Write-Text $file $Message
	$commit = (git -C $repo commit-tree $Tree -p $s.Sha -F $file).Trim()
	git -C $repo update-ref refs/worktree/review-rounds $commit
	return Get-Chain $repo
}
$noResults = & $forge $snapTree "Review round 1 closed`n`nCloses: 1`nNext: done`n"
$wrongTree = & $forge $otherTree "Review round 1 closed`n`nCloses: 1`nResult: /coherence-review none`nNext: done`n"
$wrongNext = & $forge $snapTree "Review round 1 closed`n`nCloses: 1`nResult: /coherence-review High`nNext: done`n"
$foreign = & $forge $snapTree "Review round 1 closed`n`nCloses: 1`nResult: /coherence-review none`nResult: /repo-code-review none`nNext: done`n"
$valid = & $forge $snapTree "Review round 1 closed`n`nCloses: 1`nResult: /coherence-review none`nNext: done`n"
"readable: noResults=$noResults wrongTree=$wrongTree wrongNext=$wrongNext foreign=$foreign valid=$valid"
Assert ($noResults -eq $false -and $wrongTree -eq $false -and $wrongNext -eq $false -and $foreign -eq $false) 'a close with no owed result, another tree, a wrong Next, or a foreign key does not read'
Assert ($valid) 'control: the close -CloseRound would write reads'

'## ADV006 a symbolic review ref'
$repo = New-Case 'adv006' @{ 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
git -C $repo symbolic-ref refs/worktree/review-rounds refs/heads/main
$s = Start-Round $repo $base 2
"start exit $($s.Code): $($s.Text -split "`n" | Select-Object -Last 1)"
$mainTip = (git -C $repo rev-parse refs/heads/main).Trim()
git -C $repo symbolic-ref -q refs/worktree/review-rounds 2>$null | Out-Null
$stillSymbolic = $LASTEXITCODE -eq 0
"main $mainTip; ref symbolic after: $stillSymbolic"
Assert ($mainTip -eq $base) 'the session branch main is not moved'
Assert ($s.Code -eq 0 -and -not $stillSymbolic -and (Get-Chain $repo)) 'the round replaces the symbolic ref with a direct one that reads'
$repo = New-Case 'adv006read' @{ 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$s = Start-Round $repo $base 2
[void] (Close-Round $repo $s.Sha ($s.Template -replace '<severity>', 'none'))
$direct = Get-Chain $repo
git -C $repo update-ref refs/heads/chain (Get-RefTip $repo)
git -C $repo symbolic-ref refs/worktree/review-rounds refs/heads/chain
Assert ($direct -and (Get-Chain $repo) -eq $false) 'a symbolic ref naming a valid chain does not read'

'## ADV005/COH04 one observed tip serves planning and the compare-and-swap'
$repo = New-Case 'adv005' @{ 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$s = Start-Round $repo $base 2
[void] (Close-Round $repo $s.Sha ($s.Template -replace '<severity>', 'none'))
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited twice.`n"
# The -StartRound sequence with a concurrent round started between its chain read and its old-value read: the script's
# own read order, replayed in-process with the modules under test.
$repoLiteral = ConvertTo-Literal $repo
$emulate = @"
Import-Module $(ConvertTo-Literal $inventoryModule); Import-Module $(ConvertTo-Literal $roundsModule)
`$chain = Get-ReviewRoundState -RepositoryRoot $repoLiteral -ChainOnly
`$tree = New-ReviewRoundTree $repoLiteral
`$concurrent = New-ReviewRoundCommit $repoLiteral `$tree `$chain.Last.Close.Commit (Format-ReviewRoundSnapshotMessage 2 '$base' 'code' 'ordinary' 2 @('/coherence-review') `$null)
git -C $repoLiteral update-ref refs/worktree/review-rounds `$concurrent
`$old = if (`$chain.PSObject.Properties.Name -contains 'Tip') { `$chain.Tip } else { & (Get-Module ReviewRounds) { Get-ReviewRoundRefValue $repoLiteral } }
`$mine = New-ReviewRoundCommit $repoLiteral `$tree `$chain.Last.Close.Commit (Format-ReviewRoundSnapshotMessage 2 '$base' 'words' 'ordinary' 2 @('/coherence-review') `$null)
`$moved = Update-ReviewRoundRef $repoLiteral `$mine `$old
"cas=`$moved tipIsConcurrent=`$((git -C $repoLiteral rev-parse refs/worktree/review-rounds).Trim() -eq `$concurrent)"
"@
$out = pwsh -NoProfile -NonInteractive -Command $emulate
"$out"
Assert ("$out" -match 'cas=False tipIsConcurrent=True') 'the compare-and-swap fails and the concurrent open round stays'
# The script itself: a post-index-change hook advances the ref while -StartRound builds its tree.
$repo = New-Case 'adv005hook' @{ 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
New-Item -ItemType Directory -Force "$repo/Temp/hooks" | Out-Null
Write-Text "$repo/Temp/hooks/post-index-change" "#!/bin/sh`nif [ ! -e Temp/hook-ran ]; then touch Temp/hook-ran; git update-ref refs/worktree/review-rounds HEAD; fi`n"
git -C $repo config core.hooksPath Temp/hooks
$s = Start-Round $repo $base 2
git -C $repo config --unset core.hooksPath
"start exit $($s.Code): $($s.Text)"
Assert ((Test-Path -LiteralPath "$repo/Temp/hook-ran") -and $s.Code -eq 2 -and (Get-RefTip $repo) -eq $base) 'a ref moved during the freeze fails -StartRound and keeps the other writer''s value'

'## ADV013: a sweep round reads only in its one form'
$repo = New-Case 'adv013' @{ 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
$tree = (git -C $repo rev-parse "$base^{tree}").Trim()
$forge = { param([string] $Kind, [string] $Close)
	$file = Join-Path $ScratchRoot 'forged.txt'
	Write-Text $file "Review round 1`n`nRound: 1`nBaseline: $base`nPhase: sweep`nKind: $Kind`n"
	$commit = (git -C $repo commit-tree $tree -p $base -F $file).Trim()
	if ($Close) {
		Write-Text $file $Close
		$commit = (git -C $repo commit-tree $tree -p $commit -F $file).Trim()
	}
	git -C $repo update-ref refs/worktree/review-rounds $commit
	return Get-Chain $repo
}
$checkKind = & $forge 'check' "Review round 1 closed`n`nCloses: 1`nNext: done`n"
$withResult = & $forge 'ordinary' "Review round 1 closed`n`nCloses: 1`nResult: /adversarial-review none`nNext: done`n"
$open = & $forge 'ordinary' ''
$valid = & $forge 'ordinary' "Review round 1 closed`n`nCloses: 1`nNext: done`n"
"readable: checkKind=$checkKind withResult=$withResult open=$open valid=$valid"
Assert ($checkKind -eq $false -and $withResult -eq $false -and $open -eq $false) 'a check-kind, result-carrying, or open sweep round does not read'
Assert ($valid) 'control: the sweep round Invoke-Sweep.ps1 writes reads'

'# Owed retests later routing must not displace'

'## COH201/ADV011 Tier 2: a document-only fix after a High code close'
$repo = New-Case 'coh201t2' @{ 'a.cpp' = "// Adds.`nint Add(int a, int b) { return a + b; }`n"; 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/a.cpp" "// Adds.`nint Add(int a, int b) { return a + b + 0; }`n"
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$s = Start-Round $repo $base 2
"round 1 owes $(Get-Owed $s.Text)"
"close 1: $((Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/repo-code-review' = 'High' })).Text)"
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited again.`n"
$s2 = Start-Round $repo $base 2
"round 2 owes $(Get-Owed $s2.Text)"
Assert ((Get-Owed $s2.Text) -match '/repo-code-review') 'round 2 retests /repo-code-review'
"close 2: $((Close-Round $repo $s2.Sha ($s2.Template -replace '<severity>', 'none')).Text)"
$s3 = Start-Round $repo $base 2
"round 3 owes $(Get-Owed $s3.Text); $(($s3.Text -split "`n" | Select-Object -Last 1))"

'## COH201 Tier 1: a document-only fix after a High code close keeps the owed /comment-review'
$repo = New-Case 'coh201t1' @{ 'a.cpp' = "// Adds.`nint Add(int a, int b) { return a + b; }`n"; 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/a.cpp" "// Adds.`nint Add(int a, int b) { return a + b + 0; }`n"
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$s = Start-Round $repo $base 1 @('-Landing')
"round 1 owes $(Get-Owed $s.Text)"
[void] (Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/repo-code-review' = 'High' }))
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited again.`n"
$s2 = Start-Round $repo $base 1 @('-Landing')
"round 2 owes $(Get-Owed $s2.Text); phase line: $((git -C $repo log -1 --format=%B $s2.Sha | Select-String '^Phase:') -join '')"
[void] (Close-Round $repo $s2.Sha ($s2.Template -replace '<severity>', 'none'))
$s3 = Start-Round $repo $base 1 @('-Landing')
$printed = "$(Get-Owed $s.Text),$(Get-Owed $s2.Text),$(Get-Owed $s3.Text)"
"round 3 owes $(Get-Owed $s3.Text); $(($s3.Text -split "`n" | Select-Object -Last 1))"
Assert ((Get-Owed $s2.Text) -match '/repo-code-review') 'round 2 retests /repo-code-review'
Assert ($printed -match '/comment-review') '/comment-review is printed by some round before the loop is done'

'## ADV014 an added High /adversarial-review is retested with its scope'
$repo = New-Case 'adv014' @{ 'a.cpp' = "// Adds.`nint Add(int a, int b) { return a + b; }`n"; 'doc.md' = "# Doc`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/a.cpp" "// Adds.`nint Add(int a, int b) { return a + b + 0; }`n"
$s = Start-Round $repo $base 2
"round 1 owes $(Get-Owed $s.Text)"
[void] (Close-Round $repo $s.Sha (($s.Template -replace '<severity>', 'none') + ',/adversarial-review=High'))
Write-Text "$repo/doc.md" "# Doc`n`nOne, edited.`n"
$s2 = Start-Round $repo $base 2
$adv = @(Get-ReviewRows $s2.Text | Where-Object { $_ -match '/adversarial-review' }) -join ''
"round 2 owes $(Get-Owed $s2.Text)"
"round 2 adversarial row: $adv"
Assert ($adv -match 'a\.cpp|every changed artifact type') 'the /adversarial-review retest covers a.cpp, where its finding arose (whole files naming it, or the first-pass scope)'

'## a High words close followed by a code-only fix'
$repo = New-Case 'wordshigh' @{ 'a.cpp' = "// Adds.`nint Add(int a, int b) { return a + b; }`n"; 'AGENTS.md' = "# Rules`n`nOne.`n" }
$base = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/AGENTS.md" "# Rules`n`nOne, edited.`n"
$s = Start-Round $repo $base 2
"round 1 owes $(Get-Owed $s.Text)"
[void] (Close-Round $repo $s.Sha (Set-Result $s.Template @{ '/progressive-disclosure-review' = 'High' }))
Write-Text "$repo/a.cpp" "// Adds.`nint Add(int a, int b) { return a + b + 0; }`n"
$printed = ''
for ($i = 2; $i -le 5; $i++) {
	$si = Start-Round $repo $base 2
	if ($null -eq $si.Sha) { "round ${i}: $(($si.Text -split "`n" | Select-Object -Last 1))"; break }
	"round $i owes $(Get-Owed $si.Text)"
	$printed += ",$(Get-Owed $si.Text)"
	[void] (Close-Round $repo $si.Sha ($si.Template -replace '<severity>', 'none'))
}
Assert ($printed -match '/progressive-disclosure-review') 'the High /progressive-disclosure-review is retested before the loop is done'
