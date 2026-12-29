Set-StrictMode -Version Latest

$script:FinalizeUtf8 = [Text.UTF8Encoding]::new($false, $true)
$script:PostLandingTimeoutSeconds = 1200

function Get-FinalizeRootPreservingFullPath([string] $Path) {
	$full = [IO.Path]::GetFullPath($Path)
	$root = [IO.Path]::GetPathRoot($full)
	if ($full.Length -gt $root.Length) {
		return $full.TrimEnd([IO.Path]::DirectorySeparatorChar, [IO.Path]::AltDirectorySeparatorChar)
	}
	return $full
}

if (-not ('BrokenEngine.FinalizeWorkflowPathIdentity' -as [type])) {
	Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;
namespace BrokenEngine {
public static class FinalizeWorkflowPathIdentity {
 [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
 static extern SafeFileHandle CreateFileW(string name,uint access,uint share,IntPtr security,uint creation,uint flags,IntPtr template);
 [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
 static extern uint GetFinalPathNameByHandleW(SafeFileHandle file,StringBuilder path,uint size,uint flags);
 public static string Resolve(string path) {
  using(var handle=CreateFileW(path,0,7,IntPtr.Zero,3,0x02000000,IntPtr.Zero)) {
   if(handle.IsInvalid) throw new Win32Exception(Marshal.GetLastWin32Error());
   var buffer=new StringBuilder(32768); uint length=GetFinalPathNameByHandleW(handle,buffer,(uint)buffer.Capacity,0);
   if(length==0 || length>=buffer.Capacity) throw new Win32Exception(Marshal.GetLastWin32Error());
   string result=buffer.ToString();
   if(result.StartsWith(@"\\?\UNC\",StringComparison.OrdinalIgnoreCase)) return @"\\"+result.Substring(8);
   if(result.StartsWith(@"\\?\",StringComparison.OrdinalIgnoreCase)) return result.Substring(4);
   return result;
  }
 }
}}
'@
}

function Get-FinalizeExistingWindowsIdentity([string] $Path, [string] $Label = 'Path') {
	$full = Get-FinalizeRootPreservingFullPath $Path
	if (-not (Test-Path -LiteralPath $full)) { throw "$Label does not exist: '$full'." }
	try {
		return Get-FinalizeRootPreservingFullPath ([BrokenEngine.FinalizeWorkflowPathIdentity]::Resolve($full))
	}
	catch {
		throw "Unable to resolve $Label identity '$full': $($_.Exception.Message)"
	}
}

function Test-FinalizeExistingIdentityEqual([string] $Candidate, [string] $Expected) {
	try {
		if (-not (Test-Path -LiteralPath (Get-FinalizeRootPreservingFullPath $Candidate))) { return $false }
		return (Get-FinalizeExistingWindowsIdentity $Candidate 'Registered worktree').Equals($Expected, [StringComparison]::OrdinalIgnoreCase)
	}
	catch {
		return $false
	}
}

# A positive TimeoutSeconds bounds the process and its output streams; past it the process tree is killed and this throws.
function Invoke-FinalizeNativeText([string] $Executable, [string[]] $Arguments, [string] $WorkingDirectory, [int] $TimeoutSeconds = 0) {
	$start = [Diagnostics.ProcessStartInfo]::new()
	$start.FileName = $Executable
	$start.WorkingDirectory = $WorkingDirectory
	$start.UseShellExecute = $false
	$start.RedirectStandardOutput = $true
	$start.RedirectStandardError = $true
	$start.StandardOutputEncoding = $script:FinalizeUtf8
	$start.StandardErrorEncoding = $script:FinalizeUtf8
	foreach ($argument in $Arguments) { [void] $start.ArgumentList.Add($argument) }
	$process = [Diagnostics.Process]::new()
	$process.StartInfo = $start
	if (-not $process.Start()) { throw "Could not start '$Executable'." }
	$stdoutTask = $process.StandardOutput.ReadToEndAsync()
	$stderrTask = $process.StandardError.ReadToEndAsync()
	if ($TimeoutSeconds -gt 0 -and -not [Threading.Tasks.Task]::WaitAll([Threading.Tasks.Task[]]@($process.WaitForExitAsync(), $stdoutTask, $stderrTask), $TimeoutSeconds * 1000)) {
		$process.Kill($true)
		throw "'$Executable' exceeded its limit of $TimeoutSeconds seconds and was stopped."
	}
	$process.WaitForExit()
	$result = [pscustomobject]@{
		ExitCode = $process.ExitCode
		Stdout = $stdoutTask.GetAwaiter().GetResult()
		Stderr = $stderrTask.GetAwaiter().GetResult()
	}
	$process.Dispose()
	return $result
}

function Invoke-FinalizeGit([string] $Worktree, [string[]] $Arguments) {
	$response = Invoke-FinalizeNativeText 'git.exe' (@('-C', $Worktree) + $Arguments) $Worktree
	if ($response.ExitCode -ne 0) { throw "git $($Arguments -join ' ') failed: $($response.Stderr.Trim())." }
	return $response.Stdout
}

function Test-FinalizeGitSuccess([string] $Worktree, [string[]] $Arguments) {
	return (Invoke-FinalizeNativeText 'git.exe' (@('-C', $Worktree) + $Arguments) $Worktree).ExitCode -eq 0
}

function Get-FinalizeGitIdentity([string] $Worktree, [string] $Label = 'Worktree') {
	$identity = Get-FinalizeExistingWindowsIdentity $Worktree $Label
	$topLevel = Get-FinalizeExistingWindowsIdentity ((Invoke-FinalizeGit $identity @('rev-parse', '--show-toplevel')).Trim()) "$Label Git top-level"
	if (-not $identity.Equals($topLevel, [StringComparison]::OrdinalIgnoreCase)) {
		throw "$Label is not a Git top-level: '$identity'."
	}
	$common = Get-FinalizeExistingWindowsIdentity ((Invoke-FinalizeGit $identity @('rev-parse', '--path-format=absolute', '--git-common-dir')).Trim()) "$Label Git common directory"
	$branch = (Invoke-FinalizeGit $identity @('branch', '--show-current')).Trim()
	$head = (Invoke-FinalizeGit $identity @('rev-parse', 'HEAD')).Trim()
	if ([string]::IsNullOrWhiteSpace($branch) -or $head -cnotmatch '^[0-9a-f]{40}$') {
		throw "$Label has an unattached branch or malformed HEAD."
	}
	return [pscustomobject]@{ Worktree = $identity; CommonDirectory = $common; Branch = $branch; Head = $head }
}

function Assert-FinalizeGitPath([string] $Path) {
	if ([string]::IsNullOrEmpty($Path) -or $Path.IndexOf("`0", [StringComparison]::Ordinal) -ge 0 -or
		$Path.IndexOf("`r", [StringComparison]::Ordinal) -ge 0 -or $Path.IndexOf("`n", [StringComparison]::Ordinal) -ge 0 -or
		$Path.Contains('\', [StringComparison]::Ordinal) -or $Path.StartsWith('/', [StringComparison]::Ordinal) -or
		$Path -match '^[A-Za-z]:' -or [IO.Path]::IsPathRooted($Path)) {
		throw "Git path is not canonical repository-relative text: '$Path'."
	}
	foreach ($component in $Path.Split('/')) {
		if ([string]::IsNullOrEmpty($component) -or $component -ceq '.' -or $component -ceq '..') {
			throw "Git path contains an empty or traversing component: '$Path'."
		}
	}
}

function Get-FinalizeWorktreeRecords([string] $Worktree) {
	$records = [Collections.Generic.List[object]]::new()
	$current = $null
	$output = Invoke-FinalizeGit $Worktree @('worktree', 'list', '--porcelain', '-z')
	foreach ($field in $output.Split([char]0, [StringSplitOptions]::RemoveEmptyEntries)) {
		if ($field.StartsWith('worktree ', [StringComparison]::Ordinal)) {
			if ($null -ne $current) { $records.Add([pscustomobject] $current) }
			$current = [ordered]@{ Path = $field.Substring(9); Head = $null; Branch = $null; Prunable = $false; Bare = $false }
		}
		elseif ($null -ne $current -and $field.StartsWith('HEAD ', [StringComparison]::Ordinal)) { $current.Head = $field.Substring(5) }
		elseif ($null -ne $current -and $field.StartsWith('branch refs/heads/', [StringComparison]::Ordinal)) { $current.Branch = $field.Substring(18) }
		elseif ($null -ne $current -and $field.StartsWith('prunable', [StringComparison]::Ordinal)) { $current.Prunable = $true }
		elseif ($null -ne $current -and $field -ceq 'bare') { $current.Bare = $true }
	}
	if ($null -ne $current) { $records.Add([pscustomobject] $current) }
	return $records.ToArray()
}

function Test-FinalizeWorktreeRegistration([string] $RepositoryWorktree, [string] $ExpectedWorktree, [string] $ExpectedBranch, [string] $ExpectedHead) {
	$expectedIdentity = Get-FinalizeExistingWindowsIdentity $ExpectedWorktree 'Expected worktree'
	$records = @(Get-FinalizeWorktreeRecords $RepositoryWorktree | Where-Object {
		-not $_.Prunable -and -not $_.Bare -and (Test-FinalizeExistingIdentityEqual $_.Path $expectedIdentity)
	})
	if ($records.Count -ne 1) { return [pscustomobject]@{ Registered = $false; Message = 'Worktree is not uniquely registered by canonical identity.' } }
	$record = $records[0]
	if ($record.Head -cne $ExpectedHead -or $record.Branch -cne $ExpectedBranch) {
		return [pscustomobject]@{ Registered = $false; Message = 'Registered worktree branch or HEAD differs from the expected identity.' }
	}
	return [pscustomobject]@{ Registered = $true; Message = 'Worktree registration matches canonical identity.' }
}

function New-FinalizeLandingSanityResult([bool] $Ok, [string] $Code, [string] $Message, $Session, $Primary, [string] $WorktreeCliExecutable) {
	return [pscustomobject]@{
		Ok = $Ok
		Code = $Code
		Message = $Message
		SessionWorktree = $(if ($null -ne $Session) { $Session.Worktree } else { $null })
		PrimaryWorktree = $(if ($null -ne $Primary) { $Primary.Worktree } else { $null })
		GitCommonDirectory = $(if ($null -ne $Session) { $Session.CommonDirectory } else { $null })
		SessionTip = $(if ($null -ne $Session) { $Session.Head } else { $null })
		PrimaryTip = $(if ($null -ne $Primary) { $Primary.Head } else { $null })
		WorktreeCliExecutable = $WorktreeCliExecutable
	}
}

function Get-FinalizeActiveGitOperationMarker([string] $Repository) {
	foreach ($marker in @('MERGE_HEAD', 'rebase-merge', 'rebase-apply', 'CHERRY_PICK_HEAD', 'REVERT_HEAD', 'BISECT_LOG', 'sequencer')) {
		$markerPath = (Invoke-FinalizeGit $Repository @('rev-parse', '--path-format=absolute', '--git-path', $marker)).Trim()
		if (Test-Path -LiteralPath $markerPath) { return $marker }
	}
	return $null
}

# Structural sanity shared by approval preparation and landing: two Git top-levels of one
# repository on the expected branches and tips, no Git operation in progress, clean trees,
# and the canonical WorktreeCli the session reaches through its primary Output link.
function Test-FinalizeLandingSanity {
	[CmdletBinding()] param(
		[Parameter(Mandatory)][string] $SessionWorktree,
		[Parameter(Mandatory)][string] $PrimaryWorktree,
		[Parameter(Mandatory)][string] $SessionBranch,
		[Parameter(Mandatory)][string] $PrimaryBranch,
		[string] $ExpectedSessionTip,
		[string] $ExpectedPrimaryTip
	)
	$session = $null
	$primary = $null
	try {
		$session = Get-FinalizeGitIdentity $SessionWorktree 'Session worktree'
		$primary = Get-FinalizeGitIdentity $PrimaryWorktree 'Primary worktree'
	}
	catch { return New-FinalizeLandingSanityResult $false 'identity.unreadable' $_.Exception.Message $session $primary $null }
	if (-not $session.CommonDirectory.Equals($primary.CommonDirectory, [StringComparison]::OrdinalIgnoreCase)) {
		return New-FinalizeLandingSanityResult $false 'identity.repository-mismatch' 'Session and primary worktrees do not share one Git common directory.' $session $primary $null
	}
	if ($session.Worktree.Equals($primary.Worktree, [StringComparison]::OrdinalIgnoreCase)) {
		return New-FinalizeLandingSanityResult $false 'identity.session-is-primary' 'Session landing requires distinct session and primary worktrees.' $session $primary $null
	}
	if ($session.Branch -cne $SessionBranch -or $primary.Branch -cne $PrimaryBranch) {
		return New-FinalizeLandingSanityResult $false 'git.branch-mismatch' 'A checked-out branch differs from its supplied identity.' $session $primary $null
	}
	if (-not [string]::IsNullOrWhiteSpace($ExpectedSessionTip) -and $session.Head -cne $ExpectedSessionTip) {
		return New-FinalizeLandingSanityResult $false 'git.session-tip-changed' 'Session tip differs from the recorded expectation.' $session $primary $null
	}
	if (-not [string]::IsNullOrWhiteSpace($ExpectedPrimaryTip) -and $primary.Head -cne $ExpectedPrimaryTip) {
		return New-FinalizeLandingSanityResult $false 'git.primary-tip-changed' 'Primary tip differs from the recorded expectation.' $session $primary $null
	}
	$executable = $null
	try {
		foreach ($worktree in @($session.Worktree, $primary.Worktree)) {
			$activeMarker = Get-FinalizeActiveGitOperationMarker $worktree
			if ($null -ne $activeMarker) {
				return New-FinalizeLandingSanityResult $false 'git.operation-active' "Git operation marker '$activeMarker' is active in '$worktree'." $session $primary $null
			}
		}
		# A dirty primary reading that does not persist has been observed while primary was clean,
		# most likely a background index refresh from an external Git client, so it is re-read a
		# bounded number of times instead of blocking landing. A primary still dirty on the last
		# attempt is genuinely dirty and blocks exactly as before.
		$primaryDirty = $true
		for ($attempt = 1; $attempt -le 4; $attempt++) {
			if ((Invoke-FinalizeGit $primary.Worktree @('status', '--porcelain', '-z', '--untracked-files=all')).Length -eq 0) {
				$primaryDirty = $false
				break
			}
			if ($attempt -lt 4) {
				# Callers parse stdout as JSON, so this diagnostic goes to stderr like every other one.
				[Console]::Error.WriteLine("FinalizeLandingSanity: primary read dirty; re-reading (attempt $attempt of 4).")
				Start-Sleep -Seconds 1
			}
		}
		if ($primaryDirty) {
			return New-FinalizeLandingSanityResult $false 'git.primary-dirty' 'Primary worktree is not clean.' $session $primary $null
		}
		if ((Invoke-FinalizeGit $session.Worktree @('status', '--porcelain', '-z', '--untracked-files=all')).Length -ne 0) {
			return New-FinalizeLandingSanityResult $false 'git.session-dirty' 'Session worktree has remaining staged, unstaged, or untracked status.' $session $primary $null
		}
		$relativeOutput = 'Tools\WorktreeCli\Platforms\VisualStudio2026\Output'
		$primaryOutput = Get-Item -LiteralPath (Join-Path $primary.Worktree $relativeOutput) -Force -ErrorAction Stop
		if (-not $primaryOutput.PSIsContainer -or ($primaryOutput.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
			return New-FinalizeLandingSanityResult $false 'worktreecli.primary-output-invalid' 'Primary WorktreeCli Output must be an ordinary directory.' $session $primary $null
		}
		$executable = Get-Item -LiteralPath (Join-Path $primaryOutput.FullName 'WorktreeCli.exe') -Force -ErrorAction Stop
		if ($executable.PSIsContainer -or ($executable.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0 -or $executable.Length -eq 0) {
			return New-FinalizeLandingSanityResult $false 'worktreecli.executable-invalid' 'Canonical WorktreeCli.exe must be a nonempty ordinary file.' $session $primary $null
		}
		$sessionOutput = Get-Item -LiteralPath (Join-Path $session.Worktree $relativeOutput) -Force -ErrorAction Stop
		if (-not $sessionOutput.PSIsContainer -or ($sessionOutput.Attributes -band [IO.FileAttributes]::ReparsePoint) -eq 0) {
			return New-FinalizeLandingSanityResult $false 'worktreecli.session-output-not-link' 'Session WorktreeCli Output must be a directory link.' $session $primary $null
		}
		if (-not (Test-FinalizeExistingIdentityEqual $sessionOutput.FullName (Get-FinalizeExistingWindowsIdentity $primaryOutput.FullName 'Primary WorktreeCli Output'))) {
			return New-FinalizeLandingSanityResult $false 'worktreecli.session-output-wrong-target' 'Session WorktreeCli Output does not target primary WorktreeCli Output.' $session $primary $null
		}
	}
	catch { return New-FinalizeLandingSanityResult $false 'state.unreadable' $_.Exception.Message $session $primary $null }
	return New-FinalizeLandingSanityResult $true 'ok' 'Landing sanity checks passed.' $session $primary (Get-FinalizeRootPreservingFullPath $executable.FullName)
}

function New-FinalizeLandingLockClaimResult([bool] $Claimed, [string] $Code, [string] $Message, [string] $Disposition, [bool] $RequiresUserAuthority, [int] $RetryAfterMilliseconds, [string] $Owner, $Lock, [int] $Attempts) {
	return [pscustomobject]@{
		Claimed = $Claimed
		Code = $Code
		Message = $Message
		Disposition = $Disposition
		RequiresUserAuthority = $RequiresUserAuthority
		RetryAfterMilliseconds = $RetryAfterMilliseconds
		Owner = $Owner
		Lock = $Lock
		Attempts = $Attempts
	}
}

function ConvertFrom-FinalizeLandingLockJson($Response, [string] $Operation) {
	if ([string]::IsNullOrWhiteSpace($Response.Stdout)) {
		throw "$Operation returned no JSON. stderr: $($Response.Stderr.Trim())"
	}
	try {
		$convertArguments = if ((Get-Command ConvertFrom-Json).Parameters.ContainsKey('DateKind')) { @{ DateKind = 'String' } } else { @{} }
		return $Response.Stdout.Trim() | ConvertFrom-Json -Depth 32 -ErrorAction Stop @convertArguments
	}
	catch {
		throw "$Operation returned invalid JSON: $($Response.Stdout.Trim())"
	}
}

function Test-FinalizeLandingLockClaimIdentity($Status, [string] $Owner, [string] $Session, [string] $Worktree) {
	if ($null -eq $Status) { return $false }
	$properties = @($Status.PSObject.Properties.Name)
	if (-not ($properties -ccontains 'owner') -or $Status.owner -isnot [string] -or $Status.owner -cne $Owner -or
		-not ($properties -ccontains 'session') -or $Status.session -isnot [string] -or $Status.session -cne $Session -or
		-not ($properties -ccontains 'worktree') -or $Status.worktree -isnot [string]) {
		return $false
	}
	return Test-FinalizeExistingIdentityEqual $Status.worktree $Worktree
}

function Get-FinalizeLandingLockState([string] $WorktreeCliExecutable, [string] $GitCommonDirectory, [string] $WorkingDirectory) {
	$response = Invoke-FinalizeNativeText $WorktreeCliExecutable @('lock', 'status', '--repo', $GitCommonDirectory) $WorkingDirectory
	$status = ConvertFrom-FinalizeLandingLockJson $response 'landing lock status'
	$properties = @($status.PSObject.Properties.Name)
	if ($response.ExitCode -eq 2 -and $properties -ccontains 'held' -and $status.held -is [bool] -and -not $status.held) {
		return [pscustomobject]@{ Kind = 'absent'; Status = $status; Response = $response; ExpiresAt = $null }
	}
	if ($response.ExitCode -ne 0 -or -not ($properties -ccontains 'held') -or $status.held -isnot [bool] -or -not $status.held) {
		return [pscustomobject]@{ Kind = 'terminal'; Status = $status; Response = $response; ExpiresAt = $null }
	}
	if (-not ($properties -ccontains 'leaseState') -or $status.leaseState -isnot [string]) {
		return [pscustomobject]@{ Kind = 'authority-required'; Status = $status; Response = $response; ExpiresAt = $null }
	}
	if ($status.leaseState -ceq 'unverifiable') {
		return [pscustomobject]@{ Kind = 'authority-required'; Status = $status; Response = $response; ExpiresAt = $null }
	}
	if ($status.leaseState -cnotin @('live', 'expired') -or -not ($properties -ccontains 'owner') -or $status.owner -isnot [string] -or [string]::IsNullOrWhiteSpace($status.owner) -or
		-not ($properties -ccontains 'expiresAt') -or $status.expiresAt -isnot [string]) {
		return [pscustomobject]@{ Kind = 'authority-required'; Status = $status; Response = $response; ExpiresAt = $null }
	}
	$expiresAt = [DateTimeOffset]::MinValue
	if (-not [DateTimeOffset]::TryParse($status.expiresAt, [Globalization.CultureInfo]::InvariantCulture, [Globalization.DateTimeStyles]::AssumeUniversal, [ref] $expiresAt)) {
		return [pscustomobject]@{ Kind = 'authority-required'; Status = $status; Response = $response; ExpiresAt = $null }
	}
	return [pscustomobject]@{ Kind = [string]$status.leaseState; Status = $status; Response = $response; ExpiresAt = $expiresAt.ToUniversalTime() }
}

# WorktreeCli owns the bounded wait and the guarded expired-lease recovery, so this helper
# makes one blocking claim and interprets its single outcome. It is shared by reconciliation
# and post-confirmation landing so neither path can steal a live foreign lease or reinterpret
# malformed metadata as a retryable conflict: unverifiable state still requires user authority.
function Invoke-FinalizeLandingLockClaim {
	[CmdletBinding()] param(
		[Parameter(Mandatory)][string] $WorktreeCliExecutable,
		[Parameter(Mandatory)][string] $GitCommonDirectory,
		[Parameter(Mandatory)][string] $Owner,
		[Parameter(Mandatory)][string] $Session,
		[Parameter(Mandatory)][string] $Worktree,
		[ValidateRange(60, 86400)][int] $LeaseSeconds = 3600,
		[ValidateRange(1, 3600)][int] $WaitSeconds = 300,
		[ValidateRange(50, 5000)][int] $PollMilliseconds = 500
	)
	$item = Get-Item -LiteralPath $WorktreeCliExecutable -Force -ErrorAction Stop
	if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $item.Length -eq 0) {
		throw "WorktreeCli executable must be a nonempty ordinary file: '$WorktreeCliExecutable'."
	}
	if ([string]::IsNullOrWhiteSpace($GitCommonDirectory) -or [string]::IsNullOrWhiteSpace($Owner) -or [string]::IsNullOrWhiteSpace($Session) -or [string]::IsNullOrWhiteSpace($Worktree)) {
		throw 'Landing lock claim requires nonblank repository, owner, session, and worktree identities.'
	}
	$worktreeIdentity = Get-FinalizeExistingWindowsIdentity $Worktree 'Landing worktree'
	$claim = Invoke-FinalizeNativeText $item.FullName @('lock', 'claim', '--repo', $GitCommonDirectory, '--owner', $Owner, '--session', $Session, '--worktree', $worktreeIdentity, '--lease-seconds', [string]$LeaseSeconds, '--wait-seconds', [string]$WaitSeconds, '--poll-milliseconds', [string]$PollMilliseconds) $worktreeIdentity
	if ($claim.ExitCode -eq 0) {
		$status = ConvertFrom-FinalizeLandingLockJson $claim 'landing lock claim'
		$properties = @($status.PSObject.Properties.Name)
		if (($properties -ccontains 'held') -and $status.held -is [bool] -and $status.held -and
			($properties -ccontains 'leaseState') -and $status.leaseState -ceq 'live' -and
			(Test-FinalizeLandingLockClaimIdentity $status $Owner $Session $worktreeIdentity)) {
			return New-FinalizeLandingLockClaimResult $true 'ok' 'Landing lock is live and owned by this transaction.' 'terminal' $false 0 $Owner $status 1
		}
		return New-FinalizeLandingLockClaimResult $false 'landing-lock.claim-invalid' 'Landing lock claim returned an invalid ownership record.' 'terminal' $false 0 $Owner $status 1
	}
	if ($claim.ExitCode -ne 2) {
		return New-FinalizeLandingLockClaimResult $false 'landing-lock.claim-failed' "Landing lock claim failed: $($claim.Stdout.Trim())$($claim.Stderr.Trim())" 'terminal' $false 0 $Owner $null 1
	}

	$state = Get-FinalizeLandingLockState $item.FullName $GitCommonDirectory $worktreeIdentity
	if ($state.Kind -ceq 'terminal') {
		return New-FinalizeLandingLockClaimResult $false 'landing-lock.status-failed' "Landing lock status is not a recognized absence or lease state: $($state.Response.Stdout.Trim())$($state.Response.Stderr.Trim())" 'terminal' $false 0 $Owner $state.Status 1
	}
	if ($state.Kind -ceq 'authority-required') {
		return New-FinalizeLandingLockClaimResult $false 'landing-lock.unverifiable' 'Landing lock metadata cannot be verified; external repair authority is required.' 'authority-required' $true 0 $Owner $state.Status 1
	}
	if (($state.Kind -ceq 'live') -and (Test-FinalizeLandingLockClaimIdentity $state.Status $Owner $Session $worktreeIdentity)) {
		return New-FinalizeLandingLockClaimResult $true 'ok' 'Landing lock was already live and owned by this transaction.' 'terminal' $false 0 $Owner $state.Status 1
	}
	return New-FinalizeLandingLockClaimResult $false 'landing-lock.retryable-wait' 'A foreign landing lease remains live; retry this claim after its reported expiry.' 'retryable-wait' $false $PollMilliseconds $Owner $state.Status 1
}

# The approval review receipt gate: null when the 'broken-engine-finalize-approval-review/v2' receipt at Path records
# an attempted SmartGit launch for PrimaryRepository whose reviewed commit or reviewed diff identity matches
# ApprovedCommit; otherwise its blocking Code and Message. SmartGit outcomes stay non-blocking; malformed, mismatched,
# or non-attempted receipts block.
function Test-FinalizeApprovalReviewReceipt([string] $Path, [string] $ApprovedCommit, [string] $PrimaryRepository) {
	$rerun = 'Rerun Show-FinalizeApprovalReview.ps1 for the approved commit with the documented stdout redirect so the receipt is overwritten.'
	if ([string]::IsNullOrWhiteSpace($Path)) {
		return [pscustomobject]@{ Code = 'approval-review.missing'; Message = 'No broken-engine-finalize-approval-review/v2 receipt path was given.' }
	}
	$reviewItem = Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
	if ($null -eq $reviewItem -or $reviewItem.PSIsContainer) { return [pscustomobject]@{ Code = 'approval-review.missing'; Message = "Approval review receipt '$Path' is not a readable file." } }
	try { $reviewResult = [IO.File]::ReadAllText($reviewItem.FullName) | ConvertFrom-Json -NoEnumerate -Depth 64 -ErrorAction Stop }
	catch { return [pscustomobject]@{ Code = 'approval-review.missing'; Message = "Approval review receipt '$Path' is not valid JSON: $($_.Exception.Message)" } }
	if ($null -eq $reviewResult -or $reviewResult -isnot [pscustomobject]) { return [pscustomobject]@{ Code = 'approval-review.missing'; Message = "Approval review receipt '$Path' carries no result object." } }
	$reviewProperties = @($reviewResult.PSObject.Properties.Name)
	if ($reviewProperties -cnotcontains 'schemaVersion' -or $reviewProperties -cnotcontains 'status' -or $reviewProperties -cnotcontains 'approvedTip' -or
		$reviewProperties -cnotcontains 'reviewedRepository' -or $reviewProperties -cnotcontains 'reviewedPatchId' -or $reviewProperties -cnotcontains 'reviewedChanges' -or
		$reviewResult.schemaVersion -isnot [string] -or $reviewResult.schemaVersion -cne 'broken-engine-finalize-approval-review/v2' -or
		$reviewResult.status -isnot [string] -or [string]::IsNullOrWhiteSpace($reviewResult.status) -or
		$reviewResult.approvedTip -isnot [string] -or $reviewResult.approvedTip -cnotmatch '^[0-9a-f]{40}\z' -or
		$reviewResult.reviewedRepository -isnot [string] -or [string]::IsNullOrWhiteSpace($reviewResult.reviewedRepository) -or
		$reviewResult.reviewedPatchId -isnot [string] -or [string]::IsNullOrWhiteSpace($reviewResult.reviewedPatchId) -or
		$reviewResult.reviewedChanges -isnot [string] -or [string]::IsNullOrWhiteSpace($reviewResult.reviewedChanges)) {
		return [pscustomobject]@{ Code = 'approval-review.missing'; Message = "Approval review receipt '$Path' must be a 'broken-engine-finalize-approval-review/v2' result carrying status, approvedTip, reviewedRepository, reviewedPatchId, and reviewedChanges." }
	}
	$expectedPrimary = $null
	try { $expectedPrimary = Get-FinalizeExistingWindowsIdentity $PrimaryRepository 'Primary repository' }
	catch { return [pscustomobject]@{ Code = 'approval-review.candidate-mismatch'; Message = "Approval review receipt '$Path' could not be matched to primary repository '$PrimaryRepository': $($_.Exception.Message)" } }
	if (-not (Test-FinalizeExistingIdentityEqual ([string]$reviewResult.reviewedRepository) $expectedPrimary)) {
		return [pscustomobject]@{ Code = 'approval-review.candidate-mismatch'; Message = "Approval review receipt '$Path' records a different repository than '$expectedPrimary'. $rerun" }
	}
	if ($reviewResult.approvedTip -cne $ApprovedCommit) {
		try { $candidateIdentity = Get-FinalizeReviewIdentity $expectedPrimary $ApprovedCommit }
		catch { return [pscustomobject]@{ Code = 'approval-review.candidate-mismatch'; Message = "Approval review receipt '$Path' could not verify candidate commit '$ApprovedCommit': $($_.Exception.Message) $rerun" } }
		if ($candidateIdentity.PatchId -cne [string]$reviewResult.reviewedPatchId -or $candidateIdentity.Changes -cne [string]$reviewResult.reviewedChanges) {
			return [pscustomobject]@{ Code = 'approval-review.candidate-mismatch'; Message = "Approval review receipt '$Path' records a different reviewed diff than the approved commit. $rerun" }
		}
	}
	if ($reviewResult.status -cnotin @('opened', 'unavailable', 'failed')) { return [pscustomobject]@{ Code = 'approval-review.not-launched'; Message = "Approval review receipt '$Path' does not record an attempted SmartGit launch for the approved commit. $rerun" } }
	return $null
}

function Start-FinalizeGitProcess([string] $WorkingDirectory, [string[]] $Arguments, [bool] $RedirectInput) {
	$start = [Diagnostics.ProcessStartInfo]::new()
	$start.FileName = 'git.exe'
	$start.WorkingDirectory = $WorkingDirectory
	$start.UseShellExecute = $false
	$start.RedirectStandardOutput = $true
	$start.RedirectStandardError = $true
	$start.RedirectStandardInput = $RedirectInput
	foreach ($argument in $Arguments) { [void] $start.ArgumentList.Add($argument) }
	$process = [Diagnostics.Process]::new()
	$process.StartInfo = $start
	if (-not $process.Start()) {
		$process.Dispose()
		throw "Could not start 'git.exe'."
	}
	return $process
}

# Paths in $Paths whose Git attribute $Attribute equals $ExpectedValue under $Root's .gitattributes.
# Paths go on stdin so large path lists never exceed command-line limits.
function Get-FinalizeAttributePaths([string] $Root, [string[]] $Paths, [string] $Attribute, [string] $ExpectedValue = 'set') {
	if ($null -eq $Paths -or $Paths.Count -eq 0) { return @() }
	$start = [Diagnostics.ProcessStartInfo]::new()
	$start.FileName = 'git.exe'
	$start.WorkingDirectory = $Root
	$start.UseShellExecute = $false
	$start.RedirectStandardInput = $true
	$start.RedirectStandardOutput = $true
	$start.RedirectStandardError = $true
	$start.StandardInputEncoding = [Text.UTF8Encoding]::new($false)
	$start.StandardOutputEncoding = [Text.UTF8Encoding]::new($false)
	foreach ($argument in @('-C', $Root, 'check-attr', '--stdin', '-z', $Attribute)) { [void] $start.ArgumentList.Add($argument) }
	$process = [Diagnostics.Process]::new()
	$process.StartInfo = $start
	try {
		if (-not $process.Start()) { throw "$Attribute attribute read could not start." }
		# Reading starts before writing so a full stdout pipe can never stall the stdin write.
		$stdoutTask = $process.StandardOutput.ReadToEndAsync()
		$stderrTask = $process.StandardError.ReadToEndAsync()
		$process.StandardInput.Write(($Paths -join [char] 0) + [char] 0)
		$process.StandardInput.Close()
		$process.WaitForExit()
		$stdout = $stdoutTask.GetAwaiter().GetResult()
		$stderr = $stderrTask.GetAwaiter().GetResult()
		if ($process.ExitCode -ne 0) { throw "$Attribute attribute read failed: $($stderr.Trim())" }
	}
	finally { $process.Dispose() }
	$tokens = $stdout.Split([char] 0)
	if ($tokens.Count -ne $Paths.Count * 3 + 1 -or $tokens[$tokens.Count - 1] -cne '') {
		throw "$Attribute attribute read returned malformed NUL-delimited output."
	}
	$seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	$matches = [Collections.Generic.List[string]]::new()
	for ($index = 0; $index -lt $tokens.Count - 1; $index += 3) {
		if ($tokens[$index + 1] -cne $Attribute) { throw "$Attribute attribute read returned a malformed record." }
		if ($tokens[$index + 2] -ceq $ExpectedValue -and $seen.Add($tokens[$index])) { $matches.Add($tokens[$index]) }
	}
	$matches.Sort([StringComparer]::Ordinal)
	return $matches.ToArray()
}

# Patch text reaches git patch-id as the exact bytes git produced: the identity is compared across
# the rebase to decide whether the landing bytes are still the confirmed ones, so no text decoding
# may sit between the two commands. --verbatim keeps whitespace and patch bytes significant, so a
# commit differing from the confirmed one only in whitespace cannot pass as byte-identical; it
# implies --stable, so hunk line numbers, file order, and text diff index headers stay ignored and
# a rebase over another hunk still compares equal.
function Invoke-FinalizeRawPatchIdPipeline([string] $WorkingDirectory, [string[]] $DiffArguments, [int[]] $SuccessExitCodes = @(0)) {
	$patch = [IO.MemoryStream]::new()
	$diff = $null
	$identify = $null
	$diffErrorTask = $null
	$identifyOutTask = $null
	$identifyErrorTask = $null
	try {
		$diff = Start-FinalizeGitProcess $WorkingDirectory $DiffArguments $false
		$diffErrorTask = $diff.StandardError.ReadToEndAsync()
		$diff.StandardOutput.BaseStream.CopyTo($patch)
		$diffError = $diffErrorTask.GetAwaiter().GetResult()
		$diff.WaitForExit()
		if ($SuccessExitCodes -notcontains $diff.ExitCode) { throw "git diff failed for the landing patch: $($diffError.Trim())" }
		$identify = Start-FinalizeGitProcess $WorkingDirectory @('patch-id', '--verbatim') $true
		$identifyOutTask = $identify.StandardOutput.ReadToEndAsync()
		$identifyErrorTask = $identify.StandardError.ReadToEndAsync()
		$patch.Position = 0
		$patch.CopyTo($identify.StandardInput.BaseStream)
		$identify.StandardInput.BaseStream.Flush()
		$identify.StandardInput.Close()
		$identifyOut = $identifyOutTask.GetAwaiter().GetResult()
		$identifyError = $identifyErrorTask.GetAwaiter().GetResult()
		$identify.WaitForExit()
		if ($identify.ExitCode -ne 0) { throw "git patch-id failed for the landing patch: $($identifyError.Trim())" }
		$identityValue = $identifyOut.Trim().Split(' ')[0]
		if ([string]::IsNullOrWhiteSpace($identityValue)) { return '(empty)' }
		return $identityValue
	}
	finally {
		foreach ($entry in @(
			@{ Process = $identify; HasInput = $true; Tasks = @($identifyOutTask, $identifyErrorTask) }
			@{ Process = $diff; HasInput = $false; Tasks = @($diffErrorTask) }
		)) {
			$process = $entry.Process
			if ($null -eq $process) { continue }
			try {
				if (-not $process.HasExited) { $process.Kill($true) }
			}
			catch {}
			if ($entry.HasInput) {
				try { $process.StandardInput.Dispose() } catch {}
			}
			try { $process.StandardOutput.Dispose() } catch {}
			try { $process.StandardError.Dispose() } catch {}
			try { $null = $process.WaitForExit(5000) } catch {}
			foreach ($task in $entry.Tasks) {
				if ($null -ne $task) {
					try { $null = $task.Wait(5000) } catch {}
				}
			}
			try { $process.Dispose() } catch {}
		}
		$patch.Dispose()
	}
}

function Get-FinalizeRawPatchId([string] $Repository, [string] $Base, [string] $Tip, [string[]] $Pathspec = @(), [int] $UnifiedContext = 3) {
	$diffArguments = @('-C', $Repository, 'diff-tree', '-p', "-U$UnifiedContext", '--no-color', '--no-ext-diff', '--full-index', '--no-renames', '-r', $Base, $Tip)
	if (@($Pathspec).Count -gt 0) { $diffArguments += @('--'); $diffArguments += @($Pathspec) }
	return Invoke-FinalizeRawPatchIdPipeline $Repository $diffArguments @(0)
}

function Get-FinalizePatchId([string] $Repository, [string] $Base, [string] $Tip, [string[]] $Pathspec = @()) {
	$nameArguments = @('diff-tree', '--no-commit-id', '--name-only', '-r', '-z', '--no-renames', $Base, $Tip)
	if (@($Pathspec).Count -gt 0) { $nameArguments += @('--'); $nameArguments += @($Pathspec) }
	$changedPaths = @((Invoke-FinalizeGit $Repository $nameArguments).Split([char] 0, [StringSplitOptions]::RemoveEmptyEntries))
	if ($changedPaths.Count -eq 0) { return '(empty)' }
	$unionPaths = @(Get-FinalizeAttributePaths $Repository $changedPaths 'merge' 'union')
	if ($unionPaths.Count -eq 0) { return Get-FinalizeRawPatchId $Repository $Base $Tip $Pathspec 3 }
	$unionExclusions = [string[]]@($unionPaths | ForEach-Object { ":(literal,exclude)$_" })
	$nonUnionSpec = [string[]](@($Pathspec) + $unionExclusions)
	$nonUnionId = Get-FinalizeRawPatchId $Repository $Base $Tip $nonUnionSpec 3
	$unionSpec = [string[]]@($unionPaths | ForEach-Object { ":(literal)$_" })
	$unionId = Get-FinalizeRawPatchId $Repository $Base $Tip $unionSpec 0
	return "$nonUnionId|$unionId"
}

function Get-FinalizeGitBlobBytes([string] $Repository, [string] $RevisionPath) {
	$buffer = [IO.MemoryStream]::new()
	$process = $null
	$stderrTask = $null
	try {
		$process = Start-FinalizeGitProcess $Repository @('-C', $Repository, 'show', $RevisionPath) $false
		$stderrTask = $process.StandardError.ReadToEndAsync()
		$process.StandardOutput.BaseStream.CopyTo($buffer)
		$stderr = $stderrTask.GetAwaiter().GetResult()
		$process.WaitForExit()
		if ($process.ExitCode -ne 0) { throw "git show '$RevisionPath' failed: $($stderr.Trim())" }
		return ,$buffer.ToArray()
	}
	finally {
		if ($null -ne $process) {
			try { if (-not $process.HasExited) { $process.Kill($true) } } catch {}
			try { $process.StandardOutput.Dispose() } catch {}
			try { $process.StandardError.Dispose() } catch {}
			try { $null = $process.WaitForExit(5000) } catch {}
			if ($null -ne $stderrTask) { try { $null = $stderrTask.Wait(5000) } catch {} }
			try { $process.Dispose() } catch {}
		}
		$buffer.Dispose()
	}
}

# Splits a raw Plan blob into its parsed byte-zero broken-engine-plan/v3 header (required keys
# createdUtc string, dependsOn string array, and tier integer 1-3, plus optional priority 64-bit integer
# of 0 or more, 0 when absent, and optional agentCli string) and raw suffix bytes starting at the line-1
# terminator so CRLF vs LF and raw body bytes remain exact. Returns $null for any other shape.
function Split-FinalizePlanBytes([byte[]] $Bytes) {
	$lf = [Array]::IndexOf($Bytes, [byte] 0x0A)
	if ($lf -lt 0) { $suffixStart = $Bytes.Length }
	elseif ($lf -gt 0 -and $Bytes[$lf - 1] -eq 0x0D) { $suffixStart = $lf - 1 }
	else { $suffixStart = $lf }
	try { $line1 = $script:FinalizeUtf8.GetString($Bytes, 0, $suffixStart) }
	catch { return $null }
	$match = [regex]::Match($line1, '^<!-- broken-engine-plan/v3 (\{.*\}) -->\z')
	if (-not $match.Success) { return $null }
	$doc = $null
	try {
		$doc = [Text.Json.JsonDocument]::Parse($match.Groups[1].Value)
		$root = $doc.RootElement
		if ($root.ValueKind -ne [Text.Json.JsonValueKind]::Object) { return $null }
		$hasCreatedUtc = $false
		$hasDependsOn = $false
		$hasTier = $false
		$hasPriority = $false
		$hasAgentCli = $false
		$createdUtc = $null
		$tier = 0
		[long] $priority = 0
		$agentCli = $null
		$dependsOn = [Collections.Generic.List[string]]::new()
		foreach ($property in $root.EnumerateObject()) {
			if ($property.Name -ceq 'createdUtc') {
				if ($hasCreatedUtc -or $property.Value.ValueKind -ne [Text.Json.JsonValueKind]::String) { return $null }
				$hasCreatedUtc = $true
				$createdUtc = $property.Value.GetString()
			}
			elseif ($property.Name -ceq 'dependsOn') {
				if ($hasDependsOn -or $property.Value.ValueKind -ne [Text.Json.JsonValueKind]::Array) { return $null }
				$hasDependsOn = $true
				foreach ($item in $property.Value.EnumerateArray()) {
					if ($item.ValueKind -ne [Text.Json.JsonValueKind]::String) { return $null }
					$dependsOn.Add($item.GetString())
				}
			}
			elseif ($property.Name -ceq 'tier') {
				if ($hasTier -or $property.Value.ValueKind -ne [Text.Json.JsonValueKind]::Number -or -not $property.Value.TryGetInt32([ref] $tier) -or $tier -lt 1 -or $tier -gt 3) { return $null }
				$hasTier = $true
			}
			elseif ($property.Name -ceq 'priority') {
				if ($hasPriority -or $property.Value.ValueKind -ne [Text.Json.JsonValueKind]::Number -or -not $property.Value.TryGetInt64([ref] $priority) -or $priority -lt 0) { return $null }
				$hasPriority = $true
			}
			elseif ($property.Name -ceq 'agentCli') {
				if ($hasAgentCli -or $property.Value.ValueKind -ne [Text.Json.JsonValueKind]::String) { return $null }
				$hasAgentCli = $true
				$agentCli = $property.Value.GetString()
			}
			else { return $null }
		}
		if (-not $hasCreatedUtc -or -not $hasDependsOn -or -not $hasTier) { return $null }
		$line1Bytes = [byte[]]::new($suffixStart)
		if ($suffixStart -gt 0) { [Buffer]::BlockCopy($Bytes, 0, $line1Bytes, 0, $suffixStart) }
		$suffixLength = $Bytes.Length - $suffixStart
		$suffixBytes = [byte[]]::new($suffixLength)
		if ($suffixLength -gt 0) { [Buffer]::BlockCopy($Bytes, $suffixStart, $suffixBytes, 0, $suffixLength) }
		return [pscustomobject]@{
			CreatedUtc = $createdUtc
			DependsOn = $dependsOn.ToArray()
			Tier = $tier
			Priority = $priority
			AgentCli = $agentCli
			Line1Bytes = $line1Bytes
			SuffixBytes = $suffixBytes
		}
	}
	catch { return $null }
	finally { if ($null -ne $doc) { $doc.Dispose() } }
}

# Rebase-stable review identity for a single-parent commit: inherits -U3 non-union / -U0 merge=union
# patch-id semantics and separates broken-engine-plan/v3 line-1 dependsOn edge deltas from raw body
# diffs so concurrent dependsOn-only header merges preserve standing confirmation without relaxing
# header-key, terminator, or raw-byte checks; a createdUtc, tier, priority, or agentCli change stays a raw
# diff.
function Get-FinalizeReviewIdentity([string] $Repository, [string] $Commit) {
	$parents = @((Invoke-FinalizeGit $Repository @('show', '-s', '--format=%P', $Commit)).Trim() -split ' ' | Where-Object { $_ })
	if ($parents.Count -ne 1) { throw "Commit '$Commit' must have exactly one parent." }
	$parent = $parents[0]
	$changes = Get-FinalizeChangeGuard $Repository $parent $Commit
	$planExcludedPaths = [Collections.Generic.List[string]]::new()
	$planEntries = [Collections.Generic.List[object]]::new()
	foreach ($row in @($changes -split "`n" | Where-Object { $_ })) {
		$tab = $row.IndexOf("`t", [StringComparison]::Ordinal)
		if ($tab -lt 0) { continue }
		$meta = $row.Substring(0, $tab).Split(' ')
		$path = $row.Substring($tab + 1)
		if ($meta.Count -lt 3 -or $meta[2] -cne 'M' -or $path -cnotmatch '^Documents/Plans/.*\.md\z') { continue }
		$parentBytes = Get-FinalizeGitBlobBytes $Repository "${parent}:$path"
		$commitBytes = Get-FinalizeGitBlobBytes $Repository "${Commit}:$path"
		$parentPlan = Split-FinalizePlanBytes $parentBytes
		$commitPlan = Split-FinalizePlanBytes $commitBytes
		if ($null -eq $parentPlan -or $null -eq $commitPlan -or $parentPlan.CreatedUtc -cne $commitPlan.CreatedUtc -or $parentPlan.Tier -ne $commitPlan.Tier -or $parentPlan.Priority -ne $commitPlan.Priority -or -not ($parentPlan.AgentCli -ceq $commitPlan.AgentCli)) { continue }
		$parentDeps = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		foreach ($dep in $parentPlan.DependsOn) { [void] $parentDeps.Add($dep) }
		$commitDeps = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		foreach ($dep in $commitPlan.DependsOn) { [void] $commitDeps.Add($dep) }
		$removed = [Collections.Generic.List[string]]::new()
		foreach ($dep in $parentDeps) { if (-not $commitDeps.Contains($dep)) { $removed.Add($dep) } }
		$removed.Sort([StringComparer]::Ordinal)
		$added = [Collections.Generic.List[string]]::new()
		foreach ($dep in $commitDeps) { if (-not $parentDeps.Contains($dep)) { $added.Add($dep) } }
		$added.Sort([StringComparer]::Ordinal)
		$sameLine1 = [Linq.Enumerable]::SequenceEqual([byte[]]$parentPlan.Line1Bytes, [byte[]]$commitPlan.Line1Bytes)
		if (-not $sameLine1 -and $removed.Count -eq 0 -and $added.Count -eq 0) { continue }
		if ([Linq.Enumerable]::SequenceEqual([byte[]]$parentPlan.SuffixBytes, [byte[]]$commitPlan.SuffixBytes)) {
			$bodyId = '(empty)'
		}
		else {
			$tempDir = Join-Path ([IO.Path]::GetTempPath()) ('be-plan-diff-' + [guid]::NewGuid().ToString('N'))
			[IO.Directory]::CreateDirectory($tempDir) | Out-Null
			try {
				[IO.File]::WriteAllBytes((Join-Path $tempDir 'a'), $parentPlan.SuffixBytes)
				[IO.File]::WriteAllBytes((Join-Path $tempDir 'b'), $commitPlan.SuffixBytes)
				$bodyId = Invoke-FinalizeRawPatchIdPipeline $tempDir @('-c', 'core.autocrlf=false', '-c', 'core.safecrlf=false', 'diff', '--no-index', '-p', '-U3', '--no-color', '--no-ext-diff', '--binary', '--', 'a', 'b') @(0, 1)
			}
			finally {
				if (Test-Path -LiteralPath $tempDir) { [IO.Directory]::Delete($tempDir, $true) }
			}
		}
		$planExcludedPaths.Add($path)
		$planEntries.Add([object[]]@($path, $removed.ToArray(), $added.ToArray(), $bodyId))
	}
	$spec = [string[]]@($planExcludedPaths | ForEach-Object { ":(literal,exclude)$_" })
	$basePatchId = Get-FinalizePatchId $Repository $parent $Commit $spec
	if ($planEntries.Count -eq 0) {
		$patchId = $basePatchId
	}
	else {
		$planHash = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([Text.Json.JsonSerializer]::SerializeToUtf8Bytes($planEntries, [object]))).ToLowerInvariant()
		$patchId = "$basePatchId|plans:$planHash"
	}
	return [pscustomobject]@{ PatchId = $patchId; Changes = $changes }
}

# Path, mode, and status of every changed file, with the blob object IDs deliberately dropped: an
# upstream commit touching another hunk of the same file changes the pre-image ID without changing
# what this patch does, and content — including binary blobs — is already covered by patch-id.
function Get-FinalizeChangeGuard([string] $Repository, [string] $Base, [string] $Tip) {
	$fields = (Invoke-FinalizeGit $Repository @('diff', '--raw', '--no-renames', '-z', $Base, $Tip)).Split([char]0, [StringSplitOptions]::RemoveEmptyEntries)
	if ($fields.Count % 2 -ne 0) { throw 'git diff --raw produced an incomplete record for the landing patch.' }
	$records = [Collections.Generic.List[string]]::new()
	for ($index = 0; $index -lt $fields.Count; $index += 2) {
		$parts = $fields[$index].Split(' ')
		if ($parts.Count -ne 5) { throw "git diff --raw produced an unrecognized record: '$($fields[$index])'." }
		$records.Add("$($parts[0]) $($parts[1]) $($parts[4])`t$($fields[$index + 1])")
	}
	return $records -join "`n"
}

# A blocked retry must leave the branch exactly as confirmed, never resetting a foreign branch or
# detached checkout and returning Restored = $true only when every restoration postcondition holds.
function Restore-FinalizeBranch([string] $Repository, [string] $Branch, [string] $Commit) {
	try {
		foreach ($marker in @('rebase-merge', 'rebase-apply')) {
			# `git rebase --abort` exits 128 when no rebase is in progress, so only a started one is aborted.
			if (Test-Path -LiteralPath (Invoke-FinalizeGit $Repository @('rev-parse', '--path-format=absolute', '--git-path', $marker)).Trim()) {
				Invoke-FinalizeGit $Repository @('rebase', '--abort') | Out-Null
				break
			}
		}
		$currentBranch = (Invoke-FinalizeGit $Repository @('branch', '--show-current')).Trim()
		if ($currentBranch -cne $Branch) {
			return [pscustomobject]@{ Restored = $false; Message = "Branch '$Branch' is not checked out (found '$currentBranch'); refused to reset." }
		}
		if ((Invoke-FinalizeGit $Repository @('rev-parse', "refs/heads/$Branch")).Trim() -cne $Commit) {
			Invoke-FinalizeGit $Repository @('reset', '--hard', $Commit) | Out-Null
		}
		foreach ($marker in @('rebase-merge', 'rebase-apply')) {
			if (Test-Path -LiteralPath (Invoke-FinalizeGit $Repository @('rev-parse', '--path-format=absolute', '--git-path', $marker)).Trim()) {
				return [pscustomobject]@{ Restored = $false; Message = "Rebase marker '$marker' remained active after restoration." }
			}
		}
		if ((Invoke-FinalizeGit $Repository @('branch', '--show-current')).Trim() -cne $Branch -or
			(Invoke-FinalizeGit $Repository @('rev-parse', 'HEAD')).Trim() -cne $Commit -or
			(Invoke-FinalizeGit $Repository @('rev-parse', "refs/heads/$Branch")).Trim() -cne $Commit -or
			(Invoke-FinalizeGit $Repository @('status', '--porcelain', '-z', '--untracked-files=all')).Length -ne 0) {
			return [pscustomobject]@{ Restored = $false; Message = "The worktree could not be proven restored to commit '$Commit' on branch '$Branch'." }
		}
		return [pscustomobject]@{ Restored = $true; Message = "Branch '$Branch' was restored to commit '$Commit'." }
	}
	catch {
		return [pscustomobject]@{ Restored = $false; Message = $_.Exception.Message }
	}
}

# Only a clean rebase whose patch is provably identical to the confirmed one becomes the new
# candidate, so neither engine nor private-project landing can advance primary with unconfirmed bytes.
function Invoke-FinalizeVerifiedRebase {
	[CmdletBinding()] param(
		[Parameter(Mandatory)][string] $Repository,
		[Parameter(Mandatory)][string] $Branch,
		[Parameter(Mandatory)][string] $Base,
		[Parameter(Mandatory)][string] $Commit,
		[Parameter(Mandatory)][string] $Target
	)
	$activeMarker = Get-FinalizeActiveGitOperationMarker $Repository
	if ($null -ne $activeMarker) {
		return [pscustomobject]@{ Code = 'git.operation-active'; Message = "Git operation marker '$activeMarker' is active in '$Repository'."; Commit = $null; Tree = $null }
	}
	$currentBranch = (Invoke-FinalizeGit $Repository @('branch', '--show-current')).Trim()
	if ($currentBranch -cne $Branch) {
		return [pscustomobject]@{ Code = 'git.branch-mismatch'; Message = "Checked-out branch '$currentBranch' does not match expected branch '$Branch'."; Commit = $null; Tree = $null }
	}
	$approvedPatchId = Get-FinalizePatchId $Repository $Base $Commit
	$approvedChanges = Get-FinalizeChangeGuard $Repository $Base $Commit
	$failureCode = $null
	$failureDetail = $null
	try {
		$rebase = Invoke-FinalizeNativeText 'git.exe' @('-C', $Repository, 'rebase', '--onto', $Target, $Base, $Branch) $Repository
		if ($rebase.ExitCode -ne 0) {
			$failureCode = 'rebase.conflicted'
			$failureDetail = "Rebasing onto the target commit did not apply cleanly: $($rebase.Stderr.Trim())"
		}
		else {
			$rebasedCommit = (Invoke-FinalizeGit $Repository @('rev-parse', "refs/heads/$Branch")).Trim()
			$rebasedPatchId = Get-FinalizePatchId $Repository $Target $rebasedCommit
			$rebasedChanges = Get-FinalizeChangeGuard $Repository $Target $rebasedCommit
			if ($rebasedPatchId -ceq $approvedPatchId -and $rebasedChanges -ceq $approvedChanges) {
				$rebasedTree = (Invoke-FinalizeGit $Repository @('rev-parse', "$rebasedCommit^{tree}")).Trim()
				return [pscustomobject]@{ Code = 'ok'; Message = 'Rebased commit matches the approved patch identity.'; Commit = $rebasedCommit; Tree = $rebasedTree }
			}
			$failureCode = 'rebase.patch-not-identical'
			$failureDetail = 'Rebasing onto the target commit did not reproduce the approved patch.'
		}
	}
	catch {
		$failureCode = 'rebase.verify-failed'
		$failureDetail = $_.Exception.Message
	}
	$restore = Restore-FinalizeBranch $Repository $Branch $Commit
	return [pscustomobject]@{
		Code = $(if ($restore.Restored) { $failureCode } else { 'rebase.abort-failed' })
		Message = "$failureDetail $($restore.Message)".Trim()
		Commit = $null
		Tree = $null
	}
}

function Test-FinalizePlanPath([string] $Path) {
	return $Path -cmatch '^Documents/Plans/[^/]+/[^/]+\.md\z' -and -not $Path.EndsWith('/AGENTS.md', [StringComparison]::Ordinal)
}

# Plan rows of one range as { Status, OldPath, Path }, with repository-relative paths. Git's move detection also pairs
# different Plans, so a rename stays 'R' only when both sides carry the same createdUtc, and is otherwise 'D' plus 'A'.
function Get-FinalizePlanChanges([string] $Repository, [string] $Base, [string] $Head) {
	if ($Base -ceq $Head) { return }
	$tokens = (Invoke-FinalizeGit $Repository @('diff-tree', '-r', '-M', '--name-status', '-z', $Base, $Head, '--', 'Documents/Plans')).Split([char] 0, [StringSplitOptions]::RemoveEmptyEntries)
	$index = 0
	while ($index -lt $tokens.Count) {
		$status = $tokens[$index].Substring(0, 1)
		$path = $tokens[$index + 1]
		if ($status -cne 'R') {
			$index += 2
			if (Test-FinalizePlanPath $path) { [pscustomobject]@{ Status = $status; OldPath = $null; Path = $path } }
			continue
		}
		$newPath = $tokens[$index + 2]
		$index += 3
		$oldIsPlan = Test-FinalizePlanPath $path
		$newIsPlan = Test-FinalizePlanPath $newPath
		if ($oldIsPlan -and $newIsPlan) {
			$oldPlan = Split-FinalizePlanBytes (Get-FinalizeGitBlobBytes $Repository "${Base}:$path")
			$newPlan = Split-FinalizePlanBytes (Get-FinalizeGitBlobBytes $Repository "${Head}:$newPath")
			if ($null -ne $oldPlan -and $null -ne $newPlan -and $oldPlan.CreatedUtc -ceq $newPlan.CreatedUtc) {
				[pscustomobject]@{ Status = 'R'; OldPath = $path; Path = $newPath }
				continue
			}
		}
		if ($oldIsPlan) { [pscustomobject]@{ Status = 'D'; OldPath = $null; Path = $path } }
		if ($newIsPlan) { [pscustomobject]@{ Status = 'A'; OldPath = $null; Path = $newPath } }
	}
}

# Where a Plan name that is not live went: $null when neither this landing nor the history shows the Plan was ever
# there, else MovedTo is the live path it was moved to, or $null when it was deleted.
function Resolve-FinalizeMissingPlan([string] $Name, $LivePlans, $RemovedPlans, [object[]] $Records) {
	if ($RemovedPlans.ContainsKey($Name)) { $movedTo = $RemovedPlans[$Name] }
	else {
		$prefix = if ($Name -cmatch '^Projects/[^/]+/') { $Matches[0] } else { '' }
		$record = $Records | Where-Object { $_.Prefix -ceq $prefix } | Select-Object -First 1
		if ($null -eq $record) { return $null }
		$path = $Name.Substring($prefix.Length)
		$commit = (Invoke-FinalizeGit $record.Repository @('log', '-1', '--no-show-signature', '--format=%H', '--no-renames', '--diff-filter=D', $record.Base, '--', ":(literal)$path")).Trim()
		if ($commit.Length -eq 0) { return $null }
		$move = Get-FinalizePlanChanges $record.Repository "$commit^" $commit | Where-Object { $_.Status -ceq 'R' -and $_.OldPath -ceq $path } | Select-Object -First 1
		$movedTo = if ($null -ne $move) { $prefix + $move.Path } else { $null }
	}
	if ($null -ne $movedTo -and -not $LivePlans.ContainsKey($movedTo)) { return Resolve-FinalizeMissingPlan $movedTo $LivePlans $RemovedPlans $Records }
	return [pscustomobject]@{ MovedTo = $movedTo }
}

# The one rule for dependency names a landing leaves behind. Each record is one repository: Prefix ('' or
# 'Projects/<Name>/'), Repository, Base (the commit the landing builds on), and Head (the commit or tree to check, equal
# to Base when the landing does not change that repository). Outdated holds { plan, dependency, movedTo } rows: names of
# Plans this landing deletes or moves, and, in each Plan it adds, modifies, or already has such a row for, names of Plans
# an earlier commit deleted or moved. A name that never landed belongs to a Plan another session still holds and is left
# alone. Updated holds the same rows for names Base has and Head already dropped or replaced. Unblocked holds a
# '<path> — Tier <n>' row for each Plan on both sides whose dependsOn goes from some to none.
function Get-FinalizePlanDependencyState([object[]] $Records) {
	$outdated = [Collections.Generic.List[object]]::new()
	$updated = [Collections.Generic.List[object]]::new()
	$unblocked = [Collections.Generic.List[string]]::new()
	$removedPlans = [Collections.Generic.Dictionary[string, object]]::new([StringComparer]::Ordinal)
	$changedPlans = [Collections.Generic.Dictionary[string, object]]::new([StringComparer]::Ordinal)
	foreach ($record in $Records) {
		foreach ($change in @(Get-FinalizePlanChanges $record.Repository $record.Base $record.Head)) {
			$fullPath = $record.Prefix + $change.Path
			if ($change.Status -ceq 'D') { $removedPlans[$fullPath] = $null; continue }
			if ($change.Status -ceq 'R') { $removedPlans[$record.Prefix + $change.OldPath] = $fullPath }
			$basePath = if ($change.Status -ceq 'A') { $null } elseif ($change.Status -ceq 'R') { $change.OldPath } else { $change.Path }
			$changedPlans[$fullPath] = [pscustomobject]@{ Record = $record; BasePath = $basePath }
		}
	}
	if ($removedPlans.Count + $changedPlans.Count -gt 0) {
		$livePlans = [Collections.Generic.SortedDictionary[string, object]]::new([StringComparer]::Ordinal)
		foreach ($record in $Records) {
			foreach ($path in (Invoke-FinalizeGit $record.Repository @('ls-tree', '-r', '-z', '--name-only', $record.Head, '--', 'Documents/Plans')).Split([char] 0, [StringSplitOptions]::RemoveEmptyEntries)) {
				if (Test-FinalizePlanPath $path) { $livePlans[$record.Prefix + $path] = Split-FinalizePlanBytes (Get-FinalizeGitBlobBytes $record.Repository "$($record.Head):$path") }
			}
		}
		foreach ($entry in $livePlans.GetEnumerator()) {
			# `plan validate` reports a Plan whose line 1 does not parse.
			if ($null -eq $entry.Value) { continue }
			$missing = @($entry.Value.DependsOn | Where-Object { -not $livePlans.ContainsKey($_) })
			if (-not $changedPlans.ContainsKey($entry.Key) -and @($missing | Where-Object { $removedPlans.ContainsKey($_) }).Count -eq 0) { continue }
			foreach ($name in $missing) {
				$resolved = Resolve-FinalizeMissingPlan $name $livePlans $removedPlans $Records
				if ($null -ne $resolved) { $outdated.Add([pscustomobject][ordered]@{ plan = $entry.Key; dependency = $name; movedTo = $resolved.MovedTo }) }
			}
		}
		foreach ($path in $changedPlans.get_Keys()) {
			$change = $changedPlans[$path]
			$headPlan = $livePlans[$path]
			if ($null -eq $change.BasePath -or $null -eq $headPlan) { continue }
			$basePlan = Split-FinalizePlanBytes (Get-FinalizeGitBlobBytes $change.Record.Repository "$($change.Record.Base):$($change.BasePath)")
			if ($null -eq $basePlan) { continue }
			if ($basePlan.DependsOn.Count -gt 0 -and $headPlan.DependsOn.Count -eq 0) { $unblocked.Add("$path — Tier $($headPlan.Tier)") }
			foreach ($name in $basePlan.DependsOn) {
				if ($headPlan.DependsOn -ccontains $name -or $livePlans.ContainsKey($name)) { continue }
				$resolved = Resolve-FinalizeMissingPlan $name $livePlans $removedPlans $Records
				if ($null -ne $resolved -and ($null -eq $resolved.MovedTo -or $headPlan.DependsOn -ccontains $resolved.MovedTo)) { $updated.Add([pscustomobject][ordered]@{ plan = $path; dependency = $name; movedTo = $resolved.MovedTo }) }
			}
		}
		$unblocked.Sort([StringComparer]::Ordinal)
	}
	return [pscustomobject]@{ Outdated = $outdated.ToArray(); Updated = $updated.ToArray(); Unblocked = $unblocked.ToArray() }
}

# Refuses a landing that changes what a Plan asks for while a session in another worktree on this computer holds that
# Plan's claim. Each record is one repository as in Get-FinalizePlanDependencyState. A Plan on both sides counts when its
# text after line 1 or a file of its support folder differs, or when line 1 does not parse. The claims are read only when
# a Plan counts, and through the primary checkout: `plan list` refuses a worktree that has diverged from the primary tip.
# A counted Plan without a row has invalid metadata at that tip, so no session can claim it. Returns as
# Test-FinalizePlanDependencies does.
function Test-FinalizePlanClaims([object[]] $Records, [string] $SessionWorktree, [string] $PrimaryWorktree) {
	$counted = [Collections.Generic.List[string]]::new()
	foreach ($record in $Records) {
		if ($record.Base -ceq $record.Head) { continue }
		$planStatus = [Collections.Generic.Dictionary[string, string]]::new([StringComparer]::Ordinal)
		$supportPlans = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		$plans = [Collections.Generic.SortedSet[string]]::new([StringComparer]::Ordinal)
		$tokens = (Invoke-FinalizeGit $record.Repository @('diff-tree', '-r', '--no-renames', '--name-status', '-z', $record.Base, $record.Head, '--', 'Documents/Plans')).Split([char] 0, [StringSplitOptions]::RemoveEmptyEntries)
		for ($index = 0; $index -lt $tokens.Count; $index += 2) {
			$path = $tokens[$index + 1]
			if (Test-FinalizePlanPath $path) { $planStatus[$path] = $tokens[$index] }
			elseif ($path -cmatch '^Documents/Plans/[^/]+/[^/]+(?=/)') { [void] $supportPlans.Add("$($Matches[0]).md") }
		}
		$plans.UnionWith($planStatus.get_Keys())
		$plans.UnionWith($supportPlans)
		foreach ($path in $plans) {
			if ($planStatus.ContainsKey($path)) {
				if ($planStatus[$path] -cin @('A', 'D')) { continue }
				if (-not $supportPlans.Contains($path)) {
					$basePlan = Split-FinalizePlanBytes (Get-FinalizeGitBlobBytes $record.Repository "$($record.Base):$path")
					$headPlan = Split-FinalizePlanBytes (Get-FinalizeGitBlobBytes $record.Repository "$($record.Head):$path")
					if ($null -ne $basePlan -and $null -ne $headPlan -and [Linq.Enumerable]::SequenceEqual([byte[]]$basePlan.SuffixBytes, [byte[]]$headPlan.SuffixBytes)) { continue }
				}
			}
			elseif (-not (Test-FinalizeGitSuccess $record.Repository @('cat-file', '-e', "$($record.Head):$path"))) { continue }
			$counted.Add($record.Prefix + $path)
		}
	}
	if ($counted.Count -eq 0) { return $null }
	try {
		$common = (Invoke-FinalizeGit $PrimaryWorktree @('rev-parse', '--path-format=absolute', '--git-common-dir')).Trim()
		$run = Invoke-FinalizeNativeText (Join-Path $PrimaryWorktree 'Tools\WorktreeCli\Platforms\VisualStudio2026\Output\WorktreeCli.exe') @('plan', 'list', '--repo', $common, '--worktree', $PrimaryWorktree) $PrimaryWorktree
		$listing = ConvertFrom-FinalizeLandingLockJson $run 'plan list'
		$properties = @($listing.PSObject.Properties.Name)
		if ($run.ExitCode -ne 0 -or $properties -cnotcontains 'status' -or $listing.status -cne 'ok' -or $properties -cnotcontains 'plans') {
			throw "plan list failed with exit code $($run.ExitCode): $($run.Stdout.Trim())$($run.Stderr.Trim())"
		}
		$claims = [Collections.Generic.Dictionary[string, object]]::new([StringComparer]::Ordinal)
		foreach ($row in $listing.plans) { if ($row.PSObject.Properties.Name -ccontains 'claim') { $claims[$row.path] = $row.claim } }
		$sessionIdentity = Get-FinalizeExistingWindowsIdentity $SessionWorktree 'Session worktree'
		$held = @($counted | Where-Object { $claims.ContainsKey($_) -and -not (Test-FinalizeExistingIdentityEqual $claims[$_].worktree $sessionIdentity) })
	}
	catch {
		return [pscustomobject]@{ Code = 'plans.claim-check-failed'; Message = "This landing changes what $($counted.Count) queued Plan(s) ask for, and their claims could not be read: $($_.Exception.Message)" }
	}
	if ($held.Count -eq 0) { return $null }
	$message = "'$($held[0])' is claimed by session '$($claims[$held[0]].session)' in '$($claims[$held[0]].worktree)', and this landing changes what it asks for."
	if ($held.Count -gt 1) { $message += " $($held.Count - 1) more such Plan(s) show a ``claim`` in ``WorktreeCli.exe plan list``." }
	return [pscustomobject]@{ Code = 'plans.claimed-by-peer'; Message = $message }
}

# Get-FinalizePlanDependencyState for use under the landing lock, against the live primary tips, and, once it finds no
# outdated dependency, Test-FinalizePlanClaims on the same records. -EngineCandidate is the single-parent engine commit
# about to land; -PrivateProjectCandidate holds the '<Name>=<commit>' entries of the batch, each already on, or one commit
# ahead of, its primary checkout. Every other private project in the primary checkout is read as it stands; one without a
# commit yet holds no Plan. Returns $null when the landing may proceed, otherwise Code and Message.
# Requires AgentScriptCommon.psm1 imported by the caller (Get-AgentPrivateProjectRepositories).
function Test-FinalizePlanDependencies([string] $SessionWorktree, [string] $PrimaryWorktree, [string] $EngineCandidate, [string[]] $PrivateProjectCandidate) {
	$engineTip = (Invoke-FinalizeGit $PrimaryWorktree @('rev-parse', 'HEAD')).Trim()
	$engineHead = $engineTip
	if (-not [string]::IsNullOrWhiteSpace($EngineCandidate)) {
		# Builds the tree a rebase onto the primary tip would produce without touching a branch or checkout.
		$merge = Invoke-FinalizeNativeText 'git.exe' @('-C', $SessionWorktree, 'merge-tree', '--write-tree', '--name-only', '--no-messages', "--merge-base=$EngineCandidate^", $engineTip, $EngineCandidate) $SessionWorktree
		$mergeLines = @($merge.Stdout.Split("`n", [StringSplitOptions]::RemoveEmptyEntries))
		if ($merge.ExitCode -eq 1) {
			return [pscustomobject]@{ Code = 'rebase.conflicted'; Message = "Engine commit '$EngineCandidate' does not apply cleanly onto primary tip '$engineTip': $(@($mergeLines | Select-Object -Skip 1) -join ', ')" }
		}
		if ($merge.ExitCode -ne 0) { throw "git merge-tree failed for engine commit '$EngineCandidate': $($merge.Stderr.Trim())" }
		$engineHead = $mergeLines[0]
	}
	$records = [Collections.Generic.List[object]]::new()
	$records.Add([pscustomobject]@{ Prefix = ''; Repository = $SessionWorktree; Base = $engineTip; Head = $engineHead })
	$candidates = @{}
	foreach ($entry in @($PrivateProjectCandidate | Where-Object { $_ })) {
		$name, $commit = $entry.Split('=', 2)
		$candidates[$name] = $commit
	}
	foreach ($project in @(Get-AgentPrivateProjectRepositories $PrimaryWorktree)) {
		if ($candidates.ContainsKey($project.Name)) {
			$clone = Join-Path $SessionWorktree "Projects\$($project.Name)"
			$head = $candidates[$project.Name]
			$base = (Invoke-FinalizeGit $clone @('rev-parse', "$head^")).Trim()
			$records.Add([pscustomobject]@{ Prefix = $project.Prefix; Repository = $clone; Base = $base; Head = $head })
		}
		else {
			$tipRun = Invoke-FinalizeNativeText 'git.exe' @('-C', $project.Root, 'rev-parse', 'HEAD') $project.Root
			if ($tipRun.ExitCode -ne 0) {
				# `show-ref --exists` exits 2 only for a branch that does not exist, and 1 for one that cannot be read.
				$branchRun = Invoke-FinalizeNativeText 'git.exe' @('-C', $project.Root, 'symbolic-ref', 'HEAD') $project.Root
				if ($branchRun.ExitCode -eq 0 -and (Invoke-FinalizeNativeText 'git.exe' @('-C', $project.Root, 'show-ref', '--exists', $branchRun.Stdout.Trim()) $project.Root).ExitCode -eq 2) { continue }
				throw "git rev-parse HEAD failed in '$($project.Root)': $($tipRun.Stderr.Trim())"
			}
			$tip = $tipRun.Stdout.Trim()
			$records.Add([pscustomobject]@{ Prefix = $project.Prefix; Repository = $project.Root; Base = $tip; Head = $tip })
		}
	}
	$outdated = @((Get-FinalizePlanDependencyState $records.ToArray()).Outdated)
	if ($outdated.Count -eq 0) { return Test-FinalizePlanClaims $records.ToArray() $SessionWorktree $PrimaryWorktree }
	$named = @($outdated | Select-Object -First 3 | ForEach-Object { "'$($_.plan)' names '$($_.dependency)'" }) -join '; '
	return [pscustomobject]@{ Code = 'plans.outdated-dependency'; Message = "$($outdated.Count) dependsOn name(s) of deleted or moved Plans would remain after this landing, first: $named." }
}

# Runs the optional Scripts/Invoke-PostLanding.ps1 of each named private project from the session worktree, only when the
# project clone's HEAD tracks it. Call it after the batch marker is removed and the landing lock is released. With a
# NotRunReason nothing runs. Returns an ordered map of project name to status (pass, failed, or not-run) and message;
# every failure becomes a residual, so nothing here can fail a landing.
function Invoke-FinalizePostLanding([string] $SessionWorktree, [string] $EngineCommit, [string[]] $ProjectNames, [Collections.Generic.List[string]] $Residuals, [string] $NotRunReason) {
	$outcomes = [ordered]@{}
	foreach ($name in $ProjectNames) {
		$arguments = @('-NoProfile', '-NonInteractive', '-File', "Projects/$name/Scripts/Invoke-PostLanding.ps1", '-EngineCommit', $EngineCommit)
		$status = 'failed'
		try {
			# ls-tree succeeds with no output when HEAD lacks the path, so a Git failure throws instead of reading as absent.
			if ((Invoke-FinalizeGit (Join-Path $SessionWorktree "Projects\$name") @('ls-tree', 'HEAD', '--', 'Scripts/Invoke-PostLanding.ps1')).Length -eq 0) { continue }
			if (-not [string]::IsNullOrEmpty($NotRunReason)) {
				$status = 'not-run'
				$message = $NotRunReason
			}
			else {
				$run = Invoke-FinalizeNativeText "$PSHOME\pwsh.exe" $arguments $SessionWorktree $script:PostLandingTimeoutSeconds
				if ($run.ExitCode -eq 0) { $status = 'pass' }
				$output = if ($run.ExitCode -eq 0) { $run.Stdout } else { $run.Stderr }
				$message = [string](@($output -split '\r?\n' | Where-Object { $_.Trim() }) | Select-Object -Last 1)
				if ($run.ExitCode -ne 0 -and $message.Length -eq 0) { $message = "The script exited with code $($run.ExitCode)." }
			}
		}
		catch { $message = $_.Exception.Message }
		$outcomes[$name] = [ordered]@{ status = $status; message = $message }
		if ($status -cne 'pass') {
			$outcome = if ($status -ceq 'failed') { 'failed' } else { 'was not run' }
			# The command precedes the reason because the engine landing result truncates each residual.
			$Residuals.Add("The post-landing script of private project '$name' $outcome. The landing stands. Run from this worktree before its next task: ``pwsh $($arguments -join ' ')`` Reason: $message")
		}
	}
	return $outcomes
}

# Deletes the incomplete-batch marker only when it names this session, worktree, and, when given, RequiredOwner. A
# per-repository mutex spans the read and the delete, so a run paused between them cannot delete a marker another session
# created meanwhile. Returns Removed and the Projects this session's marker names, which stay known when it could not be
# deleted. Every failure becomes a residual, so nothing here can fail a landing.
# Requires AgentScriptCommon.psm1 imported by the caller (Get-AgentWorktreeCliRepositoryIdentity).
function Remove-FinalizeBatchMarker([string] $MarkerPath, [string] $Session, [string] $Worktree, [string] $RequiredOwner, [Collections.Generic.List[string]] $Residuals) {
	$waitSeconds = 15
	$outcome = [pscustomobject]@{ Removed = $false; Projects = @() }
	$mutex = $null
	$held = $false
	try {
		# A lock failure matters only for this session's own marker, so it is reported after the comparison.
		$lockFailure = "Timed out after $waitSeconds seconds waiting for the batch marker mutex, which another landing run holds."
		try {
			$mutex = [Threading.Mutex]::new($false, "$((Get-AgentWorktreeCliRepositoryIdentity (Split-Path -Parent $MarkerPath)).MutexName)_LandingBatchMarker")
			try {
				$held = $mutex.WaitOne($waitSeconds * 1000)
			}
			catch [Threading.AbandonedMutexException] { $held = $true }
		}
		catch { $lockFailure = $_.Exception.Message }
		if (-not (Test-Path -LiteralPath $MarkerPath -PathType Leaf -ErrorAction Stop)) { return $outcome }
		$recorded = [Collections.Generic.Dictionary[string, string]]::new([StringComparer]::Ordinal)
		foreach ($line in [IO.File]::ReadAllLines($MarkerPath)) {
			$key, $value = $line.Split('=', 2)
			if ($null -ne $value) { $recorded[$key] = $value }
		}
		if ($recorded['session'] -cne $Session -or -not $Worktree.Equals($recorded['worktree'], [StringComparison]::OrdinalIgnoreCase)) { return $outcome }
		if (-not [string]::IsNullOrEmpty($RequiredOwner) -and $recorded['owner'] -cne $RequiredOwner) { return $outcome }
		$outcome.Projects = @("$($recorded['projects'])" -split ',' | Where-Object { $_ })
		if (-not $held) { throw $lockFailure }
		Remove-Item -LiteralPath $MarkerPath -Force -ErrorAction Stop
		$outcome.Removed = $true
	}
	catch { $Residuals.Add("Incomplete-batch marker '$MarkerPath' could not be removed after landing: $($_.Exception.Message)") }
	finally {
		if ($held) { $mutex.ReleaseMutex() }
		if ($null -ne $mutex) { $mutex.Dispose() }
	}
	return $outcome
}

Export-ModuleMember -Function Get-FinalizeRootPreservingFullPath, Get-FinalizeExistingWindowsIdentity, Test-FinalizeExistingIdentityEqual, Invoke-FinalizeNativeText, Invoke-FinalizeGit, Test-FinalizeGitSuccess, Get-FinalizeGitIdentity, Assert-FinalizeGitPath, Get-FinalizeWorktreeRecords, Test-FinalizeWorktreeRegistration, Test-FinalizeLandingSanity, Test-FinalizeLandingLockClaimIdentity, Get-FinalizeLandingLockState, Invoke-FinalizeLandingLockClaim, Test-FinalizeApprovalReviewReceipt, Get-FinalizeAttributePaths, Get-FinalizePatchId, Get-FinalizeReviewIdentity, Split-FinalizePlanBytes, Get-FinalizeChangeGuard, Restore-FinalizeBranch, Invoke-FinalizeVerifiedRebase, Get-FinalizePlanDependencyState, Test-FinalizePlanDependencies, Invoke-FinalizePostLanding, Remove-FinalizeBatchMarker
