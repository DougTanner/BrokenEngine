# Approval preparation's session-baseline guard: Invoke-FinalizeApprovalPreparation.ps1 refuses with
# git.baseline-not-in-primary, leaving the session ref unchanged, when primary's commits above the session baseline
# were rewritten into one same-tree commit through a reflog-recording branch update, also after that branch's reflog
# expired, and still prepares a one-commit session over an independently advanced primary, a two-commit session, and a
# -CommitMessageFile session. Each case is a scratch primary with a linked claude/<uuid> session worktree and the
# WorktreeCli Output layout the landing sanity check reads.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')
$prepareScript = Join-Path $script:Wt '.agents/skills/finalize-changes/scripts/Invoke-FinalizeApprovalPreparation.ps1'
$outputRelative = 'Tools/WorktreeCli/Platforms/VisualStudio2026/Output'

# A session case whose primary holds a nonempty WorktreeCli.exe, ignored, that the session's Output link targets.
function New-PrepCase([string] $Name) {
	$c = New-SessionCase $Name @{ '.gitignore' = "Temp/`n$outputRelative`n"; 'a.txt' = "a`n" }
	New-Item -ItemType Directory -Force (Join-Path $c.Primary $outputRelative) | Out-Null
	Write-Text (Join-Path $c.Primary "$outputRelative/WorktreeCli.exe") "scratch`n"
	$link = Join-Path $c.Session $outputRelative
	New-Item -ItemType Directory -Force (Split-Path $link) | Out-Null
	New-Item -ItemType Junction -Path $link -Target (Join-Path $c.Primary $outputRelative) | Out-Null
	return $c
}
function Add-Commit([string] $Repo, [string] $Path, [string] $Text) {
	Write-Text (Join-Path $Repo $Path) $Text
	git -C $Repo add -A; git -C $Repo commit -q -m "edit $Path"
	return (git -C $Repo rev-parse HEAD).Trim()
}
function Invoke-Prepare([object] $Case, [string[]] $Extra = @()) {
	$branch = (git -C $Case.Session branch --show-current).Trim()
	$out = & pwsh -NoProfile -NonInteractive -File $prepareScript -CurrentWorktree $Case.Session -PrimaryWorktree $Case.Primary `
		-CurrentBranch $branch -PrimaryBranch main -ExpectedCurrentTip (git -C $Case.Session rev-parse HEAD).Trim() `
		-ExpectedPrimaryTip (git -C $Case.Primary rev-parse main).Trim() @Extra 2>$null
	$code = $LASTEXITCODE
	$text = "$($out -join "`n")".Trim()
	"prepare exit $code`: $text" | Out-Host
	$json = $null
	try { $json = $text | ConvertFrom-Json } catch { $json = $null }
	return [pscustomobject] @{ Code = $code; Json = $json }
}

'## (a)primary rewritten under the session baseline'
$a = New-PrepCase 'rewrite'
[void] (Add-Commit $a.Primary 'p1.txt' "p1`n")
$preRewrite = Add-Commit $a.Primary 'p2.txt' "p2`n"
git -C $a.Session merge -q --ff-only $preRewrite
git -C $a.Session config --worktree brokenengine.session.baseline $preRewrite
[void] (Add-Commit $a.Session 's1.txt' "s1`n")
git -C $a.Primary reset -q --soft $a.B0
git -C $a.Primary commit -q -m rewritten
$sessionRef = "refs/heads/$((git -C $a.Session branch --show-current).Trim())"
$before = (git -C $a.Session rev-parse $sessionRef).Trim()
$r = Invoke-Prepare $a
$after = (git -C $a.Session rev-parse $sessionRef).Trim()
Assert ($r.Code -eq 2 -and $null -ne $r.Json -and $r.Json.status -eq 'blocked' -and $r.Json.code -eq 'git.baseline-not-in-primary') 'rewrite: exit 2, blocked, git.baseline-not-in-primary'
Assert ($null -ne $r.Json -and $r.Json.message -match 'Repair-SessionForkPoint\.ps1') 'rewrite: the message names Repair-SessionForkPoint.ps1'
Assert ($after -ceq $before -and $null -ne $r.Json -and $r.Json.squash.refUpdated -is [bool] -and -not $r.Json.squash.refUpdated -and $r.Json.squash.rollback -eq 'not-required') 'rewrite: session ref unchanged, refUpdated false, rollback not-required'

