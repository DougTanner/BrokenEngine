# The session sync before a review round: the step script's sync row and -StartRound refusals on a session branch that
# primary or the Coretide upstream moved past, Repair-SessionForkPoint.ps1 -Advance and its refusals, the review the
# next round owes a conflict resolution, a stopped replay in either mode finished by rerunning the repair, the commands
# a diagnostic ends with for what a rerun cannot finish, the plain repair mode's unchanged blocker, its replay from the
# recorded baseline after an expired primary reflog or a rewritten landing, its refusal without a recorded baseline, and
# the tip it records after a failed restore. Each session is a linked worktree on a claude/<uuid> branch of a scratch
# primary repository; the repair runs with it as working directory.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')
$repairScript = Join-Path $script:Wt '.agents/scripts/Repair-SessionForkPoint.ps1'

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
# The last backtick-delimited command in Message matching Pattern, or ''.
function Get-Emitted([string] $Message, [string] $Pattern) {
	$commands = @([regex]::Matches($Message, '`([^`]+)`') | ForEach-Object { $_.Groups[1].Value } | Where-Object { $_ -match $Pattern })
	if ($commands.Count -eq 0) { return '' }
	return $commands[-1]
}
function Test-EndsWithCommand([string] $Message, [string] $Command) { return $Command -ne '' -and $Message.EndsWith("``$Command``", [StringComparison]::Ordinal) }
# Runs an emitted command verbatim in a child shell; returns its exit code.
function Invoke-Emitted([string] $Command) {
	pwsh -NoProfile -NonInteractive -Command $Command 2>&1 | Out-Host
	return $LASTEXITCODE
}
# Runs the reset command Message ends with and asserts that it marked the restore conflicts in Repo resolved.
function Invoke-EmittedReset([string] $Message, [string] $Repo, [string] $Name) {
	$reset = Get-Emitted $Message 'reset -q --'
	Assert (Test-EndsWithCommand $Message $reset) "$Name`: the message ends with the reset command it emits"
	$resetExit = Invoke-Emitted $reset
	$unmerged = @(git -C $Repo diff --name-only --diff-filter=U)
	$diffExit = $LASTEXITCODE
	Assert ($resetExit -eq 0 -and $diffExit -eq 0 -and $unmerged.Count -eq 0) "$Name`: the emitted reset exits 0 and leaves no unmerged path"
}
function Get-StashFile([string] $Repo) { return Join-Path (git -C $Repo rev-parse --path-format=absolute --git-path rebase-merge) 'broken-engine-fork-point-stash' }
function Test-Rebasing([string] $Repo) { return Test-Path -LiteralPath (git -C $Repo rev-parse --path-format=absolute --git-path rebase-merge) }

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
	Invoke-EmittedReset $a.Json.message $s "-Advance ($variant) restore conflict"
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
	$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
	Write-Text "$s/a.cpp" $sessionCpp
	Invoke-EmittedReset $a.Json.message $s "-Advance (kept over a primary $variant) restore conflict"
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

'## a refused index restores nothing and ends with the plain apply; an untracked-only collision emits no command'
$c = New-SessionCase 'engine-index' @{ 'doc.md' = $doc }
$s = $c.Session
Write-Text "$s/doc.md" "# Doc`n`nFirst paragraph.`n`nSecond paragraph, session.`n"
git -C $s add doc.md
$m1 = Add-PrimaryCommit $c.Primary @{ 'doc.md' = $primaryDoc }
$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
$apply = Get-Emitted $a.Json.message 'stash apply [0-9a-f]{40}$'
$stash = [regex]::Match($apply, '[0-9a-f]{40}$').Value
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.repair-refused' -and $a.Json.rebased -eq $true -and $a.Json.baseline -eq $m1 -and (Get-ConfigBaseline $s) -eq $m1 -and $a.Json.message -match 'saved index' -and $a.Json.message -match "$stash\^2" -and (Test-EndsWithCommand $a.Json.message $apply)) '-Advance with a refused index exits 2, rebased, the new tip recorded, naming <sha>^2 and ending with the plain apply'
$exit = Invoke-Emitted $apply
$docText = [IO.File]::ReadAllText("$s/doc.md")
Assert ($exit -eq 0 -and $docText -match 'First paragraph, primary\.' -and $docText -match 'Second paragraph, session\.' -and @(git -C $s stash list --format=%H) -contains $stash) 'the emitted plain apply exits 0 with both edits in doc.md and the tagged stash still listed'
git -C $s reset -q --hard
Write-Text "$s/extra.md" "# Extra, session`n"
$m2 = Add-PrimaryCommit $c.Primary @{ 'extra.md' = "# Extra, primary`n" }
$a = Invoke-Repair $s @('-Advance', '-Baseline', $m1)
Assert ($a.Code -eq 2 -and $a.Json.rebased -eq $true -and $a.Json.baseline -eq $m2 -and $a.Json.message -match '[0-9a-f]{40}\^3' -and $a.Json.message -notmatch 'saved index' -and (Get-Emitted $a.Json.message '^git ') -eq '' -and [IO.File]::ReadAllText("$s/extra.md") -match 'Extra, primary') 'an untracked-only stash whose path primary now tracks exits 2, rebased, keeping primary''s bytes, naming <sha>^3, and emitting no command'

