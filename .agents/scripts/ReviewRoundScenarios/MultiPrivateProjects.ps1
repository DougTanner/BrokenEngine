# Multi-private-project scenarios:
# (a) two nested private repos (Coretide and CoretideSurvivors) with same-named relative paths and different bytes
#     inventory under v4 keyed privateProjects, snapshot with Private-Project trailers, read frozen historical bytes
#     after HEAD moves, and freeze private-project membership so a clone added post-freeze is never read at the old head;
# (b) tracked-directory exclusion, unborn-HEAD error handling, and Reset-AgentWorktree.ps1 refusal on a dirty or ahead
#     second private clone before any HEAD or review ref moves;
# (c) two-private-project landing with no engine commit under one lease, including second-project failure and retry
#     without premature review-chain deletion.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')

$commonModule = [WildcardPattern]::Escape((Join-Path $script:Wt '.agents/scripts/AgentScriptCommon.psm1'))
$privateProjectScript = Join-Path $script:Wt '.agents/skills/finalize-changes/scripts/Invoke-FinalizePrivateProject.ps1'
$resetScript = Join-Path $script:Wt '.agents/skills/reset-worktree/scripts/Reset-AgentWorktree.ps1'
$outputRelative = 'Tools/WorktreeCli/Platforms/VisualStudio2026/Output'
$realCli = Join-Path $script:Wt "$outputRelative/WorktreeCli.exe"

function New-PrivateClone([string] $PrimaryEngine, [string] $SessionEngine, [string] $ProjectName, [hashtable] $Files) {
	$primaryProj = Join-Path $PrimaryEngine "Projects/$ProjectName"
	New-ScratchRepo $primaryProj
	foreach ($path in $Files.Keys) {
		$full = Join-Path $primaryProj $path
		New-Item -ItemType Directory -Force (Split-Path $full) | Out-Null
		Write-Text $full $Files[$path]
	}
	git -C $primaryProj add -A
	git -C $primaryProj commit -q -m seed
	$sessionProj = Join-Path $SessionEngine "Projects/$ProjectName"
	git clone -q -c core.autocrlf=false $primaryProj $sessionProj 2>$null
	git -C $sessionProj config user.name scratch
	git -C $sessionProj config user.email scratch@example.invalid
	return [pscustomobject]@{ Primary = $primaryProj; Session = $sessionProj }
}

function Write-ApprovalReceipt([string] $Path, [string] $PrimaryRepo, [string] $ApprovedSha) {
	$payload = [ordered]@{
		schemaVersion = 'broken-engine-finalize-approval-review/v2'
		status = 'opened'
		approvedTip = $ApprovedSha
		reviewedRepository = [IO.Path]::GetFullPath($PrimaryRepo)
		reviewedPatchId = 'test-patch-id'
		reviewedChanges = 'test-changes'
	}
	Write-Text $Path ($payload | ConvertTo-Json -Compress)
}

'# (a) Two private repos with same-named paths, frozen historical bytes, and frozen membership'
$primaryA = New-Case 'multi-a-primary' @{
	'doc.md' = "# Doc`n"
	'Projects/TrackedDemo/notes.md' = "# Tracked`n"
}
$bA = (git -C $primaryA rev-parse HEAD).Trim()
$ctA = New-PrivateClone $primaryA $primaryA 'Coretide' @{ 'notes.md' = "# Coretide base`n" }
# Re-clone into a separate session checkout so primary/session are distinct.
$sessionA = Join-Path $ScratchRoot 'multi-a-session'
git -C $primaryA config --local extensions.worktreeConfig true
$idA = [guid]::NewGuid().ToString()
git -C $primaryA worktree add -q -b "claude/$idA" $sessionA $bA 2>$null
git -C $sessionA config --worktree brokenengine.session.targetBranch main
git -C $sessionA config --worktree brokenengine.session.baseline $bA

$cloneCtA = Join-Path $sessionA 'Projects/Coretide'
git clone -q -c core.autocrlf=false $ctA.Primary $cloneCtA 2>$null
git -C $cloneCtA config user.name scratch; git -C $cloneCtA config user.email scratch@example.invalid
Write-Text "$cloneCtA/notes.md" "# Coretide round 1`n"

# Round 1: only Coretide exists at freeze time.
$s1 = Start-Round $sessionA $bA 2 @('-Landing')
$r1Sha = $s1.Sha
Assert ($s1.Code -eq 0 -and $null -ne $r1Sha) 'round 1 freezes with only Coretide present'
[void] (Close-Round $sessionA $r1Sha ($s1.Template -replace '<severity>', 'none'))

# Add CoretideSurvivors AFTER round 1 freeze.
$csA = New-PrivateClone $primaryA $sessionA 'CoretideSurvivors' @{ 'notes.md' = "# Survivors base`n" }
$cloneCsA = $csA.Session
Write-Text "$cloneCsA/notes.md" "# Survivors round 2`n"

