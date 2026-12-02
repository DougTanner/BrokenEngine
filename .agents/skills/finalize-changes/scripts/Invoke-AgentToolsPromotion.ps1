# Promotes a freshly built AgentTools candidate pair (WorktreeCli.exe +
# AgentHarness.exe) to canonical primary Output after a landing. The candidate
# executables are supplied by the caller that built them, and the landed commit
# must already be contained in the primary branch. Promotion runs inside the
# WorktreeCli exclusion ledger's exclusive-operation window (in-flight transient
# operation claims block, excluding CooperatingSessionOwner if supplied).
#
# Transaction: under the exclusive lock, verify the landed commit is on primary
# HEAD and check for newer non-Markdown AgentTools trigger-path inputs on primary
# HEAD (if superseded, close on a covering verified receipt matching the
# installed pair or block with promotion.superseded without touching canonical
# outputs). Otherwise snapshot the complete previous canonical pair (both-present
# or both-absent; a partial pair blocks), rename each previous executable aside
# within its Output directory as the backup and move its staged candidate into
# the freed name, re-run the capability contract from the canonical paths, verify
# the promoted hashes, and write AgentToolsSourceStamp.txt from the landed commit.
# A running image can be renamed but not overwritten, so a session already
# running a tool finishes on the old copy. On any replacement or post-promotion
# failure, rename the candidates aside and the backups back, re-verify the
# rollback, and report it before releasing coordination. A schema-versioned
# broken-engine-agenttools-promotion/v2 receipt records the previous, candidate,
# and promoted identities and the backup paths.
#
# Result contract: one broken-engine-agenttools-promotion-result/v1 JSON object on
# stdout. Exit 0 = promoted, 2 = deterministic blocker (mismatch, blocked
# coordination, verified rollback), 1 = malformed input, internal failure, or a
# failed rollback leaving partial canonical state (named in the message).
[CmdletBinding()]
param(
	[Parameter(Mandatory = $true)]
	[string] $PrimaryRoot,
	[Parameter(Mandatory = $true)]
	[string] $WorktreeCliCandidate,
	[Parameter(Mandatory = $true)]
	[string] $AgentHarnessCandidate,
	[Parameter(Mandatory = $true)]
	[string] $LandedCommit,
	[string] $CooperatingSessionOwner,
	[ValidateRange(1, 55)][int] $WaitSeconds = 55
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$sharedScripts = Join-Path $PSScriptRoot '..\..\..\scripts'
if (-not (Test-Path -LiteralPath (Join-Path $sharedScripts 'AgentScriptCommon.psm1'))) {
	$sharedScripts = Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'
}
Import-Module (Join-Path $sharedScripts 'AgentScriptCommon.psm1') -Force
Import-Module (Join-Path $sharedScripts 'WorktreeCliSessionExclusion.psm1') -Force -DisableNameChecking

$result = [ordered]@{
	schemaVersion = 'broken-engine-agenttools-promotion-result/v1'
	status = 'error'
	code = 'internal.error'
	message = 'Promotion did not run.'
	promoted = $false
	rollback = 'not-required'
	receipt = $null
	disposition = 'terminal'
	requiresUserAuthority = $false
	retryAfterMilliseconds = 0
	blocker = $null
}

function Complete-Promotion([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message, [string] $Disposition = 'terminal', [bool] $RequiresUserAuthority = $false, [int] $RetryAfterMilliseconds = 0) {
	$result.status = $Status
	$result.code = $Code
	$result.message = $Message
	$result.disposition = $Disposition
	$result.requiresUserAuthority = $RequiresUserAuthority
	$result.retryAfterMilliseconds = $RetryAfterMilliseconds
	if ($Status -cne 'pass') {
		$result.blocker = [ordered]@{
			disposition = $Disposition
			requiresUserAuthority = $RequiresUserAuthority
			retryAfterMilliseconds = $RetryAfterMilliseconds
		}
	}
	Write-Output ($result | ConvertTo-Json -Depth 100 -Compress)
	exit $ExitCode
}

function Get-ExecutableIdentity([string] $Path) {
	$item = Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
	if ($null -eq $item -or $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
		return [ordered]@{ path = $Path; present = $false; sha256 = $null; bytes = $null }
	}
	return [ordered]@{
		path = $Path
		present = $true
		sha256 = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
		bytes = $item.Length
	}
}

$agentToolsTriggerPathspecs = @(
	'Tools/WorktreeCli',
	'Tools/AgentHarness',
	'Tools/ToolCommon',
	'Common/Sha256Hasher.h',
	'Common/DebugDefines.h',
	':(exclude,icase)*.md'
)

function Test-AgentToolsNewerInputs([string] $Root, [string] $Commit) {
	& git -C $Root diff --quiet $Commit HEAD -- @agentToolsTriggerPathspecs 2>$null
	if ($LASTEXITCODE -eq 0) { return $false }
	if ($LASTEXITCODE -eq 1) { return $true }
	throw "Failed to compare AgentTools trigger paths between '$Commit' and primary HEAD (git exit $LASTEXITCODE)."
}

function Find-CoveringPromotionReceipt([string] $Root, [string] $ReceiptDirectory, [System.Collections.IDictionary] $Installed) {
	if (-not ($Installed.WorktreeCli.present -and $Installed.AgentHarness.present)) { return $null }
	if (-not (Test-Path -LiteralPath $ReceiptDirectory -PathType Container)) { return $null }
	$receiptFiles = @(Get-ChildItem -LiteralPath $ReceiptDirectory -Filter '*.json' -File -ErrorAction SilentlyContinue | Sort-Object Name -Descending)
	foreach ($receiptFile in $receiptFiles) {
		try {
			$parsed = Get-Content -Raw -LiteralPath $receiptFile.FullName | ConvertFrom-Json
		}
		catch { continue }
		if ($parsed -isnot [pscustomobject]) { continue }
		$schemaProp = $parsed.PSObject.Properties['schemaVersion']
		$capProp = $parsed.PSObject.Properties['capabilityCheck']
		$rootProp = $parsed.PSObject.Properties['primaryRoot']
		$commitProp = $parsed.PSObject.Properties['landedCommit']
		$promotedProp = $parsed.PSObject.Properties['promoted']
		if ($null -eq $schemaProp -or $schemaProp.Value -isnot [string] -or $schemaProp.Value -cne 'broken-engine-agenttools-promotion/v2') { continue }
		if ($null -eq $capProp -or $capProp.Value -isnot [string] -or $capProp.Value -cne 'pass') { continue }
		if ($null -eq $rootProp -or $rootProp.Value -isnot [string] -or [string]::IsNullOrWhiteSpace($rootProp.Value)) { continue }
		try {
			if (-not (Get-AgentCanonicalPath $rootProp.Value).Equals($Root, [StringComparison]::OrdinalIgnoreCase)) { continue }
		}
		catch { continue }
		if ($null -eq $commitProp -or $commitProp.Value -isnot [string] -or $commitProp.Value -cnotmatch '^[0-9a-f]{40}\z') { continue }
		if ($null -eq $promotedProp -or $promotedProp.Value -isnot [pscustomobject]) { continue }
		$wtProp = $promotedProp.Value.PSObject.Properties['WorktreeCli']
		$ahProp = $promotedProp.Value.PSObject.Properties['AgentHarness']
		if ($null -eq $wtProp -or $wtProp.Value -isnot [pscustomobject] -or $null -eq $ahProp -or $ahProp.Value -isnot [pscustomobject]) { continue }
		$wtShaProp = $wtProp.Value.PSObject.Properties['sha256']
		$ahShaProp = $ahProp.Value.PSObject.Properties['sha256']
		if ($null -eq $wtShaProp -or $wtShaProp.Value -isnot [string] -or $wtShaProp.Value -cne $Installed.WorktreeCli.sha256) { continue }
		if ($null -eq $ahShaProp -or $ahShaProp.Value -isnot [string] -or $ahShaProp.Value -cne $Installed.AgentHarness.sha256) { continue }

		& git -C $Root merge-base --is-ancestor $commitProp.Value HEAD 2>$null
		if ($LASTEXITCODE -ne 0) { continue }
		if (Test-AgentToolsNewerInputs $Root $commitProp.Value) { continue }

		return [ordered]@{
			landedCommit = $commitProp.Value
			receipt = [ordered]@{
				path = $receiptFile.FullName
				sha256 = (Get-FileHash -LiteralPath $receiptFile.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
				bytes = $receiptFile.Length
			}
		}
	}
	return $null
}

try {
	if (-not [IO.Path]::IsPathRooted($PrimaryRoot)) { throw 'PrimaryRoot must be absolute.' }
	$primaryRoot = Get-AgentCanonicalPath $PrimaryRoot
	$topLevel = Get-AgentCanonicalPath (@(Invoke-AgentGit @('-C', $primaryRoot, 'rev-parse', '--show-toplevel'))[0].Trim())
	if (-not $topLevel.Equals($primaryRoot, [StringComparison]::OrdinalIgnoreCase)) {
		throw "PrimaryRoot is not the repository root: '$primaryRoot'."
	}
	$gitDirectory = Get-Item -LiteralPath (Join-Path $primaryRoot '.git') -Force -ErrorAction Stop
	if (-not $gitDirectory.PSIsContainer -or ($gitDirectory.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
		throw "PrimaryRoot must be the primary checkout with an ordinary .git directory: '$primaryRoot'."
	}

	# \z rather than $: .NET's $ also matches before a trailing newline, so a hex value carrying one would pass.
	if ($LandedCommit -cnotmatch '^[0-9a-f]{8,40}\z') { throw 'LandedCommit must be 8 to 40 lowercase hexadecimal characters.' }
	# Only an abbreviated input is expanded, here, so the ancestry check, the stamp, and the receipt all carry the
	# full ID; a full 40-character input keeps the unchanged path that never resolved it.
	if ($LandedCommit.Length -ne 40) {
		$expanded = @(& git -C $primaryRoot rev-parse --verify --quiet "$LandedCommit^{commit}")
		if ($LASTEXITCODE -ne 0 -or $expanded.Count -ne 1 -or $expanded[0] -cnotmatch '^[0-9a-f]{40}\z') {
			throw "LandedCommit '$LandedCommit' does not resolve to exactly one commit."
		}
		$LandedCommit = $expanded[0]
	}
	$candidates = [ordered]@{}
	foreach ($entry in @(@('WorktreeCli', $WorktreeCliCandidate), @('AgentHarness', $AgentHarnessCandidate))) {
		$candidateItem = Get-Item -LiteralPath $entry[1] -Force -ErrorAction SilentlyContinue
		if ($null -eq $candidateItem -or $candidateItem.PSIsContainer -or ($candidateItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $candidateItem.Length -eq 0) {
			throw "Candidate '$($entry[0])' must be a nonempty ordinary file: '$($entry[1])'."
		}
		$candidates[$entry[0]] = [ordered]@{ path = $candidateItem.FullName; sha256 = (Get-FileHash -LiteralPath $candidateItem.FullName -Algorithm SHA256).Hash.ToLowerInvariant(); bytes = $candidateItem.Length }
	}

	$worktreeCliOutput = Join-Path $primaryRoot 'Tools\WorktreeCli\Platforms\VisualStudio2026\Output'
	$agentHarnessOutput = Join-Path $primaryRoot 'Tools\AgentHarness\Platforms\VisualStudio2026\Output'
	foreach ($output in @($worktreeCliOutput, $agentHarnessOutput)) {
		$outputItem = Get-Item -LiteralPath $output -Force -ErrorAction SilentlyContinue
		if ($null -ne $outputItem -and (-not $outputItem.PSIsContainer -or ($outputItem.Attributes -band [IO.FileAttributes]::ReparsePoint))) {
			throw "Primary AgentTools Output must be an ordinary directory: '$output'."
		}
		if ($null -eq $outputItem) { New-Item -ItemType Directory -Force $output | Out-Null }
	}
	$canonical = [ordered]@{
		WorktreeCli = Join-Path $worktreeCliOutput 'WorktreeCli.exe'
		AgentHarness = Join-Path $agentHarnessOutput 'AgentHarness.exe'
	}
	$capabilityScript = Join-Path $primaryRoot '.agents\scripts\Invoke-AgentToolsCapabilitiesCheck.ps1'
	if (-not (Test-Path -LiteralPath $capabilityScript -PathType Leaf)) { throw "AgentTools capability checker is missing: '$capabilityScript'." }

	$receiptDirectory = Join-Path $env:LOCALAPPDATA 'BrokenEngine\AgentToolsPromotions'

	$promotionAction = {
		& git -C $primaryRoot merge-base --is-ancestor $LandedCommit HEAD 2>$null
		if ($LASTEXITCODE -ne 0) {
			Complete-Promotion 2 'blocked' 'promotion.not-landed' "Landed commit '$LandedCommit' is not contained in the primary branch; promotion is impossible from an unlanded tree."
		}
		$previous = [ordered]@{
			WorktreeCli = Get-ExecutableIdentity $canonical.WorktreeCli
			AgentHarness = Get-ExecutableIdentity $canonical.AgentHarness
		}
		if (Test-AgentToolsNewerInputs $primaryRoot $LandedCommit) {
			$covering = Find-CoveringPromotionReceipt $primaryRoot $receiptDirectory $previous
			if ($null -ne $covering) {
				$result.promoted = $true
				$result.receipt = $covering.receipt
				Complete-Promotion 0 'pass' 'ok' "Landed commit '$LandedCommit' was superseded by newer AgentTools inputs already promoted by commit '$($covering.landedCommit)' (verified receipt '$($covering.receipt.path)'); canonical pair left untouched."
			}
			Complete-Promotion 2 'blocked' 'promotion.superseded' "Primary HEAD contains newer non-Markdown AgentTools inputs than landed commit '$LandedCommit', and no verified promotion receipt covers primary HEAD; leaving canonical pair untouched until a covering promotion completes."
		}
		if ($previous.WorktreeCli.present -ne $previous.AgentHarness.present) {
			Complete-Promotion 2 'blocked' 'promotion.partial-previous' 'Canonical AgentTools output is a partial pair; repair it before promotion.' 'authority-required' $true
		}
		$firstRollout = -not $previous.WorktreeCli.present

		$asideTag = "$([DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ'))-$PID"
		$backup = [ordered]@{}
		$failedAside = [ordered]@{}
		foreach ($name in @('WorktreeCli', 'AgentHarness')) {
			$backup[$name] = "$($canonical[$name]).previous-$asideTag"
			$failedAside[$name] = "$($canonical[$name]).failed-$asideTag"
			# Best-effort: an aside still running in another session cannot be deleted yet.
			$leaf = Split-Path -Leaf $canonical[$name]
			foreach ($kind in @('previous', 'failed')) {
				try { Get-ChildItem -LiteralPath (Split-Path -Parent $canonical[$name]) -Filter "$leaf.$kind-*" -File -Force | ForEach-Object { try { [IO.File]::Delete($_.FullName) } catch { } } } catch { }
			}
		}
		# The stamp belongs to the promoted state; snapshot it so rollback can restore it
		# even after a failed WriteAllText truncated the file.
		$stampPath = Join-Path $worktreeCliOutput 'AgentToolsSourceStamp.txt'
		$previousStamp = if (Test-Path -LiteralPath $stampPath -PathType Leaf) { [IO.File]::ReadAllBytes($stampPath) } else { $null }

		$failure = $null
		$renamedAside = @()
		$replaced = @()
		try {
			foreach ($name in @('WorktreeCli', 'AgentHarness')) {
				$staging = "$($canonical[$name]).promoting"
				Copy-Item -LiteralPath $candidates[$name].path -Destination $staging -Force
				if (-not $firstRollout) {
					[IO.File]::Move($canonical[$name], $backup[$name])
					$renamedAside += $name
				}
				[IO.File]::Move($staging, $canonical[$name])
				$replaced += $name
			}
			& $capabilityScript -WorktreeCliExecutable $canonical.WorktreeCli -AgentHarnessExecutable $canonical.AgentHarness | Out-Null
			foreach ($name in @('WorktreeCli', 'AgentHarness')) {
				$promotedIdentity = Get-ExecutableIdentity $canonical[$name]
				if (-not $promotedIdentity.present -or $promotedIdentity.sha256 -cne $candidates[$name].sha256) {
					throw "Promoted '$name' does not match the candidate hash."
				}
			}
			# The stamp is part of the promoted state (a built-source provenance record, no longer
			# read by bootstrap); a stamp failure rolls the pair back rather than leaving an
			# inconsistent provenance record.
			[IO.File]::WriteAllText($stampPath, $LandedCommit + "`n")
		}
		catch {
			$failure = $_.Exception.Message
		}

		if ($null -ne $failure) {
			try {
				foreach ($name in @('WorktreeCli', 'AgentHarness')) {
					$staging = "$($canonical[$name]).promoting"
					if (Test-Path -LiteralPath $staging) { Remove-Item -LiteralPath $staging -Force -Confirm:$false -ErrorAction SilentlyContinue }
				}
				foreach ($name in $replaced) { [IO.File]::Move($canonical[$name], $failedAside[$name]) }
				foreach ($name in $renamedAside) { [IO.File]::Move($backup[$name], $canonical[$name]) }
				if (-not $firstRollout) {
					foreach ($name in @('WorktreeCli', 'AgentHarness')) {
						$restoredIdentity = Get-ExecutableIdentity $canonical[$name]
						if (-not $restoredIdentity.present -or $restoredIdentity.sha256 -cne $previous[$name].sha256) {
							throw "Restored '$name' does not match the previous hash."
						}
					}
					& $capabilityScript -WorktreeCliExecutable $canonical.WorktreeCli -AgentHarnessExecutable $canonical.AgentHarness | Out-Null
				}
				if ($null -ne $previousStamp) {
					[IO.File]::WriteAllBytes($stampPath, $previousStamp)
					$restoredStamp = [IO.File]::ReadAllBytes($stampPath)
					if ([Convert]::ToBase64String($restoredStamp) -cne [Convert]::ToBase64String($previousStamp)) { throw 'Restored source stamp does not match the previous content.' }
				}
				elseif (Test-Path -LiteralPath $stampPath) {
					Remove-Item -LiteralPath $stampPath -Force -Confirm:$false
				}
				$result.rollback = 'verified'
				Complete-Promotion 2 'blocked' 'promotion.rolled-back' "Promotion failed and the previous canonical pair was restored and re-verified. Failure: $failure"
			}
			catch {
				$result.rollback = 'failed'
				$rollbackFailure = $_.Exception.Message
				$asides = @(foreach ($name in @('WorktreeCli', 'AgentHarness')) { foreach ($path in @($backup[$name], $failedAside[$name])) { if (Test-Path -LiteralPath $path) { $path } } })
				$asideText = if ($asides.Count -ne 0) { "asides retained at '$($asides -join "', '")'" } else { 'no aside remains' }
				Complete-Promotion 1 'error' 'promotion.rollback-failed' "Promotion failed AND rollback could not restore the complete previous state (canonical pair or stamp may be partial; $asideText). Promotion failure: $failure. Rollback failure: $rollbackFailure" 'authority-required' $true
			}
		}

		$receiptValue = [ordered]@{
			schemaVersion = 'broken-engine-agenttools-promotion/v2'
			promotedAt = [DateTime]::UtcNow.ToString('O')
			primaryRoot = $primaryRoot
			landedCommit = $LandedCommit
			previous = $previous
			candidate = [ordered]@{
				WorktreeCli = [ordered]@{ path = $candidates.WorktreeCli.path; sha256 = $candidates.WorktreeCli.sha256 }
				AgentHarness = [ordered]@{ path = $candidates.AgentHarness.path; sha256 = $candidates.AgentHarness.sha256 }
			}
			promoted = [ordered]@{
				WorktreeCli = Get-ExecutableIdentity $canonical.WorktreeCli
				AgentHarness = Get-ExecutableIdentity $canonical.AgentHarness
			}
			backup = $(if ($firstRollout) { $null } else { $backup })
			capabilityCheck = 'pass'
		}
		$result.promoted = $true
		try {
			New-Item -ItemType Directory -Force $receiptDirectory | Out-Null
			$receiptPath = Join-Path $receiptDirectory "promotion-$([DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ'))-$($LandedCommit.Substring(0, 8)).json"
			[IO.File]::WriteAllText($receiptPath, ($receiptValue | ConvertTo-Json -Depth 100), [Text.UTF8Encoding]::new($false))
			$result.receipt = [ordered]@{
				path = $receiptPath
				sha256 = (Get-FileHash -LiteralPath $receiptPath -Algorithm SHA256).Hash.ToLowerInvariant()
				bytes = (Get-Item -LiteralPath $receiptPath -Force).Length
			}
		}
		catch {
			# The pair is promoted, verified, and stamped; only the receipt is outstanding.
			Complete-Promotion 2 'blocked' 'promotion.receipt-failed' "The candidate pair was promoted, re-verified, and stamped, but the promotion receipt could not be written: $($_.Exception.Message)"
		}
		Complete-Promotion 0 'pass' 'ok' 'AgentTools candidate pair was promoted to canonical primary output and re-verified.'
	}

	try {
		Invoke-WorktreeCliExclusiveOperation -RepositoryRoot $primaryRoot -Label 'AgentTools promotion' -CooperatingSessionOwner $CooperatingSessionOwner -WaitSeconds $WaitSeconds -Action $promotionAction 6> $null
	}
	catch {
		$ledgerFailure = $_.Exception.Message -match '^WorktreeCli session ledger (is unreadable or malformed|failed validation|contains an invalid)'
		if ($_.Exception.Message -match 'Timed out') {
			Complete-Promotion 2 'blocked' 'promotion.shared-quiescence' "Canonical AgentTools remains in use by an in-flight operation claim owner: $($_.Exception.Message)" 'shared-quiescence' $false 500
		}
		if ($ledgerFailure -or $_.Exception.Message -match 'not initialized|ledger mutex') {
			Complete-Promotion 2 'blocked' 'promotion.coordination-unverifiable' "Canonical AgentTools coordination state cannot be verified: $($_.Exception.Message)" 'authority-required' $true
		}
		throw
	}
}
catch {
	Complete-Promotion 1 'error' 'promotion.failed' $_.Exception.Message
}