'## a session commit replayed onto primary stops at its conflict, and reruns finish it'
$c = New-SessionCase 'engine-commit' @{ 'doc.md' = $doc; 'other.md' = "# Other`n"; 'staged.md' = "# Staged`n"; 'unstaged.md' = "# Unstaged`n" }
$s = $c.Session
$branch = (git -C $s branch --show-current).Trim()
Write-Text "$s/doc.md" $sessionDoc
git -C $s commit -q -am 'session doc commit'
Write-Text "$s/other.md" "# Other`n`nSession edit.`n"
git -C $s commit -q -am 'session other commit'
Write-Text "$s/staged.md" "# Staged`n`nLocal.`n"
git -C $s add staged.md
Write-Text "$s/unstaged.md" "# Unstaged`n`nLocal.`n"
Write-Text "$s/extra.md" "# Extra`n"
$m1 = Add-PrimaryCommit $c.Primary @{ 'doc.md' = $primaryDoc; 'other.md' = "# Other`n`nPrimary edit.`n" }
$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
$stash = [regex]::Match("$($a.Json.message)", 'Retained recovery stash ([0-9a-f]{40})').Groups[1].Value
$stashFile = Get-StashFile $s
$recorded = if (Test-Path -LiteralPath $stashFile) { [IO.File]::ReadAllText($stashFile) } else { $null }
$tagged = @(git -C $s stash list --format='%H %gs' | Where-Object { $_ -match "^$stash On claude/[^:]+: fork-point-recovery-" })
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.repair-refused' -and $a.Json.rebased -eq $false -and $a.Json.primaryTip -eq $m1 -and (Test-Rebasing $s) -and -not (Test-Path -LiteralPath "$s/extra.md") -and $stash -and $recorded -ceq $stash -and $tagged.Count -eq 1) 'the replay stops at the conflict with the rebase in progress, the work unrestored, primaryTip the new tip, and the stash file naming the tagged stash the message names'
$tip = Get-RefTip $s
$r = Start-Round $s $c.B0 2
Assert ($r.Code -eq 2 -and @($r.Text -split "`n").Count -eq 1 -and $r.Text -match 'rebase-merge.*engine-commit-session.*finish or abort' -and (Get-RefTip $s) -eq $tip) '-StartRound while the replay is stopped exits 2 with one line naming the marker, the worktree, and the action, ref unchanged'
Write-Text "$s/doc.md" $mergedDoc
$head = (git -C $s rev-parse HEAD).Trim()
$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
Assert ($a.Code -eq 2 -and $a.Json.message -match 'doc\.md' -and (Test-Rebasing $s) -and (git -C $s rev-parse HEAD).Trim() -eq $head) 'a rerun with doc.md resolved but not staged exits 2 naming it, the rebase in progress and HEAD unchanged'
$m2 = Add-PrimaryCommit $c.Primary @{ 'late.md' = "# Late`n" }
git -C $s add doc.md
$env:GIT_EDITOR = 'false'
$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
Assert ($a.Code -eq 2 -and $a.Json.message -match 'other\.md' -and $null -eq $a.Json.primaryTip -and $null -eq $a.Json.branch -and $null -eq $a.Json.baseline -and (Test-Rebasing $s)) 'a rerun with doc.md staged stops at the second conflict with null primaryTip, branch, and baseline'
Write-Text "$s/other.md" "# Other`n`nPrimary and session edit.`n"
git -C $s add other.md
$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
Remove-Item Env:GIT_EDITOR
$staged = @(git -C $s diff --cached --name-only)
$unstaged = @(git -C $s diff --name-only)
Assert ($a.Code -eq 0 -and $a.Json.code -eq 'ok' -and $a.Json.rebased -eq $true -and $a.Json.baseline -eq $m1 -and (Get-ConfigBaseline $s) -eq $m1 -and $a.Json.primaryTip -eq $m2 -and -not (Test-Rebasing $s) -and (git -C $s branch --show-current).Trim() -eq $branch) 'the last rerun exits 0 with baseline the first primaryTip, primaryTip the later tip, and the session branch checked out'
Assert (($staged -join ',') -eq 'staged.md' -and ($unstaged -join ',') -eq 'unstaged.md' -and (Test-Path -LiteralPath "$s/extra.md") -and @(git -C $s stash list --format=%H) -contains $stash) 'the staged, unstaged, and untracked work is restored with its index and the tagged stash still listed'
$d = Get-Default $s $m1
Assert (Test-SyncRow $d $m1) 'the default run with the recorded baseline prints the sync row while primary is past it'

