[CmdletBinding()]
param([string] $Plan,[string] $Tier,[string[]] $Among,[switch] $ResumeRetained,[switch] $UserAuthorizedTakeover,[switch] $AllowAgentCliMismatch)
$ErrorActionPreference='Stop'; Set-StrictMode -Version Latest
$landingWaitClock=[Diagnostics.Stopwatch]::StartNew()
$landingWaitBudgetMs=300000
$landingPollMs=500
# How many existing files two Plans must both name in `## Critical files` or `## In scope` to overlap.
$overlapFileCutoff=5
$phaseMs=[ordered]@{}
$result=[ordered]@{schemaVersion='broken-engine-next-plan-claim-result/v18';status='error';code='internal.error';message='Claim did not run.';nextAction='stop-report-to-user';claim=$null}
$liveClaim=$null
$liveClaimExpiresAt=$null
$releasedHolder=$null
$remoteReleaseFailures=[Collections.Generic.List[string]]::new()
# What the last landing-in-progress answer of plan claim-next said about a moved shared target; blank for any other cause.
$sharedTargetMove=''
# The eligible Plans the last selection left out because they overlap a Plan another session holds (Find-PlanOverlap rows).
$passedOver=@()
function ConvertTo-UtcDateTimeOffset($Value){if($null -eq $Value){return $null};if($Value -is [DateTimeOffset]){return $Value.ToUniversalTime()};if($Value -is [DateTime]){$utc=if($Value.Kind -eq [DateTimeKind]::Unspecified){[DateTime]::SpecifyKind($Value,[DateTimeKind]::Utc)}else{$Value.ToUniversalTime()};return [DateTimeOffset]::new($utc)};$parsed=[DateTimeOffset]::MinValue;if([DateTimeOffset]::TryParse([string]$Value,[Globalization.CultureInfo]::InvariantCulture,[Globalization.DateTimeStyles]::AssumeUniversal,[ref]$parsed)){return $parsed.ToUniversalTime()};return $null}
# Every record of a claim passes through here, so an -Among run stops whichever lookup finds a held Plan its list omits.
function Set-LiveClaim([string]$PlanPath,[string]$State,$ExpiresAt=$null){
	if($hasAmong -and $Among -cnotcontains $PlanPath){Clear-LiveClaim;$result.conflict=[ordered]@{requestedPlan=$Among -join ', ';heldPlan=$PlanPath};if($result.Contains('sync')){Clear-PartialSync};Complete-Claim 2 'blocked' 'claim.plan-mismatch' 'This session already holds a different Plan claim.' 'stop-report-to-user'}
	$script:liveClaim=[ordered]@{claimed=$true;plan=$PlanPath;state=$State};$script:liveClaimExpiresAt=ConvertTo-UtcDateTimeOffset $ExpiresAt;$result.claim=$script:liveClaim
}
function Clear-LiveClaim{$script:liveClaim=$null;$script:liveClaimExpiresAt=$null;$result.claim=$null}
function Sync-LiveClaimLiveness{if($null -ne $script:liveClaim -and $null -ne $script:liveClaimExpiresAt -and [DateTimeOffset]::UtcNow -ge $script:liveClaimExpiresAt){Clear-LiveClaim}}
function Get-ClaimWaitOutcomePhrase([switch]$Capitalize){Sync-LiveClaimLiveness;$phrase=if($null -eq $script:liveClaim){'no Plan was claimed'}elseif([string]$script:liveClaim.state -ceq 'claimed'){'the newly claimed Plan could not finish syncing'}else{'no new Plan was claimed'};if($Capitalize){return $phrase.Substring(0,1).ToUpperInvariant()+$phrase.Substring(1)};return $phrase}
function Get-RetryUntouchedPhrase([string]$Untouched,[string]$RetryUntouched){if($result.Contains('sync')){return "$RetryUntouched (the earlier fast-forward in sync remains applied)"};return $Untouched}
function Complete-PhaseTiming([string]$Phase,[Diagnostics.Stopwatch]$PhaseClock,[int]$SlowPhaseMs=5000){
	$elapsedMs=$PhaseClock.ElapsedMilliseconds
	if($phaseMs.Contains($Phase)){$phaseMs[$Phase]=[long]$phaseMs[$Phase]+$elapsedMs}else{$phaseMs[$Phase]=$elapsedMs}
	if($elapsedMs -ge $SlowPhaseMs){[Console]::Error.WriteLine("NextPlanClaim: phase=$Phase elapsedMs=$elapsedMs totalMs=$($landingWaitClock.ElapsedMilliseconds)")}
}
function Complete-Claim([int]$ExitCode,[string]$Status,[string]$Code,[string]$Message,[string]$NextAction,[Nullable[bool]]$PlanChanged=$null,[Nullable[bool]]$BuildInputsChanged=$null){
	if($Status -cne 'pass'){Sync-LiveClaimLiveness}
	if($null -ne $script:releasedHolder -and -not $result.Contains('holder')){$result.holder=$script:releasedHolder}
	$result.status=$Status;$result.code=$Code;$result.message=$Message
	if($null -ne $result.claim -and $Status -cne 'pass'){$result.message+=" This session's claim on '$($result.claim.plan)' remains held."}
	foreach($failure in $remoteReleaseFailures){$result.message+=" $failure"}
	# A run that passes after reading the layout found no violation other than support-orphan.
	if($Status -ceq 'pass' -and $result.Contains('integrity') -and $result.integrity.totalCount -ne 0){$result.message+=" $($result.integrity.totalCount) support folder(s) stand without their Plan (first: '$($result.integrity.items[0].path)'); report each listed integrity item to the user."}
	$result.nextAction=$NextAction
	$totalMs=$landingWaitClock.ElapsedMilliseconds
	if($Status -cne 'pass' -or $totalMs -ge 15000){
		$phaseSummary=(@($phaseMs.GetEnumerator()|ForEach-Object{"$($_.Key)=$($_.Value)"}) -join ' ')
		if([string]::IsNullOrEmpty($phaseSummary)){$phaseSummary='none'}
		[Console]::Error.WriteLine("NextPlanClaim: exit status=$Status code=$Code totalMs=$totalMs phases=$phaseSummary")
	}
	if($result.Contains('sync')){
		$projectedSync=[ordered]@{to=[string]$result.sync.to}
		if($Status -ceq 'pass' -and $NextAction -ceq 'prepare' -and $null -ne $PlanChanged){$projectedSync.planChanged=[bool]$PlanChanged}
		if($Status -ceq 'pass' -and $NextAction -ceq 'prepare' -and $null -ne $BuildInputsChanged){$projectedSync.buildInputsChanged=[bool]$BuildInputsChanged}
		$result.sync=$projectedSync
	}
	[Console]::Out.Write(($result|ConvertTo-Json -Depth 100 -Compress))
	exit $ExitCode
}
# Keeps a failure to delete a remote claim marker for Complete-Claim to report, once however often the retry loop meets it.
function Add-RemoteReleaseFailure([string]$Lead,[string]$Failure){
	$entry="${Lead}: $($Failure.Trim().TrimEnd('.')). The next claim of a main session on this computer in that repository tries to remove a leftover marker; a shared session's claim of the same Plan replaces it."
	if(-not $remoteReleaseFailures.Contains($entry)){$remoteReleaseFailures.Add($entry)}
}
# Returns the plan unclaim result code, or '' for unusable output, and keeps a remoteFailure for Complete-Claim to report.
function Read-UnclaimCode($Response,[string]$PlanPath){
	try{
		$release=ConvertFrom-NextPlanProcessJson $Response 'plan unclaim'
		if($release.PSObject.Properties.Name -ccontains 'remoteFailure'){Add-RemoteReleaseFailure "Removing the remote claim marker of '$PlanPath' failed earlier in this run" ([string]$release.remoteFailure)}
		return [string]$release.code
	}catch{return ''}
}
# NUL-delimited porcelain v1 emits raw paths, so a path containing a space or a quotable character is never C-quoted;
# a rename or copy record is followed by one extra field holding the original path, and both sides matter because both
# are worktree paths a fast-forward could touch. -IndexOnly keeps only records whose index column is not blank: staged,
# untracked (??), or unmerged.
function Get-DirtyPath([string]$Porcelain,[switch]$IndexOnly){$paths=[Collections.Generic.List[string]]::new();$fields=@($Porcelain -split "`0");$index=0;while($index -lt $fields.Count){$record=$fields[$index];$index++;if($record.Length -lt 4){continue};$state=$record.Substring(0,2);$keep=-not $IndexOnly -or $state[0] -cne [char]' ';if($keep){$paths.Add($record.Substring(3))};if($state.Contains('R') -or $state.Contains('C')){if($index -lt $fields.Count){if($keep){$paths.Add($fields[$index])};$index++}}};return $paths}
function Format-DirtyPath([string[]]$Paths){$text=@($Paths|Select-Object -First 10) -join ', ';if($Paths.Count -gt 10){$text+=" (+$($Paths.Count-10) more)"};return $text}
function Format-PowerShellLiteral([string]$Value){return "'$($Value.Replace("'", "''"))'"}
function Format-LiteralPathspecList([string[]]$Paths){return (@($Paths|ForEach-Object{Format-PowerShellLiteral $_}) -join ' ')}
# Decides whether the uncommitted edits to Overlap, the retained paths the fast-forward of Repository from Head to Target
# also changes, can be carried across it. They cannot under -ResumeRetained, when an overlapping path is untracked or
# staged (IndexPaths), or when a three-way merge of the uncommitted tracked state into Target, with Head as base, conflicts.
# The test moves no ref and changes no staged content or working-tree file, and merge-tree applies the same merge
# attributes the carry's restore does, so a merge=union log keeps both rows in both. A test error stops the run.
function Test-CarryableOverlap([string]$Repository,[string]$Name,[string]$Head,[string]$Target,[string[]]$Overlap,[string[]]$IndexPaths){
	if($ResumeRetained -or @($Overlap|Where-Object{$IndexPaths -ccontains $_}).Count -ne 0){return $false}
	$snapshot=Invoke-NextPlanProcess 'git.exe' @('-C',$Repository,'stash','create') $Repository
	$commit=$snapshot.Stdout.Trim()
	if($snapshot.ExitCode -ne 0 -or $commit.Length -eq 0){Complete-Claim 1 'error' 'claim.session-sync-failed' "Testing whether the uncommitted edits in the $Name merge with its fast-forward failed before anything moved: git stash create exited $($snapshot.ExitCode) and printed $(if($commit.Length -eq 0){'no commit'}else{$commit}); $(Get-ClaimWaitOutcomePhrase) and $(Get-RetryUntouchedPhrase 'the worktree was not touched' 'this retry did not touch the worktree'). git reported: $($snapshot.Stderr.Trim())" 'stop-report-to-user'}
	$merge=Invoke-NextPlanProcess 'git.exe' @('-C',$Repository,'merge-tree','--write-tree',"--merge-base=$Head",$Target,$commit) $Repository
	if($merge.ExitCode -ne 0 -and $merge.ExitCode -ne 1){Complete-Claim 1 'error' 'claim.session-sync-failed' "Testing whether the uncommitted edits in the $Name merge with its fast-forward failed before anything moved: git merge-tree exited $($merge.ExitCode); $(Get-ClaimWaitOutcomePhrase) and $(Get-RetryUntouchedPhrase 'the worktree was not touched' 'this retry did not touch the worktree'). git reported: $($merge.Stderr.Trim())" 'stop-report-to-user'}
	return $merge.ExitCode -eq 0
}
function Test-CanonicalPlanPath([string]$Path){if([string]::IsNullOrEmpty($Path) -or $Path.IndexOf("`0",[StringComparison]::Ordinal) -ge 0 -or $Path.IndexOf("`r",[StringComparison]::Ordinal) -ge 0 -or $Path.IndexOf("`n",[StringComparison]::Ordinal) -ge 0){return $false};$relative=$null;if($Path.StartsWith('Documents/Plans/',[StringComparison]::Ordinal)){$relative=$Path.Substring('Documents/Plans/'.Length)}elseif($Path -cmatch '^Projects/[^/]+/Documents/Plans/(.+)$'){$relative=$Matches[1]};if($null -eq $relative){return $false};$segments=@($relative.Split('/'));if($segments.Count -ne 2){return $false};$area=$segments[0];$name=$segments[1];if([string]::IsNullOrWhiteSpace($area) -or $area -ceq '.' -or $area -ceq '..'){return $false};if(-not $name.EndsWith('.md',[StringComparison]::Ordinal) -or $name.Length -le 3 -or $name -ceq 'AGENTS.md' -or [string]::IsNullOrWhiteSpace($name.Substring(0,$name.Length-3))){return $false};return $true}
function Resolve-PlanSyncTarget($Context,$Sync,$PrivateStates,[string]$PlanPath){
	if($null -eq $Sync){return $null}
	$repository=$null;$prefix='';$relativePath=$PlanPath;$targetSync=$null;$matchedPrivate=$false
	if($null -ne $PrivateStates){
		foreach($ps in @($PrivateStates)){
			if($null -ne $ps -and $PlanPath.StartsWith($ps.Prefix,[StringComparison]::Ordinal)){
				$repository=$ps.Root;$prefix=$ps.Prefix;$relativePath=$PlanPath.Substring($ps.Prefix.Length);$targetSync=$ps.Sync;$matchedPrivate=$true;break
			}
		}
	}
	if(-not $matchedPrivate){
		if($PlanPath -cmatch '^Projects/([^/]+)/(.+)$'){
			$repository=$null;$prefix="Projects/$($Matches[1])/";$relativePath=$Matches[2]
			$targetSync=if($Sync.Contains('privateProjects') -and $null -ne $Sync.privateProjects -and $Sync.privateProjects.Contains($Matches[1])){$Sync.privateProjects[$Matches[1]]}else{$null}
		}else{
			$repository=$Context.Worktree;$prefix='';$relativePath=$PlanPath;$targetSync=$Sync
		}
	}
	if($null -eq $targetSync){return $null}
	$from=[string]$targetSync['from'];$to=[string]$targetSync['to']
	if([string]::IsNullOrEmpty($from) -or [string]::IsNullOrEmpty($to) -or $from -ceq $to){return $null}
	return [ordered]@{Repository=$repository;Prefix=$prefix;RelativePath=$relativePath;Sync=$targetSync}
}
function Test-ClaimedPlanChanged($Context,$Sync,$PrivateStates,[string]$ClaimedPlan){
	$target=Resolve-PlanSyncTarget $Context $Sync $PrivateStates $ClaimedPlan
	if($null -eq $target){return $false}
	if([string]::IsNullOrEmpty($target.Repository) -or -not [IO.Directory]::Exists($target.Repository)){
		Complete-Claim 1 'error' 'claim.session-sync-failed' "Checking whether claimed Plan '$ClaimedPlan' changed across the fast-forward failed: owning repository directory is unavailable." 'stop-report-to-user'
	}
	$pathspecs=[Collections.Generic.List[string]]::new()
	$pathspecs.Add($target.RelativePath)
	if($target.RelativePath.EndsWith('.md',[StringComparison]::Ordinal) -and $target.RelativePath.Length -gt 3){
		$pathspecs.Add($target.RelativePath.Substring(0,$target.RelativePath.Length-3))
	}
	$diffArgs=@('--literal-pathspecs','-C',$target.Repository,'diff','--quiet','--no-renames',[string]$target.Sync.from,[string]$target.Sync.to,'--')+$pathspecs.ToArray()
	$diff=Invoke-NextPlanProcess 'git.exe' $diffArgs $target.Repository
	if($diff.ExitCode -eq 0){return $false}
	if($diff.ExitCode -eq 1){return $true}
	Complete-Claim 1 'error' 'claim.session-sync-failed' "Checking whether claimed Plan '$ClaimedPlan' changed across the fast-forward failed: git diff --quiet exited $($diff.ExitCode). git reported: $($diff.Stderr.Trim())" 'stop-report-to-user'
}
function Test-SyncBuildInputsChanged($Context,$Sync){
	if($Sync.Contains('privateProjects') -and $null -ne $Sync['privateProjects']){
		foreach($entry in $Sync['privateProjects'].Values){
			if($null -eq $entry){return $true}
			$pFrom=[string]$entry['from'];$pTo=[string]$entry['to']
			if([string]::IsNullOrWhiteSpace($pFrom) -or [string]::IsNullOrWhiteSpace($pTo) -or $pFrom -cne $pTo){return $true}
		}
	}
	$from=[string]$Sync['from'];$to=[string]$Sync['to']
	if([string]::IsNullOrWhiteSpace($from) -or [string]::IsNullOrWhiteSpace($to)){return $true}
	if($from -ceq $to){return $false}
	return Test-AgentWorktreeBuildInputsChanged $Context.Worktree $from $to
}
function Get-PlanSectionMetadata([string]$WorktreeRoot,[string]$PlanPath){
	$fullPath=Join-Path $WorktreeRoot $PlanPath
	if(-not [IO.File]::Exists($fullPath)){return [ordered]@{lineCount=0;sections=[object[]]@();tier=$null}}
	$header=Split-FinalizePlanBytes ([IO.File]::ReadAllBytes($fullPath))
	$tier=if($null -ne $header){$header.Tier}else{$null}
	$lines=[IO.File]::ReadAllLines($fullPath,[Text.Encoding]::UTF8)
	$sections=[Collections.Generic.List[object]]::new()
	if($lines.Length -gt 0){
		$searchLines=(Get-AgentMarkdownSearchText -Body ($lines -join "`n") -KeepInlineCode).Split("`n")
		for($i=0;$i -lt $lines.Length;$i++){
			if($searchLines[$i] -match '^##\s+'){
				if($sections.Count -gt 0){$sections[$sections.Count-1].endLine=$i}
				$sections.Add([ordered]@{heading=$lines[$i].TrimEnd();startLine=$i+1;endLine=$lines.Length})
			}
		}
	}
	return [ordered]@{lineCount=$lines.Length;sections=[object[]]@($sections);tier=$tier}
}
# Lists the executable Plans a partial pattern selects, from the plan validate and plan list results, in ordinal order. A
# Plan that arrives at exactly the typed path during the run is the only match, whatever its state.
function Get-PartialPlanMatch($Validation,$Listing,[string]$Pattern){
	$hiddenPlans=[Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	if($Listing.PSObject.Properties.Name -ccontains 'plans' -and $null -ne $Listing.plans){
		foreach($row in @($Listing.plans)){
			if([string]$row.path -ceq $Pattern){return $Pattern}
			if($row.PSObject.Properties.Name -ccontains 'agentCliMismatch' -and -not [string]::IsNullOrWhiteSpace([string]$row.agentCliMismatch)){[void]$hiddenPlans.Add([string]$row.path)}
		}
	}
	$candidates=[Collections.Generic.List[string]]::new()
	foreach($executablePlan in @($Validation.plans)){
		if($executablePlan.PSObject.Properties.Name -ccontains 'path'){
			$candidate=[string]$executablePlan.path
			if($hiddenPlans.Contains($candidate)){continue}
			# Match below whichever Plans root prefixes the candidate, so a pattern naming a root cannot match every Plan. Only
			# the whole candidate path can contain a pattern that itself starts with Documents/Plans/.
			$relative=$candidate
			if($candidate.StartsWith('Documents/Plans/',[StringComparison]::Ordinal)){$relative=$candidate.Substring('Documents/Plans/'.Length)}
			elseif($candidate -cmatch '^Projects/[^/]+/Documents/Plans/(.+)$'){$relative=$Matches[1]}
			if($Pattern.StartsWith('Documents/Plans/',[StringComparison]::Ordinal)){$relative=$candidate}
			if($relative.Contains($Pattern,[StringComparison]::Ordinal)){$candidates.Add($candidate)}
		}
	}
	$candidates.Sort([StringComparer]::Ordinal)
	return $candidates
}
function Get-PlanListing($Context){
	$listClock=[Diagnostics.Stopwatch]::StartNew()
	$response=Invoke-NextPlanProcess $Context.WorktreeCli @('plan','list','--repo',$Context.CommonDirectory,'--worktree',$Context.Worktree) $Context.Worktree
	Complete-PhaseTiming 'plan-list' $listClock
	return [pscustomobject]@{ExitCode=$response.ExitCode;Listing=ConvertFrom-NextPlanProcessJson $response 'plan list'}
}
function Complete-PlanListFailure($Listed){$downstreamCode=if($Listed.Listing.PSObject.Properties.Name -ccontains 'code'){[string]$Listed.Listing.code}else{'unknown'};$exit=if($Listed.ExitCode -eq 2){2}else{1};Complete-Claim $exit $(if($exit -eq 2){'blocked'}else{'error'}) $downstreamCode "WorktreeCli plan list failed: $downstreamCode." 'stop-report-to-user'}
# The files the Plan's scope sections name that exist in the session tree.
function Get-PlanNamedFiles($Context,[string]$PlanPath){
	$fullPath=Join-Path $Context.Worktree $PlanPath
	if(-not [IO.File]::Exists($fullPath)){return}
	$spans=Get-AgentPlanSectionPaths ([IO.File]::ReadAllText($fullPath))
	return @($spans|Where-Object{[IO.File]::Exists([IO.Path]::Join($Context.Worktree,$_))})
}
# The Plans of a plan list result that other sessions hold, with their named files and claim expiry.
function Get-OtherHeldPlans($Context,$Listing){
	foreach($row in @($Listing.plans)){
		if($row.PSObject.Properties.Name -cnotcontains 'claim' -or [string]$row.claim.session -ceq $Context.Session){continue}
		[pscustomobject]@{Plan=[string]$row.path;Files=@(Get-PlanNamedFiles $Context ([string]$row.path));ExpiresAt=ConvertTo-UtcDateTimeOffset $row.claim.expiresAt}
	}
}
# The first of HeldPlans that PlanPath overlaps, or nothing.
function Find-PlanOverlap($Context,[string]$PlanPath,$HeldPlans){
	$files=@(Get-PlanNamedFiles $Context $PlanPath)
	foreach($held in $HeldPlans){
		$shared=@($files|Where-Object{$held.Files -ccontains $_}).Count
		if($shared -ge $overlapFileCutoff){return [pscustomobject]@{Plan=$PlanPath;Holder=$held.Plan;Shared=$shared}}
	}
}
# The end of an unnamed claim's message that reports passedOver, blank when nothing was passed over.
function Get-PassedOverSentence([switch]$NoneAvailable){
	if($passedOver.Count -eq 0){return ''}
	$entries=@($passedOver|ForEach-Object{"'$($_.Plan)' shares $($_.Shared) files with '$($_.Holder)'"})
	return " Eligible Plans passed over because they overlap a Plan another session holds ($($entries.Count)): $(Format-DirtyPath $entries).$(if($NoneAvailable){' Claiming one by its full path leaves out only this check.'})"
}
function Get-UnnamedNoneMessage{$message=if($hasAmong){"None of the $($Among.Count) Plans passed with -Among is available: $(Format-DirtyPath $Among)."}elseif($hasTier){"No eligible Tier $Tier Plan is available."}else{'No eligible Plan is available.'};return $message+(Get-PassedOverSentence -NoneAvailable)}
function Get-TargetedNoneMessage($Context,[string]$RequestedPlan){
	$fallback="The requested Plan '$RequestedPlan' could not be classified after the claim attempt; retry the targeted claim."
	try {
		$response=Invoke-NextPlanProcess $Context.WorktreeCli @('plan','list','--repo',$Context.CommonDirectory,'--worktree',$Context.Worktree) $Context.Worktree
		$listing=ConvertFrom-NextPlanProcessJson $response 'plan list'
		if($response.ExitCode -ne 0){return $fallback}
		if($listing.PSObject.Properties.Name -cnotcontains 'plans' -or $null -eq $listing.plans -or $listing.PSObject.Properties.Name -cnotcontains 'diagnostics' -or $null -eq $listing.diagnostics){return $fallback}
		$rows=@($listing.plans)
		$matches=@($rows|Where-Object{[string]$_.path -ceq $RequestedPlan})
		if($matches.Count -eq 1){
			$row=$matches[0];$state=[string]$row.state
			if($state -ceq 'blocked' -and $row.PSObject.Properties.Name -ccontains 'blockedBy'){$blockers=[Collections.Generic.List[string]]::new();foreach($path in @($row.blockedBy)){$blockers.Add([string]$path)};if($blockers.Count -eq 0){return $fallback};$blockers.Sort([StringComparer]::Ordinal);return "The requested Plan '$RequestedPlan' is blocked by prerequisite Plans: $(Format-DirtyPath $blockers.ToArray())."}
			if($state -ceq 'excluded' -and $row.PSObject.Properties.Name -ccontains 'agentCliMismatch' -and -not [string]::IsNullOrWhiteSpace([string]$row.agentCliMismatch) -and $row.PSObject.Properties.Name -ccontains 'diagnostic' -and [string]$row.diagnostic -ceq "locked to agent CLI '$([string]$row.agentCliMismatch)'"){
				# claim-next already handled any CLI-lock refusal via agentCliLock before calling this fallback, so a
				# CLI-excluded row here was actually stopped by a prerequisite, a live claim, or a post-claim race.
				if($row.PSObject.Properties.Name -ccontains 'blockedBy' -and $null -ne $row.blockedBy){
					$blockers=[Collections.Generic.List[string]]::new()
					foreach($path in @($row.blockedBy)){$blockers.Add([string]$path)}
					if($blockers.Count -gt 0){$blockers.Sort([StringComparer]::Ordinal);return "The requested Plan '$RequestedPlan' is blocked by prerequisite Plans: $(Format-DirtyPath $blockers.ToArray())."}
				}
				if($row.PSObject.Properties.Name -ccontains 'claim' -and $null -ne $row.claim){
					$result.holder=[ordered]@{session=[string]$row.claim.session;worktree=[string]$row.claim.worktree;expiresAt=$row.claim.expiresAt}
					$script:targetedAgentCliMismatch=[string]$row.agentCliMismatch
					return "The requested Plan '$RequestedPlan' is claimed by session $($result.holder.session) in worktree '$($result.holder.worktree)' until $((ConvertTo-Json -InputObject $result.holder.expiresAt -Compress).Trim('"'))."
				}
				return $fallback
			}
			if($state -ceq 'excluded' -and $row.PSObject.Properties.Name -ccontains 'diagnostic' -and -not [string]::IsNullOrWhiteSpace([string]$row.diagnostic)){return "The requested Plan '$RequestedPlan' is excluded from selection: $([string]$row.diagnostic)."}
			if($state -ceq 'claimed'){
				# ConvertFrom-Json turned the timestamp into a UTC DateTime; ConvertTo-Json renders the same instant as ISO 8601
				# text, though not necessarily WorktreeCli's exact digits.
				$result.holder=[ordered]@{session=[string]$row.claim.session;worktree=[string]$row.claim.worktree;expiresAt=$row.claim.expiresAt}
				return "The requested Plan '$RequestedPlan' is claimed by session $($result.holder.session) in worktree '$($result.holder.worktree)' until $((ConvertTo-Json -InputObject $result.holder.expiresAt -Compress).Trim('"'))."
			}
			if($state -ceq 'eligible'){return "A later scheduler listing currently reports the requested Plan '$RequestedPlan' as eligible; retry the targeted claim."}
			return $fallback
		}
		if($matches.Count -gt 1){return $fallback}
		$diagnostics=@($listing.diagnostics)
		$matchingDiagnostics=@($diagnostics|Where-Object{$_.PSObject.Properties.Name -ccontains 'plan' -and [string]$_.plan -ceq $RequestedPlan})
		if($matchingDiagnostics.Count -eq 1 -and $matchingDiagnostics[0].PSObject.Properties.Name -ccontains 'message' -and -not [string]::IsNullOrWhiteSpace([string]$matchingDiagnostics[0].message)){return "The requested Plan '$RequestedPlan' is excluded from selection: $([string]$matchingDiagnostics[0].message)."}
		if($matchingDiagnostics.Count -gt 0){return $fallback}
		# A private project Plan moves only with its session clone's fast-forward, whose paths lack the Projects/<Name>/ prefix.
		$target=Resolve-PlanSyncTarget $Context $(if($result.Contains('sync')){$result.sync}else{$null}) $privateStates $RequestedPlan
		if($null -ne $target){
			if([string]::IsNullOrEmpty($target.Repository)){return $fallback}
			# Each NUL-delimited rename record is three fields: status with similarity score, source path, destination path.
			$renames=Invoke-NextPlanProcess 'git.exe' @('-C',$target.Repository,'diff','--name-status','-z','-M','--diff-filter=R',[string]$target.Sync.from,[string]$target.Sync.to,'--','Documents/Plans') $target.Repository
			if($renames.ExitCode -ne 0){return $fallback}
			$fields=@($renames.Stdout -split "`0")
			for($index=0;$index+2 -lt $fields.Count;$index+=3){
				if($target.Prefix+$fields[$index+1] -ceq $RequestedPlan){
					$result.moved=[ordered]@{from=$RequestedPlan;to=$target.Prefix+$fields[$index+2]}
					return "The requested Plan '$RequestedPlan' was renamed to '$($result.moved.to)' by the fast-forward; no Plan was claimed. Report this to the user, who decides whether to claim the Plan at its new path by rerunning this command with -Plan '$($result.moved.to)'."
				}
			}
		}
		$script:absentPlanHasPartialMatch=@(Get-PartialPlanMatch $validation $listing $RequestedPlan).Count -ne 0
		return "The requested Plan '$RequestedPlan' is absent from the session tree."
	} catch {return $fallback}
}
function Get-PrivateProjectStates($Context,$ExistingPrivateSync){
	$phaseClock=[Diagnostics.Stopwatch]::StartNew()
	$states=[Collections.Generic.List[object]]::new()
	$allCurrent=$true
	foreach($repo in @(Get-AgentPrivateProjectRepositories $Context.Worktree)){
		$fetch=Invoke-NextPlanProcess 'git.exe' @('-C',$repo.Root,'fetch') $repo.Root
		if($fetch.ExitCode -ne 0){throw "git fetch failed in the session private project clone '$($repo.Name)'. $($fetch.Stderr.Trim())"}
		$headCheck=Invoke-NextPlanProcess 'git.exe' @('-C',$repo.Root,'rev-parse','--verify','--quiet','HEAD^{commit}') $repo.Root
		if($headCheck.ExitCode -ne 0){Complete-PhaseTiming 'private-fetch' $phaseClock;Complete-Claim 2 'blocked' 'claim.session-diverged' "The session private project clone '$($repo.Name)' at '$($repo.Root)' has no initial commit (unborn HEAD); $(Get-ClaimWaitOutcomePhrase) and $(Get-RetryUntouchedPhrase 'nothing was moved' 'this retry moved nothing')." 'stop-report-to-user'}
		$pRangeCheck=Invoke-NextPlanProcess 'git.exe' @('-C',$repo.Root,'rev-parse','HEAD','@{upstream}') $repo.Root
		if($pRangeCheck.ExitCode -ne 0){throw "git rev-parse HEAD @{upstream} failed in the session private project clone '$($repo.Name)'. $($pRangeCheck.Stderr.Trim())"}
		$pHead,$pUpstream=@(($pRangeCheck.Stdout -split "`n")|ForEach-Object{$_.Trim()}|Where-Object{$_.Length -gt 0})
		if($pHead -cne $pUpstream){$allCurrent=$false}
		$existingSync=if($null -ne $ExistingPrivateSync -and $ExistingPrivateSync.Contains($repo.Name)){$ExistingPrivateSync[$repo.Name]}else{$null}
		$states.Add([pscustomobject]@{Name=$repo.Name;Prefix=$repo.Prefix;Root=$repo.Root;Head=$pHead;Upstream=$pUpstream;StatusStdout='';Dirty=@();SchedulerDirtyRaw=@();Carry=$false;Sync=$existingSync})
	}
	Complete-PhaseTiming 'private-fetch' $phaseClock
	return [pscustomobject]@{States=$states;AllCurrent=$allCurrent}
}
function Get-LandingLockStateOrContention($Context,[switch]$NonFatal){
	try { return Get-FinalizeLandingLockState $Context.WorktreeCli $Context.CommonDirectory $Context.Worktree }
	catch {
		if($_.Exception.Message -cmatch 'could not acquire lock transition guard \(timed out\)'){
			return [pscustomobject]@{Kind='guard-contention';Status=$null;Response=$null;ExpiresAt=$null}
		}
		if($NonFatal){
			return [pscustomobject]@{Kind='probe-error';Status=$null;Response=$null;ExpiresAt=$null}
		}
		Complete-Claim 1 'error' 'claim.failed' $_.Exception.Message 'stop-report-to-user'
	}
}
function Format-LandingLockDetail($Context,$LockState,[string]$CauseOverride=''){
	$cause=$null
	if(-not [string]::IsNullOrEmpty($CauseOverride)){$cause=$CauseOverride}
	elseif($null -eq $LockState){$cause='probe-error'}
	elseif([string]$LockState.Kind -cin @('absent','expired')){
		$batchMarkerPath=Join-Path $Context.CommonDirectory 'worktree-landing-batch.lock'
		$cause=if(Test-Path -LiteralPath $batchMarkerPath -PathType Leaf){'incomplete-batch-marker'}else{'lock-cleared-at-timeout'}
	}else{$cause=[string]$LockState.Kind}
	$parts=[Collections.Generic.List[string]]::new()
	$parts.Add("repo='$($Context.CommonDirectory)'")
	$parts.Add("cause=$cause")
	if($null -ne $LockState -and [string]$LockState.Kind -ceq 'live' -and $null -ne $LockState.Status){
		$status=$LockState.Status
		$props=@($status.PSObject.Properties.Name)
		if($props -ccontains 'owner' -and -not [string]::IsNullOrWhiteSpace([string]$status.owner)){$parts.Add("owner=$([string]$status.owner)")}
		if($props -ccontains 'session' -and -not [string]::IsNullOrWhiteSpace([string]$status.session)){$parts.Add("session=$([string]$status.session)")}
		if($props -ccontains 'worktree' -and -not [string]::IsNullOrWhiteSpace([string]$status.worktree)){$parts.Add("worktree='$([string]$status.worktree)'")}
		if($props -ccontains 'expiresAt' -and -not [string]::IsNullOrWhiteSpace([string]$status.expiresAt)){$parts.Add("expiresAt=$([string]$status.expiresAt)")}
		elseif($null -ne $LockState.ExpiresAt){$parts.Add("expiresAt=$($LockState.ExpiresAt.ToString('o',[Globalization.CultureInfo]::InvariantCulture))")}
	}
	return ($parts -join ' ')
}
function Wait-ForLandingLockClear($Context,[Diagnostics.Stopwatch]$Clock,[int]$BudgetMs,[int]$PollMs){
	$waited=$false
	$seenOrphanMarkerText=$null
	$lastWaitSignature=$null
	$batchMarkerPath=Join-Path $Context.CommonDirectory 'worktree-landing-batch.lock'
	$waitPhaseClock=[Diagnostics.Stopwatch]::StartNew()
	while($true){
		$lockState=Get-LandingLockStateOrContention $Context
		if($lockState.Kind -ceq 'terminal'){
			$detail=if($null -ne $lockState.Response){(($lockState.Response.Stdout,$lockState.Response.Stderr) -join "`n").Trim()}else{'unknown error'}
			Complete-PhaseTiming 'landing-wait' $waitPhaseClock
			Complete-Claim 1 'error' 'claim.failed' "WorktreeCli could not read the repository landing lock state: $detail" 'stop-report-to-user'
		}
		if($lockState.Kind -ceq 'authority-required'){
			$noClaimPhrase=Get-ClaimWaitOutcomePhrase
			Complete-PhaseTiming 'landing-wait' $waitPhaseClock
			Complete-Claim 2 'blocked' 'claim.landing-lock-unverifiable' "The repository landing lock metadata is unverifiable or malformed; $noClaimPhrase. Report this to the user to inspect or recover the landing lock." 'stop-report-to-user'
		}
		if($lockState.Kind -ceq 'absent' -or $lockState.Kind -ceq 'expired'){
			if(-not (Test-Path -LiteralPath $batchMarkerPath -PathType Leaf)){
				$seenOrphanMarkerText=$null
				Complete-PhaseTiming 'landing-wait' $waitPhaseClock
				return $waited
			}
			$markerText=$null
			try { $markerText=[IO.File]::ReadAllText($batchMarkerPath,[Text.Encoding]::UTF8) }
			catch [IO.FileNotFoundException] {
				$seenOrphanMarkerText=$null
				Complete-PhaseTiming 'landing-wait' $waitPhaseClock
				return $waited
			}
			$detail=Format-LandingLockDetail $Context $lockState 'incomplete-batch-marker'
			if($null -ne $seenOrphanMarkerText -and $markerText -ceq $seenOrphanMarkerText){
				$noClaimPhrase=Get-ClaimWaitOutcomePhrase
				Complete-PhaseTiming 'landing-wait' $waitPhaseClock
				Complete-Claim 2 'blocked' 'claim.landing-in-progress' "An orphaned incomplete-batch marker ('$batchMarkerPath') is present with no live landing lease ($detail); $noClaimPhrase. Report this to the user to inspect or clear the batch landing state." 'stop-report-to-user'
			}
			$seenOrphanMarkerText=$markerText
			$remainingMs=$BudgetMs - $Clock.Elapsed.TotalMilliseconds
			if($remainingMs -le 0){
				$noClaimPhrase=Get-ClaimWaitOutcomePhrase
				Complete-PhaseTiming 'landing-wait' $waitPhaseClock
				Complete-Claim 2 'blocked' 'claim.landing-in-progress' "The repository landing lock or incomplete-batch marker did not clear within the wait budget ($detail); $noClaimPhrase. Tell the user and retry later." 'retry-later'
			}
			if($lastWaitSignature -cne $detail){
				$lastWaitSignature=$detail
				[Console]::Error.WriteLine("NextPlanClaim: waiting $detail elapsedMs=$($Clock.ElapsedMilliseconds)/$BudgetMs")
			}
			$sleepMs=[Math]::Max(1,[int][Math]::Ceiling([Math]::Min([double]$PollMs,$remainingMs)))
			Start-Sleep -Milliseconds $sleepMs
			$waited=$true
			continue
		}
		$seenOrphanMarkerText=$null
		$remainingMs=$BudgetMs - $Clock.Elapsed.TotalMilliseconds
		$detail=Format-LandingLockDetail $Context $lockState
		if($remainingMs -le 0){
			$noClaimPhrase=Get-ClaimWaitOutcomePhrase
			$waitCause=if($lockState.Kind -ceq 'guard-contention'){'The repository landing lock guard did not clear within the wait budget'}else{'The repository landing lock did not clear within the wait budget'}
			Complete-PhaseTiming 'landing-wait' $waitPhaseClock
			Complete-Claim 2 'blocked' 'claim.landing-in-progress' "$waitCause ($detail); $noClaimPhrase. Tell the user and retry later." 'retry-later'
		}
		if($lastWaitSignature -cne $detail){
			$lastWaitSignature=$detail
			[Console]::Error.WriteLine("NextPlanClaim: waiting $detail elapsedMs=$($Clock.ElapsedMilliseconds)/$BudgetMs")
		}
		$sleepDouble=[Math]::Min([double]$PollMs,$remainingMs)
		if($lockState.Kind -ceq 'live' -and $null -ne $lockState.ExpiresAt){
			$untilExpiryMs=($lockState.ExpiresAt - [DateTimeOffset]::UtcNow).TotalMilliseconds
			if($untilExpiryMs -gt 0 -and $untilExpiryMs -lt $sleepDouble){$sleepDouble=$untilExpiryMs}
		}
		$sleepMs=[Math]::Max(1,[int][Math]::Ceiling($sleepDouble))
		Start-Sleep -Milliseconds $sleepMs
		$waited=$true
	}
}
function Complete-WaitBudgetExceeded($Context){
	$noClaimPhrase=Get-ClaimWaitOutcomePhrase
	$timeoutLock=Get-LandingLockStateOrContention $Context -NonFatal
	$detail=Format-LandingLockDetail $Context $timeoutLock
	$move=if($sharedTargetMove.Length -ne 0){" The last claim attempt for '$($Context.TargetBranch)' reported: $sharedTargetMove."}else{''}
	Complete-Claim 2 'blocked' 'claim.landing-in-progress' "Landing or primary-tip synchronization did not settle within the wait budget ($detail); $noClaimPhrase.$move Tell the user and retry later." 'retry-later'
}
# Reads a shared target's tip without fetching it, because the context lookup and plan claim-next fetch it. A shared
# target that no longer exists counts as advanced, so the caller releases a provisional claim before its retry refuses.
function Test-TipsAdvancedSinceSync($Context,$PrivateStates){
	if(Test-AgentSharedTargetBranch $Context.TargetBranch){$primaryTip=Get-AgentSharedTargetTip $Context.Primary $Context.TargetReference}
	else{
		$primaryTipCheck=Invoke-NextPlanProcess 'git.exe' @('-C',$Context.Primary,'rev-parse',$Context.TargetReference) $Context.Primary
		if($primaryTipCheck.ExitCode -ne 0){throw "git rev-parse $($Context.TargetReference) failed in the primary checkout. $($primaryTipCheck.Stderr.Trim())"}
		$primaryTip=$primaryTipCheck.Stdout.Trim()
	}
	if($primaryTip -cne $Context.PrimaryTip){return $true}
	foreach($ps in @($PrivateStates)){
		$fetch=Invoke-NextPlanProcess 'git.exe' @('-C',$ps.Root,'fetch') $ps.Root
		if($fetch.ExitCode -ne 0){throw "git fetch failed in the session private project clone '$($ps.Name)'. $($fetch.Stderr.Trim())"}
		$upCheck=Invoke-NextPlanProcess 'git.exe' @('-C',$ps.Root,'rev-parse','@{upstream}') $ps.Root
		if($upCheck.ExitCode -ne 0){throw "git rev-parse @{upstream} failed in the session private project clone '$($ps.Name)'. $($upCheck.Stderr.Trim())"}
		if($upCheck.Stdout.Trim() -cne $ps.Upstream){return $true}
	}
	return $false
}
try {
 $sharedScripts=Join-Path $PSScriptRoot '..\..\..\scripts';if(-not (Test-Path -LiteralPath (Join-Path $sharedScripts 'AgentScriptCommon.psm1'))){$sharedScripts=Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'}
 Import-Module (Join-Path $sharedScripts 'AgentScriptCommon.psm1') -Force -DisableNameChecking
 Import-Module (Join-Path $PSScriptRoot 'NextPlanWorkflowCommon.psm1') -Force -DisableNameChecking
 # NextPlanWorkflowCommon.psm1 imports these modules privately, so the carry and landing-lock helpers are imported here.
 Import-Module (Join-Path $sharedScripts 'AgentWorktreeSession.psm1') -Force -DisableNameChecking
 Import-Module (Join-Path $sharedScripts 'FinalizeWorkflowCommon.psm1') -Force -DisableNameChecking
 $targeted=-not [string]::IsNullOrWhiteSpace($Plan)
 if($ResumeRetained -and -not $targeted){Complete-Claim 2 'blocked' 'claim.usage-error' '-ResumeRetained is valid only with -Plan, because only a named Plan can carry work retained by an earlier deferral; no Plan was claimed and the worktree was not touched.' 'stop-report-to-user'}
 if($UserAuthorizedTakeover -and -not $targeted){Complete-Claim 2 'blocked' 'claim.usage-error' '-UserAuthorizedTakeover is valid only with -Plan, because only a named Plan has a holder to release; no claim was released or made and the worktree was not touched.' 'stop-report-to-user'}
 $hasTier=$PSBoundParameters.ContainsKey('Tier')
 if($hasTier -and $targeted){Complete-Claim 2 'blocked' 'claim.usage-error' '-Tier is valid only on a bare claim, because an exact path or pattern already names its Plan; no Plan was claimed and the worktree was not touched.' 'stop-report-to-user'}
 if($hasTier -and $Tier -cnotin '1','2','3'){Complete-Claim 2 'blocked' 'claim.usage-error' "-Tier must be 1, 2, or 3, not '$Tier'; no Plan was claimed and the worktree was not touched." 'stop-report-to-user'}
 $hasAmong=$PSBoundParameters.ContainsKey('Among')
 if($hasAmong -and ($targeted -or -not $Among -or @($Among|Where-Object{-not (Test-CanonicalPlanPath $_)}).Count -ne 0)){Complete-Claim 2 'blocked' 'claim.usage-error' '-Among is valid only without -Plan and takes one or more separately quoted canonical Plan paths (Documents/Plans/<Area>/<Name>.md or Projects/<Name>/Documents/Plans/<Area>/<Name>.md); no Plan was claimed and the worktree was not touched.' 'stop-report-to-user'}
 $normalizedPlan=if($targeted){$Plan.Replace('\','/')}else{''}
 if($AllowAgentCliMismatch -and (-not $targeted -or -not (Test-CanonicalPlanPath $normalizedPlan))){Complete-Claim 2 'blocked' 'claim.usage-error' '-AllowAgentCliMismatch is valid only with a canonical -Plan path (Documents/Plans/<Area>/<Name>.md or Projects/<Name>/Documents/Plans/<Area>/<Name>.md), because overriding a CLI lock requires an exact confirmed Plan; no Plan was claimed and the worktree was not touched.' 'stop-report-to-user'}
 $pattern=$null
 if ($Plan) {
  $Plan=$Plan.Replace('\','/')
  Assert-NextPlanGitPath $Plan
  if (($Plan.StartsWith('Documents/Plans/',[StringComparison]::Ordinal) -and $Plan.EndsWith('.md',[StringComparison]::Ordinal)) -or $Plan -cmatch '^Projects/[^/]+/Documents/Plans/') {
   # WorktreeCli owns canonical path validation; preserve its exact-path contract. A Documents/Plans/ path without .md can
   # name no Plan, so it is a partial pattern.
  } else {
   $pattern=$Plan
   $Plan=$null
  }
 }
 $phaseClock=[Diagnostics.Stopwatch]::StartNew()
 $context=Get-NextPlanContext -Fetch
 Complete-PhaseTiming 'context' $phaseClock
 # A bare or exact request reports an authoritative different-Plan mismatch before the gates below. A held claim is
 # reused without git/tree gates or scheduler mutation only when the session is at the primary tip (still reading
 # claim.lineCount, claim.sections, and claim.tier from the working-copy Plan file, or 0/[]/null when locally absent); off it, the request
 # falls through so the fast-forward below reports the sync object the /next-plan final claim refresh reads. A partial
 # pattern needs tree-backed resolution below. Remaining claim-status outcomes, unreadable output included, fall through
 # to the ordinary flow, which can synchronize before plan claim-next re-reports the held claim or returns the scheduler's stop.
 $pinnedPlan=$null
 $knownUnclaimed=$false
 if($null -eq $pattern){try{$phaseClock=[Diagnostics.Stopwatch]::StartNew();try{$claimStatus=Get-NextPlanClaimStatus $context $Plan}finally{Complete-PhaseTiming 'claim-status' $phaseClock};$knownUnclaimed=$claimStatus.ExitCode -eq 0 -and [string]$claimStatus.Status.code -ceq 'none';if($claimStatus.ExitCode -eq 2 -and [string]$claimStatus.Status.code -ceq 'claim-plan-mismatch'){$result.conflict=[ordered]@{requestedPlan=[string]$claimStatus.Status.requestedPlan;heldPlan=[string]$claimStatus.Status.heldPlan};Complete-Claim 2 'blocked' 'claim.plan-mismatch' 'This session already holds a different Plan claim.' 'stop-report-to-user'};if($claimStatus.ExitCode -eq 0 -and [string]$claimStatus.Status.code -ceq 'claimed'){$pinnedPlan=[string]$claimStatus.Status.plan;$claimExpiry=if($claimStatus.Status.PSObject.Properties.Name -ccontains 'expiresAt'){$claimStatus.Status.expiresAt}else{$null};Set-LiveClaim $pinnedPlan 'existing' $claimExpiry}}catch{$pinnedPlan=$null;Clear-LiveClaim}}
 # Each session private project clone is fetched and checked for HEAD/upstream currency before the early reused fast-path
 # so a held private Plan updated or renamed on its primary branch always synchronizes and reports its sync range.
 $partialSyncPath=Join-Path $context.Worktree 'Temp\next-plan-partial-sync.json'
 $carriedSync=$null;$hasCarriedSync=$false
 if(Test-Path -LiteralPath $partialSyncPath -PathType Leaf){try{$carriedSync=[IO.File]::ReadAllText($partialSyncPath,[Text.Encoding]::UTF8)|ConvertFrom-Json -Depth 16 -ErrorAction Stop;$hasCarriedSync=$null -ne $carriedSync}catch{$carriedSync=$null;$hasCarriedSync=$false}}
 $initialPrivate=Get-PrivateProjectStates $context $null
 $privateStates=$initialPrivate.States
 $allPrivateCurrent=$initialPrivate.AllCurrent
 Sync-LiveClaimLiveness
 if($null -ne $liveClaim -and $context.SessionHead -ceq $context.PrimaryTip -and $allPrivateCurrent -and -not $hasCarriedSync){$planMeta=Get-PlanSectionMetadata $context.Worktree $result.claim.plan;$result.claim.lineCount=$planMeta.lineCount;$result.claim.sections=$planMeta.sections;$result.claim.tier=$planMeta.tier;$result.claim.workflowMode=if(Test-AgentSessionAutonomousMode $context.Worktree @([string]$result.claim.plan)){'autonomous'}else{'interactive'};Complete-Claim 0 'pass' 'reused' 'Existing Plan claim remains live for this session.' 'prepare'}
 $privateSync=[ordered]@{}
 if($hasCarriedSync){
  $carriedFrom=if($carriedSync.PSObject.Properties.Name -ccontains 'from' -and -not [string]::IsNullOrWhiteSpace([string]$carriedSync.from)){[string]$carriedSync.from}else{$context.SessionHead}
  # The baseline, unlike HEAD, leaves out the session's own unlanded commits.
  $result.sync=[ordered]@{from=$carriedFrom;to=$context.Baseline}
  if($carriedSync.PSObject.Properties.Name -ccontains 'privateProjects' -and $null -ne $carriedSync.privateProjects){
   foreach($prop in $carriedSync.privateProjects.PSObject.Properties){
    # A clone that is gone keeps the unresolved name, so its range still counts as changed.
    $range=[ordered]@{from=[string]$prop.Value.from;to='HEAD'}
    $privateSync[$prop.Name]=$range
    foreach($ps in $privateStates){if($ps.Name -ceq $prop.Name){$range.to=$ps.Head;$ps.Sync=$range;break}}
   }
   if($privateSync.Count -gt 0){$result.sync.privateProjects=$privateSync}
  }
 }
 # Stores only where each range starts; a retry takes the ends from where the session and its clones are then.
 function Save-PartialSync {
  if(-not $result.Contains('sync')){return}
  $starts=[ordered]@{from=$result.sync.from;privateProjects=[ordered]@{}}
  foreach($entry in $privateSync.GetEnumerator()){$starts.privateProjects[$entry.Key]=[ordered]@{from=$entry.Value.from}}
  [void][IO.Directory]::CreateDirectory((Split-Path -Parent $partialSyncPath))
  [IO.File]::WriteAllText($partialSyncPath,($starts|ConvertTo-Json -Depth 16 -Compress),[Text.UTF8Encoding]::new($false))
 }
 function Clear-PartialSync {
  if(Test-Path -LiteralPath $partialSyncPath -PathType Leaf){Remove-Item -LiteralPath $partialSyncPath -Force}
 }
 function Record-EngineSync {
  if($result.Contains('sync')){$result.sync.to=$context.PrimaryTip}else{$result.sync=[ordered]@{from=$context.SessionHead;to=$context.PrimaryTip}}
 }
 function Record-PrivateSync($State,[string]$From,[string]$To){
  $rangeFrom=if($privateSync.Contains($State.Name)){[string]$privateSync[$State.Name].from}else{$From}
  $State.Sync=[ordered]@{from=$rangeFrom;to=$To}
  $privateSync[$State.Name]=$State.Sync
  if(-not $result.Contains('sync')){$result.sync=[ordered]@{from=$context.SessionHead;to=$context.PrimaryTip}}
  $result.sync.privateProjects=$privateSync
 }
 $requestedPlan=$Plan
 # claim-next reports claim-plan-mismatch before none, so reaching the none branch proves this session holds no other
 # claim; a user-authorized takeover releases the named holder's claim there at most once, then claims through this path.
 $takeover=$UserAuthorizedTakeover.IsPresent
 $claim=$null
 $code=''
 $claimedInThisRun=$false
 :retryLoop for($isRetry=$false; ; $isRetry=$true){
  if($isRetry -and $landingWaitClock.Elapsed.TotalMilliseconds -ge $landingWaitBudgetMs){Complete-WaitBudgetExceeded $context}
  $waited=Wait-ForLandingLockClear $context $landingWaitClock $landingWaitBudgetMs $landingPollMs
  if($waited -or $isRetry){
   if($landingWaitClock.Elapsed.TotalMilliseconds -ge $landingWaitBudgetMs){Complete-WaitBudgetExceeded $context}
   $phaseClock=[Diagnostics.Stopwatch]::StartNew()
   $context=Get-NextPlanContext -Fetch
   Complete-PhaseTiming 'context' $phaseClock
   $privateRefresh=Get-PrivateProjectStates $context $privateSync
   $privateStates=$privateRefresh.States
   $Plan=$requestedPlan
   foreach($staleKey in @('retained','validation','integrity','holder')){$result.Remove($staleKey)}
  }
  $syncPhaseClock=[Diagnostics.Stopwatch]::StartNew()
  $status=Invoke-NextPlanProcess 'git.exe' @('-C',$context.Worktree,'status','--porcelain=v1','-z','--untracked-files=all') $context.Worktree
  if($status.ExitCode -ne 0){throw (New-NextPlanStateBlocker "git status could not read the session worktree. $($status.Stderr.Trim())")}
  $engineDirty=@(Get-DirtyPath $status.Stdout)
  $dirty=@($engineDirty)
  $schedulerPaths=[Collections.Generic.List[string]]::new()
  $engineSchedulerPaths=[Collections.Generic.List[string]]::new()
  foreach($path in $engineDirty){if($path.StartsWith('Documents/Plans/',[StringComparison]::Ordinal)){$schedulerPaths.Add($path);$engineSchedulerPaths.Add($path)}}
  foreach($ps in $privateStates){
   $pStatus=Invoke-NextPlanProcess 'git.exe' @('-C',$ps.Root,'status','--porcelain=v1','-z','--untracked-files=all') $ps.Root
   if($pStatus.ExitCode -ne 0){throw (New-NextPlanStateBlocker "git status could not read the session private project clone '$($ps.Name)'. $($pStatus.Stderr.Trim())")}
   $pDirtyRaw=@(Get-DirtyPath $pStatus.Stdout)
   $pDirty=@($pDirtyRaw|ForEach-Object{"$($ps.Prefix)$_"})
   $pSchedulerDirtyRaw=@($pDirtyRaw|Where-Object{$_.StartsWith('Documents/Plans/',[StringComparison]::Ordinal)})
   foreach($path in $pSchedulerDirtyRaw){$schedulerPaths.Add("$($ps.Prefix)$path")}
   $ps.StatusStdout=$pStatus.Stdout
   $ps.Dirty=$pDirty
   $ps.SchedulerDirtyRaw=$pSchedulerDirtyRaw
   $dirty+=$pDirty
  }
  $carrySession=$false
  if($dirty.Count -ne 0){
   # Uncommitted scheduler input must never reach selection or healing. plan claim-next reads only committed trees
   # (session HEAD and the primary tip) and with --plan claims only that Plan, and healing reads the primary tip, so two
   # runs that pass --plan are exempt: a run whose early lookup reported the held claim, whatever is dirty, and an exact
   # -Plan request whose every dirty path is under a Plans root and none is the requested Plan. The overlap
   # check below protects retained work.
   $exempt=($null -ne $pinnedPlan) -or ($targeted -and $null -eq $pattern -and $schedulerPaths.Count -eq $dirty.Count -and $dirty -cnotcontains $Plan)
   if($schedulerPaths.Count -ne 0 -and -not $exempt){
    $stashSteps=[Collections.Generic.List[string]]::new()
    if($engineSchedulerPaths.Count -gt 0){$stashSteps.Add("in the engine worktree: git --literal-pathspecs stash push -u -m '<tag>' -- $(Format-LiteralPathspecList $engineSchedulerPaths.ToArray()), then after rerunning: git stash apply --index <that stash entry>")}
    foreach($ps in $privateStates){if($ps.SchedulerDirtyRaw.Count -gt 0){$repoDir=$ps.Prefix.TrimEnd('/');$quotedRepoDir=Format-PowerShellLiteral $repoDir;$stashSteps.Add("in '$repoDir': git --literal-pathspecs -C $quotedRepoDir stash push -u -m '<tag>' -- $(Format-LiteralPathspecList $ps.SchedulerDirtyRaw), then after rerunning: git -C $quotedRepoDir stash apply --index <that stash entry>")}}
    Complete-Claim 2 'blocked' 'claim.worktree-dirty' "A plan claim cannot run while scheduler input is uncommitted; $($schedulerPaths.Count) path(s) under a Plans root are modified or untracked: $(Format-DirtyPath $schedulerPaths.ToArray()). $(Get-ClaimWaitOutcomePhrase -Capitalize) and $(Get-RetryUntouchedPhrase 'the worktree was not touched' 'this retry did not touch the worktree'). Report this to the user, who decides whether to set those paths aside per owning repository ($($stashSteps -join '; '), which keeps a staged version) or to land that work first." 'stop-report-to-user'
   }
   if(-not $ResumeRetained -and -not $exempt){$route=if($targeted){' To resume uncommitted work retained by an earlier deferral of this Plan, rerun this command with -ResumeRetained.'}else{''};Complete-Claim 2 'blocked' 'claim.worktree-dirty' "Session worktree must be clean before a plan claim; $($dirty.Count) path(s) are modified or untracked: $(Format-DirtyPath $dirty). $(Get-ClaimWaitOutcomePhrase -Capitalize) and $(Get-RetryUntouchedPhrase 'the worktree was not touched' 'this retry did not touch the worktree').$route" $(if($targeted){'resume-with-flag'}else{'stop-report-to-user'})}
   if($context.SessionHead -cne $context.PrimaryTip){
    # The claim below fast-forwards the session, which carries a retained path the primary movement also changed only
    # when Test-CarryableOverlap allows it. NUL-delimited output keeps both sides of the comparison in the same raw path
    # form, and --no-renames lists an incoming rename's source path as well as its destination.
    $incoming=Invoke-NextPlanProcess 'git.exe' @('-C',$context.Worktree,'diff','--name-only','--no-renames','-z',$context.SessionHead,$context.PrimaryTip) $context.Worktree
    if($incoming.ExitCode -ne 0){throw (New-NextPlanStateBlocker "git diff --name-only could not compare the session head with the primary tip. $($incoming.Stderr.Trim())")}
    $incomingPaths=@(($incoming.Stdout -split "`0")|Where-Object{-not [string]::IsNullOrEmpty($_)})
    $overlap=@($dirty|Where-Object{$incomingPaths -ccontains $_})
    $carrySession=$overlap.Count -ne 0 -and (Test-CarryableOverlap $context.Worktree 'session worktree' $context.SessionHead $context.PrimaryTip $overlap @(Get-DirtyPath $status.Stdout -IndexOnly))
    if($overlap.Count -ne 0 -and -not $carrySession){Complete-Claim 2 'blocked' 'claim.worktree-dirty' "The claim cannot proceed because fast-forwarding the session from $($context.SessionHead) to the primary tip $($context.PrimaryTip) would touch $($overlap.Count) retained path(s): $(Format-DirtyPath $overlap). $(Get-ClaimWaitOutcomePhrase -Capitalize) and $(Get-RetryUntouchedPhrase 'the worktree was not touched' 'this retry did not touch the worktree'). Report this to the user, who decides how to resolve it, for example by landing that work first." 'stop-report-to-user'}
   }
   foreach($ps in $privateStates){
    if($ps.Dirty.Count -eq 0){continue}
    # The claim below also fast-forwards each session private project clone to its upstream, under the same carry test.
    $pIncoming=Invoke-NextPlanProcess 'git.exe' @('-C',$ps.Root,'diff','--name-only','--no-renames','-z','HEAD','@{upstream}') $ps.Root
    if($pIncoming.ExitCode -ne 0){throw (New-NextPlanStateBlocker "git diff --name-only could not compare the session private project clone '$($ps.Name)' with its upstream. $($pIncoming.Stderr.Trim())")}
    $pIncomingPaths=@(($pIncoming.Stdout -split "`0")|Where-Object{-not [string]::IsNullOrEmpty($_)}|ForEach-Object{"$($ps.Prefix)$_"})
    $pOverlap=@($ps.Dirty|Where-Object{$pIncomingPaths -ccontains $_})
    $ps.Carry=$pOverlap.Count -ne 0 -and (Test-CarryableOverlap $ps.Root "session private project clone '$($ps.Name)'" 'HEAD' '@{upstream}' $pOverlap @(Get-DirtyPath $ps.StatusStdout -IndexOnly|ForEach-Object{"$($ps.Prefix)$_"}))
    if($pOverlap.Count -ne 0 -and -not $ps.Carry){Complete-Claim 2 'blocked' 'claim.worktree-dirty' "The claim cannot proceed because fast-forwarding the session private project clone '$($ps.Name)' to its upstream would touch $($pOverlap.Count) retained path(s): $(Format-DirtyPath $pOverlap). $(Get-ClaimWaitOutcomePhrase -Capitalize) and $(Get-RetryUntouchedPhrase 'the worktree was not touched' 'this retry did not touch the worktree'). Report this to the user, who decides how to resolve it, for example by landing that work first." 'stop-report-to-user'}
   }
   $result.retained=[ordered]@{count=$dirty.Count;truncated=($dirty.Count -gt 10);paths=@($dirty|Select-Object -First 10)}
  }
  foreach($ps in $privateStates){
   # WorktreeCli's claim path also requires each clone HEAD to be an ancestor of its primary HEAD, so a clone
   # holding any commit its upstream lacks stops here, before any fast-forward moves anything.
   $pRevList=Invoke-NextPlanProcess 'git.exe' @('-C',$ps.Root,'rev-list','@{upstream}..HEAD') $ps.Root
   if($pRevList.ExitCode -ne 0){throw "git rev-list @{upstream}..HEAD failed in the session private project clone '$($ps.Name)'. $($pRevList.Stderr.Trim())"}
   $pHeld=@(($pRevList.Stdout -split "`n")|ForEach-Object{$_.Trim()}|Where-Object{$_.Length -gt 0})
   if($pHeld.Count -ne 0){Complete-Claim 2 'blocked' 'claim.session-diverged' "The session private project clone '$($ps.Name)' holds $($pHeld.Count) commit(s) its upstream does not ($($pHeld -join ', ')), so it cannot be fast-forwarded; $(Get-ClaimWaitOutcomePhrase) and $(Get-RetryUntouchedPhrase 'neither the session branch nor any clone was moved' 'this retry moved neither the session branch nor any clone'). Report this to the user, who decides how to resolve it; these are ordinary unlanded private-project commits to land." 'stop-report-to-user'}
  }
  # The executable-Plan inventory below is read from the session tree, so a session behind primary hides
  # Plans that already exist at the primary tip; fast-forward first so the inventory matches primary.
  if($context.SessionHead -cne $context.PrimaryTip){
   # WorktreeCli's claim path requires session HEAD to be an ancestor of the primary tip, so a session
   # holding any commit the primary tip lacks stops here instead of reaching a confusing claim rejection.
   $behind=Invoke-NextPlanProcess 'git.exe' @('-C',$context.Worktree,'merge-base','--is-ancestor',$context.SessionHead,$context.PrimaryTip) $context.Worktree
   if($behind.ExitCode -gt 1){throw "git merge-base --is-ancestor failed. $($behind.Stderr.Trim())"}
   if($behind.ExitCode -ne 0){
    $revList=Invoke-NextPlanProcess 'git.exe' @('-C',$context.Worktree,'rev-list',"$($context.PrimaryTip)..$($context.SessionHead)") $context.Worktree
    if($revList.ExitCode -ne 0){throw "git rev-list $($context.PrimaryTip)..$($context.SessionHead) failed. $($revList.Stderr.Trim())"}
    $held=@(($revList.Stdout -split "`n")|ForEach-Object{$_.Trim()}|Where-Object{$_.Length -gt 0})
    Complete-Claim 2 'blocked' 'claim.session-diverged' "Session HEAD $($context.SessionHead) holds $($held.Count) commit(s) the primary tip $($context.PrimaryTip) does not ($($held -join ', ')), so the session cannot be fast-forwarded; $(Get-ClaimWaitOutcomePhrase) and $(Get-RetryUntouchedPhrase 'the session branch was not moved' 'this retry did not move the session branch'). Report this to the user, who decides how to resolve it. If the primary branch was rewritten under this session, for example by a history squash, those commits are every commit absent from the current primary history, which can include commits already landed on the old primary history as well as session work, and the user-authorized recovery is pwsh -NoProfile -NonInteractive -File .agents/scripts/Repair-SessionForkPoint.ps1 run from the session worktree root, which replays this session onto the primary tip, after which any replayed commits still ahead of the primary tip are ordinary unlanded commits to land before rerunning this command; that repair changes nothing and reports fork-point.not-recoverable when no recorded session baseline is both off the rewritten primary history and on session HEAD's history, and on every other refusal reports fork-point.repair-refused with the cause in its own message. Otherwise these are ordinary unlanded commits to land." 'stop-report-to-user'
   }
   # A carry saves local work under a uniquely tagged stash, fast-forwards, and restores it with its index; a failure
   # is reported, never rolled back, and the helper's message names that stash whenever it saved one.
   if($carrySession){try{[void](Repair-AgentWorktreeForkPoint $context.Worktree $context.PrimaryTip $context.SessionBranch $context.SessionHead)}catch{if($null -ne $_.Exception.Data -and $_.Exception.Data.Contains('Rebased') -and [bool]$_.Exception.Data['Rebased']){Set-AgentWorktreeSessionConfig -Worktree $context.Worktree -Baseline $context.PrimaryTip;Record-EngineSync};Save-PartialSync;Complete-Claim 1 'error' 'claim.session-sync-failed' "Carrying uncommitted edits in the session worktree across its fast-forward from $($context.SessionHead) to the primary tip $($context.PrimaryTip) failed; $(Get-ClaimWaitOutcomePhrase) and nothing was rolled back, so inspect the session worktree before retrying. $($_.Exception.Message)" 'stop-report-to-user'}}
   else{
    $merge=Invoke-NextPlanProcess 'git.exe' @('-C',$context.Worktree,'merge','--ff-only',$context.PrimaryTip) $context.Worktree
    if($merge.ExitCode -ne 0){Save-PartialSync;$mergeDetail=(($merge.Stdout,$merge.Stderr) -join "`n").Trim();Complete-Claim 1 'error' 'claim.session-sync-failed' "Fast-forwarding the session branch from $($context.SessionHead) to the primary tip $($context.PrimaryTip) failed; $(Get-ClaimWaitOutcomePhrase), and the worktree may be partially updated, so inspect it before retrying. git reported: $mergeDetail" 'stop-report-to-user'}
   }
   Set-AgentWorktreeSessionConfig -Worktree $context.Worktree -Baseline $context.PrimaryTip
   Record-EngineSync
   Save-PartialSync
  }
  foreach($ps in $privateStates){
   $pFrom=$ps.Head;$pTo=$ps.Upstream
   if($pFrom -ceq $pTo){continue}
   if($ps.Carry){try{$cloneBranch=@(Invoke-AgentGit @('-C',$ps.Root,'branch','--show-current'))[0].Trim();[void](Repair-AgentWorktreeForkPoint $ps.Root $pTo $cloneBranch $pFrom)}catch{if($null -ne $_.Exception.Data -and $_.Exception.Data.Contains('Rebased') -and [bool]$_.Exception.Data['Rebased']){Record-PrivateSync $ps $pFrom $pTo};Save-PartialSync;Complete-Claim 1 'error' 'claim.session-sync-failed' "Carrying uncommitted edits in the session private project clone '$($ps.Name)' across its fast-forward from $pFrom to its upstream $pTo failed; $(Get-ClaimWaitOutcomePhrase) and nothing was rolled back, so inspect the clone before retrying. $($_.Exception.Message)" 'stop-report-to-user'}}
   else{
    $pMerge=Invoke-NextPlanProcess 'git.exe' @('-C',$ps.Root,'merge','--ff-only','@{upstream}') $ps.Root
    if($pMerge.ExitCode -ne 0){Save-PartialSync;$pMergeDetail=(($pMerge.Stdout,$pMerge.Stderr) -join "`n").Trim();Complete-Claim 1 'error' 'claim.session-sync-failed' "Fast-forwarding the session private project clone '$($ps.Name)' to its upstream failed; $(Get-ClaimWaitOutcomePhrase), and the clone may be partially updated, so inspect it before retrying. git reported: $pMergeDetail" 'stop-report-to-user'}
   }
   Record-PrivateSync $ps $pFrom $pTo
   Save-PartialSync
  }
  Save-PartialSync
  Complete-PhaseTiming 'sync' $syncPhaseClock
  $validatePhaseClock=[Diagnostics.Stopwatch]::StartNew()
  $validate=Invoke-NextPlanProcess $context.WorktreeCli @('plan','validate','--repo',$context.CommonDirectory,'--worktree',$context.Worktree) $context.Worktree
  $validation=ConvertFrom-NextPlanProcessJson $validate 'plan validate'; $projection=[ordered]@{}; foreach($name in @('status','code','message','diagnostics','healedClaims')){if($validation.PSObject.Properties.Name -ccontains $name){$projection[$name]=$validation.$name}}; $result.validation=$projection
  $validateCode=if($projection.Contains('code')){[string]$projection['code']}else{''}
  $healedCount=if($projection.Contains('healedClaims') -and $null -ne $projection['healedClaims']){@($projection['healedClaims']).Count}else{0}
  Complete-PhaseTiming 'validate' $validatePhaseClock
  if($validateCode -ceq 'local-app-data-unavailable'){Clear-LiveClaim}
  elseif($null -ne $liveClaim -and $healedCount -gt 0){
   try{
    $phaseClock=[Diagnostics.Stopwatch]::StartNew()
    try{$recheckStatus=Get-NextPlanClaimStatus $context $null}finally{Complete-PhaseTiming 'claim-status' $phaseClock}
    if($recheckStatus.ExitCode -eq 0 -and [string]$recheckStatus.Status.code -ceq 'claimed'){
     $recheckExpiry=if($recheckStatus.Status.PSObject.Properties.Name -ccontains 'expiresAt'){$recheckStatus.Status.expiresAt}else{$null}
     Set-LiveClaim ([string]$recheckStatus.Status.plan) ([string]$liveClaim.state) $recheckExpiry
    }else{Clear-LiveClaim}
   }catch{Clear-LiveClaim}
  }
  if($validate.ExitCode -eq 2 -and $validateCode -ceq 'busy'){Complete-Claim 2 'blocked' 'scheduler.busy' "Another session held the plan scheduler for the full wait; $(Get-ClaimWaitOutcomePhrase). Tell the user and retry later." 'retry-later'}
  if($validate.ExitCode -eq 1 -and $validateCode -ceq 'guard-unavailable'){Complete-Claim 1 'error' 'scheduler.guard-unavailable' "The plan scheduler lock storage is unusable; $(Get-ClaimWaitOutcomePhrase). Tell the user - this is not a Plan metadata problem." 'stop-report-to-user'}
  if($validate.ExitCode -ne 0){$exit=if($validate.ExitCode -eq 2){2}else{1};Complete-Claim $exit $(if($exit -eq 2){'blocked'}else{'error'}) 'plan.validation-failed' 'Plan validation failed.' 'stop-report-to-user'}
  # WorktreeCli reads every .md under Documents/Plans/ as a plan document, and one without valid metadata can fail every
  # plan complete|reject, so a layout violation or an invalid-metadata diagnostic stops the run before any claim. A support
  # folder without its Plan is only reported: nothing reads its files, and a .md in one is its own violation.
  $violations=@(Get-AgentPlansLayoutViolation -RepositoryRoot $context.Worktree);$result.integrity=[ordered]@{totalCount=$violations.Count;items=@($violations|Select-Object -First 16);truncated=($violations.Count -gt 16)}
  $invalidMetadata=@(@($projection['diagnostics'])|Where-Object{$null -ne $_ -and $_.PSObject.Properties.Name -ccontains 'code' -and [string]$_.code -ceq 'invalid-metadata'})
  $stopping=@($violations|Where-Object{$_.rule -cne 'support-orphan'})
  if($stopping.Count -ne 0 -or $invalidMetadata.Count -ne 0){$firstViolation=if($stopping.Count -ne 0){" (first: $($stopping[0].rule) '$($stopping[0].path)')"}else{''};$firstInvalid=if($invalidMetadata.Count -ne 0 -and $invalidMetadata[0].PSObject.Properties.Name -ccontains 'plan'){" (first: '$([string]$invalidMetadata[0].plan)')"}else{''};Complete-Claim 2 'blocked' 'claim.plans-integrity' "Blocking problems in Documents/Plans/: $($stopping.Count) layout violation(s)$firstViolation and $($invalidMetadata.Count) invalid-metadata diagnostic(s)$firstInvalid; $(Get-ClaimWaitOutcomePhrase). Report each listed integrity item and diagnostic to the user." 'stop-report-to-user'}
  if($null -ne $pattern){
   $listed=Get-PlanListing $context
   if($listed.ExitCode -ne 0){Complete-PlanListFailure $listed}
   $candidates=@(Get-PartialPlanMatch $validation $listed.Listing $pattern)
   if($candidates.Count -ne 1 -and (Test-TipsAdvancedSinceSync $context $privateStates)){continue retryLoop}
   if($candidates.Count -eq 0){
    if($null -ne $pinnedPlan){
     $movedMessage=Get-TargetedNoneMessage $context $pinnedPlan
     if($result.Contains('moved')){Clear-LiveClaim;Clear-PartialSync;Complete-Claim 2 'blocked' 'claim.plan-moved' $movedMessage 'stop-report-to-user'}
     $result.Remove('holder')
    }
    Clear-PartialSync;Complete-Claim 2 'blocked' 'plan-name-not-found' "Pattern '$pattern' matched no validated executable Plan." 'stop-report-to-user'
   }
   if($candidates.Count -gt 1){$result.candidates=@($candidates);Clear-PartialSync;Complete-Claim 2 'blocked' 'plan-name-ambiguous' "Pattern '$pattern' matched multiple validated executable Plans; pass the full path of one from candidates." 'stop-report-to-user'}
   if($null -ne $pinnedPlan -and $candidates[0] -cne $pinnedPlan){
    if(Test-TipsAdvancedSinceSync $context $privateStates){continue retryLoop}
    $phaseClock=[Diagnostics.Stopwatch]::StartNew()
    try{$mismatchStatus=Get-NextPlanClaimStatus $context $candidates[0]}finally{Complete-PhaseTiming 'claim-status' $phaseClock}
    $mismatchCode=if($mismatchStatus.Status.PSObject.Properties.Name -ccontains 'code'){[string]$mismatchStatus.Status.code}else{''}
    if($mismatchStatus.ExitCode -eq 2 -and $mismatchCode -ceq 'claim-plan-mismatch'){Clear-LiveClaim;$result.conflict=[ordered]@{requestedPlan=[string]$mismatchStatus.Status.requestedPlan;heldPlan=[string]$mismatchStatus.Status.heldPlan};Clear-PartialSync;Complete-Claim 2 'blocked' 'claim.plan-mismatch' 'This session already holds a different Plan claim.' 'stop-report-to-user'}
    if($mismatchStatus.ExitCode -eq 2 -and $mismatchCode -ceq 'busy'){Complete-Claim 2 'blocked' 'scheduler.busy' "Another session held the plan scheduler for the full wait; $(Get-ClaimWaitOutcomePhrase). Tell the user and retry later." 'retry-later'}
    if($mismatchStatus.ExitCode -eq 1 -and $mismatchCode -ceq 'guard-unavailable'){Complete-Claim 1 'error' 'scheduler.guard-unavailable' "The plan scheduler lock storage is unusable; $(Get-ClaimWaitOutcomePhrase). Tell the user - this is not a Plan metadata problem." 'stop-report-to-user'}
    if($mismatchStatus.ExitCode -ne 0){$exit=if($mismatchStatus.ExitCode -eq 2){2}else{1};Complete-Claim $exit $(if($exit -eq 2){'blocked'}else{'error'}) 'claim.failed' "WorktreeCli plan claim-status failed while checking held Plan '$pinnedPlan' against '$($candidates[0])' (exit $($mismatchStatus.ExitCode), code '$mismatchCode')." 'stop-report-to-user'}
    if($mismatchCode -ceq 'claimed'){Clear-LiveClaim;$result.conflict=[ordered]@{requestedPlan=$candidates[0];heldPlan=$pinnedPlan};Clear-PartialSync;Complete-Claim 2 'blocked' 'claim.plan-mismatch' 'This session already holds a different Plan claim.' 'stop-report-to-user'}
    Clear-LiveClaim
    $pinnedMessage=Get-TargetedNoneMessage $context $pinnedPlan
    if($result.Contains('moved')){Clear-PartialSync;Complete-Claim 2 'blocked' 'claim.plan-moved' $pinnedMessage 'stop-report-to-user'}
    Clear-PartialSync;Complete-Claim 0 'pass' 'none-available' $pinnedMessage 'stop-no-checkpoint'
   }
   $Plan=$candidates[0]
  }
  # An unnamed claim selects only among eligible Plans that overlap no Plan another session holds. A run that cannot tell
  # whether this session holds a Plan leaves the check out: plan claim-next reports a held Plan, and the check after the
  # claim covers a new one.
  $selectAmong=$Among;$passedOver=@()
  if(-not $targeted -and $null -eq $pinnedPlan -and $knownUnclaimed){
   $listed=Get-PlanListing $context
   if($listed.ExitCode -ne 0){if(Test-TipsAdvancedSinceSync $context $privateStates){continue retryLoop};Complete-PlanListFailure $listed}
   # plan list rows carry no tier.
   $tierPlans=@($validation.plans|Where-Object{$hasTier -and [string]$_.tier -ceq $Tier}|ForEach-Object{[string]$_.path})
   $considered=@($listed.Listing.plans|Where-Object{[string]$_.state -ceq 'eligible' -and (-not $hasAmong -or $Among -ccontains [string]$_.path) -and (-not $hasTier -or $tierPlans -ccontains [string]$_.path)}|ForEach-Object{[string]$_.path})
   $heldPlans=@(Get-OtherHeldPlans $context $listed.Listing)
   $passedOver=@($considered|ForEach-Object{Find-PlanOverlap $context $_ $heldPlans})
   if($passedOver.Count -ne 0){
    $selectAmong=@($considered|Where-Object{$passedOver.Plan -cnotcontains $_})
    # Without any --among, plan claim-next would claim a Plan just passed over.
    if($selectAmong.Count -eq 0){
     if(Test-TipsAdvancedSinceSync $context $privateStates){continue retryLoop}
     Clear-PartialSync;Complete-Claim 0 'pass' 'none-available' (Get-UnnamedNoneMessage) 'stop-no-checkpoint'
    }
   }
  }
  # A bare run holding a claim targets that Plan, so a claim healed away since the lookup ends in none or a fresh claim on
  # that same Plan, never in a claim on another Plan over this Plan's retained work.
  $claimArguments=@('plan','claim-next','--repo',$context.CommonDirectory,'--primary-worktree',$context.Primary,'--worktree',$context.Worktree,'--branch',$context.SessionBranch,'--owner',$context.Owner,'--session',$context.Session);if($Plan){$claimArguments+=@('--plan',$Plan)}elseif($null -ne $pinnedPlan){$claimArguments+=@('--plan',$pinnedPlan)}else{if($hasTier){$claimArguments+=@('--tier',[string]$Tier)};foreach($amongPlan in $selectAmong){$claimArguments+=@('--among',$amongPlan)}};if($AllowAgentCliMismatch){$claimArguments+='--allow-agent-cli-mismatch'};if($UserAuthorizedTakeover){$claimArguments+='--user-authorized-takeover'}
  $claimNextPhaseClock=[Diagnostics.Stopwatch]::StartNew()
  while($true){
   $script:targetedAgentCliMismatch=$null
   $script:absentPlanHasPartialMatch=$false
   $response=Invoke-NextPlanProcess $context.WorktreeCli $claimArguments $context.Worktree;$claim=ConvertFrom-NextPlanProcessJson $response 'plan claim-next'
   $claimErrorCode=if($claim.PSObject.Properties.Name -ccontains 'code'){[string]$claim.code}else{''}
   if($response.ExitCode -eq 2 -and $claimErrorCode -ceq 'claim-plan-mismatch'){Complete-PhaseTiming 'claim-next' $claimNextPhaseClock;Clear-LiveClaim;$result.conflict=[ordered]@{requestedPlan=[string]$claim.requestedPlan;heldPlan=[string]$claim.heldPlan};Clear-PartialSync;Complete-Claim 2 'blocked' 'claim.plan-mismatch' 'This session already holds a different Plan claim.' 'stop-report-to-user'}
   if($response.ExitCode -eq 2 -and $claimErrorCode -ceq 'landing-in-progress'){
    Clear-LiveClaim
    if(Test-AgentSharedTargetBranch $context.TargetBranch){
     $cause,$markerFailure=[string]$claim.message -split [regex]::Escape('; the remote claim ref was not deleted: '),2
     $sharedTargetMove=if($cause.StartsWith('the shared branch or main moved',[StringComparison]::Ordinal)){$cause}else{''}
     if($null -ne $markerFailure){Add-RemoteReleaseFailure 'A remote claim marker was not deleted earlier in this run' $markerFailure}
    }
    $remainingMs=$landingWaitBudgetMs - $landingWaitClock.Elapsed.TotalMilliseconds
    if($remainingMs -le 0){
     Complete-PhaseTiming 'claim-next' $claimNextPhaseClock
     Complete-WaitBudgetExceeded $context
    }
    $sleepMs=[Math]::Max(1,[int][Math]::Ceiling([Math]::Min([double]$landingPollMs,$remainingMs)))
    Start-Sleep -Milliseconds $sleepMs
    Complete-PhaseTiming 'claim-next' $claimNextPhaseClock
    continue retryLoop
   }
   if($response.ExitCode -ne 0){
    Complete-PhaseTiming 'claim-next' $claimNextPhaseClock
    if($claimErrorCode -cin @('local-app-data-unavailable','scan-failed','claim-scan-failed','storage-failed','guard-unavailable','claim-write-failed','remote-claims-unavailable')){Clear-LiveClaim}
    $noClaimSuffix=if($claimErrorCode -ceq 'remote-claims-unavailable'){"; $(Get-ClaimWaitOutcomePhrase)"}else{''}
    $detail=(($response.Stdout,$response.Stderr) -join "`n").Trim();$exit=if($response.ExitCode -eq 2){2}else{1};Complete-Claim $exit $(if($exit -eq 2){'blocked'}else{'error'}) 'claim.rejected' "WorktreeCli rejected the plan claim (exit $($response.ExitCode))$noClaimSuffix. WorktreeCli reported: $detail" 'stop-report-to-user'
   }
   $code=$claimErrorCode
   if($code -cne 'none'){Complete-PhaseTiming 'claim-next' $claimNextPhaseClock;break}
   Clear-LiveClaim
   if(Test-TipsAdvancedSinceSync $context $privateStates){Complete-PhaseTiming 'claim-next' $claimNextPhaseClock;continue retryLoop}
   $diagnosticPlan=if($Plan){$Plan}elseif($null -ne $pinnedPlan){$pinnedPlan}else{''}
   if($claim.PSObject.Properties.Name -ccontains 'agentCliLock' -and -not [string]::IsNullOrWhiteSpace([string]$claim.agentCliLock)){Complete-PhaseTiming 'claim-next' $claimNextPhaseClock;$result.agentCliLock=[string]$claim.agentCliLock;Clear-PartialSync;Complete-Claim 0 'pass' 'none-available' "The requested Plan '$diagnosticPlan' is locked to agent CLI '$($result.agentCliLock)'." 'stop-no-checkpoint'}
   if($claim.PSObject.Properties.Name -ccontains 'remoteHold'){Complete-PhaseTiming 'claim-next' $claimNextPhaseClock;Clear-PartialSync;Complete-Claim 0 'pass' 'none-available' "The requested Plan '$diagnosticPlan' cannot be claimed: $(([string]$claim.remoteHold).Trim().TrimEnd('.'))." 'stop-no-checkpoint'}
   $message=if($diagnosticPlan){Get-TargetedNoneMessage $context $diagnosticPlan}else{Get-UnnamedNoneMessage}
   if($result.Contains('moved')){Complete-PhaseTiming 'claim-next' $claimNextPhaseClock;Clear-PartialSync;Complete-Claim 2 'blocked' 'claim.plan-moved' $message 'stop-report-to-user'}
   # The rerun as a partial pattern passes the gates above again, because the dirty gate let uncommitted Plans-root paths
   # through only for an exact request. A takeover or an agent CLI override applies only to the Plan it names.
   if($targeted -and $null -eq $pattern -and -not $UserAuthorizedTakeover -and -not $AllowAgentCliMismatch -and $script:absentPlanHasPartialMatch){Complete-PhaseTiming 'claim-next' $claimNextPhaseClock;$pattern=$Plan;continue retryLoop}
   if(-not $takeover -or -not $result.Contains('holder') -or [string]$result.holder.session -ceq $context.Session){Complete-PhaseTiming 'claim-next' $claimNextPhaseClock;Clear-PartialSync;Complete-Claim 0 'pass' 'none-available' $message 'stop-no-checkpoint'}
   if(-not $AllowAgentCliMismatch -and -not [string]::IsNullOrWhiteSpace($script:targetedAgentCliMismatch)){Complete-PhaseTiming 'claim-next' $claimNextPhaseClock;$result.agentCliLock=$script:targetedAgentCliMismatch;Clear-PartialSync;Complete-Claim 0 'pass' 'none-available' "The requested Plan '$diagnosticPlan' is claimed by session $($result.holder.session) in worktree '$($result.holder.worktree)' and is also locked to agent CLI '$($result.agentCliLock)'; the existing claim was left intact until both takeover and CLI override are authorized." 'stop-no-checkpoint'}
   $takeover=$false
   # Every scheduler claim is created by this script with owner and session both set to the session ID, and plan unclaim
   # finds a claim by owner and session alone, using --worktree only to resolve the repository.
   $unclaim=Invoke-NextPlanProcess $context.WorktreeCli @('plan','unclaim','--repo',$context.CommonDirectory,'--worktree',$context.Worktree,'--owner',$result.holder.session,'--session',$result.holder.session) $context.Worktree
   $releaseCode=Read-UnclaimCode $unclaim $diagnosticPlan
   if($unclaim.ExitCode -ne 0 -or $releaseCode -notin @('released','already-absent')){Complete-PhaseTiming 'claim-next' $claimNextPhaseClock;$exit=if($unclaim.ExitCode -eq 2){2}else{1};Complete-Claim $exit $(if($exit -eq 2){'blocked'}else{'error'}) 'claim.takeover-failed' "WorktreeCli did not release the claim session $($result.holder.session) holds on '$diagnosticPlan' (exit $($unclaim.ExitCode), code '$releaseCode'); no Plan was claimed." 'stop-report-to-user'}
   $script:releasedHolder=$result.holder
  }
  if($code -cne 'claimed' -and $code -cne 'existing'){throw "plan claim-next returned an unknown result code '$code'."}
  $claimExpiry=if($claim.PSObject.Properties.Name -ccontains 'expiresAt'){$claim.expiresAt}else{$null}
  if($code -ceq 'existing'){
   $pinnedPlan=[string]$claim.plan
   Set-LiveClaim ([string]$claim.plan) $(if($claimedInThisRun){'claimed'}else{'existing'}) $claimExpiry
   $existingWaited=Wait-ForLandingLockClear $context $landingWaitClock $landingWaitBudgetMs $landingPollMs
   if($existingWaited -or (Test-TipsAdvancedSinceSync $context $privateStates)){
    continue retryLoop
   }
   Sync-LiveClaimLiveness
   if($null -eq $liveClaim){continue retryLoop}
  }else{
   $freshProvisionalClaim=(-not $targeted -or $null -ne $pattern) -and $null -eq $pinnedPlan
   Set-LiveClaim ([string]$claim.plan) 'claimed' $claimExpiry
   # Another session can claim an overlapping Plan after the listing above. Every claim lives equally long, so of two such
   # claims only the later one meets a holder that expires no later than itself, and only that one is given back.
   $overlap=$null;$listed=$null;$checkError=$null
   if(-not $targeted){
    try{
     if(@(Get-PlanNamedFiles $context ([string]$claim.plan)).Count -ge $overlapFileCutoff){
      $listed=Get-PlanListing $context
      if($listed.ExitCode -eq 0){$overlap=Find-PlanOverlap $context ([string]$claim.plan) @(Get-OtherHeldPlans $context $listed.Listing|Where-Object{$_.ExpiresAt -le $liveClaimExpiresAt})}
     }
    }catch{$checkError=$_}
   }
   $checkFailed=$null -ne $overlap -or $null -ne $checkError -or ($null -ne $listed -and $listed.ExitCode -ne 0)
   if($checkFailed -or (Test-TipsAdvancedSinceSync $context $privateStates)){
    if($freshProvisionalClaim -or $checkFailed){
     $unclaim=Invoke-NextPlanProcess $context.WorktreeCli @('plan','unclaim','--repo',$context.CommonDirectory,'--worktree',$context.Worktree,'--owner',$context.Owner,'--session',$context.Session) $context.Worktree
     $releaseCode=Read-UnclaimCode $unclaim ([string]$claim.plan)
     if($unclaim.ExitCode -eq 0 -and $releaseCode -in @('released','already-absent')){
      Clear-LiveClaim
      if($freshProvisionalClaim){$claimedInThisRun=$false;$knownUnclaimed=$true;continue retryLoop}
      # The session held this Plan when the run started and may keep unfinished work for it, so no other Plan is selected.
      if($null -ne $overlap){$passedOver=@($overlap);Clear-PartialSync;Complete-Claim 0 'pass' 'none-available' "This session's claim on '$($overlap.Plan)' ended during the run and was not renewed.$(Get-PassedOverSentence -NoneAvailable)" 'stop-no-checkpoint'}
      if($null -ne $checkError){throw $checkError}
      Complete-PlanListFailure $listed
     }
     $claimedInThisRun=$true;$pinnedPlan=[string]$claim.plan
     $exit=if($unclaim.ExitCode -eq 2){2}else{1}
     Complete-Claim $exit $(if($exit -eq 2){'blocked'}else{'error'}) 'claim.failed' "The claim this run made on '$([string]$claim.plan)' has to be given back, and releasing it failed (exit $($unclaim.ExitCode), code '$releaseCode')." 'stop-report-to-user'
    }
    $claimedInThisRun=$true;$pinnedPlan=[string]$claim.plan
    continue retryLoop
   }
   $claimedInThisRun=$true;$pinnedPlan=[string]$claim.plan
  }
  break retryLoop
 }
 $finalClaimState=if($claimedInThisRun){'claimed'}else{$code}
 $finalClaimExpiry=if($claim.PSObject.Properties.Name -ccontains 'expiresAt'){$claim.expiresAt}else{$null}
 Set-LiveClaim ([string]$claim.plan) $finalClaimState $finalClaimExpiry
 $planMeta=Get-PlanSectionMetadata $context.Worktree $result.claim.plan
 $result.claim.lineCount=$planMeta.lineCount;$result.claim.sections=$planMeta.sections;$result.claim.tier=$planMeta.tier
 $result.claim.workflowMode=if(Test-AgentSessionAutonomousMode $context.Worktree @([string]$result.claim.plan)){'autonomous'}else{'interactive'}
 $planChanged=if($result.Contains('sync')){Test-ClaimedPlanChanged $context $result.sync $privateStates ([string]$result.claim.plan)}else{$null}
 $buildInputsChanged=if($result.Contains('sync')){Test-SyncBuildInputsChanged $context $result.sync}else{$null}
 Clear-PartialSync
 if($finalClaimState -ceq 'existing'){Complete-Claim 0 'pass' 'reused' 'Existing Plan claim remains live for this session.' 'prepare' $planChanged $buildInputsChanged}
 Complete-Claim 0 'pass' 'ok' "Plan claimed for this session.$(Get-PassedOverSentence)" 'prepare' $planChanged $buildInputsChanged
} catch {if(Get-Command Test-NextPlanStateBlocker -ErrorAction SilentlyContinue){if(Test-NextPlanStateBlocker $_){Complete-Claim 2 'blocked' 'claim.context-conflict' $_.Exception.Message 'stop-report-to-user'}};Complete-Claim 1 'error' 'claim.failed' $_.Exception.Message 'stop-report-to-user'}
