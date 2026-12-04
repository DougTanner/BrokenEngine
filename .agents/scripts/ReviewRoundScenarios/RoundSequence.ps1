# A sequence of review rounds in one repository: round snapshots for a stage that does not land, then loop rules (a)
# and (b) with -Landing, each continuing in the repository the previous part left. RoundSequenceChecks.ps1 runs loop
# rules (c) to (e) and RoundSequenceLanding.ps1 the landing gate, each on a rebuilt first repository.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')

'# Round snapshots for a stage that does not land'
$first = New-FirstRepo
$repo = $first.Repo
$baseline = $first.Baseline
$head0 = (git -C $repo rev-parse HEAD).Trim()
$index0 = (git -C $repo ls-files -s --sparse | Out-String)
$status0 = (git -C $repo status --porcelain | Out-String)
"baseline $baseline"
"sparse ls-files -t: $((git -C $repo ls-files -t -- sparse/keep.txt) -join ' ')"

$common = @('-RepositoryRoot', $repo, '-Baseline', $baseline, '-Tier', '2')
$r = Invoke-Steps $common
Show 'default run 1' $r
Assert ($r.Code -eq 0 -and $r.Text -match '-StartRound' -and $r.Text -notmatch '; Head ') 'default run prints prepare rows and a -StartRound row and no review row'
Assert ($null -eq (Get-RefTip $repo)) 'ref stays absent after a default run'

$r = Invoke-Steps ($common + '-StartRound')
Show 'start round 1' $r
$sha = Get-RoundHead $r.Text
Assert ($null -ne $sha -and $sha -eq (Get-RefTip $repo)) 'review rows end Head <ref tip>'
Assert ($r.Text -match 'fresh reviewer /repo-code-review' -and $r.Text -match '/coherence-review coherence mode' -and $r.Text -notmatch 'mechanic /comment-review') 'round 1 prints /repo-code-review and /coherence-review and no /comment-review'
$tree = git -C $repo ls-tree -r $sha
$keepBlob = (git -C $repo rev-parse "${baseline}:sparse/keep.txt").Trim()
Assert ((@($tree) -join "`n") -match "$keepBlob\tsparse/keep.txt" -and (@($tree) -join "`n") -match "\tnew\.md") 'snapshot holds sparse/keep.txt at its baseline blob and new.md'
$msg = (git -C $repo log -1 --format=%B $sha | Out-String)
"snapshot message:"; $msg
Assert ($msg -match '(?m)^Owes: ' -and $msg -notmatch 'a\.cpp|doc\.md|new\.md|changed') 'message holds Owes lines and no scope text or file path'
Assert ((git -C $repo rev-parse HEAD).Trim() -eq $head0 -and (git -C $repo ls-files -s --sparse | Out-String) -eq $index0 -and (git -C $repo status --porcelain | Out-String) -eq $status0) 'HEAD, index, and status unchanged'
$first = @($r.Text -split "`n")
$r = Invoke-Steps $common
Show 'default rerun (open round)' $r
$rerun = @($r.Text -split "`n")
Assert ($first[0] -match '^Start each row once its after clause') '-StartRound output opens with the dispatch line'
Assert ($rerun[0] -match '^Start only a printed row that has no running worker and no handoff at the printed Head') 'an open-round default rerun opens with the open-round dispatch line'
Assert ((($first | Select-Object -Skip 1) -join "`n") -ceq (($rerun | Select-Object -Skip 1) -join "`n"))'every later line of the open-round rerun equals the -StartRound output'

$r = Invoke-Steps @('-RepositoryRoot', $repo, '-CloseRound', '-Head', $sha, '-Results', '/repo-code-review=none')
Show 'close missing coherence' $r
Assert ($r.Code -eq 2 -and $r.Text -match '/coherence-review') 'close missing a key exits 2 naming /coherence-review'
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-CloseRound', '-Head', $baseline, '-Results', '/repo-code-review=none,/coherence-review=none')
Show 'close with wrong head' $r
Assert ($r.Code -eq 2 -and $r.Text -match 'is not round 1''s snapshot') 'close with -Head at the baseline exits 2'
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-CloseRound', '-Head', $sha, '-Results', '/repo-code-review=none,/coherence-review=none')
Show 'close round 1' $r
$tip = Get-RefTip $repo
Assert ($r.Code -eq 0 -and $r.Text -match 'closed: done') 'close prints closed: done'
Assert ((git -C $repo rev-parse "$tip^").Trim() -eq $sha -and (git -C $repo rev-parse "$tip^{tree}").Trim() -eq (git -C $repo rev-parse "$sha^{tree}").Trim()) 'close parent is the snapshot with the same tree'
$cmsg = (git -C $repo log -1 --format=%B $tip | Out-String)
"close message:"; $cmsg
Assert ($cmsg -match '(?m)^Result: /repo-code-review none' -and $cmsg -match '(?m)^Next: done') 'close holds Result lines and Next: done'
git -C $repo cat-file -e $sha
Assert ($LASTEXITCODE -eq 0) 'snapshot object exists'

