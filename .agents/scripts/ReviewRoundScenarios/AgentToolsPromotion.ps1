# AgentTools promotion ordering: reverse-arrival superseded-input guard, covering verified receipt closure,
# malformed receipt rejection, non-AgentTools and Markdown-only follow-up commits, and unlanded-commit rejection.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')

$promotionScript = Join-Path $script:Wt '.agents/skills/finalize-changes/scripts/Invoke-AgentToolsPromotion.ps1'
$env:LOCALAPPDATA = Join-Path $script:ScratchRoot 'localappdata'
New-Item -ItemType Directory -Force $env:LOCALAPPDATA | Out-Null

function Invoke-Git([string] $Repo, [string[]] $Arguments) {
	$out = & git -C $Repo @Arguments 2>&1
	if ($LASTEXITCODE -ne 0) {
		throw "git -C '$Repo' $($Arguments -join ' ') failed (exit $LASTEXITCODE): $(($out | ForEach-Object { "$_" }) -join "`n")"
	}
	return $out
}

function Invoke-Promotion([string] $PrimaryRoot, [string] $WtCandidate, [string] $AhCandidate, [string] $LandedCommit) {
	$out = & pwsh -NoProfile -NonInteractive -File $promotionScript `
		-PrimaryRoot $PrimaryRoot `
		-WorktreeCliCandidate $WtCandidate `
		-AgentHarnessCandidate $AhCandidate `
		-LandedCommit $LandedCommit 2>&1
	$code = $LASTEXITCODE
	$text = (($out | ForEach-Object { "$_" }) -join "`n").Trim()
	$json = $null
	try { $json = $text | ConvertFrom-Json } catch { }
	return [pscustomobject] @{ Code = $code; Text = $text; Json = $json }
}

function Get-Sha([string] $Path) {
	return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

'# AgentTools promotion superseded-input guard'

$repo = New-Case 'agenttools-promotion' @{
	'.agents/scripts/Invoke-AgentToolsCapabilitiesCheck.ps1' = "param([string] `$WorktreeCliExecutable, [string] `$AgentHarnessExecutable)`nexit 0`n"
	'Tools/WorktreeCli/main.cpp' = "int main() { return 0; }`n"
	'Tools/WorktreeCli/AGENTS.md' = "# WorktreeCli`n"
	'Engine/Source/stub.cpp' = "int Stub() { return 0; }`n"
}
Write-Text "$repo/.gitignore" "Temp/`nProjects/Coretide/`nTools/*/Platforms/VisualStudio2026/Output/`n"
[void](Invoke-Git $repo @('add', '.gitignore'))
[void](Invoke-Git $repo @('commit', '-q', '-m', 'ignore tool outputs'))

$wtCanonical = Join-Path $repo 'Tools/WorktreeCli/Platforms/VisualStudio2026/Output/WorktreeCli.exe'
$ahCanonical = Join-Path $repo 'Tools/AgentHarness/Platforms/VisualStudio2026/Output/AgentHarness.exe'
$stampPath = Join-Path $repo 'Tools/WorktreeCli/Platforms/VisualStudio2026/Output/AgentToolsSourceStamp.txt'
New-Item -ItemType Directory -Force (Split-Path $wtCanonical) | Out-Null
New-Item -ItemType Directory -Force (Split-Path $ahCanonical) | Out-Null

$candidatesDir = Join-Path $script:ScratchRoot 'candidates'
New-Item -ItemType Directory -Force $candidatesDir | Out-Null
$wtCandA = Join-Path $candidatesDir 'WorktreeCli-A.exe'
$ahCandA = Join-Path $candidatesDir 'AgentHarness-A.exe'
$wtCandB = Join-Path $candidatesDir 'WorktreeCli-B.exe'
$ahCandB = Join-Path $candidatesDir 'AgentHarness-B.exe'
Write-Text $wtCandA 'worktreecli-candidate-A'
Write-Text $ahCandA 'agentharness-candidate-A'
Write-Text $wtCandB 'worktreecli-candidate-B'
Write-Text $ahCandB 'agentharness-candidate-B'

# Seed an initial canonical pair and stamp before A and B land.
$baseCommit = ("$(Invoke-Git $repo @('rev-parse', 'HEAD'))").Trim()
Write-Text $wtCanonical 'worktreecli-initial'
Write-Text $ahCanonical 'agentharness-initial'
Write-Text $stampPath ($baseCommit + "`n")
$initialWtSha = Get-Sha $wtCanonical
$initialAhSha = Get-Sha $ahCanonical
$initialStamp = [IO.File]::ReadAllText($stampPath)

# Create an unlanded commit on a side branch to verify promotion.not-landed.
[void](Invoke-Git $repo @('switch', '-q', '-c', 'unlanded'))
Write-Text "$repo/Tools/WorktreeCli/main.cpp" "int main() { return 99; }`n"
[void](Invoke-Git $repo @('add', '-A'))
[void](Invoke-Git $repo @('commit', '-q', '-m', 'unlanded tool change'))
$unlandedCommit = ("$(Invoke-Git $repo @('rev-parse', 'HEAD'))").Trim()
[void](Invoke-Git $repo @('switch', '-q', 'main'))

# Commit A and newer commit B both change a non-Markdown AgentTools trigger path on primary.
Write-Text "$repo/Tools/WorktreeCli/main.cpp" "int main() { return 1; }`n"
[void](Invoke-Git $repo @('add', '-A'))
[void](Invoke-Git $repo @('commit', '-q', '-m', 'commit A tool change'))
$commitA = ("$(Invoke-Git $repo @('rev-parse', 'HEAD'))").Trim()

Write-Text "$repo/Tools/WorktreeCli/main.cpp" "int main() { return 2; }`n"
[void](Invoke-Git $repo @('add', '-A'))
[void](Invoke-Git $repo @('commit', '-q', '-m', 'commit B tool change'))
$commitB = ("$(Invoke-Git $repo @('rev-parse', 'HEAD'))").Trim()

'## Unlanded commit is rejected with promotion.not-landed'
$rUnlanded = Invoke-Promotion $repo $wtCandA $ahCandA $unlandedCommit
Assert ($rUnlanded.Code -eq 2 -and $null -ne $rUnlanded.Json -and $rUnlanded.Json.status -ceq 'blocked' -and $rUnlanded.Json.code -ceq 'promotion.not-landed' -and $rUnlanded.Json.promoted -eq $false) 'unlanded commit exits 2 with promotion.not-landed'
Assert ((Get-Sha $wtCanonical) -ceq $initialWtSha -and (Get-Sha $ahCanonical) -ceq $initialAhSha -and ([IO.File]::ReadAllText($stampPath) -ceq $initialStamp)) 'unlanded rejection leaves canonical pair and stamp untouched'

'## (a) Before B promotes, superseded commit A blocks without touching canonical outputs'
# Seed a malformed receipt using one-element arrays for schemaVersion and capabilityCheck to verify strict string checks.
$receiptDir = Join-Path $env:LOCALAPPDATA 'BrokenEngine\AgentToolsPromotions'
New-Item -ItemType Directory -Force $receiptDir | Out-Null
$malformedReceiptPath = Join-Path $receiptDir 'promotion-20990101T000000000Z-malformed.json'
$malformedReceipt = [ordered]@{
	schemaVersion = @('broken-engine-agenttools-promotion/v2')
	primaryRoot = $repo
	landedCommit = $commitB
	promoted = [ordered]@{
		WorktreeCli = [ordered]@{ sha256 = $initialWtSha }
		AgentHarness = [ordered]@{ sha256 = $initialAhSha }
	}
	capabilityCheck = @('pass')
}
Write-Text $malformedReceiptPath ($malformedReceipt | ConvertTo-Json -Depth 10)

$rSupersededBefore = Invoke-Promotion $repo $wtCandA $ahCandA $commitA
Assert ($rSupersededBefore.Code -eq 2 -and $null -ne $rSupersededBefore.Json -and $rSupersededBefore.Json.status -ceq 'blocked' -and $rSupersededBefore.Json.code -ceq 'promotion.superseded' -and $rSupersededBefore.Json.promoted -eq $false) 'superseded commit A blocks before B promotes (ignoring malformed array receipt)'
Assert ((Get-Sha $wtCanonical) -ceq $initialWtSha -and (Get-Sha $ahCanonical) -ceq $initialAhSha -and ([IO.File]::ReadAllText($stampPath) -ceq $initialStamp)) 'superseded block leaves canonical pair and stamp untouched'
Remove-Item -LiteralPath $malformedReceiptPath -Force

'## (c) Non-AgentTools commit C and Markdown-only tool edit after B do not block B promotion'
Write-Text "$repo/Engine/Source/stub.cpp" "int Stub() { return 1; }`n"
[void](Invoke-Git $repo @('add', '-A'))
[void](Invoke-Git $repo @('commit', '-q', '-m', 'commit C non-AgentTools change'))
$commitC = ("$(Invoke-Git $repo @('rev-parse', 'HEAD'))").Trim()

Write-Text "$repo/Tools/WorktreeCli/AGENTS.md" "# WorktreeCli`n`nUpdated docs.`n"
[void](Invoke-Git $repo @('add', '-A'))
[void](Invoke-Git $repo @('commit', '-q', '-m', 'commit D Markdown-only under Tools/WorktreeCli'))
$commitD = ("$(Invoke-Git $repo @('rev-parse', 'HEAD'))").Trim()
$changedAfterB = @(Invoke-Git $repo @('diff', '--name-only', $commitB, 'HEAD'))
Assert ($commitD -cne $commitC -and ($changedAfterB -ccontains 'Tools/WorktreeCli/AGENTS.md')) 'Markdown-only edit under Tools/WorktreeCli is committed on HEAD after B'

$rPromoteB = Invoke-Promotion $repo $wtCandB $ahCandB $commitB
$bWtSha = Get-Sha $wtCandB
$bAhSha = Get-Sha $ahCandB
Assert ($rPromoteB.Code -eq 0 -and $null -ne $rPromoteB.Json -and $rPromoteB.Json.status -ceq 'pass' -and $rPromoteB.Json.code -ceq 'ok' -and $rPromoteB.Json.promoted -eq $true -and $null -ne $rPromoteB.Json.receipt -and (Test-Path -LiteralPath $rPromoteB.Json.receipt.path -PathType Leaf)) 'commit B promotes cleanly past non-AgentTools and Markdown-only commits'
Assert ((Get-Sha $wtCanonical) -ceq $bWtSha -and (Get-Sha $ahCanonical) -ceq $bAhSha -and ([IO.File]::ReadAllText($stampPath) -ceq ($commitB + "`n"))) 'commit B promotion updates canonical pair and stamp'

'## (b) After B promotes, superseded commit A closes on B verified receipt without touching canonical outputs'
$rSupersededAfter = Invoke-Promotion $repo $wtCandA $ahCandA $commitA
Assert ($rSupersededAfter.Code -eq 0 -and $null -ne $rSupersededAfter.Json -and $rSupersededAfter.Json.status -ceq 'pass' -and $rSupersededAfter.Json.code -ceq 'ok' -and $rSupersededAfter.Json.promoted -eq $true -and $null -ne $rSupersededAfter.Json.receipt -and $rSupersededAfter.Json.receipt.path -ceq $rPromoteB.Json.receipt.path) 'superseded commit A closes exit 0 citing B verified receipt'
Assert ((Get-Sha $wtCanonical) -ceq $bWtSha -and (Get-Sha $ahCanonical) -ceq $bAhSha -and ([IO.File]::ReadAllText($stampPath) -ceq ($commitB + "`n"))) 'superseded receipt closure leaves B canonical pair and stamp untouched'

'## Tampered canonical binary invalidates covering receipt match'
Write-Text $wtCanonical 'worktreecli-tampered'
$tamperedSha = Get-Sha $wtCanonical
$rTampered = Invoke-Promotion $repo $wtCandA $ahCandA $commitA
Assert ($rTampered.Code -eq 2 -and $null -ne $rTampered.Json -and $rTampered.Json.status -ceq 'blocked' -and $rTampered.Json.code -ceq 'promotion.superseded' -and $rTampered.Json.promoted -eq $false) 'mismatched installed binary rejects covering receipt and blocks with promotion.superseded'
Assert ((Get-Sha $wtCanonical) -ceq $tamperedSha -and (Get-Sha $ahCanonical) -ceq $bAhSha -and ([IO.File]::ReadAllText($stampPath) -ceq ($commitB + "`n"))) 'rejected receipt mismatch leaves canonical pair and stamp untouched'