'## a rewritten primary is synced directly by -Advance, refusing session-only and unresolvable baselines'
$c = New-SessionCase 'engine-rewritten' @{ 'doc.md' = $doc; 'other.md' = "# Other`n" }
$s = $c.Session
$sessionBytes = "# Session`n`nSession edit.`n"
Write-Text "$s/session.md" $sessionBytes
git -C $s add session.md
git -C $s commit -q -m 'session edit'
$sessionHead = (git -C $s rev-parse HEAD).Trim()
$sessionBlob = (git -C $s rev-parse "${sessionHead}:session.md").Trim()
Write-Text "$($c.Primary)/doc.md" $primaryDoc
git -C $c.Primary commit -q -a --amend -m 'rewritten baseline'
$amended = (git -C $c.Primary rev-parse main).Trim()
$d = Get-Default $s $c.B0
Assert (Test-SyncRow $d $c.B0) 'rewritten primary: default run emits -Advance -Baseline <B0> sync row'
$before = Get-RepoState $s
$a = Invoke-Repair $s @('-Advance', '-Baseline', $sessionHead)
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.repair-refused' -and $a.Json.rebased -eq $false -and (Get-ConfigBaseline $s) -eq $c.B0 -and (Get-RepoState $s) -eq $before) 'rewritten primary: -Advance with session HEAD as -Baseline exits 2 with fork-point.repair-refused and changes nothing'
$a = Invoke-Repair $s @('-Advance', '-Baseline', 'nonexistent-ref')
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.repair-refused' -and $a.Json.rebased -eq $false -and (Get-ConfigBaseline $s) -eq $c.B0 -and (Get-RepoState $s) -eq $before) 'rewritten primary: -Advance with unresolvable nonempty -Baseline exits 2 with fork-point.repair-refused and changes nothing'
$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
$parent = (git -C $s rev-parse 'HEAD^').Trim()
$replayedBlob = (git -C $s rev-parse 'HEAD:session.md').Trim()
Assert ($a.Code -eq 0 -and $a.Json.code -eq 'ok' -and $a.Json.rebased -eq $true -and $a.Json.baseline -eq $amended -and $a.Json.forkPoint -eq $c.B0 -and (Get-ConfigBaseline $s) -eq $amended -and $parent -eq $amended -and $replayedBlob -eq $sessionBlob) 'rewritten primary: -Advance -Baseline <B0> replays the session commit onto the amended tip, records it, and preserves the session edit'

