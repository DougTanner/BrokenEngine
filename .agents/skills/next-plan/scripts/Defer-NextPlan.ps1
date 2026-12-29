[CmdletBinding()]
param()
$ErrorActionPreference='Stop';Set-StrictMode -Version Latest
$result=[ordered]@{schemaVersion='broken-engine-next-plan-deferral-result/v1';status='error';code='internal.error';message='Deferral did not run.';nextAction='stop-report-to-user';claim=$null}
function Complete-Deferral([int]$ExitCode,[string]$Status,[string]$Code,[string]$Message,[string]$NextAction){$result.status=$Status;$result.code=$Code;$result.message=$Message;$result.nextAction=$NextAction;[Console]::Out.Write(($result|ConvertTo-Json -Depth 20 -Compress));exit $ExitCode}
# NUL-delimited porcelain v1 emits raw paths, so a path containing a space or a quotable character is never C-quoted;
# a rename or copy record is followed by one extra field holding the original path, and both sides are worktree paths
# the resume claim must weigh.
function Get-DirtyPath([string]$Porcelain){$paths=[Collections.Generic.List[string]]::new();$fields=@($Porcelain -split "`0");$index=0;while($index -lt $fields.Count){$record=$fields[$index];$index++;if($record.Length -lt 4){continue};$paths.Add($record.Substring(3));$state=$record.Substring(0,2);if($state.Contains('R') -or $state.Contains('C')){if($index -lt $fields.Count){$paths.Add($fields[$index]);$index++}}};return $paths}
try {
	$sharedScripts=Join-Path $PSScriptRoot '..\..\..\scripts';if(-not (Test-Path -LiteralPath (Join-Path $sharedScripts 'AgentScriptCommon.psm1'))){$sharedScripts=Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'}
	Import-Module (Join-Path $sharedScripts 'AgentScriptCommon.psm1') -Force -DisableNameChecking
	Import-Module (Join-Path $PSScriptRoot 'NextPlanWorkflowCommon.psm1') -Force -DisableNameChecking
	# Releasing a claim needs no target tip, so a shared branch deleted on the remote does not stop a deferral.
	$context=Get-NextPlanContext -AllowMissingTarget
	$status=Get-NextPlanClaimStatus $context
	$claimArguments=$status.Arguments;$claimStatus=$status.Status
	if($status.ExitCode -ne 0){Complete-Deferral $(if($status.ExitCode -eq 2){2}else{1}) $(if($status.ExitCode -eq 2){'blocked'}else{'error'}) 'defer.claim-status-failed' 'WorktreeCli could not report the Plan claim.' 'stop-report-to-user'}
	if([string]$claimStatus.code -ceq 'none'){Complete-Deferral 0 'pass' 'no-claim' 'No Plan claim is present.' 'checkpoint-followup-gate'}
	# Read the retained work before releasing, so a failure to read it stops with the claim still held.
	$tree=Invoke-NextPlanProcess 'git.exe' @('-C',$context.Worktree,'status','--porcelain=v1','-z','--untracked-files=all') $context.Worktree
	if($tree.ExitCode -ne 0){throw (New-NextPlanStateBlocker "git status could not read the session worktree, so retained work could not be reported; the Plan claim is unchanged. $($tree.Stderr.Trim())")}
	$retained=@(Get-DirtyPath $tree.Stdout)
	# Each session private project clone's retained work is reported under its session prefix.
	foreach($repo in @(Get-AgentPrivateProjectRepositories $context.Worktree)){
		$repoTree=Invoke-NextPlanProcess 'git.exe' @('-C',$repo.Root,'status','--porcelain=v1','-z','--untracked-files=all') $repo.Root
		if($repoTree.ExitCode -ne 0){throw (New-NextPlanStateBlocker "git status could not read the session private project clone '$($repo.Name)', so retained work could not be reported; the Plan claim is unchanged. $($repoTree.Stderr.Trim())")}
		$retained+=@(Get-DirtyPath $repoTree.Stdout|ForEach-Object{"$($repo.Prefix)$_"})
	}
	$response=Invoke-NextPlanProcess $context.WorktreeCli (@('plan','unclaim')+$claimArguments) $context.Worktree
	$release=ConvertFrom-NextPlanProcessJson $response 'plan unclaim'
	if($response.ExitCode -ne 0 -or [string]$release.code -notin @('released','already-absent')){Complete-Deferral $(if($response.ExitCode -eq 2){2}else{1}) $(if($response.ExitCode -eq 2){'blocked'}else{'error'}) 'defer.unclaim-failed' 'WorktreeCli did not release the Plan claim.' 'stop-report-to-user'}
	$result.claim=[ordered]@{released=$true};$result.retained=[ordered]@{count=$retained.Count;truncated=($retained.Count -gt 10);paths=@($retained|Select-Object -First 10)}
	$message='Plan claim deferred.'
	if($release.PSObject.Properties.Name -ccontains 'remoteFailure'){$message+=" The remote claim was not released: $(([string]$release.remoteFailure).Trim().TrimEnd('.'))."}
	# The release check above admits only 'released' and 'already-absent', and both take the deferral row's checkpoint route.
	Complete-Deferral 0 'pass' ([string]$release.code) $message 'checkpoint-followup-gate'
} catch {if(Get-Command Test-NextPlanStateBlocker -ErrorAction SilentlyContinue){if(Test-NextPlanStateBlocker $_){Complete-Deferral 2 'blocked' 'defer.context-conflict' $_.Exception.Message 'stop-report-to-user'}};Complete-Deferral 1 'error' 'defer.failed' $_.Exception.Message 'stop-report-to-user'}