# Reading historical round 1 snapshot MUST freeze membership to ONLY Coretide (PA-F-003).
$inv1Path = Join-Path $ScratchRoot 'inv-r1.json'
& pwsh -NoProfile -NonInteractive -File $script:InventoryCli -RepositoryRoot $sessionA -Baseline $bA -Head $r1Sha -OutputPath $inv1Path 2>&1 | Out-Null
$inv1 = Get-Content -Raw -LiteralPath $inv1Path | ConvertFrom-Json
$r1Keys = @($inv1.privateProjects.PSObject.Properties.Name)
Assert ($inv1.schemaVersion -ceq 'broken-engine-session-change-inventory/v4') 'v4 schemaVersion emitted'
Assert (($r1Keys -join ',') -ceq 'Coretide') "round 1 snapshot freezes private-project membership to Coretide only (got: $($r1Keys -join ','))"
Assert (@($inv1.entries | Where-Object { $_.path -ceq 'Projects/CoretideSurvivors/notes.md' }).Count -eq 0) 'post-freeze CoretideSurvivors clone is absent from round 1 historical inventory'

# Round 2: both Coretide and CoretideSurvivors exist with same-named notes.md and different bytes.
$s2 = Start-Round $sessionA $bA 2 @('-Landing')
$r2Sha = $s2.Sha
$r2Msg = (git -C $sessionA log -1 --format=%B $r2Sha | Out-String)
$ctTip2 = Get-RefTip $cloneCtA
$csTip2 = Get-RefTip $cloneCsA
Assert ($s2.Code -eq 0 -and $r2Msg -match "(?m)^Private-Project: Coretide $ctTip2 [0-9a-f]{40}\r?$" -and $r2Msg -match "(?m)^Private-Project: CoretideSurvivors $csTip2 [0-9a-f]{40}\r?$") 'round 2 emits combined Private-Project trailers for both clones'
[void] (Close-Round $sessionA $r2Sha ($s2.Template -replace '<severity>', 'none'))

# Move both clones' HEADs after round 2 freeze, then read round 2 historical inventory.
Write-Text "$cloneCtA/notes.md" "# Coretide moved`n"
git -C $cloneCtA commit -q -am 'ct moved'
Write-Text "$cloneCsA/notes.md" "# Survivors moved`n"
git -C $cloneCsA commit -q -am 'cs moved'
$inv2Path = Join-Path $ScratchRoot 'inv-r2.json'
& pwsh -NoProfile -NonInteractive -File $script:InventoryCli -RepositoryRoot $sessionA -Baseline $bA -Head $r2Sha -OutputPath $inv2Path 2>&1 | Out-Null
$inv2 = Get-Content -Raw -LiteralPath $inv2Path | ConvertFrom-Json
$r2Keys = @($inv2.privateProjects.PSObject.Properties.Name)
$ctEntry = @($inv2.entries | Where-Object { $_.path -ceq 'Projects/Coretide/notes.md' }) | Select-Object -First 1
$csEntry = @($inv2.entries | Where-Object { $_.path -ceq 'Projects/CoretideSurvivors/notes.md' }) | Select-Object -First 1
Assert (($r2Keys -join ',') -ceq 'Coretide,CoretideSurvivors') "round 2 privateProjects keys ordered ordinally ($($r2Keys -join ','))"
$expectedCtSha256 = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([Text.Encoding]::UTF8.GetBytes("# Coretide round 1`n"))).ToLowerInvariant()
$expectedCsSha256 = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([Text.Encoding]::UTF8.GetBytes("# Survivors round 2`n"))).ToLowerInvariant()
Assert ($null -ne $ctEntry -and $null -ne $csEntry -and $ctEntry.current.sha256 -ceq $expectedCtSha256 -and $csEntry.current.sha256 -ceq $expectedCsSha256) 'same-named notes.md in both private repos carry exact frozen round-2 SHA-256 hashes (not live moved HEADs)'
$ctFrozenBytes = (git -C $cloneCtA show "${ctTip2}:notes.md").Trim()
$csFrozenBytes = (git -C $cloneCsA show "${csTip2}:notes.md").Trim()
Assert ($ctFrozenBytes -ceq '# Coretide round 1' -and $csFrozenBytes -ceq '# Survivors round 2') 'frozen snapshot bytes remain intact after both clones move HEAD'

'# (b) Tracked-directory exclusion, unborn-HEAD error, and Reset-AgentWorktree.ps1 preflight refusal'
$discovered = @(pwsh -NoProfile -NonInteractive -Command "Import-Module $(ConvertTo-Literal $commonModule); (Get-AgentPrivateProjectRepositories $(ConvertTo-Literal $sessionA)) | ForEach-Object Name")
Assert (($discovered -join ',') -ceq 'Coretide,CoretideSurvivors') "TrackedDemo excluded; discovered private repos: $($discovered -join ',')"