'## an unrecoverable rewritten primary with expired reflog refuses before moving a behind Coretide clone'
$primary = New-Case 'engine-expired' @{ 'doc.md' = $doc }
$a0 = (git -C $primary rev-parse HEAD).Trim()
$b0 = Add-PrimaryCommit $primary @{ 'other.md' = "# Other`n" }
git -C $primary config --local extensions.worktreeConfig true
$s = Join-Path $ScratchRoot 'engine-expired-session'
git -C $primary worktree add -q -b "claude/$([guid]::NewGuid())" $s $b0 2>$null
git -C $s config --worktree brokenengine.session.targetBranch main
git -C $s config --worktree brokenengine.session.baseline $b0
$ct = New-CoretideClone $s 'engine-expired' @{ 'notes.md' = "# Notes`n" }
$clone = $ct.Clone
[void] (Push-Upstream $ct.Seed @{ 'notes.md' = "# Notes`n`nUpstream edit.`n" })
Write-Text "$primary/other.md" "# Other`n`nRewritten.`n"
git -C $primary commit -q -a --amend -m 'rewritten B0'
git -C $primary reflog expire --expire=now --expire-unreachable=now --all
$before = "$(Get-RepoState $s)|$(Get-RepoState $clone)|$((git -C $clone rev-parse '@{upstream}').Trim())"
$a = Invoke-Repair $s @('-Advance', '-Baseline', $b0)
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.not-recoverable' -and $a.Json.rebased -eq $false -and $a.Json.forkPoint -eq $a0 -and $a.Json.baseline -eq $a0 -and (Get-ConfigBaseline $s) -eq $b0 -and "$(Get-RepoState $s)|$(Get-RepoState $clone)|$((git -C $clone rev-parse '@{upstream}').Trim())" -eq $before) 'expired reflog under -Advance: exits 2 with fork-point.not-recoverable, reports A0, keeps B0 in worktree config, and leaves both repositories unchanged'
Import-Module (Join-Path $script:Wt '.agents/scripts/AgentWorktreeSession.psm1') -Force -DisableNameChecking
$ctxBaseline = (Get-AgentWorktreeSessionContext -Worktree $s).Baseline
$d = Get-Default $s $ctxBaseline
Assert ($ctxBaseline -eq $a0 -and (Test-SyncRow $d $a0)) 'expired reflog: session context falls back to A0 and default run emits -Advance -Baseline <A0>'
$a = Invoke-Repair $s @('-Advance', '-Baseline', $ctxBaseline)
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.not-recoverable' -and $a.Json.rebased -eq $false -and $a.Json.forkPoint -eq $a0 -and $a.Json.baseline -eq $a0 -and (Get-ConfigBaseline $s) -eq $b0 -and "$(Get-RepoState $s)|$(Get-RepoState $clone)|$((git -C $clone rev-parse '@{upstream}').Trim())" -eq $before) 'expired reflog under -Advance with session-context fallback A0: exits 2 with fork-point.not-recoverable, keeps B0 in worktree config, and leaves both repositories unchanged'

'## a partially expired reflog retaining an earlier primary commit refuses that commit and reports unrecoverable for B0/A0'
$primary = New-Case 'engine-partial' @{ 'doc.md' = $doc }
$a0 = (git -C $primary rev-parse HEAD).Trim()
$cCommit = Add-PrimaryCommit $primary @{ 'mid.md' = "# Mid`n" }
$b0 = Add-PrimaryCommit $primary @{ 'other.md' = "# Other`n" }
git -C $primary config --local extensions.worktreeConfig true
$s = Join-Path $ScratchRoot 'engine-partial-session'
git -C $primary worktree add -q -b "claude/$([guid]::NewGuid())" $s $b0 2>$null
git -C $s config --worktree brokenengine.session.targetBranch main
git -C $s config --worktree brokenengine.session.baseline $b0
git -C $primary reset -q --hard $a0
[void] (Add-PrimaryCommit $primary @{ 'rewritten.md' = "# Rewritten`n" })
$b0Entry = @(git -C $primary reflog show --format='%H %gd' refs/heads/main | Where-Object { $_ -like "$b0 *" })[0].Split(' ')[1]
git -C $primary reflog delete $b0Entry
$partialFork = (git -C $s merge-base --fork-point refs/heads/main HEAD).Trim()
Assert ($partialFork -eq $cCommit) 'partial reflog fixture: git merge-base --fork-point returns the earlier primary commit C'
$before = Get-RepoState $s
$a = Invoke-Repair $s @('-Advance', '-Baseline', $cCommit)
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.repair-refused' -and $a.Json.rebased -eq $false -and (Get-ConfigBaseline $s) -eq $b0 -and (Get-RepoState $s) -eq $before) 'partial reflog under -Advance with earlier primary commit C: exits 2 with fork-point.repair-refused and changes nothing'
$a = Invoke-Repair $s @('-Advance', '-Baseline', $b0)
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.not-recoverable' -and $a.Json.rebased -eq $false -and $a.Json.forkPoint -eq $a0 -and $a.Json.baseline -eq $a0 -and (Get-ConfigBaseline $s) -eq $b0 -and (Get-RepoState $s) -eq $before) 'partial reflog under -Advance with recorded B0: exits 2 with fork-point.not-recoverable, reports A0, keeps B0 in worktree config, and changes nothing'
$a = Invoke-Repair $s @('-Advance', '-Baseline', $a0)
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.not-recoverable' -and $a.Json.rebased -eq $false -and $a.Json.forkPoint -eq $a0 -and $a.Json.baseline -eq $a0 -and (Get-ConfigBaseline $s) -eq $b0 -and (Get-RepoState $s) -eq $before) 'partial reflog under -Advance with merge-base A0: exits 2 with fork-point.not-recoverable, reports A0, keeps B0 in worktree config, and changes nothing'

