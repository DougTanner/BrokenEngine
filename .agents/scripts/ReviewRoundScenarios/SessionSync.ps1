# The session sync before a review round: the step script's sync row and -StartRound refusals on a session branch that
# primary or the Coretide upstream moved past, Repair-SessionForkPoint.ps1 -Advance and its refusals, the review the
# next round owes a conflict resolution, and the plain repair mode's unchanged blocker. Each session is a linked
# worktree on a claude/<uuid> branch of a scratch primary repository; the repair runs with it as working directory.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')
$repairScript = Join-Path $script:Wt '.agents/scripts/Repair-SessionForkPoint.ps1'

# A primary repository Name holding Files at B0 and a session worktree on a session branch with its worktree config.
function New-SessionCase([string] $Name, [hashtable] $Files) {
	$primary = New-Case $Name $Files
	$b0 = (git -C $primary rev-parse HEAD).Trim()
	git -C $primary config --local extensions.worktreeConfig true
	$session = Join-Path $ScratchRoot "$Name-session"
	git -C $primary worktree add -q -b "claude/$([guid]::NewGuid())" $session $b0 2>$null
	git -C $session config --worktree brokenengine.session.targetBranch main
	git -C $session config --worktree brokenengine.session.baseline $b0
	return [pscustomobject] @{ Primary = $primary; Session = $session; B0 = $b0 }
}
# A commit on primary's main writing Files; returns the new tip.
function Add-PrimaryCommit([string] $Primary, [hashtable] $Files) {
	foreach ($path in $Files.Keys) { Write-Text (Join-Path $Primary $path) $Files[$path] }
	git -C $Primary add -A; git -C $Primary commit -q -m primary
	return (git -C $Primary rev-parse main).Trim()
}
# A Coretide clone at Session/Projects/Coretide of a bare repository seeded with Files; returns the clone and the seed.
function New-CoretideClone([string] $Session, [string] $Name, [hashtable] $Files) {
	$bare = Join-Path $ScratchRoot "$Name-coretide.git"
	git init -q --bare -b main $bare
	$seed = "$bare-seed"
	git clone -q $bare $seed 2>$null
	git -C $seed config user.name scratch; git -C $seed config user.email scratch@example.invalid
	foreach ($path in $Files.Keys) { Write-Text (Join-Path $seed $path) $Files[$path] }
	git -C $seed add -A; git -C $seed commit -q -m seed; git -C $seed push -q origin main 2>$null
	$clone = "$Session/Projects/Coretide"
	git clone -q $bare $clone 2>$null
	git -C $clone config user.name scratch; git -C $clone config user.email scratch@example.invalid
	return [pscustomobject] @{ Clone = $clone; Seed = $seed }
}
function Push-Upstream([string] $Seed, [hashtable] $Files) {
	foreach ($path in $Files.Keys) { Write-Text (Join-Path $Seed $path) $Files[$path] }
	git -C $Seed add -A; git -C $Seed commit -q -m upstream; git -C $Seed push -q origin main 2>$null
	return (git -C $Seed rev-parse HEAD).Trim()
}
function Invoke-Repair([string] $Directory, [string[]] $Arguments = @()) {
	$log = Join-Path $ScratchRoot "repair-$([guid]::NewGuid().ToString('N')).txt"
	$p = Start-Process pwsh -WorkingDirectory $Directory -Wait -PassThru -NoNewWindow -RedirectStandardOutput $log -RedirectStandardError "$log.err" `
		-ArgumentList (@('-NoProfile', '-NonInteractive', '-File', "`"$repairScript`"") + $Arguments)
	$text = "$(Get-Content -Raw -LiteralPath $log)".Trim()
	"repair $($Arguments -join ' ') exit $($p.ExitCode): $text" | Out-Host
	$json = $null
	try { $json = $text | ConvertFrom-Json } catch { $json = $null }
	return [pscustomobject] @{ Code = $p.ExitCode; Json = $json }
}
function Invoke-Gate([string] $Repo, [string] $Arguments) {
	$out = pwsh -NoProfile -NonInteractive -Command "Import-Module $(ConvertTo-Literal $script:InventoryModule); `$r = Test-ReviewRoundCoverage -RepositoryRoot $(ConvertTo-Literal $Repo) $Arguments; if (`$null -eq `$r) { 'none' } else { `"`$(`$r.Code) `$(`$r.Message)`" }" 2>&1
	return "$out".Trim()
}
# HEAD, the review-round ref, and the stash list of Repo.
function Get-RepoState([string] $Repo) { return "$((git -C $Repo rev-parse HEAD).Trim())|$(Get-RefTip $Repo)|$((git -C $Repo stash list --format=%H) -join ',')" }
function Get-Default([string] $Session, [string] $Baseline) { return Invoke-Steps @('-RepositoryRoot', $Session, '-Baseline', $Baseline, '-Tier', '2') }
function Test-SyncRow([object] $Run, [string] $Baseline) {
	return $Run.Code -eq 0 -and $Run.Text -match "Repair-SessionForkPoint\.ps1 -Advance -Baseline $Baseline " -and $Run.Text -notmatch '-StartRound' -and $Run.Text -notmatch 'Invoke-StaticChecks'
}
function Test-PrepareRows([object] $Run) { return $Run.Code -eq 0 -and $Run.Text -match 'Invoke-StaticChecks\.ps1' -and $Run.Text -match '-StartRound' -and $Run.Text -notmatch 'Repair-SessionForkPoint' }
function Get-ConfigBaseline([string] $Session) { return "$(git -C $Session config --worktree --get brokenengine.session.baseline)".Trim() }
function Clear-Unmerged([string] $Repo) {
	$unmerged = @(git -C $Repo diff --name-only --diff-filter=U)
	if ($unmerged.Count -ne 0) { git -C $Repo reset -q -- @unmerged }
}

$doc = "# Doc`n`nFirst paragraph.`n`nSecond paragraph.`n"
$sessionDoc = "# Doc`n`nFirst paragraph, session.`n`nSecond paragraph.`n"
$primaryDoc = "# Doc`n`nFirst paragraph, primary.`n`nSecond paragraph.`n"
$mergedDoc = "# Doc`n`nFirst paragraph, primary and session.`n`nSecond paragraph.`n"

