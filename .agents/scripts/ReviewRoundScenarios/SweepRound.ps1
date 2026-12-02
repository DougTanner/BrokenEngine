# Sweep rounds: Invoke-Sweep.ps1 -ReviewRound in a scratch repository holding a copy of the worktree's .agents/scripts
# and .agents/skills/sweep (plus the skill scripts the static checks compose), its landing verdicts, its recovered
# freeze after a rebase over a primary edit, and its refusals. The session branch is a claude/ branch whose worktree
# config names main as its target, so a recovered freeze resolves the primary tip in this one checkout.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')
$repo = Join-Path $ScratchRoot 'sweep'
New-ScratchRepo $repo
Write-Text "$repo/.gitignore" "Temp/`n"
Write-Text "$repo/doc.md" "# Doc`n`nOne paragraph.`n`nA.`n`nB.`n`nC.`n`nD.`n`nTwo paragraph.`n"
Write-Text "$repo/other.md" "# Other`n`nUnswept.`n"
New-Item -ItemType Directory -Force "$repo/.agents/skills" | Out-Null
Copy-Item -Recurse -LiteralPath (Join-Path $script:Wt '.agents/scripts') -Destination "$repo/.agents/scripts"
foreach ($skill in @('sweep', 'external-skill-creator/scripts', 'update-vcxproj/scripts')) {
	New-Item -ItemType Directory -Force (Split-Path "$repo/.agents/skills/$skill") | Out-Null
	Copy-Item -Recurse -LiteralPath (Join-Path $script:Wt ".agents/skills/$skill") -Destination "$repo/.agents/skills/$skill"
}
New-Item -ItemType Directory -Force "$repo/Documents/Investigations/ChangeWorkflow" | Out-Null
Write-Text "$repo/Documents/Investigations/ChangeWorkflow/Sweep.md" "# Sweep`n`n## Sweep`n`n- Type: ``document```n- Targets: ``doc.md```n"
git -C $repo add -A
git -C $repo commit -q -m baseline
$main = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/doc.md" "# Doc`n`nOne paragraph, swept.`n`nA.`n`nB.`n`nC.`n`nD.`n`nTwo paragraph.`n"
$spec = 'Documents/Investigations/ChangeWorkflow/Sweep.md'
$session = "claude/$([guid]::NewGuid())"
$script:Steps = Join-Path $repo '.agents/scripts/Get-ChangeWorkflowSteps.ps1'
$log = Join-Path $ScratchRoot 'sweep.txt'
function Invoke-SweepRound([string[]] $Mode = @('-ReviewRound')) {
	$p = Start-Process pwsh -WorkingDirectory $repo -Wait -PassThru -NoNewWindow -RedirectStandardOutput $log -RedirectStandardError "$log.err" -ArgumentList (@('-NoProfile', '-NonInteractive', '-File', '.agents/skills/sweep/scripts/Invoke-Sweep.ps1', '-Spec', $spec) + $Mode)
	"sweep $($Mode -join ' ') exit $($p.ExitCode): $((Get-Content -Raw -LiteralPath $log)) $((Get-Content -Raw -LiteralPath "$log.err"))" | Out-Host
	return $p.ExitCode
}
# The -Landing inventory of the copied scripts.
function Invoke-SweepLanding([string] $Base = $main) {
	$json = Join-Path $ScratchRoot 'landing.json'
	# A run that writes no result must not be read as the previous call's result.
	if (Test-Path -LiteralPath $json) { Remove-Item -LiteralPath $json }
	& pwsh -NoProfile -NonInteractive -File (Join-Path $repo '.agents/scripts/Get-SessionChangeInventory.ps1') -RepositoryRoot $repo -Baseline $Base -Head $session -Landing -OutputPath $json 2>&1 | Out-Null
	$result = Get-Content -Raw -LiteralPath $json | ConvertFrom-Json
	"landing: status=$($result.status) code=$($result.code) message=$($result.message)" | Out-Host
	return $result
}