'## an unrelated-history rewrite with a partial reflog reports session.unresolved for B0 and refuses C cleanly'
$primary = New-Case 'engine-unrelated' @{ 'doc.md' = $doc }
$cCommit = (git -C $primary rev-parse HEAD).Trim()
$b0 = Add-PrimaryCommit $primary @{ 'other.md' = "# Other`n" }
git -C $primary config --local extensions.worktreeConfig true
$s = Join-Path $ScratchRoot 'engine-unrelated-session'
git -C $primary worktree add -q -b "claude/$([guid]::NewGuid())" $s $b0 2>$null
git -C $s config --worktree brokenengine.session.targetBranch main
git -C $s config --worktree brokenengine.session.baseline $b0
git -C $primary checkout -q --orphan unrelated-main
git -C $primary rm -q -rf .
Write-Text "$primary/unrelated.md" "# Unrelated`n"
git -C $primary add unrelated.md
git -C $primary commit -q -m 'unrelated root'
$unrelatedTip = (git -C $primary rev-parse HEAD).Trim()
git -C $primary checkout -q main
git -C $primary reset -q --hard $unrelatedTip
git -C $primary branch -q -D unrelated-main
$b0Entry = @(git -C $primary reflog show --format='%H %gd' refs/heads/main | Where-Object { $_ -like "$b0 *" })[0].Split(' ')[1]
git -C $primary reflog delete $b0Entry
$unrelatedMergeBase = "$(& git -C $s merge-base HEAD main 2>$null)".Trim()
$partialFork = (git -C $s merge-base --fork-point refs/heads/main HEAD).Trim()
Assert ([string]::IsNullOrEmpty($unrelatedMergeBase) -and $partialFork -eq $cCommit) 'unrelated-history partial-reflog fixture: merge-base is empty while --fork-point returns earlier commit C'
$before = Get-RepoState $s
$a = Invoke-Repair $s @('-Advance', '-Baseline', $b0)
Assert ($a.Code -eq 1 -and $a.Json.code -eq 'session.unresolved' -and $a.Json.status -eq 'error' -and $null -eq $a.Json.forkPoint -and $null -eq $a.Json.baseline -and $a.Json.rebased -eq $false -and (Get-ConfigBaseline $s) -eq $b0 -and (Get-RepoState $s) -eq $before) 'unrelated-history partial reflog under -Advance with recorded B0: exits 1 with session.unresolved, null forkPoint/baseline, keeps B0 in worktree config, and changes nothing'
$a = Invoke-Repair $s @('-Advance', '-Baseline', $cCommit)
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.repair-refused' -and $a.Json.rebased -eq $false -and $a.Json.message -match 'share no merge base' -and $a.Json.message -notmatch 'is not ,' -and (Get-ConfigBaseline $s) -eq $b0 -and (Get-RepoState $s) -eq $before) 'unrelated-history partial reflog under -Advance with earlier commit C: exits 2 with fork-point.repair-refused without "is not ," and changes nothing'

'## a stale recorded baseline B0 does not veto a newer reflog fork B1 after primary rewrote B0..B1'
$c = New-SessionCase 'engine-stale-rw' @{ 'doc.md' = $doc }
$s = $c.Session
Write-Text "$s/session.md" $sessionBytes
git -C $s add session.md
git -C $s commit -q -m 'session edit'
$sessionBlob = (git -C $s rev-parse 'HEAD:session.md').Trim()
$b1 = Add-PrimaryCommit $c.Primary @{ 'mid.md' = "# Mid`n" }
git -C $s rebase -q $b1
git -C $c.Primary reset -q --hard $c.B0
Write-Text "$($c.Primary)/doc.md" $primaryDoc
git -C $c.Primary commit -q -a --amend -m 'rewritten B0..B1'
$b2 = (git -C $c.Primary rev-parse main).Trim()
$ctx = Get-AgentWorktreeSessionContext -Worktree $s
$d = Get-Default $s $ctx.Baseline
Assert ($ctx.Baseline -eq $b1 -and $ctx.OrphanedBaseline -eq $c.B0 -and (Test-SyncRow $d $b1)) 'stale config B0 with newer fork B1: context reports B1 baseline, B0 orphaned, and default run emits -Advance -Baseline <B1>'
$a = Invoke-Repair $s @('-Advance', '-Baseline', $b1)
$parent = (git -C $s rev-parse 'HEAD^').Trim()
$replayedBlob = (git -C $s rev-parse 'HEAD:session.md').Trim()
Assert ($a.Code -eq 0 -and $a.Json.code -eq 'ok' -and $a.Json.rebased -eq $true -and $a.Json.baseline -eq $b2 -and $a.Json.forkPoint -eq $b1 -and (Get-ConfigBaseline $s) -eq $b2 -and $parent -eq $b2 -and $replayedBlob -eq $sessionBlob) 'stale config B0 with newer fork B1: -Advance -Baseline <B1> replays onto B2, records it, and preserves the session edit'