'# Engine side'
foreach ($variant in @('merged', 'keep')) {
	"## a restore conflict on doc.md, $variant resolution"
	$c = New-SessionCase "engine-$variant" @{ 'doc.md' = $doc; 'other.md' = "# Other`n" }
	$s = $c.Session
	Write-Text "$s/doc.md" $sessionDoc
	Write-Text "$s/extra.md" "# Extra`n"
	$r1 = Start-Round $s $c.B0 2
	$m1 = Add-PrimaryCommit $c.Primary @{ 'doc.md' = $primaryDoc; 'other.md' = "# Other`n`nPrimary edit.`n" }
	if ($variant -eq 'merged') {
		$before = Get-RepoState $s
		$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
		Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.repair-refused' -and (Get-RepoState $s) -eq $before) '-Advance with a round open exits 2 and changes nothing'
	}
	[void] (Close-Round $s $r1.Sha ($r1.Template -replace '<severity>', 'none'))
	$d = Get-Default $s $c.B0
	Show 'default run, behind' $d
	Assert (Test-SyncRow $d $c.B0) "default run ($variant): prints the sync row alone"
	$before = Get-RepoState $s
	$r = Start-Round $s $c.B0 2
	Assert ($r.Code -eq 2 -and @($r.Text -split "`n").Count -eq 1 -and (Get-RepoState $s) -eq $before) "-StartRound ($variant): exits 2 with one stderr line while behind, ref unchanged"
	if ($variant -eq 'merged') {
		$a = Invoke-Repair $s @('-Advance', '-Baseline', $m1)
		Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.repair-refused' -and (Get-RepoState $s) -eq $before) '-Advance with a -Baseline other than the fork point exits 2 and changes nothing'
		$primaryBefore = Get-RepoState $c.Primary
		$a = Invoke-Repair $c.Primary @('-Advance', '-Baseline', $c.B0)
		Assert ($a.Code -eq 1 -and $a.Json.code -eq 'session.unresolved' -and (Get-RepoState $c.Primary) -eq $primaryBefore) '-Advance off a session branch exits 1 and changes nothing'
	}
	$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
	$docText = [IO.File]::ReadAllText("$s/doc.md")
	Assert ($a.Code -eq 2 -and $a.Json.rebased -eq $true -and $a.Json.baseline -eq $m1 -and (Get-ConfigBaseline $s) -eq $m1 -and $docText -match '<<<<<<<' -and (Test-Path -LiteralPath "$s/extra.md")) "-Advance ($variant): the restore conflict exits 2, rebased, the new tip recorded and reported, doc.md conflicted, extra.md restored"
	$tip = Get-RefTip $s
	$r = Start-Round $s $m1 2
	Assert ($r.Code -eq 2 -and @($r.Text -split "`n").Count -eq 1 -and $r.Text -match "doc\.md.*engine-$variant-session.*resolve each unmerged path and mark it resolved" -and (Get-RefTip $s) -eq $tip) "-StartRound ($variant) with doc.md unmerged exits 2 with one line naming the path, the worktree, and the action, ref unchanged"
	Write-Text "$s/doc.md" $(if ($variant -eq 'merged') { $mergedDoc } else { $sessionDoc })
	Clear-Unmerged $s
	$r = Start-Round $s $c.B0 2
	Assert ($r.Code -eq 2 -and $r.Text -match $m1) "-StartRound ($variant) with the old -Baseline exits 2 naming the new tip"
	$d = Get-Default $s $m1
	Assert (Test-PrepareRows $d) "default run ($variant) with the new baseline prints the prepare rows and -StartRound"
	$r2 = Start-Round $s $m1 2
	Show "round 2 ($variant)" $r2
	$message = (git -C $s log -1 --format=%B $r2.Sha | Out-String)
	$otherEqual = (git -C $s rev-parse "$($r2.Sha):other.md").Trim() -eq (git -C $s rev-parse "${m1}:other.md").Trim()
	Assert ($r2.Code -eq 0 -and $otherEqual -and $message -match "(?m)^Baseline: $m1\r?$" -and (Get-Owed $r2.Text) -match '/coherence-review') "round 2 ($variant): holds primary's other.md, records the new baseline, and owes /coherence-review"
	[void] (Close-Round $s $r2.Sha ($r2.Template -replace '<severity>', 'none'))
	git -C $s add -A; git -C $s commit -q -m candidate
	$candidate = (git -C $s rev-parse HEAD).Trim()
	git -C $s merge-base --is-ancestor main $candidate
	$ancestor = $LASTEXITCODE -eq 0
	$g = Invoke-Gate $s "-EngineBase main -EngineCandidate $candidate"
	$bytes = (git -C $s rev-parse "${candidate}:doc.md").Trim() -eq (git -C $s rev-parse "$($r2.Sha):doc.md").Trim()
	"gate ($variant): $g"
	Assert ($ancestor -and $g -eq 'none' -and $bytes) "the candidate ($variant) holds main, passes the landing gate, and carries the reviewed doc.md"
}