$code = Invoke-SweepRound
Assert ($code -ne 0 -and (Get-Content -Raw -LiteralPath "$log.err") -match 'no -Batch run has written Temp/Sweep/Baseline\.txt' -and $null -eq (Get-RefTip $repo)) 'no Temp/Sweep: exits non-zero and writes no ref'
git -C $repo switch -q -c $session
git -C $repo config extensions.worktreeConfig true
git -C $repo config --worktree brokenengine.session.targetBranch main
git -C $repo commit -q -am swept
$j = Invoke-SweepLanding
Assert ($j.code -eq 'inventory.review-round-missing') 'the bare committed edit: missing'
git -C $repo reset -q HEAD~1
New-Item -ItemType Directory -Force "$repo/Temp/Sweep" | Out-Null
Write-Text "$repo/Temp/Sweep/Baseline.txt" "$main`n$spec`n"
Write-Text "$repo/Temp/Sweep/Status.txt" "RUNNING close $(Get-Date -Format s)`n"
$code = Invoke-SweepRound
Assert ($code -ne 0 -and (Get-Content -Raw -LiteralPath "$log.err") -match 'does not read CLOSE-DONE' -and $null -eq (Get-RefTip $repo)) 'Status RUNNING close: exits non-zero and writes no ref'
Write-Text "$repo/Temp/Sweep/Status.txt" "CLOSE-DONE units=1 applied=1 deferred=0 ordering=0 cpp=no builds=none profile=no ledger=Documents/Investigations/ChangeWorkflow/SweepDeferredFixes.md`n"
git -C $repo commit -q -am swept
$code = Invoke-SweepRound
Assert ($code -ne 0 -and (Get-Content -Raw -LiteralPath "$log.err") -match 'belongs to commit' -and $null -eq (Get-RefTip $repo)) 'control: with no sweep round, -ReviewRound refuses a HEAD that descends from the sweep baseline and writes no ref'
git -C $repo reset -q HEAD~1
$code = Invoke-SweepRound
$tip = Get-RefTip $repo
$tipMsg = (git -C $repo log -1 --format=%B $tip | Out-String)
$parentMsg = (git -C $repo log -1 --format=%B "$tip^" | Out-String)
"tip message:`n$tipMsg`nparent message:`n$parentMsg"
Assert ($code -eq 0 -and (Get-Content -Raw -LiteralPath $log) -match 'round 1 closed: done') 'CLOSE-DONE: exits 0 and prints round 1 closed: done'
Assert ($tipMsg -match '(?m)^Next: done' -and $tipMsg -notmatch '(?m)^Result:' -and $parentMsg -match '(?m)^Phase: sweep' -and $parentMsg -notmatch '(?m)^Owes:') 'tip Next: done, no Result; parent Phase: sweep, no Owes'
Assert ($parentMsg -match "(?m)^Baseline: $main\b") 'the first freeze records the sweep baseline as its Baseline'
git -C $repo commit -q -am swept
$j = Invoke-SweepLanding
Assert ($j.status -eq 'pass') 'committed sweep edit after its round: pass'
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $main, '-Tier', '2', '-SweepRound')
Show 'step script with -SweepRound' $r
Assert ($r.Code -ne 0 -and $r.Text -match 'parameter') 'the step script rejects -SweepRound at parameter binding'