'## a stale recorded baseline B0 off HEAD does not block an ordinary advance after rebasing onto replacement P1'
$c = New-SessionCase 'engine-stale-adv' @{ 'doc.md' = $doc }
$s = $c.Session
Write-Text "$s/session.md" $sessionBytes
git -C $s add session.md
git -C $s commit -q -m 'session edit'
$sessionBlob = (git -C $s rev-parse 'HEAD:session.md').Trim()
Write-Text "$($c.Primary)/doc.md" $primaryDoc
git -C $c.Primary commit -q -a --amend -m 'replacement P1'
$p1 = (git -C $c.Primary rev-parse main).Trim()
git -C $s rebase -q --onto $p1 $c.B0
$p2 = Add-PrimaryCommit $c.Primary @{ 'next.md' = "# Next`n" }
$ctx = Get-AgentWorktreeSessionContext -Worktree $s
$d = Get-Default $s $ctx.Baseline
Assert ($ctx.Baseline -eq $p1 -and $ctx.OrphanedBaseline -eq $c.B0 -and (Test-SyncRow $d $p1)) 'stale config B0 off HEAD: context reports P1 baseline, B0 orphaned, and default run emits -Advance -Baseline <P1>'
$a = Invoke-Repair $s @('-Advance', '-Baseline', $p1)
$parent = (git -C $s rev-parse 'HEAD^').Trim()
$replayedBlob = (git -C $s rev-parse 'HEAD:session.md').Trim()
Assert ($a.Code -eq 0 -and $a.Json.code -eq 'ok' -and $a.Json.rebased -eq $true -and $a.Json.baseline -eq $p2 -and $a.Json.forkPoint -eq $p1 -and (Get-ConfigBaseline $s) -eq $p2 -and $parent -eq $p2 -and $replayedBlob -eq $sessionBlob) 'stale config B0 off HEAD: -Advance -Baseline <P1> advances onto P2, records it, and preserves the session edit'

'# Coretide side'
$notes = "# Notes`n`nFirst paragraph.`n`nSecond paragraph.`n"
$variant = 'merged'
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
$baseline = Add-PrimaryCommit $c.Primary @{ 'doc.md' = "# Doc`n`nPrimary edit.`n" }
$head = (git -C $s rev-parse HEAD).Trim()
$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
Assert ($a.Code -eq 2 -and $a.Json.message -match [regex]::Escape("private project clone 'Coretide'") -and $a.Json.rebased -eq $false -and $a.Json.baseline -eq $c.B0 -and (git -C $s rev-parse HEAD).Trim() -eq $head -and (git -C $clone rev-parse HEAD).Trim() -eq $u1) "-Advance ($variant): the clone restore conflict exits 2 naming the clone, the engine unchanged"
Write-Text "$clone/notes.md" "# Notes`n`nFirst paragraph, upstream and session.`n`nSecond paragraph.`n"
Invoke-EmittedReset $a.Json.message $clone "-Advance ($variant) clone restore conflict"
$a = Invoke-Repair $s @('-Advance', '-Baseline', $c.B0)
Assert ($a.Code -eq 0 -and $a.Json.rebased -eq $true -and $a.Json.baseline -eq $baseline) 'after the clone resolution a rerun syncs the engine'
$r2 = Start-Round $s $baseline 2
Show "Coretide round 2 ($variant)" $r2
$message = (git -C $s log -1 --format=%B $r2.Sha | Out-String)
$trailerMatch = [regex]::Match($message, '(?m)^Private-Project: Coretide ([0-9a-f]{40}) ([0-9a-f]{40})\r?$')
$snapshot = if ($trailerMatch.Success) { $trailerMatch.Groups[1].Value } else { '' }
$recordedBase = if ($trailerMatch.Success) { $trailerMatch.Groups[2].Value } else { '' }
$otherEqual = $snapshot -and (git -C $clone rev-parse "${snapshot}:other.md").Trim() -eq (git -C $clone rev-parse "${u1}:other.md").Trim()
Assert ($r2.Code -eq 0 -and $otherEqual -and $recordedBase -ceq $u1 -and (Get-Owed $r2.Text) -match '/coherence-review') "Coretide round 2 ($variant): holds upstream's other.md, records the new upstream tip, and owes /coherence-review"
[void] (Close-Round $s $r2.Sha ($r2.Template -replace '<severity>', 'none'))
git -C $clone add -A; git -C $clone commit -q -m candidate
$g = Invoke-Gate $s "-PrivateProjectCandidate 'Coretide=$((git -C $clone rev-parse HEAD).Trim())'"
"Coretide gate ($variant): $g"
Assert ($g -eq 'none') "the clone candidate ($variant) passes the landing gate"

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

