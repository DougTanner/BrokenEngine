# The landing gate, the second repository, Coretide snapshots, and the split save. The landing gate starts on a rebuilt
# first repository holding RoundSequence.ps1's round snapshot edits, its loop done with -Landing, and the Coretide
# snapshot part continues in the repository the landing gate left; the second repository and split save parts start
# their own, and the last part returns to the first repository and its clone.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')

$first = New-FirstRepo
$repo = $first.Repo
$baseline = $first.Baseline
$common = @('-RepositoryRoot', $repo, '-Baseline', $baseline, '-Tier', '2', '-Landing')
Complete-Loop

'# The landing gate (the first repository''s loop is done with -Landing)'
git -C $repo switch -q -c session
git -C $repo add -A
git -C $repo commit -q -m session
$passing = (git -C $repo rev-parse HEAD).Trim()
$main = (git -C $repo rev-parse main).Trim()
$j = Invoke-Landing $repo $main
Assert ($j.status -eq 'pass') 'committed session after the loop: pass'

git -C $repo switch -q main
Write-Text "$repo/other.md" "# Other`n"
git -C $repo add other.md
git -C $repo commit -q -m other
$main = (git -C $repo rev-parse main).Trim()
git -C $repo switch -q session
git -C $repo rebase -q main
$passing = (git -C $repo rev-parse HEAD).Trim()
$j = Invoke-Landing $repo $main
Assert ($j.status -eq 'pass') 'rebase over an unrelated primary change: pass'

$text = [IO.File]::ReadAllText("$repo/doc.md")
Write-Text "$repo/doc.md" ($text + "`nLate paragraph.`n")
git -C $repo commit -q -am late
$j = Invoke-Landing $repo $main
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.review-round-unfinished') 'one more doc.md edit: an owed round'
git -C $repo reset -q --hard $passing
git -C $repo checkout -q $baseline -- doc.md
"doc.md vs baseline after restore: '$(git -C $repo diff --stat $baseline -- doc.md)'"
git -C $repo commit -q -am restore
$j = Invoke-Landing $repo $main
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.review-round-unfinished') 'doc.md restored to baseline bytes: an owed round'
git -C $repo reset -q --hard $passing

git -C $repo switch -q main
$text = [IO.File]::ReadAllText("$repo/doc.md")
Write-Text "$repo/doc.md" $text.Replace('# Doc', '# Document')
git -C $repo commit -q -am heading
$main = (git -C $repo rev-parse main).Trim()
git -C $repo switch -q session
git -C $repo rebase -q main
"rebase exit $LASTEXITCODE"
$j = Invoke-Landing $repo $main
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.review-round-unfinished') 'clean same-patch rebase over a primary edit to doc.md: an owed round'

$r = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $main, '-Tier', '2', '-Landing', '-StartRound')
Show 'start round without closing' $r
$j = Invoke-Landing $repo $main
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.review-round-unfinished') 'open round: unfinished'

git -C $repo update-ref refs/worktree/review-rounds HEAD
$j = Invoke-Landing $repo $main
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.review-round-missing') 'ref at HEAD: missing'
$r = Invoke-Steps @('-RepositoryRoot', $repo, '-Baseline', $main, '-Tier', '2', '-Landing')
Show 'default run with the ref at HEAD' $r
Assert ($r.Text -match 'main -StartRound' -and $r.Text -notmatch 'Review rounds:') 'a default run prints a first round -StartRound row'