'## a rebase over primary edits to another region of a swept file and to an unswept file, then a second sweep round'
git -C $repo switch -q main
Write-Text "$repo/doc.md" "# Doc`n`nOne paragraph.`n`nA.`n`nB.`n`nC.`n`nD.`n`nTwo paragraph, primary edit.`n"
$otherPrimary = "# Other`n`nUnswept, primary edit.`n"
Write-Text "$repo/other.md" $otherPrimary
git -C $repo commit -q -am primary
git -C $repo switch -q $session
git -C $repo rebase -q main
$newMain = (git -C $repo rev-parse main).Trim()
$rebased = Get-Content -Raw -LiteralPath "$repo/doc.md"
"rebased doc.md: $($rebased -replace "`n", ' | ')"
$j = Invoke-SweepLanding $newMain
Assert ($j.code -eq 'inventory.review-round-unfinished') 'VS014 red precondition: landing refuses the rebased candidate'
$tip = Get-RefTip $repo
$sessionTip = (git -C $repo rev-parse HEAD).Trim()
Write-Text "$repo/Temp/Sweep/Baseline.txt" "$sessionTip`n$spec`n"
$code = Invoke-SweepRound
Assert ($code -ne 0 -and (Get-Content -Raw -LiteralPath "$log.err") -match 'needs the sweep baseline to be an ancestor' -and (Get-RefTip $repo) -eq $tip) 'control: a recovered freeze refuses a sweep baseline on HEAD but not on its merge base with primary and moves no ref'
Write-Text "$repo/Temp/Sweep/Baseline.txt" "$main`n$spec`n"
Write-Text "$repo/doc.md" "$rebased`n[Missing](missing.md)`n"
git -C $repo commit -q --amend -a --no-edit
$code = Invoke-SweepRound
Assert ($code -ne 0 -and (Get-Content -Raw -LiteralPath "$log.err") -match 'the static checks exited' -and (Get-RefTip $repo) -eq $tip) 'a recovered freeze refuses a candidate that fails the static checks and moves no ref'
Write-Text "$repo/doc.md" $rebased
git -C $repo commit -q --amend -a --no-edit
$code = Invoke-SweepRound
Assert ($code -eq 0 -and (Get-Content -Raw -LiteralPath $log) -match 'round 2 closed: done') 'VS014: -ReviewRound freezes a second sweep round on the rebased branch'
$roundMsg = (git -C $repo log -1 --format=%B "$(Get-RefTip $repo)^" | Out-String)
"round 2 snapshot message:`n$roundMsg"
Assert ($roundMsg -match '(?m)^Phase: sweep' -and $roundMsg -match "(?m)^Baseline: $newMain\b") 'VS014: the second sweep round records the new main tip, not the sweep baseline'
$j = Invoke-SweepLanding $newMain
Assert ($j.status -eq 'pass') 'VS014: the landing inventory passes after the second sweep round'

'## primary reverts its unswept-file edit and the session restores those bytes: the second round does not credit them'
git -C $repo switch -q main
Write-Text "$repo/other.md" "# Other`n`nUnswept.`n"
git -C $repo commit -q -am revert
$revertedMain = (git -C $repo rev-parse main).Trim()
git -C $repo switch -q $session
git -C $repo rebase -q main
Write-Text "$repo/other.md" $otherPrimary
git -C $repo commit -q -am restore
$j = Invoke-SweepLanding $revertedMain
Assert ($j.code -eq 'inventory.review-round-unfinished' -and $j.message -match '/coherence-review') 'the restored primary edit leaves /coherence-review owed at landing'
$sinceJson = Join-Path $ScratchRoot 'since.json'
& pwsh -NoProfile -NonInteractive -File (Join-Path $repo '.agents/scripts/Get-SessionChangeInventory.ps1') -RepositoryRoot $repo -Baseline $revertedMain -Head $session -SinceLastRound -OutputPath $sinceJson 2>&1 | Out-Host
$sincePaths = @((Get-Content -Raw -LiteralPath $sinceJson | ConvertFrom-Json).entries | ForEach-Object { $_.path })
"entries since the last round: $($sincePaths -join ', ')"
Assert ($sincePaths -contains 'other.md') 'the inventory since the last round lists the file primary edited before the second round'
$code = Invoke-SweepRound @('-Model', 'none', '-Batch', 'doc.md')
Assert ($code -ne 0 -and (Get-Content -Raw -LiteralPath "$log.err") -match 'belongs to commit') 'control: -Batch still refuses a HEAD other than the sweep baseline'
[void] (Invoke-SweepRound @('-Model', 'none', '-Close'))
$status = Get-Content -Raw -LiteralPath "$repo/Temp/Sweep/Status.txt"
"Status.txt after -Close: $status"
Assert ($status -match '^CLOSE-FAILED Baseline .*belongs to commit') 'control: -Close still refuses a HEAD other than the sweep baseline'
git -C $repo switch -q --detach $main
Write-Text "$repo/Temp/Sweep/Status.txt" "CLOSE-DONE units=1 applied=1 deferred=0 ordering=0 cpp=no builds=none profile=no ledger=Documents/Investigations/ChangeWorkflow/SweepDeferredFixes.md`n"
Write-Text "$repo/Temp/Sweep/Baseline.txt" "$newMain`n$spec`n"
$code = Invoke-SweepRound
Assert ($code -ne 0 -and (Get-Content -Raw -LiteralPath "$log.err") -match 'belongs to commit') 'control: -ReviewRound refuses a HEAD that does not descend from the sweep baseline'