'## a rewritten primary stops the plain replay at a conflict'
$c = New-SessionCase 'plain-stopped' @{ 'doc.md' = $doc; 'notes.md' = "# Notes`n" }
$s = $c.Session
Write-Text "$s/doc.md" $sessionDoc
git -C $s commit -q -am 'session commit'
$sessionTip = (git -C $s rev-parse HEAD).Trim()
Write-Text "$s/notes.md" "# Notes`n`nLocal.`n"
git -C $s add notes.md
Write-Text "$s/extra.md" "# Extra`n"
Write-Text "$($c.Primary)/doc.md" $primaryDoc
git -C $c.Primary commit -q -a --amend -m 'rewritten baseline'
$amended = (git -C $c.Primary rev-parse main).Trim()
$a = Invoke-Repair $s
$abort = Get-Emitted $a.Json.message 'rebase --abort$'
$apply = Get-Emitted $a.Json.message 'stash apply --index [0-9a-f]{40}$'
$stash = [regex]::Match($apply, '[0-9a-f]{40}$').Value
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.repair-refused' -and (Test-Rebasing $s) -and $abort -and (Test-EndsWithCommand $a.Json.message $apply)) 'the plain replay stops at the conflict with the rebase in progress, ending with the abandon commands'
[void] (Invoke-Emitted $abort)
[void] (Invoke-Emitted $apply)
Assert (-not (Test-Rebasing $s) -and (git -C $s rev-parse HEAD).Trim() -eq $sessionTip -and (@(git -C $s diff --cached --name-only) -join ',') -eq 'notes.md' -and (Test-Path -LiteralPath "$s/extra.md") -and @(git -C $s stash list --format=%H) -contains $stash) 'the abandon commands leave no rebase, HEAD at the session tip, the local work restored with its index, and the stash listed'
git -C $s reset -q --hard
Remove-Item -LiteralPath "$s/extra.md"
$a = Invoke-Repair $s
$stashFile = Get-StashFile $s
$recorded = if (Test-Path -LiteralPath $stashFile) { [IO.File]::ReadAllText($stashFile) } else { $null }
Assert ($a.Code -eq 2 -and (Test-Rebasing $s) -and $recorded -ceq '' -and $a.Json.message -notmatch 'stash apply') 'a clean run stops again with an empty stash file and no apply command'
Write-Text "$s/doc.md" $mergedDoc
git -C $s add doc.md
$a = Invoke-Repair $s
$status = @(git -C $s status --porcelain)
$parent = (git -C $s rev-parse 'HEAD^').Trim()
Assert ($a.Code -eq 0 -and $a.Json.code -eq 'ok' -and $a.Json.baseline -eq $amended -and $parent -eq $amended -and (Get-ConfigBaseline $s) -eq $amended -and $status.Count -eq 0 -and @(git -C $s stash list --format=%H) -contains $stash) 'the rerun finishes the plain replay onto the amended tip, records it, restores nothing of the first stash, and keeps it listed'