'## keeping the session''s C++ bytes over a primary code edit, and over a primary delete'
$cpp = "int Add(int a, int b) { return a + b; }`n"
$sessionCpp = "int Add(int a, int b) { return a + b + 1; }`n"
foreach ($variant in @('edit', 'delete')) {
	$c = New-SessionCase "engine-kept-$variant" @{ 'a.cpp' = $cpp }
	$s = $c.Session
	Write-Text "$s/a.cpp" $sessionCpp
	$r1 = Start-Round $s $c.B0 2
	[void] (Close-Round $s $r1.Sha ($r1.Template -replace '<severity>', 'none'))
	if ($variant -eq 'delete') { Remove-Item -LiteralPath "$($c.Primary)/a.cpp"; $m1 = Add-PrimaryCommit $c.Primary @{} }
	else { $m1 = Add-PrimaryCommit $c.Primary @{ 'a.cpp' = "int Add(int a, int b) { return a + b + 2; }`n" } }
	[void] (Invoke-Repair $s @('-Advance', '-Baseline', $c.B0))
	Write-Text "$s/a.cpp" $sessionCpp
	Clear-Unmerged $s
	if ($variant -eq 'delete') {
		$d = Get-Default $s $m1
		Show 'default run (kept over a delete)' $d
		Assert ($d.Code -eq 0 -and $d.Text -match '/code-style-review') 'the preview prepares a.cpp, kept untracked at its round-1 bytes after primary deleted it'
	}
	else {
		$r2 = Start-Round $s $m1 2
		Show 'round 2 (kept over an edit)' $r2
		Assert ($r2.Code -eq 0 -and (Get-Owed $r2.Text) -match '/repo-code-review') 'round 2 owes /repo-code-review for a.cpp kept at its round-1 bytes over a primary code edit'
	}
}