# Unborn-HEAD private repo returns clear error (inventory.unborn-head).
$unbornEngine = New-Case 'multi-unborn' @{ 'doc.md' = "# Doc`n" }
$unbornBase = (git -C $unbornEngine rev-parse HEAD).Trim()
$unbornProj = Join-Path $unbornEngine 'Projects/UnbornProj'
New-ScratchRepo $unbornProj
$unbornOut = Join-Path $ScratchRoot 'inv-unborn.json'
& pwsh -NoProfile -NonInteractive -File $script:InventoryCli -RepositoryRoot $unbornEngine -Baseline $unbornBase -OutputPath $unbornOut 2>&1 | Out-Null
$unbornJson = Get-Content -Raw -LiteralPath $unbornOut | ConvertFrom-Json
Assert ($unbornJson.status -ceq 'blocked' -and $unbornJson.code -ceq 'inventory.unborn-head' -and $unbornJson.message -match 'no initial commit') "unborn-HEAD private repo fails cleanly ($($unbornJson.code))"

# Reset-AgentWorktree.ps1 refuses when second private clone is dirty or ahead BEFORE moving any HEAD or review ref.
$primaryReset = New-Case 'multi-reset-primary' @{ 'doc.md' = "# Doc`n" }
$bReset0 = (git -C $primaryReset rev-parse HEAD).Trim()
git -C $primaryReset config --local extensions.worktreeConfig true
$idReset = [guid]::NewGuid().ToString()
$sessionReset = Join-Path $ScratchRoot 'multi-reset-session'
git -C $primaryReset worktree add -q -b "claude/$idReset" $sessionReset $bReset0 2>$null
git -C $sessionReset config --worktree brokenengine.session.targetBranch main
git -C $sessionReset config --worktree brokenengine.session.baseline $bReset0
$ctReset = New-PrivateClone $primaryReset $sessionReset 'Coretide' @{ 'a.txt' = "a`n" }
$csReset = New-PrivateClone $primaryReset $sessionReset 'CoretideSurvivors' @{ 'b.txt' = "b`n" }
# Advance primary so session HEAD is behind primary tip, and create review refs in all 3 repos.
Write-Text "$primaryReset/doc.md" "# Doc primary`n"
git -C $primaryReset commit -q -am 'primary advance'
git -C $sessionReset update-ref refs/worktree/review-rounds HEAD
git -C $ctReset.Session update-ref refs/worktree/review-rounds HEAD
git -C $csReset.Session update-ref refs/worktree/review-rounds HEAD

$ctResetHead0 = (git -C $ctReset.Session rev-parse HEAD).Trim()
$csResetHead0 = (git -C $csReset.Session rev-parse HEAD).Trim()
$engineRef0 = Get-RefTip $sessionReset
$ctRef0 = Get-RefTip $ctReset.Session
$csRef0 = Get-RefTip $csReset.Session