'## a rewritten primary whose reflog expired replays from the recorded baseline'
$c = New-SessionCase 'plain-expired' @{ 'doc.md' = $doc }
$s = $c.Session
[void] (Add-PrimaryCommit $c.Primary @{ 'p1.md' = "# P1`n" })
$preRewrite = Add-PrimaryCommit $c.Primary @{ 'p2.md' = "# P2`n" }
git -C $s merge -q --ff-only $preRewrite
git -C $s config --worktree brokenengine.session.baseline $preRewrite
Write-Text "$s/s1.md" "# S1`n"
git -C $s add -A; git -C $s commit -q -m 'session commit'
git -C $c.Primary reset -q --soft $c.B0
git -C $c.Primary commit -q -m rewritten
git -C $c.Primary reflog expire --expire=all refs/heads/main
$rewritten = (git -C $c.Primary rev-parse main).Trim()
$a = Invoke-Repair $s
$ahead = @(git -C $s log --format=%s main..HEAD)
Import-Module (Join-Path $script:Wt '.agents/scripts/AgentWorktreeSession.psm1') -Force -DisableNameChecking
$context = Get-AgentWorktreeSessionContext -Worktree $s
$parent = (git -C $s rev-parse 'HEAD^').Trim()
Assert ($a.Code -eq 0 -and $a.Json.rebased -eq $true -and $a.Json.baseline -eq $rewritten -and $parent -eq $rewritten -and (Get-ConfigBaseline $s) -eq $rewritten -and ($ahead -join ',') -eq 'session commit' -and $null -eq $context.OrphanedBaseline) 'with the reflog expired the plain repair replays the session commit onto the rewritten tip, records and reports it, and leaves no orphaned baseline'

'## a rewrite after a recorded landing replays only the post-landing commit'
$c = New-SessionCase 'plain-landed' @{ 'doc.md' = $doc }
$s = $c.Session
Write-Text "$s/doc.md" $sessionDoc
git -C $s commit -q -am 'landed commit'
$landed = (git -C $s rev-parse HEAD).Trim()
git -C $c.Primary merge -q --ff-only $landed
git -C $s config --worktree brokenengine.session.baseline $landed
Write-Text "$s/notes.md" "# Notes`n"
git -C $s add -A; git -C $s commit -q -m 'post-landing commit'
git -C $c.Primary reset -q --soft $c.B0
git -C $c.Primary commit -q -m rewritten
[void] (Add-PrimaryCommit $c.Primary @{ 'doc.md' = $primaryDoc })
git -C $c.Primary reflog expire --expire=all refs/heads/main
$a = Invoke-Repair $s
$ahead = @(git -C $s log --format=%s main..HEAD)
Assert ($a.Code -eq 0 -and $a.Json.rebased -eq $true -and -not (Test-Rebasing $s) -and ($ahead -join ',') -eq 'post-landing commit') 'after a recorded landing the plain repair replays only the post-landing commit, with no conflict in the landed one'

'## no recorded baseline refuses and changes nothing'
$c = New-SessionCase 'plain-unrecorded' @{ 'doc.md' = $doc }
$s = $c.Session
Write-Text "$s/notes.md" "# Notes`n"
git -C $s add -A; git -C $s commit -q -m 'session commit'
git -C $s config --worktree --unset brokenengine.session.baseline
Write-Text "$($c.Primary)/doc.md" $primaryDoc
git -C $c.Primary commit -q -a --amend -m 'rewritten baseline'
$before = Get-RepoState $s
$a = Invoke-Repair $s
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.not-recoverable' -and $a.Json.rebased -eq $false -and $null -eq $a.Json.forkPoint -and $null -eq $a.Json.baseline -and (Get-RepoState $s) -eq $before -and (Get-ConfigBaseline $s) -eq '') 'without a recorded baseline the plain repair exits 2 with fork-point.not-recoverable and changes nothing, even with the old tip in the reflog'

'## a failed restore after a plain replay records the replay tip'
$c = New-SessionCase 'plain-restore' @{ 'doc.md' = $doc; 'notes.md' = "# Notes`n" }
$s = $c.Session
Write-Text "$s/notes.md" "# Notes`n`nSession.`n"
git -C $s commit -q -am 'session commit'
Write-Text "$s/doc.md" $sessionDoc
Write-Text "$($c.Primary)/doc.md" $primaryDoc
git -C $c.Primary commit -q -a --amend -m 'rewritten baseline'
$amended = (git -C $c.Primary rev-parse main).Trim()
$a = Invoke-Repair $s
$docText = [IO.File]::ReadAllText("$s/doc.md")
Assert ($a.Code -eq 2 -and $a.Json.code -eq 'fork-point.repair-refused' -and $a.Json.rebased -eq $true -and $a.Json.baseline -eq $amended -and (Get-ConfigBaseline $s) -eq $amended -and $docText -match '<<<<<<<') 'a plain restore conflict exits 2, rebased, the amended tip recorded and reported, doc.md conflicted'
Write-Text "$s/doc.md" $mergedDoc
Invoke-EmittedReset $a.Json.message $s 'plain restore conflict'