'## a non-conflicting sync keeps its stash entry'
$c = New-SessionCase 'engine-clean' @{ 'doc.md' = $doc; 'other.md' = "# Other`n" }
$s = $c.Session
Write-Text "$s/doc.md" "# Doc`n`nFirst paragraph.`n`nSecond paragraph, session.`n"
$m1 = Add-PrimaryCommit $c.Primary @{ 'doc.md' = $primaryDoc }
$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
$tagged = @(git -C $s stash list --format=%gs | Where-Object { $_ -match "^On claude/[^:]+: fork-point-recovery-" })
Assert ($a.Code -eq 0 -and $a.Json.code -eq 'ok' -and $a.Json.baseline -eq $m1 -and $tagged.Count -eq 1) 'a clean sync exits 0 with ok and keeps its tagged stash entry'

'## a session commit replayed onto primary stops at its conflict'
$c = New-SessionCase 'engine-commit' @{ 'doc.md' = $doc; 'other.md' = "# Other`n" }
$s = $c.Session
Write-Text "$s/doc.md" $sessionDoc
git -C $s commit -q -am 'session commit'
Write-Text "$s/extra.md" "# Extra`n"
$m1 = Add-PrimaryCommit $c.Primary @{ 'doc.md' = $primaryDoc }
$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
$rebasing = Test-Path -LiteralPath (git -C $s rev-parse --path-format=absolute --git-path rebase-merge)
Assert ($a.Code -eq 2 -and $a.Json.rebased -eq $false -and $a.Json.primaryTip -eq $m1 -and $rebasing -and -not (Test-Path -LiteralPath "$s/extra.md")) 'the replay stops at the conflict with the rebase in progress, the work unrestored, and primaryTip the new tip'
$tip = Get-RefTip $s
$r = Start-Round $s $c.B0 2
Assert ($r.Code -eq 2 -and @($r.Text -split "`n").Count -eq 1 -and $r.Text -match 'rebase-merge.*engine-commit-session.*finish or abort' -and (Get-RefTip $s) -eq $tip) '-StartRound while the replay is stopped exits 2 with one line naming the marker, the worktree, and the action, ref unchanged'
Write-Text "$s/doc.md" $mergedDoc
git -C $s add doc.md
git -C $s -c core.editor=true rebase --continue 2>$null | Out-Null
$stash = @(git -C $s stash list --format='%H%x09%gs' | Where-Object { $_ -match 'fork-point-recovery-' })[0].Split("`t")[0]
git -C $s stash apply --index $stash 2>$null | Out-Null
git -C $s config --worktree --replace-all brokenengine.session.baseline $a.Json.primaryTip
$d = Get-Default $s $m1
Assert ((Get-ConfigBaseline $s) -eq $m1 -and (Test-Path -LiteralPath "$s/extra.md") -and (Test-PrepareRows $d)) 'after the finish, restore, and record, the default run with the new baseline prints the prepare rows and -StartRound'