$r = Invoke-Steps $common
Show 'default run after round 1' $r
Assert ($r.Text -match '/update-claude-docs' -and $r.Text -match '-StartRound' -and $r.Text -notmatch 'new\.md') 'next default run prints /update-claude-docs and -StartRound and no row for new.md'
$prepareLine = @($r.Text -split "`n")[0]
Assert ($prepareLine -match '^Start a printed row that has no running worker once its after clause' -and
	$prepareLine -match 'passing worker handoff or main-run Invoke-StaticChecks\.ps1 result returned since the session baseline' -and
	$prepareLine -notmatch 'since the last round closed' -and
	$prepareLine -match "satisfies the row's scope conditions" -and
	$prepareLine -match 'Always run a printed -StartRound once its after clause, if any, is satisfied\.') 'the default run after round 1 opens with the session-baseline passing-result prepare dispatch line requiring -StartRound'
$r = Invoke-Steps ($common + '-StartRound')
Show 'start round 2' $r
$sha2 = Get-RoundHead $r.Text
Assert ($r.Text -match 'mechanic /comment-review' -and (git -C $repo log -1 --format=%B $sha2 | Out-String) -match 'Phase: words') 'round 2 is a words round with /comment-review'
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-CloseRound', '-Head', $sha2, '-Results', '/comment-review=none')
Show 'close round 2' $r
$doneStaticChecksRow = '- main Invoke-StaticChecks.ps1: -IncludeUntracked; skipped when a passing Invoke-StaticChecks.ps1 -IncludeUntracked run at the current -Baseline and each private project baseline already covers the current working tree (no tracked or untracked file changed since, including in any private project clone); after /compile'
$r = Invoke-Steps ($common + '-Landing')
Show 'default run -Landing after round 2' $r
Assert ($r.Text -match 'Review rounds: done at round 2' -and (@($r.Text -split "`n") -ccontains $doneStaticChecksRow)) 'with -Landing: done at round 2 with skip-when-covered Invoke-StaticChecks.ps1 row'
Assert (@($r.Text -split "`n")[0] -ceq $prepareLine) 'done output with -Landing opens with the prepare dispatch line'
$r = Invoke-Steps $common
Show 'default run without -Landing after round 2' $r
Assert ($r.Text -match '-StartRound' -and $r.Text -notmatch 'Review rounds: done') 'without -Landing: an acceptance round is owed'
$r = Invoke-Steps ($common + '-StartRound')
Show 'start round 3' $r
$sha3 = Get-RoundHead $r.Text
Assert ($r.Text -match '/verify-acceptance') 'round 3 prints /verify-acceptance'
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-CloseRound', '-Head', $sha3, '-Results', '/verify-acceptance=none')
Show 'close round 3' $r
$r = Invoke-Steps $common
Show 'default run after round 3' $r
Assert ($r.Text -match 'Review rounds: done at round 3' -and (@($r.Text -split "`n") -ccontains $doneStaticChecksRow)) 'done at round 3 with skip-when-covered Invoke-StaticChecks.ps1 row'
Assert (@($r.Text -split "`n")[0] -ceq $prepareLine) 'default done output opens with the prepare dispatch line'
$r = Invoke-Steps ($common + '-HarnessChecks' + '-Landing')
Show 'default run -HarnessChecks -Landing after round 3' $r
Assert ($r.Text -match 'Review rounds: done at round 3' -and $r.Text -match 'runner /agent-harness' -and $r.Text -match 'no later build has covered') 'done with -HarnessChecks prints /agent-harness and preserves compile scope timing'
Assert (@($r.Text -split "`n")[0] -ceq $prepareLine) 'done output with -HarnessChecks opens with the prepare dispatch line'
$runnerRow = @($r.Text -split "`n" | Where-Object { $_ -match '^- runner /agent-harness: ' }) -join ''
Assert ($r.Text -match 'Review rounds: done at round 3' -and $runnerRow -match 'a check marked before the first edit runs only its edited-tree part, taking its unedited-tree result from the brief' -and $runnerRow -match 'one observing only the unedited tree \(a pre-change red run or baseline run\) does not run again' -and $runnerRow -notmatch 'including those marked before the first edit' -and $runnerRow -match '; before /finalize-changes(; after [^;]*)?$') 'the done-output /agent-harness row with -Landing runs only a marked check''s edited-tree part and does not rerun an unedited-tree-only check'
"baseline=$baseline"