# Dirty second clone:
Write-Text "$($csReset.Session)/b.txt" "b dirty`n"
$pDirty = Start-Process pwsh -WorkingDirectory $sessionReset -Wait -PassThru -NoNewWindow -ArgumentList @('-NoProfile', '-NonInteractive', '-File', "`"$resetScript`"")
Assert ($pDirty.ExitCode -ne 0 -and (git -C $sessionReset rev-parse HEAD).Trim() -ceq $bReset0 -and (git -C $ctReset.Session rev-parse HEAD).Trim() -ceq $ctResetHead0 -and (git -C $csReset.Session rev-parse HEAD).Trim() -ceq $csResetHead0 -and (Get-RefTip $sessionReset) -ceq $engineRef0 -and (Get-RefTip $ctReset.Session) -ceq $ctRef0 -and (Get-RefTip $csReset.Session) -ceq $csRef0) 'Reset-AgentWorktree refuses dirty second clone before moving any HEAD or review ref'

# Ahead second clone:
git -C $csReset.Session commit -q -am 'unlanded second clone commit'
$csResetHeadAhead = (git -C $csReset.Session rev-parse HEAD).Trim()
$pAhead = Start-Process pwsh -WorkingDirectory $sessionReset -Wait -PassThru -NoNewWindow -ArgumentList @('-NoProfile', '-NonInteractive', '-File', "`"$resetScript`"")
Assert ($pAhead.ExitCode -ne 0 -and (git -C $sessionReset rev-parse HEAD).Trim() -ceq $bReset0 -and (git -C $ctReset.Session rev-parse HEAD).Trim() -ceq $ctResetHead0 -and (git -C $csReset.Session rev-parse HEAD).Trim() -ceq $csResetHeadAhead -and (Get-RefTip $sessionReset) -ceq $engineRef0 -and (Get-RefTip $ctReset.Session) -ceq $ctRef0 -and (Get-RefTip $csReset.Session) -ceq $csRef0) 'Reset-AgentWorktree refuses ahead second clone before moving any HEAD or review ref'

'# (c) Two-private-project landing with no engine commit, mid-batch failure, and retry (with Plan claim)'
$primaryC = New-Case 'multi-land-primary' @{
	'.gitignore' = "Temp/`nProjects/Coretide/`nProjects/CoretideSurvivors/`n$outputRelative`n"
	'doc.md' = "# Doc`n"
	'Documents/Plans/Area/BatchClaimTest.md' = "<!-- broken-engine-plan/v2 {`"createdUtc`":`"2026-01-01T00:00:00.000Z`",`"dependsOn`":[]} -->`n# Batch Claim Test`n"
}
$bC = (git -C $primaryC rev-parse HEAD).Trim()
git -C $primaryC config --local extensions.worktreeConfig true
New-Item -ItemType Directory -Force (Join-Path $primaryC $outputRelative) | Out-Null
Copy-Item -LiteralPath $realCli -Destination (Join-Path $primaryC "$outputRelative/WorktreeCli.exe")
$idC = [guid]::NewGuid().ToString()
$sessionC = Join-Path $ScratchRoot 'multi-land-session'
git -C $primaryC worktree add -q -b "claude/$idC" $sessionC $bC 2>$null
git -C $sessionC config --worktree brokenengine.session.targetBranch main
git -C $sessionC config --worktree brokenengine.session.baseline $bC
New-Item -ItemType Junction -Path (Join-Path $sessionC $outputRelative) -Target (Join-Path $primaryC $outputRelative) | Out-Null

$ctC = New-PrivateClone $primaryC $sessionC 'Coretide' @{ 'notes.md' = "# Coretide`n" }
$csC = New-PrivateClone $primaryC $sessionC 'CoretideSurvivors' @{ 'notes.md' = "# Survivors`n" }

# Claim a Plan before editing/preparing commits (while clones match primary HEAD).
$commonC = (git -C $sessionC rev-parse --path-format=absolute --git-common-dir).Trim()
$cliC = Join-Path $primaryC "$outputRelative/WorktreeCli.exe"
$planClaimOut = (& $cliC plan claim-next --repo $commonC --primary-worktree $primaryC --worktree $sessionC --branch "claude/$idC" --owner $idC --session $idC --plan 'Documents/Plans/Area/BatchClaimTest.md' 2>&1 | Out-String)
if ($LASTEXITCODE -ne 0) { throw "plan claim-next failed: $planClaimOut" }
$planClaimJson = $planClaimOut | ConvertFrom-Json
Assert ($planClaimJson.code -ceq 'claimed') "initial Plan claim succeeded ($($planClaimJson.code): $planClaimOut)"

Write-Text "$($ctC.Session)/notes.md" "# Coretide landed`n"
Write-Text "$($csC.Session)/notes.md" "# Survivors landed`n"

# Complete review round covering both private clones.
$sC = Start-Round $sessionC $bC 2 @('-Landing')
[void] (Close-Round $sessionC $sC.Sha ($sC.Template -replace '<severity>', 'none'))

# Prepare both commits.
$msgCt = Join-Path $ScratchRoot 'msg-ct.txt'; Write-Text $msgCt "Coretide change`n"
$msgCs = Join-Path $ScratchRoot 'msg-cs.txt'; Write-Text $msgCs "Survivors change`n"
$prepCt = (& pwsh -NoProfile -NonInteractive -File $privateProjectScript -Prepare -CurrentWorktree $sessionC -Project Coretide -CommitMessageFile $msgCt | ConvertFrom-Json)
$prepCs = (& pwsh -NoProfile -NonInteractive -File $privateProjectScript -Prepare -CurrentWorktree $sessionC -Project CoretideSurvivors -CommitMessageFile $msgCs | ConvertFrom-Json)
Assert ($prepCt.status -ceq 'pass' -and $prepCs.status -ceq 'pass') 'both private projects prepared cleanly'

$recCt = Join-Path $ScratchRoot 'rec-ct.json'; Write-ApprovalReceipt $recCt $ctC.Primary $prepCt.commit
$recCs = Join-Path $ScratchRoot 'rec-cs.json'; Write-ApprovalReceipt $recCs $csC.Primary $prepCs.commit

# Acquire one landing lease for the batch.
$ownerToken = "multi-land-$idC"
$leaseOut = & $cliC lock claim --repo $commonC --owner $ownerToken --session $idC --worktree $sessionC --lease-seconds 60 --wait-seconds 10 --poll-milliseconds 100 2>&1
if ($LASTEXITCODE -ne 0) { throw "lock claim failed: $leaseOut" }
try {
	# Advance CoretideSurvivors primary on a disjoint path BEFORE the injected failure so the fixture exercises
	# verified rebase, Restore-RebasedProjects on failure, and retry landing with the changed rebased SHA (CR-08).
	Write-Text "$($csC.Primary)/upstream-disjoint.txt" "upstream`n"
	git -C $csC.Primary add -A
	git -C $csC.Primary commit -q -m 'upstream disjoint'
	$csPrimaryMoved = (git -C $csC.Primary rev-parse HEAD).Trim()

	$specs = @("Coretide|$($prepCt.commit)|$recCt", "CoretideSurvivors|$($prepCs.commit)|$recCs")
	$landCmd = "& $(ConvertTo-Literal $privateProjectScript) -Land -CurrentWorktree $(ConvertTo-Literal $sessionC) -PrimaryWorktree $(ConvertTo-Literal $primaryC) -OwnerToken $(ConvertTo-Literal $ownerToken) -ReleasePlanClaim -ProjectSpec $(ConvertTo-Literal $specs[0]),$(ConvertTo-Literal $specs[1])"
	$batchMarker = Join-Path $commonC 'worktree-landing-batch.lock'

	# Simulate mid-batch failure on second project via main.lock in CoretideSurvivors primary.
	$csLockFile = Join-Path $csC.Primary '.git/refs/heads/main.lock'
	Write-Text $csLockFile 'lock'
	$landFail = (& pwsh -NoProfile -NonInteractive -Command $landCmd | ConvertFrom-Json)
	Assert ($landFail.status -ceq 'blocked' -and $landFail.code -ceq 'primary.advance-failed') "second-project mid-batch failure returns primary.advance-failed ($($landFail.code))"
	Assert ($landFail.projects.Coretide.status -ceq 'landed' -and $landFail.projects.Coretide.commit -ceq $prepCt.commit) 'first project landed proof is recorded in projects on partial failure'
	Assert ((git -C $csC.Session rev-parse HEAD).Trim() -ceq $prepCs.commit) 'rebased second-project clone was restored to its approved commit after mid-batch advance failure'
	Assert (Test-Path -LiteralPath $batchMarker -PathType Leaf) 'incomplete-batch marker remains present after partial batch failure'
	Assert (-not $landFail.planClaim.released) 'Plan claim is not released on partial batch failure'
	$claimDuringFail = (& $cliC plan claim-status --repo $commonC --worktree $sessionC --owner $idC --session $idC | ConvertFrom-Json)
	Assert ($claimDuringFail.code -ceq 'claimed') "Plan claim remains held in scheduler after partial batch failure ($($claimDuringFail.code))"
	Assert ((git -C $ctC.Primary rev-parse HEAD).Trim() -ceq $prepCt.commit) 'first project advanced primary before second project failed'
	Assert ((git -C $csC.Primary rev-parse HEAD).Trim() -ceq $csPrimaryMoved) 'second project primary stayed at its disjoint upstream commit on failure'
	Assert ($null -ne (Get-RefTip $sessionC) -and $null -ne (Get-RefTip $ctC.Session) -and $null -ne (Get-RefTip $csC.Session)) 'review-round chains stay intact across all repos after partial batch failure'

	# CR-33: same-session subset retry (Coretide only while CoretideSurvivors is still pending) must block with
	# landing-batch.project-mismatch and preserve marker, Plan claim, and review-round refs.
	$subsetCmd = "& $(ConvertTo-Literal $privateProjectScript) -Land -CurrentWorktree $(ConvertTo-Literal $sessionC) -PrimaryWorktree $(ConvertTo-Literal $primaryC) -OwnerToken $(ConvertTo-Literal $ownerToken) -ReleasePlanClaim -ProjectSpec $(ConvertTo-Literal $specs[0])"
	$subsetRes = (& pwsh -NoProfile -NonInteractive -Command $subsetCmd | ConvertFrom-Json)
	Assert ($subsetRes.status -ceq 'blocked' -and $subsetRes.code -ceq 'landing-batch.project-mismatch') "same-session subset retry refuses with landing-batch.project-mismatch ($($subsetRes.status) $($subsetRes.code))"
	Assert (Test-Path -LiteralPath $batchMarker -PathType Leaf) 'incomplete-batch marker stays intact on subset retry refusal'
	$claimAfterSubset = (& $cliC plan claim-status --repo $commonC --worktree $sessionC --owner $idC --session $idC | ConvertFrom-Json)
	Assert ($claimAfterSubset.code -ceq 'claimed') "Plan claim remains held after subset retry refusal ($($claimAfterSubset.code))"
	Assert ($null -ne (Get-RefTip $sessionC) -and $null -ne (Get-RefTip $ctC.Session) -and $null -ne (Get-RefTip $csC.Session)) 'review-round chains stay intact after subset retry refusal'

	# Remove lock without resetting primary (proving failed advance left primary clean).
	# First prove CR-26 refuses a dirty already-landed primary checkout before releasing marker/claim/refs;
	# then simulate an interrupted advance (HEAD at landed commit, index/worktree still at parent), prove VS002
	# refuses a later project's dirty primary BEFORE repairing Coretide's primary checkout, and finally prove retry
	# reconciles the interrupted checkout cleanly and lands rebased CoretideSurvivors.
	Assert ((git -C $csC.Primary status --porcelain -z --untracked-files=all).Length -eq 0) 'failed second-project advance left primary checkout clean with no manual reset'
	Remove-Item -LiteralPath $csLockFile -Force
	$dirtyMarkerFile = Join-Path $ctC.Primary 'untracked-after-land.txt'
	Write-Text $dirtyMarkerFile "ok`n"
	$landDirtyRefuse = (& pwsh -NoProfile -NonInteractive -Command $landCmd | ConvertFrom-Json)
	Assert ($landDirtyRefuse.status -ceq 'blocked' -and $landDirtyRefuse.code -ceq 'primary.dirty') "batch retry refuses dirty already-landed Coretide primary ($($landDirtyRefuse.status) $($landDirtyRefuse.code))"
	Assert (Test-Path -LiteralPath $batchMarker -PathType Leaf) 'incomplete-batch marker stays intact when retry refuses dirty primary'
	Remove-Item -LiteralPath $dirtyMarkerFile -Force
	git -C $ctC.Primary read-tree -m -u $prepCt.commit "$($prepCt.commit)^1"
	$csDirtyFile = Join-Path $csC.Primary 'untracked-blocks-repair.txt'
	Write-Text $csDirtyFile "block`n"
	$landDeferRefuse = (& pwsh -NoProfile -NonInteractive -Command $landCmd | ConvertFrom-Json)
	Assert ($landDeferRefuse.status -ceq 'blocked' -and $landDeferRefuse.code -ceq 'primary.dirty') "batch retry blocks on dirty second project before repairing first project ($($landDeferRefuse.status) $($landDeferRefuse.code))"
	Assert ((git -C $ctC.Primary status --porcelain -z --untracked-files=all).Length -ne 0 -and ((Get-Content -LiteralPath (Join-Path $ctC.Primary 'notes.md') -Raw) -notmatch 'Coretide landed')) 'VS002: interrupted Coretide primary checkout remains unmutated when later project preflight fails'
	Remove-Item -LiteralPath $csDirtyFile -Force
	$landRetry = (& pwsh -NoProfile -NonInteractive -Command $landCmd | ConvertFrom-Json)
	Assert ($landRetry.status -ceq 'landed' -and $landRetry.projects.Coretide.status -ceq 'already-landed' -and $landRetry.projects.CoretideSurvivors.status -ceq 'landed') "batch retry reconciles interrupted Coretide and lands rebased CoretideSurvivors ($($landRetry.status) $($landRetry.code) $($landRetry.message))"
	Assert ((git -C $ctC.Primary status --porcelain -z --untracked-files=all).Length -eq 0 -and ((Get-Content -LiteralPath (Join-Path $ctC.Primary 'notes.md') -Raw) -cmatch 'Coretide landed')) 'interrupted Coretide primary checkout was reconciled cleanly to landed tree'
	Assert ($landRetry.projects.CoretideSurvivors.commit -cne $prepCs.commit) 'rebased CoretideSurvivors landed with a changed SHA'
	Assert (-not (Test-Path -LiteralPath $batchMarker -PathType Leaf)) 'incomplete-batch marker is removed after full batch lands'
	Assert ($landRetry.planClaim.released) 'Plan claim is reported released after full batch lands'
	$claimAfterRetry = (& $cliC plan claim-status --repo $commonC --worktree $sessionC --owner $idC --session $idC | ConvertFrom-Json)
	Assert ($claimAfterRetry.code -ceq 'none') "Plan claim is released in scheduler after full batch lands ($($claimAfterRetry.code))"
	Assert ((git -C $csC.Primary rev-parse HEAD).Trim() -ceq $landRetry.projects.CoretideSurvivors.commit) 'second project primary advanced to the verified rebased commit on retry'
	Assert (Test-Path -LiteralPath (Join-Path $csC.Primary 'upstream-disjoint.txt') -PathType Leaf) 'disjoint upstream commit preserved in second project primary after rebased retry'
	Assert ($null -eq (Get-RefTip $sessionC) -and $null -eq (Get-RefTip $ctC.Session) -and $null -eq (Get-RefTip $csC.Session)) 'review-round chains deleted across engine and both private clones only after full batch lands'
}
finally {
	& $cliC plan unclaim --repo $commonC --worktree $sessionC --owner $idC --session $idC 2>&1 | Out-Null
	& $cliC lock release --repo $commonC --owner $ownerToken 2>&1 | Out-Null
}

'# (d) Mixed 1-private + engine marker retention, foreign marker preservation, multi-commit refusal, and rebase project name'
$primaryD = New-Case 'multi-mixed-primary' @{
	'.gitignore' = "Temp/`nProjects/Coretide/`n$outputRelative`n"
	'doc.md' = "# Doc`n"
}
$bD = (git -C $primaryD rev-parse HEAD).Trim()
git -C $primaryD config --local extensions.worktreeConfig true
New-Item -ItemType Directory -Force (Join-Path $primaryD $outputRelative) | Out-Null
Copy-Item -LiteralPath $realCli -Destination (Join-Path $primaryD "$outputRelative/WorktreeCli.exe")
$idD = [guid]::NewGuid().ToString()
$sessionD = Join-Path $ScratchRoot 'multi-mixed-session'
git -C $primaryD worktree add -q -b "claude/$idD" $sessionD $bD 2>$null
git -C $sessionD config --worktree brokenengine.session.targetBranch main
git -C $sessionD config --worktree brokenengine.session.baseline $bD
New-Item -ItemType Junction -Path (Join-Path $sessionD $outputRelative) -Target (Join-Path $primaryD $outputRelative) | Out-Null

$ctD = New-PrivateClone $primaryD $sessionD 'Coretide' @{ 'notes.md' = "# Base`n" }
$commonD = (git -C $sessionD rev-parse --path-format=absolute --git-common-dir).Trim()
$cliD = Join-Path $primaryD "$outputRelative/WorktreeCli.exe"
$batchMarkerD = Join-Path $commonD 'worktree-landing-batch.lock'

# Prepare a 1-private + engine change and complete a review round.
Write-Text "$sessionD/doc.md" "# Doc mixed`n"
git -C $sessionD commit -q -am 'engine mixed'
$engCommitD = (git -C $sessionD rev-parse HEAD).Trim()
Write-Text "$($ctD.Session)/notes.md" "# Coretide mixed`n"
$sD = Start-Round $sessionD $bD 2 @('-Landing')
[void] (Close-Round $sessionD $sD.Sha ($sD.Template -replace '<severity>', 'none'))
$msgCtD = Join-Path $ScratchRoot 'msg-ct-d.txt'; Write-Text $msgCtD "Coretide mixed`n"
$prepCtD = (& pwsh -NoProfile -NonInteractive -File $privateProjectScript -Prepare -CurrentWorktree $sessionD -Project Coretide -CommitMessageFile $msgCtD | ConvertFrom-Json)
$recCtD = Join-Path $ScratchRoot 'rec-ct-d.json'; Write-ApprovalReceipt $recCtD $ctD.Primary $prepCtD.commit
$recEngD = Join-Path $ScratchRoot 'rec-eng-d.json'; Write-ApprovalReceipt $recEngD $primaryD $engCommitD

$ownerD = "multi-mixed-$idD"
$leaseOutD = & $cliD lock claim --repo $commonD --owner $ownerD --session $idD --worktree $sessionD --lease-seconds 60 --wait-seconds 10 --poll-milliseconds 100 2>&1
if ($LASTEXITCODE -ne 0) { throw "lock claim D failed: $leaseOutD" }
try {
	$specD = "Coretide|$($prepCtD.commit)|$recCtD"
	# 1. Multi-commit private clone refusal (ADV011): place an extra local commit beneath a patch-equivalent tip.
	$approvedBaseD = (git -C $ctD.Session rev-parse "$($prepCtD.commit)^").Trim()
	git -C $ctD.Session reset -q --hard $approvedBaseD
	Write-Text "$($ctD.Session)/unapproved-extra.txt" "extra`n"
	git -C $ctD.Session add -A
	git -C $ctD.Session commit -q -m 'unrelated local commit'
	Write-Text "$($ctD.Session)/notes.md" "# Coretide mixed`n"
	git -C $ctD.Session commit -q -am 'reapplied approved patch'
	$multiCommitRes = (& pwsh -NoProfile -NonInteractive -Command "& $(ConvertTo-Literal $privateProjectScript) -Land -CurrentWorktree $(ConvertTo-Literal $sessionD) -PrimaryWorktree $(ConvertTo-Literal $primaryD) -OwnerToken $(ConvertTo-Literal $ownerD) -ProjectSpec $(ConvertTo-Literal $specD) -ApprovedEngineCommit $engCommitD -EngineApprovalReviewResultFile $(ConvertTo-Literal $recEngD)" | ConvertFrom-Json)
	Assert ($multiCommitRes.status -ceq 'blocked' -and $multiCommitRes.code -ceq 'private-project.unapproved-history' -and $multiCommitRes.project -ceq 'Coretide') "multi-commit private clone refused before rebase ($($multiCommitRes.code), project=$($multiCommitRes.project))"
	git -C $ctD.Session reset -q --hard $prepCtD.commit

	# 2. Conflicting rebase refusal names the failed project (VS004).
	$ctPrimaryBeforeConflict = (git -C $ctD.Primary rev-parse HEAD).Trim()
	Write-Text "$($ctD.Primary)/notes.md" "# Upstream conflict`n"
	git -C $ctD.Primary commit -q -am 'upstream conflict'
	$conflictRes = (& pwsh -NoProfile -NonInteractive -Command "& $(ConvertTo-Literal $privateProjectScript) -Land -CurrentWorktree $(ConvertTo-Literal $sessionD) -PrimaryWorktree $(ConvertTo-Literal $primaryD) -OwnerToken $(ConvertTo-Literal $ownerD) -ProjectSpec $(ConvertTo-Literal $specD) -ApprovedEngineCommit $engCommitD -EngineApprovalReviewResultFile $(ConvertTo-Literal $recEngD)" | ConvertFrom-Json)
	Assert ($conflictRes.status -ceq 'blocked' -and $conflictRes.code -ceq 'rebase.conflicted' -and $conflictRes.project -ceq 'Coretide' -and $conflictRes.message -match "Private project 'Coretide':") "rebase conflict refusal names failed project ($($conflictRes.project): $($conflictRes.message))"
	git -C $ctD.Primary reset -q --hard $ctPrimaryBeforeConflict
	git -C $ctD.Session fetch -q

	# 3. 1-private + engine mixed landing creates and retains batch marker for step 10 (CR-18 / VS001 / CXX005 / CR-33).
	$mixedLand = (& pwsh -NoProfile -NonInteractive -Command "& $(ConvertTo-Literal $privateProjectScript) -Land -CurrentWorktree $(ConvertTo-Literal $sessionD) -PrimaryWorktree $(ConvertTo-Literal $primaryD) -OwnerToken $(ConvertTo-Literal $ownerD) -ProjectSpec $(ConvertTo-Literal $specD) -ApprovedEngineCommit $engCommitD -EngineApprovalReviewResultFile $(ConvertTo-Literal $recEngD)" | ConvertFrom-Json)
	Assert ($mixedLand.status -ceq 'landed' -and (Test-Path -LiteralPath $batchMarkerD -PathType Leaf)) '1-private + engine mixed landing creates and retains batch marker until engine advance'
	$markerText = [IO.File]::ReadAllText($batchMarkerD)
	Assert ($markerText -match "(?m)^owner=$([regex]::Escape($ownerD))\r?$" -and $markerText -match "(?m)^session=$([regex]::Escape($idD))\r?$" -and $markerText -match '(?m)^worktree=.+\r?$' -and $markerText -match '(?m)^projects=Coretide\r?$' -and $markerText -match '(?m)^engine=1\r?$') 'batch marker records owner, session, canonical worktree, projects, and engine=1'

	# 4. Already-landed retry with -ApprovedEngineCommit still retains the batch marker; omitting engine blocks (CR-33).
	$mixedRetry = (& pwsh -NoProfile -NonInteractive -Command "& $(ConvertTo-Literal $privateProjectScript) -Land -CurrentWorktree $(ConvertTo-Literal $sessionD) -PrimaryWorktree $(ConvertTo-Literal $primaryD) -OwnerToken $(ConvertTo-Literal $ownerD) -ProjectSpec $(ConvertTo-Literal $specD) -ApprovedEngineCommit $engCommitD -EngineApprovalReviewResultFile $(ConvertTo-Literal $recEngD)" | ConvertFrom-Json)
	Assert ($mixedRetry.status -ceq 'none' -and (Test-Path -LiteralPath $batchMarkerD -PathType Leaf)) 'mixed already-landed retry retains batch marker while engine commit is pending'
	$mixedOmitEngine = (& pwsh -NoProfile -NonInteractive -Command "& $(ConvertTo-Literal $privateProjectScript) -Land -CurrentWorktree $(ConvertTo-Literal $sessionD) -PrimaryWorktree $(ConvertTo-Literal $primaryD) -OwnerToken $(ConvertTo-Literal $ownerD) -ProjectSpec $(ConvertTo-Literal $specD)" | ConvertFrom-Json)
	Assert ($mixedOmitEngine.status -ceq 'blocked' -and $mixedOmitEngine.code -ceq 'landing-batch.project-mismatch' -and (Test-Path -LiteralPath $batchMarkerD -PathType Leaf)) "mixed batch retry omitting engine blocks with landing-batch.project-mismatch and retains marker ($($mixedOmitEngine.status) $($mixedOmitEngine.code))"

	# 5. Foreign-session batch marker refuses an unrelated private landing and is preserved (CXX005 / VS003).
	Write-Text $batchMarkerD "owner=foreign-owner`nsession=foreign-session`nworktree=C:\foreign\worktree`nprojects=Coretide`nengine=0`n"
	$foreignCheck = (& pwsh -NoProfile -NonInteractive -Command "& $(ConvertTo-Literal $privateProjectScript) -Land -CurrentWorktree $(ConvertTo-Literal $sessionD) -PrimaryWorktree $(ConvertTo-Literal $primaryD) -OwnerToken $(ConvertTo-Literal $ownerD) -ProjectSpec $(ConvertTo-Literal $specD)" | ConvertFrom-Json)
	Assert ($foreignCheck.status -ceq 'blocked' -and $foreignCheck.code -ceq 'landing-batch.foreign-marker' -and (Test-Path -LiteralPath $batchMarkerD -PathType Leaf)) "unrelated private landing refuses and preserves foreign-owned batch marker ($($foreignCheck.status) $($foreignCheck.code))"
	Remove-Item -LiteralPath $batchMarkerD -Force
}
finally {
	& $cliD lock release --repo $commonD --owner $ownerD 2>&1 | Out-Null
}