'# Coretide side'
$notes = "# Notes`n`nFirst paragraph.`n`nSecond paragraph.`n"
foreach ($variant in @('merged', 'keep')) {
	"## a clone restore conflict on notes.md, $variant resolution"
	$c = New-SessionCase "coretide-$variant" @{ 'doc.md' = "# Doc`n" }
	$s = $c.Session
	$ct = New-CoretideClone $s "coretide-$variant" @{ 'notes.md' = $notes }
	$clone = $ct.Clone
	Write-Text "$clone/notes.md" "# Notes`n`nFirst paragraph, session.`n`nSecond paragraph.`n"
	$r1 = Start-Round $s $c.B0 2
	[void] (Close-Round $s $r1.Sha ($r1.Template -replace '<severity>', 'none'))
	$u1 = Push-Upstream $ct.Seed @{ 'notes.md' = "# Notes`n`nFirst paragraph, upstream.`n`nSecond paragraph.`n"; 'other.md' = "# Other`n" }
	$tracking = (git -C $clone rev-parse origin/main).Trim()
	$d = Get-Default $s $c.B0
	$r = Start-Round $s $c.B0 2
	Assert ((Test-SyncRow $d $c.B0) -and $r.Code -eq 2 -and (git -C $clone rev-parse origin/main).Trim() -eq $tracking) "an unfetched upstream advance ($variant): the sync row prints and -StartRound exits 2 with the tracking ref unchanged"
	$baseline = $c.B0
	if ($variant -eq 'merged') { $baseline = Add-PrimaryCommit $c.Primary @{ 'doc.md' = "# Doc`n`nPrimary edit.`n" } }
	$head = (git -C $s rev-parse HEAD).Trim()
	$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
	Assert ($a.Code -eq 2 -and $a.Json.message -match [regex]::Escape('Coretide clone') -and $a.Json.rebased -eq $false -and $a.Json.baseline -eq $c.B0 -and (git -C $s rev-parse HEAD).Trim() -eq $head -and (git -C $clone rev-parse HEAD).Trim() -eq $u1) "-Advance ($variant): the clone restore conflict exits 2 naming the clone, the engine unchanged"
	Write-Text "$clone/notes.md" $(if ($variant -eq 'merged') { "# Notes`n`nFirst paragraph, upstream and session.`n`nSecond paragraph.`n" } else { "# Notes`n`nFirst paragraph, session.`n`nSecond paragraph.`n" })
	Clear-Unmerged $clone
	if ($variant -eq 'merged') {
		$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
		Assert ($a.Code -eq 0 -and $a.Json.rebased -eq $true -and $a.Json.baseline -eq $baseline) 'after the clone resolution a rerun syncs the engine'
	}
	$r2 = Start-Round $s $baseline 2
	Show "Coretide round 2 ($variant)" $r2
	$message = (git -C $s log -1 --format=%B $r2.Sha | Out-String)
	$snapshot = [regex]::Match($message, '(?m)^Coretide-Snapshot: ([0-9a-f]{40})').Groups[1].Value
	$otherEqual = $snapshot -and (git -C $clone rev-parse "${snapshot}:other.md").Trim() -eq (git -C $clone rev-parse "${u1}:other.md").Trim()
	Assert ($r2.Code -eq 0 -and $otherEqual -and $message -match "(?m)^Coretide-Baseline: $u1\r?$" -and (Get-Owed $r2.Text) -match '/coherence-review') "Coretide round 2 ($variant): holds upstream's other.md, records the new upstream tip, and owes /coherence-review"
	[void] (Close-Round $s $r2.Sha ($r2.Template -replace '<severity>', 'none'))
	git -C $clone add -A; git -C $clone commit -q -m candidate
	$g = Invoke-Gate $s "-CoretideCandidate $((git -C $clone rev-parse HEAD).Trim())"
	"Coretide gate ($variant): $g"
	Assert ($g -eq 'none') "the clone candidate ($variant) passes the landing gate"
}

'## a clone commit its upstream lacks stops the sync for the user'
$c = New-SessionCase 'coretide-held' @{ 'doc.md' = "# Doc`n" }
$s = $c.Session
$ct = New-CoretideClone $s 'coretide-held' @{ 'notes.md' = $notes }
$clone = $ct.Clone
Write-Text "$clone/notes.md" "# Notes`n`nSession commit.`n"
git -C $clone commit -q -am 'session clone commit'
$held = (git -C $clone rev-parse HEAD).Trim()
Write-Text "$clone/notes2.md" "# Notes two`n"
[void] (Push-Upstream $ct.Seed @{ 'other.md' = "# Other`n" })
[void] (Add-PrimaryCommit $c.Primary @{ 'doc.md' = "# Doc`n`nPrimary edit.`n" })
$before = "$(Get-RepoState $s)|$(Get-RepoState $clone)"
$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.repair-refused' -and $a.Json.message -match $held -and $a.Json.message -match 'user' -and "$(Get-RepoState $s)|$(Get-RepoState $clone)" -eq $before) 'the held clone commit is refused, named, and routed to the user, with both repositories and the stash list unchanged'
$r = Start-Round $s $c.B0 2
Assert ($r.Code -eq 2) '-StartRound still exits 2'

'# Plain mode'
$c = New-SessionCase 'plain' @{ 'doc.md' = $doc }
$s = $c.Session
Write-Text "$s/doc.md" $sessionDoc
[void] (Add-PrimaryCommit $c.Primary @{ 'other.md' = "# Other`n" })
$before = Get-RepoState $s
$a = Invoke-Repair $s
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.not-recoverable' -and $a.Json.schemaVersion -eq 'broken-engine-fork-point-repair/v1' -and $a.Json.rebased -eq $false -and (Get-RepoState $s) -eq $before) 'without -Advance the repair still reports fork-point.not-recoverable and changes nothing'