'## second repository'
$repo2 = Join-Path $ScratchRoot 'repo2'
New-ScratchRepo $repo2
New-Item -ItemType Directory -Force "$repo2/Documents/Investigations/ChangeWorkflow" | Out-Null
Write-Text "$repo2/.gitignore" "Temp/`n"
Write-Text "$repo2/doc.md" "# Doc`n"
Write-Text "$repo2/Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md" "# Incidents`n"
git -C $repo2 add -A
git -C $repo2 commit -q -m baseline
$main2 = (git -C $repo2 rev-parse HEAD).Trim()
git -C $repo2 switch -q -c session
Write-Text "$repo2/doc.md" "# Doc edited`n"
git -C $repo2 commit -q -am doc
$j = Invoke-Landing $repo2 $main2
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.review-round-missing') 'no ref, doc.md edit: missing'
git -C $repo2 reset -q --hard $main2
Write-Text "$repo2/Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md" "# Incidents`n`n| row |`n"
git -C $repo2 commit -q -am incidents
$j = Invoke-Landing $repo2 $main2
Assert ($j.status -eq 'pass') 'no ref, WorkflowIncidents.md modification only: pass'
git -C $repo2 reset -q --hard $main2
New-Item -ItemType Directory -Force "$repo2/Documents/Plans/ChangeWorkflow" | Out-Null
Write-Text "$repo2/Documents/Plans/ChangeWorkflow/Saved.md" "# Saved`n"
git -C $repo2 add -A
git -C $repo2 commit -q -m saved
$j = Invoke-Landing $repo2 $main2 @('-SavePlanPaths', 'Documents/Plans/ChangeWorkflow/Saved.md')
Assert ($j.status -eq 'pass') 'no ref, new saved Plan with -SavePlanPaths: pass'
$j = Invoke-Landing $repo2 $main2
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.review-round-missing') 'control: the same saved Plan without -SavePlanPaths: missing'

'# Coretide snapshots (the first repository after the landing gate) and the split save'
$main = (git -C $repo rev-parse main).Trim()
function New-CoretideClone([string] $Bare, [string] $Engine) {
	git init -q --bare -b main $Bare
	$seed = "$Bare-seed"
	git clone -q $Bare $seed 2>$null
	git -C $seed config user.name scratch; git -C $seed config user.email scratch@example.invalid
	Write-Text "$seed/notes.md" "# Notes`n"
	git -C $seed add -A; git -C $seed commit -q -m seed; git -C $seed push -q origin main 2>$null
	git clone -q $Bare "$Engine/Projects/Coretide" 2>$null
	$clone = "$Engine/Projects/Coretide"
	git -C $clone config user.name scratch; git -C $clone config user.email scratch@example.invalid
	$top = [IO.Path]::GetFullPath((git -C $clone rev-parse --show-toplevel).Trim())
	if ($top -ne [IO.Path]::GetFullPath($clone)) { throw "clone toplevel mismatch $top" }
	return $clone
}

$clone = New-CoretideClone (Join-Path $ScratchRoot 'coretide.git') $repo
Write-Text "$clone/notes.md" "# Notes`n`nEdited in the session.`n"
$cHead = (git -C $clone rev-parse HEAD).Trim(); $cIndex = (git -C $clone ls-files -s | Out-String); $cStatus = (git -C $clone status --porcelain | Out-String)
$common = @('-RepositoryRoot', $repo, '-Baseline', $main, '-Tier', '2', '-Landing')
$r = Invoke-Steps ($common + '-StartRound')
Show 'start round with a Coretide clone' $r
$sha = Get-RoundHead $r.Text
$cTip = Get-RefTip $clone
$msg = (git -C $repo log -1 --format=%B $sha | Out-String)
Assert ($null -ne $cTip -and $msg -match "(?m)^Private-Project: Coretide $cTip [0-9a-f]{40}\r?$" -and $r.Text -match "Coretide head $cTip") 'engine message and rows name the clone ref tip in Private-Project'
Assert ((git -C $clone rev-parse HEAD).Trim() -eq $cHead -and (git -C $clone ls-files -s | Out-String) -eq $cIndex -and (git -C $clone status --porcelain | Out-String) -eq $cStatus) 'clone HEAD, index, and status unchanged'
$inv = pwsh -NoProfile -NonInteractive -Command "Import-Module $(ConvertTo-Literal $inventoryModule); (Get-SessionChangeInventory -RepositoryRoot $(ConvertTo-Literal $repo) -Baseline $main -Head $sha).privateProjects.Coretide.headSha"
Assert ("$inv".Trim() -eq $cTip) "inventory -Head <engine snapshot> reports privateProjects.Coretide.headSha $inv"
Assert ((git -C $repo log --format=%B refs/worktree/review-rounds | Out-String) -notmatch 'Projects/Coretide|notes\.md') 'engine chain messages name no Coretide path'
$owes = ([regex]::Match($r.Text, "-Results '([^']*)'").Groups[1].Value) -replace '<severity>', 'none'
$c = Invoke-Steps @('-RepositoryRoot', $repo, '-CloseRound', '-Head', $sha, '-Results', $owes)
Show 'close' $c
for ($i = 0; $i -lt 4; $i++) {
	$r = Invoke-Steps ($common + '-StartRound')
	$s = Get-RoundHead $r.Text
	if ($null -eq $s) { break }
	Show 'drain' $r
	[void] (Invoke-Steps @('-RepositoryRoot', $repo, '-CloseRound', '-Head', $s, '-Results', (([regex]::Match($r.Text, "-Results '([^']*)'").Groups[1].Value) -replace '<severity>', 'none')))
}
Show 'loop state' (Invoke-Steps $common)
git -C $clone commit -q -am 'session notes'
$j = $closedLanding = Invoke-Landing $repo $main
Assert ($j.status -eq 'pass') 'clone commit of the reviewed bytes: pass'
git -C $clone reset -q --hard HEAD~1
Write-Text "$clone/notes.md" "# Notes`n`nDifferent bytes.`n"
git -C $clone commit -q -am 'different notes'
$j = Invoke-Landing $repo $main
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.review-round-unfinished') 'clone commit of different bytes: an owed round'