'## (b)one session commit over an independently advanced primary'
$b = New-PrepCase 'advanced'
[void] (Add-Commit $b.Session 's1.txt' "s1`n")
[void] (Add-Commit $b.Primary 'p1.txt' "p1`n")
$r = Invoke-Prepare $b
Assert ($r.Code -eq 0 -and $null -ne $r.Json -and $r.Json.status -eq 'pass' -and $r.Json.code -eq 'ok' -and $r.Json.squash.disposition -eq 'one-commit-no-op') 'advanced: pass, ok, one-commit-no-op'
Assert ($null -ne $r.Json -and $r.Json.candidate.parent -ceq $b.B0) 'advanced: candidate.parent is the fork point'

'## (c)two session commits'
$c = New-PrepCase 'squash'
[void] (Add-Commit $c.Session 's1.txt' "s1`n")
[void] (Add-Commit $c.Session 's2.txt' "s2`n")
$r = Invoke-Prepare $c
Assert ($r.Code -eq 0 -and $null -ne $r.Json -and $r.Json.status -eq 'pass' -and $r.Json.code -eq 'ok' -and $r.Json.squash.disposition -eq 'squashed') 'squash: pass, ok, squashed'

'## (d)one session commit with -CommitMessageFile'
$d = New-PrepCase 'message'
[void] (Add-Commit $d.Session 's1.txt' "s1`n")
$messageFile = Join-Path $ScratchRoot 'message.txt'
Write-Text $messageFile "Replacement message`n"
$r = Invoke-Prepare $d @('-CommitMessageFile', $messageFile)
Assert ($r.Code -eq 0 -and $null -ne $r.Json -and $r.Json.status -eq 'pass' -and $r.Json.code -eq 'ok' -and $r.Json.squash.disposition -eq 'message-replaced') 'message: pass, ok, message-replaced'

'## (e)primary rewritten under the session baseline, then its reflog expired'
$e = New-PrepCase 'expired'
[void] (Add-Commit $e.Primary 'p1.txt' "p1`n")
$preRewrite = Add-Commit $e.Primary 'p2.txt' "p2`n"
git -C $e.Session merge -q --ff-only $preRewrite
git -C $e.Session config --worktree brokenengine.session.baseline $preRewrite
[void] (Add-Commit $e.Session 's1.txt' "s1`n")
git -C $e.Primary reset -q --soft $e.B0
git -C $e.Primary commit -q -m rewritten
git -C $e.Primary reflog expire --expire=all refs/heads/main
Import-Module (Join-Path $script:Wt '.agents/scripts/AgentWorktreeSession.psm1') -Force -DisableNameChecking
$context = Get-AgentWorktreeSessionContext -Worktree $e.Session
Assert ($context.OrphanedBaseline -ceq $preRewrite -and $context.Baseline -ceq $e.B0) 'expired: context reports OrphanedBaseline as the pre-rewrite tip and Baseline as the fork point'
$sessionRef = "refs/heads/$((git -C $e.Session branch --show-current).Trim())"
$before = (git -C $e.Session rev-parse $sessionRef).Trim()
$r = Invoke-Prepare $e
$after = (git -C $e.Session rev-parse $sessionRef).Trim()
Assert ($r.Code -eq 2 -and $null -ne $r.Json -and $r.Json.status -eq 'blocked' -and $r.Json.code -eq 'git.baseline-not-in-primary') 'expired: exit 2, blocked, git.baseline-not-in-primary'
Assert ($null -ne $r.Json -and $r.Json.message.Contains($preRewrite) -and $r.Json.message -match 'Repair-SessionForkPoint\.ps1') 'expired: the message names the pre-rewrite tip and Repair-SessionForkPoint.ps1'
Assert ($after -ceq $before -and $null -ne $r.Json -and $r.Json.squash.refUpdated -is [bool] -and -not $r.Json.squash.refUpdated -and $r.Json.squash.rollback -eq 'not-required') 'expired: session ref unchanged, refUpdated false, rollback not-required'