'# Loop rules with -Landing (the acceptance rounds are above)'
$common = @('-RepositoryRoot', $repo, '-Baseline', $baseline, '-Tier', '2', '-Landing')

'## (a)'
Edit-File 'a.cpp' '// Adds two values.' '// Adds two integer values.'
$s = Start-LoopRound 'comment-only a.cpp'
Assert ($s.Text -match 'mechanic /comment-review: changed C\+\+ and GLSL;' -and $s.Text -notmatch '/repo-code-review' -and (Get-Message $s.Sha) -match 'Phase: words') 'comment-only a.cpp edit: words round, /comment-review with the first-pass scope, no /repo-code-review'
[void] (Close-LoopRound $s.Sha (Get-Owes $s.Text)); Complete-Loop
Edit-File 'a.cpp' "#define FIRST 1`n#define SECOND 2" '#define FIRST 1 #define SECOND 2'
$s = Start-LoopRound 'joined #define lines'
Assert ($s.Text -match 'fresh reviewer /repo-code-review') 'joining the #define lines prints /repo-code-review'
[void] (Close-LoopRound $s.Sha (Get-Owes $s.Text)); Complete-Loop
Edit-File 'b.cpp' '// Subtracts.' '// Subtracts two values.'
$s = Start-LoopRound 'comment-only b.cpp, new to the rounds'
Assert ($s.Text -match 'fresh reviewer /repo-code-review') 'comment-only edit of b.cpp that no round froze prints /repo-code-review'
[void] (Close-LoopRound $s.Sha (Get-Owes $s.Text)); Complete-Loop
Edit-File 'b.cpp' '// Subtracts two values.' '// Subtracts.'
$s = Start-LoopRound 'b.cpp restored to baseline bytes'
Assert ($null -ne $s.Sha -and $s.Text -match '/comment-review: changed C\+\+ and GLSL;') 'restoring b.cpp to baseline bytes prints a /comment-review round with the first-pass scope'
[void] (Close-LoopRound $s.Sha (Get-Owes $s.Text)); Complete-Loop

'## (b)'
Edit-File 'doc.md' 'Second paragraph.' 'Second paragraph, edited.'
$s1 = Start-LoopRound 'doc.md edit'
$c = Close-LoopRound $s1.Sha '/coherence-review=High'
Assert ($c.Text -match 'closed: repeat') 'High closes repeat'
$s2 = Start-LoopRound 'retest with no edit'
$row1 = ($s1.Text -split "`n" | Where-Object { $_ -match '/coherence-review coherence mode' }) -replace '; Head .*$', ''
$row2 = ($s2.Text -split "`n" | Where-Object { $_ -match '/coherence-review coherence mode' }) -replace '; Head .*$', ''
"row1: $row1"; "row2: $row2"
Assert ($null -ne $s2.Sha -and $row1 -eq $row2) 'with no edit -StartRound prints the same /coherence-review row'
$c = Close-LoopRound $s2.Sha '/coherence-review=High'
Edit-File 'doc.md' 'Third paragraph.' 'Third paragraph, edited.'
$s3 = Start-LoopRound 'second doc.md edit'
$reviewLines = @($s3.Text -split "`n" | Where-Object { $_ -match '; Head ' })
Assert ($reviewLines.Count -eq 1 -and $reviewLines[0] -match '/coherence-review coherence mode: changed non-C\+\+ artifacts;') 'next round prints only /coherence-review with the first-pass scope'
$c = Close-LoopRound $s3.Sha '/coherence-review=High'
Assert ($c.Text -match '/external-diagnose-bug') 'third consecutive High prints the /external-diagnose-bug row'
$r = Invoke-Steps $common
Show 'default run after third High' $r
Assert ($r.Text -match '/external-diagnose-bug') 'a default run repeats the diagnosis row'
Complete-Loop