'## a landing candidate whose message carries the last round snapshot''s Private-Project line'
$pre = (git -C $repo rev-parse session).Trim()
$lines = @((Get-Message "$(Get-RefTip $repo)^1") -split "`r?`n" | Where-Object { $_ -match '^Private-Project: Coretide [0-9a-f]{40} [0-9a-f]{40}$' })
# The session commit's tree and parent under its message plus Lines.
function New-MarkedCommit([string[]] $Lines) { return (git -C $repo commit-tree "$pre^{tree}" -p "$pre^" -m (Get-Message $pre).TrimEnd() -m ($Lines -join "`n")).Trim() }
$marked = New-MarkedCommit $lines
$malformed = New-MarkedCommit @('Private-Project: Coretide malformed')
$cloneHead = (git -C $clone rev-parse HEAD).Trim()
# One child process per checked-out session commit: each Arguments entry's refusal code, or none.
$codes = {
	param([string[]] $Arguments)
	$body = @($Arguments | ForEach-Object { "`$r = Test-ReviewRoundCoverage -RepositoryRoot $(ConvertTo-Literal $repo) $_; if (`$null -eq `$r) { 'none' } else { `$r.Code }" }) -join '; '
	pwsh -NoProfile -NonInteractive -Command "Import-Module $(ConvertTo-Literal $inventoryModule); $body"
}
git -C $repo reset -q --hard $marked
$a = @(& $codes @("-EngineBase $main -EngineCandidate $marked -PrivateProjectCandidate 'Coretide=$cloneHead'", "-EngineBase $main -EngineCandidate $pre -PrivateProjectCandidate 'Coretide=$cloneHead'", "-EngineBase $main -EngineCandidate $marked", "-EngineBase $main -EngineCandidate $malformed -PrivateProjectCandidate 'Coretide=$cloneHead'"))
Assert ($a.Count -eq 4 -and $a[0] -ceq 'inventory.round-evaluation-failed') "Private-Project line, private candidate supplied: $($a[0])"
Assert ($a[1] -ceq 'inventory.review-round-unfinished') "control: the unmarked candidate while the marked commit is checked out: $($a[1])"
Assert ($a[2] -ceq 'inventory.round-evaluation-failed') "Private-Project line, engine side alone: $($a[2])"
Assert ($a[3] -ceq 'inventory.round-evaluation-failed') "malformed Private-Project line, private candidate supplied: $($a[3])"
$a = @(& $codes @("-PrivateProjectCandidate 'Coretide=$cloneHead'"))
Assert ($a.Count -eq 1 -and $a[0] -ceq 'inventory.round-evaluation-failed') "Private-Project line, private side alone: $($a[0])"
$j = Invoke-Landing $repo $main
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.round-evaluation-failed') 'Private-Project line, -Landing inventory: round evaluation failed'
git -C $repo reset -q --hard $pre

'## split save'
$repo3 = Join-Path $ScratchRoot 'repo3'
New-ScratchRepo $repo3
Write-Text "$repo3/.gitignore" "Temp/`nProjects/Coretide/`n"
Write-Text "$repo3/doc.md" "# Doc`n"
git -C $repo3 add -A; git -C $repo3 commit -q -m baseline
$main3 = (git -C $repo3 rev-parse HEAD).Trim()
$clone3 = New-CoretideClone (Join-Path $ScratchRoot 'coretide3.git') $repo3
git -C $repo3 switch -q -c session
foreach ($root in @($repo3, $clone3)) {
	New-Item -ItemType Directory -Force "$root/Documents/Plans/ChangeWorkflow" | Out-Null
	Write-Text "$root/Documents/Plans/ChangeWorkflow/Saved.md" "# Saved`n"
	git -C $root add -A; git -C $root commit -q -m saved
}
$session3 = (git -C $repo3 rev-parse session).Trim()
$cand3 = (git -C $clone3 rev-parse HEAD).Trim()
$bothExpr = "'Documents/Plans/ChangeWorkflow/Saved.md','Projects/Coretide/Documents/Plans/ChangeWorkflow/Saved.md'"
function Invoke-LandingCmd([string] $RepoPath, [string] $BaseSha, [string] $ExtraExpr) {
	$json = Join-Path $script:ScratchRoot 'landing.json'
	if (Test-Path -LiteralPath $json) { Remove-Item -LiteralPath $json }
	& pwsh -NoProfile -NonInteractive -Command "& $(ConvertTo-Literal $script:InventoryCli) -RepositoryRoot $(ConvertTo-Literal $RepoPath) -Baseline $BaseSha -Head session -Landing -OutputPath $(ConvertTo-Literal $json) $ExtraExpr" 2>&1 | Out-Null
	return (Get-Content -Raw -LiteralPath $json | ConvertFrom-Json)
}
$call = { param([string] $Arguments) pwsh -NoProfile -NonInteractive -Command "Import-Module $(ConvertTo-Literal $inventoryModule); `$r = Test-ReviewRoundCoverage -RepositoryRoot $(ConvertTo-Literal $repo3) $Arguments; if (`$null -eq `$r) { 'none' } else { `$r.Code }" }
$a = & $call "-EngineBase $main3 -EngineCandidate $session3 -PrivateProjectCandidate 'Coretide=$cand3' -SavePlanPaths $bothExpr"
Assert ("$a".Trim() -eq 'none') "both sides with both paths authorized: $a"
$a = & $call "-EngineBase $main3 -EngineCandidate $session3 -SavePlanPaths $bothExpr"
Assert ("$a".Trim() -eq 'none') "engine side alone with both paths authorized: $a"
$a = & $call "-EngineBase $main3 -EngineCandidate $session3 -SavePlanPaths 'Projects/Coretide/Documents/Plans/ChangeWorkflow/Saved.md'"
Assert ("$a".Trim() -eq 'inventory.review-round-missing') "engine side alone with only the Coretide path authorized: $a"
git -C $clone3 push -q origin HEAD:main 2>$null; git -C $clone3 fetch -q 2>$null
Assert ((git -C $clone3 rev-parse '@{upstream}').Trim() -ceq $cand3) 'Coretide upstream holds the landed commit'
$landedExpr = "-SavePlanPaths $bothExpr -LandedPrivateProjectCommit 'Coretide=$cand3'"
$j = Invoke-LandingCmd $repo3 $main3 $landedExpr
$rows = @($j.landing.reviewed | ForEach-Object { "$($_.status) $($_.path)" }) -join ', '
Assert ($j.status -eq 'pass' -and $rows -ceq 'A Documents/Plans/ChangeWorkflow/Saved.md, A Projects/Coretide/Documents/Plans/ChangeWorkflow/Saved.md') "landed Coretide side told its commit: pass with reviewed $rows"
$checks = @($j.landing.acceptanceSkeleton | ForEach-Object { $_.check }) -join ', '
Assert ($checks -ceq 'Executable Plan check') "landed Coretide side told its commit: skeleton $checks"
Write-Text "$repo3/doc.md" "# Doc edited`n"
git -C $repo3 commit -q -am doc
$j = Invoke-LandingCmd $repo3 $main3 $landedExpr
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.review-round-missing') 'landed Coretide side plus an engine doc.md edit: missing'
git -C $repo3 reset -q --hard $session3
$m = @(pwsh -NoProfile -NonInteractive -Command "Import-Module $(ConvertTo-Literal $inventoryModule); `$d = Get-SessionChangeInventory -RepositoryRoot $(ConvertTo-Literal $repo3) -Baseline $main3 -Head session -LandedPrivateProjectCommit 'Coretide=$cand3'; `$d.code; `$d.message")
Assert ($m[0] -ceq 'inventory.mode-conflict' -and $m[1] -ceq 'The -LandedPrivateProjectCommit option is valid only with -Landing.') "-LandedPrivateProjectCommit without -Landing: $($m -join ' ')"
Write-Text "$clone3/Documents/Plans/ChangeWorkflow/Saved.md" "# Saved edited`n"
git -C $clone3 commit -q -am 'saved edit'
$j = Invoke-LandingCmd $repo3 $main3 $landedExpr
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.landed-private-project-commit-invalid') 'clone advanced past the landed commit: invalid'
git -C $clone3 reset -q --hard "$cand3^"
$j = Invoke-LandingCmd $repo3 $main3 "-SavePlanPaths $bothExpr"
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.review-round-missing') 'clone reset to the parent of the landed commit, -LandedPrivateProjectCommit omitted: missing'
Write-Text "$clone3/notes.md" "# Notes`n`nLanded without the Plan.`n"
git -C $clone3 commit -q -am 'notes without the Plan'
git -C $clone3 push -q -f origin HEAD:main 2>$null; git -C $clone3 fetch -q 2>$null
Assert ((git -C $clone3 rev-parse '@{upstream}').Trim() -ceq (git -C $clone3 rev-parse HEAD).Trim()) 'Coretide upstream holds the landed commit without the Plan'
$j = Invoke-LandingCmd $repo3 $main3 "-SavePlanPaths $bothExpr -LandedPrivateProjectCommit 'Coretide=$((git -C $clone3 rev-parse HEAD).Trim())'"
Assert ($j.status -eq 'blocked' -and $j.code -eq 'inventory.review-round-missing') 'landed Coretide commit that never adds the authorized Plan: missing'

# Comma-in-filename single-element -SavePlanPaths must not split on commas (CR-20).
git -C $repo3 reset -q --hard $main3
New-Item -ItemType Directory -Force "$clone3/Documents/Features" | Out-Null
Write-Text "$clone3/Documents/Features/One,Two.md" "# Comma feature`n"
git -C $clone3 add -A; git -C $clone3 commit -q -m 'comma feature'
$commaPath = 'Projects/Coretide/Documents/Features/One,Two.md'
$j = Invoke-Landing $repo3 $main3 @('-SavePlanPaths', $commaPath)
Assert ($j.status -ceq 'pass') "single-element -SavePlanPaths with comma in filename passes without splitting ($($j.status) $($j.code))"

'## landed Coretide side after a closed round'
$landedCommit = $closedLanding.privateProjects.Coretide.headSha
git -C $clone reset -q --hard $landedCommit
git -C $clone push -q origin HEAD:main 2>$null; git -C $clone fetch -q 2>$null
Assert ((git -C $clone rev-parse '@{upstream}').Trim() -ceq $landedCommit) 'Coretide upstream holds the closed-round landed commit'
$j = Invoke-Landing $repo $main @('-LandedPrivateProjectCommit', "Coretide=$landedCommit")
$before = (@($closedLanding.landing.reviewed | ForEach-Object { "$($_.status) $($_.path)" }) -join ', ') + ' | ' + (@($closedLanding.landing.acceptanceSkeleton | ForEach-Object { $_.check }) -join ', ')
$after = (@($j.landing.reviewed | ForEach-Object { "$($_.status) $($_.path)" }) -join ', ') + ' | ' + (@($j.landing.acceptanceSkeleton | ForEach-Object { $_.check }) -join ', ')
Assert ($j.status -eq 'pass' -and $after -ceq $before -and $after -cmatch '(^|, )M Projects/Coretide/notes\.md(,| \|)') "recovery told the landed commit: pass with the reviewed rows and skeleton before landing: $after"
