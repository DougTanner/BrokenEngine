# Regression test for .agents/skills/update-claude-docs/scripts/Get-AffectedAgentsDocs.ps1.
# Verifies broken-engine-affected-agents-docs/v2 default chains-only output,
# -IncludeBudgets hub-candidate and token-budget output, default-mode byte-cap
# omission and batch recovery, and unknown-parameter / outside-repo rejections.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:DiscoveryPath = Join-Path $PSScriptRoot 'Get-AffectedAgentsDocs.ps1'

function Assert-True([bool] $Condition, [string] $Message) {
	if (-not $Condition) {
		throw "Assertion failed: $Message"
	}
}

function Assert-Equal($Actual, $Expected, [string] $Message) {
	if ($Actual -cne $Expected) {
		throw "Assertion failed: $Message (expected '$Expected', got '$Actual')"
	}
}

function Assert-ArrayEqual([string[]] $Actual, [string[]] $Expected, [string] $Message) {
	$actualList = @($Actual)
	$expectedList = @($Expected)
	if ($actualList.Count -ne $expectedList.Count) {
		throw "Assertion failed: $Message (expected count $($expectedList.Count), got $($actualList.Count): [$($actualList -join ', ')])"
	}
	for ($i = 0; $i -lt $expectedList.Count; $i++) {
		if ($actualList[$i] -cne $expectedList[$i]) {
			throw "Assertion failed: $Message at index $i (expected '$($expectedList[$i])', got '$($actualList[$i])')"
		}
	}
}

function Invoke-Discovery([string[]] $Arguments) {
	$raw = & pwsh -NoProfile -NonInteractive -File $script:DiscoveryPath @Arguments
	$exitCode = $LASTEXITCODE
	$doc = ($raw -join "`n") | ConvertFrom-Json -Depth 8
	return [pscustomobject]@{
		ExitCode = $exitCode
		Doc = $doc
	}
}

$hubPath = 'Engine/Source/Graphics/AGENTS.md'
$waterPath = 'Engine/Data/Shaders/Water/AGENTS.md'
$knownHubChild = 'Engine/Source/Graphics/Managers/AGENTS.md'
$expectedHubChain = @('AGENTS.md', 'Engine/Source/AGENTS.md', 'Engine/Source/Graphics/AGENTS.md')
$expectedWaterChain = @('AGENTS.md', 'Engine/Data/AGENTS.md', 'Engine/Data/Shaders/AGENTS.md', 'Engine/Data/Shaders/Water/AGENTS.md')

# (1) Default chains-only mode: v2 schema, governing chains, no sizes/budgets/hubCandidates.
$defaultRun = Invoke-Discovery @($hubPath, $waterPath)
Assert-Equal $defaultRun.ExitCode 0 'default: exit code'
$doc = $defaultRun.Doc
Assert-Equal $doc.schemaVersion 'broken-engine-affected-agents-docs/v2' 'default: schemaVersion'
Assert-Equal $doc.status 'pass' 'default: status'
Assert-Equal $doc.code 'ok' 'default: code'
Assert-True (-not ($doc.PSObject.Properties.Name -ccontains 'sizes')) 'default: sizes omitted from top-level envelope'
Assert-Equal $doc.chains.totalCount 2 'default: chains.totalCount'
Assert-Equal $doc.chains.omittedCount 0 'default: chains.omittedCount'
$defaultItems = @($doc.chains.items)
Assert-Equal $defaultItems.Count 2 'default: chains.items.Count'

Assert-Equal $defaultItems[0].changedPath $hubPath 'default: item 0 changedPath'
Assert-Equal $defaultItems[0].governing $hubPath 'default: item 0 governing'
Assert-ArrayEqual @($defaultItems[0].documents) $expectedHubChain 'default: item 0 documents'
Assert-Equal $defaultItems[1].changedPath $waterPath 'default: item 1 changedPath'
Assert-Equal $defaultItems[1].governing $waterPath 'default: item 1 governing'
Assert-ArrayEqual @($defaultItems[1].documents) $expectedWaterChain 'default: item 1 documents'

foreach ($item in $defaultItems) {
	$keys = @($item.PSObject.Properties.Name)
	Assert-True (-not ($keys -ccontains 'hubCandidates')) "default: $($item.changedPath) omits hubCandidates"
	Assert-True (-not ($keys -ccontains 'totalTokens')) "default: $($item.changedPath) omits totalTokens"
	Assert-True (-not ($keys -ccontains 'verdict')) "default: $($item.changedPath) omits verdict"
}

# (2) -IncludeBudgets mode: preserves chains plus hubCandidates, sizes, totalTokens, and verdict.
$budgetRun = Invoke-Discovery @('-IncludeBudgets', $hubPath, $waterPath)
Assert-Equal $budgetRun.ExitCode 0 'budgets: exit code'
$budgetDoc = $budgetRun.Doc
Assert-Equal $budgetDoc.schemaVersion 'broken-engine-affected-agents-docs/v2' 'budgets: schemaVersion'
Assert-Equal $budgetDoc.status 'pass' 'budgets: status'
Assert-Equal $budgetDoc.code 'ok' 'budgets: code'
Assert-True ($budgetDoc.PSObject.Properties.Name -ccontains 'sizes') 'budgets: sizes present'
Assert-Equal $budgetDoc.chains.totalCount 2 'budgets: chains.totalCount'
Assert-Equal $budgetDoc.chains.omittedCount 0 'budgets: chains.omittedCount'
$budgetItems = @($budgetDoc.chains.items)
Assert-Equal $budgetItems.Count 2 'budgets: chains.items.Count'

Assert-Equal $budgetItems[0].changedPath $hubPath 'budgets: item 0 changedPath'
Assert-Equal $budgetItems[0].governing $hubPath 'budgets: item 0 governing'
Assert-ArrayEqual @($budgetItems[0].documents) $expectedHubChain 'budgets: item 0 documents'
Assert-True (@($budgetItems[0].hubCandidates) -ccontains $knownHubChild) "budgets: hubCandidates contains $knownHubChild"
Assert-Equal $budgetItems[1].changedPath $waterPath 'budgets: item 1 changedPath'
Assert-Equal $budgetItems[1].governing $waterPath 'budgets: item 1 governing'
Assert-ArrayEqual @($budgetItems[1].documents) $expectedWaterChain 'budgets: item 1 documents'

$expectedUniqueDocs = @($expectedHubChain + $expectedWaterChain | Select-Object -Unique | Sort-Object)
Assert-Equal $budgetDoc.sizes.totalCount $expectedUniqueDocs.Count 'budgets: sizes.totalCount'
Assert-Equal $budgetDoc.sizes.omittedCount 0 'budgets: sizes.omittedCount'
$sizeItems = @($budgetDoc.sizes.items)
Assert-Equal $sizeItems.Count $expectedUniqueDocs.Count 'budgets: sizes.items.Count'

$tokensByDoc = @{}
foreach ($sizeRow in $sizeItems) {
	Assert-True ([int64] $sizeRow.tokens -gt 0) "budgets: $($sizeRow.path) tokens > 0"
	Assert-True ([int64] $sizeRow.budget -gt 0) "budgets: $($sizeRow.path) budget > 0"
	Assert-True (@('root', 'override', 'formula') -ccontains $sizeRow.budgetRule) "budgets: $($sizeRow.path) valid budgetRule"
	Assert-True (@('ok', 'over-target') -ccontains $sizeRow.verdict) "budgets: $($sizeRow.path) valid verdict"
	$tokensByDoc[$sizeRow.path] = [int64] $sizeRow.tokens
}
Assert-ArrayEqual (@($tokensByDoc.Keys | Sort-Object)) $expectedUniqueDocs 'budgets: sizes covers every chain document'

foreach ($item in $budgetItems) {
	$expectedTotal = [int64] 0
	foreach ($docPath in @($item.documents)) {
		$expectedTotal += $tokensByDoc[$docPath]
	}
	Assert-Equal ([int64] $item.totalTokens) $expectedTotal "budgets: $($item.changedPath) totalTokens equals sum of document tokens"
	Assert-True (@('ok', 'over-target', 'warning') -ccontains $item.verdict) "budgets: $($item.changedPath) valid chain verdict"
}

# (3) Default-mode byte-cap omission and recovery via smaller batches.
$manyPaths = @(1..40 | ForEach-Object { "Engine/Source/Graphics/Managers/SyntheticPath_$($_.ToString('000')).cpp" })
$cappedRun = Invoke-Discovery $manyPaths
Assert-Equal $cappedRun.ExitCode 0 'byte-cap: exit code'
$cappedDoc = $cappedRun.Doc
Assert-Equal $cappedDoc.status 'pass' 'byte-cap: status'
Assert-True (-not ($cappedDoc.PSObject.Properties.Name -ccontains 'sizes')) 'byte-cap: sizes omitted'
Assert-Equal $cappedDoc.chains.totalCount $manyPaths.Count 'byte-cap: totalCount'
Assert-True ([int] $cappedDoc.chains.omittedCount -gt 0) 'byte-cap: omittedCount > 0'
Assert-Equal (@($cappedDoc.chains.items).Count) ($cappedDoc.chains.totalCount - $cappedDoc.chains.omittedCount) 'byte-cap: items count matches totalCount - omittedCount'
Assert-Equal $cappedDoc.message 'Output cap reached; rerun with fewer paths for omitted entries.' 'byte-cap: recovery message'

$recovered = [Collections.Generic.List[string]]::new()
$batchSize = 10
for ($offset = 0; $offset -lt $manyPaths.Count; $offset += $batchSize) {
	$end = [Math]::Min($offset + $batchSize - 1, $manyPaths.Count - 1)
	$batch = @($manyPaths[$offset..$end])
	$batchRun = Invoke-Discovery $batch
	Assert-Equal $batchRun.ExitCode 0 "batch[$offset]: exit code"
	Assert-Equal $batchRun.Doc.chains.omittedCount 0 "batch[$offset]: omittedCount == 0"
	foreach ($item in @($batchRun.Doc.chains.items)) {
		$recovered.Add([string] $item.changedPath)
	}
}
Assert-ArrayEqual @($recovered) $manyPaths 'byte-cap: smaller batches recover every requested path'

# (4) Error rejections: unknown dash-prefixed parameters (including prefix typos) and outside-repository path.
$unknownRun = Invoke-Discovery @('-Paths', $hubPath)
Assert-Equal $unknownRun.ExitCode 1 'unknown-parameter: exit code'
Assert-Equal $unknownRun.Doc.schemaVersion 'broken-engine-affected-agents-docs/v2' 'unknown-parameter: schemaVersion'
Assert-Equal $unknownRun.Doc.status 'error' 'unknown-parameter: status'
Assert-Equal $unknownRun.Doc.code 'input.unknown-parameter' 'unknown-parameter: code'
Assert-True (-not ($unknownRun.Doc.PSObject.Properties.Name -ccontains 'sizes')) 'unknown-parameter: sizes omitted'

$prefixTypoRun = Invoke-Discovery @('-IncludeBudget', $hubPath)
Assert-Equal $prefixTypoRun.ExitCode 1 'prefix-typo: exit code'
Assert-Equal $prefixTypoRun.Doc.schemaVersion 'broken-engine-affected-agents-docs/v2' 'prefix-typo: schemaVersion'
Assert-Equal $prefixTypoRun.Doc.status 'error' 'prefix-typo: status'
Assert-Equal $prefixTypoRun.Doc.code 'input.unknown-parameter' 'prefix-typo: code'
Assert-True (-not ($prefixTypoRun.Doc.PSObject.Properties.Name -ccontains 'sizes')) 'prefix-typo: sizes omitted'

$outsideRun = Invoke-Discovery @('../outside-repo-sentinel.txt')
Assert-Equal $outsideRun.ExitCode 1 'outside-repo: exit code'
Assert-Equal $outsideRun.Doc.schemaVersion 'broken-engine-affected-agents-docs/v2' 'outside-repo: schemaVersion'
Assert-Equal $outsideRun.Doc.status 'error' 'outside-repo: status'
Assert-Equal $outsideRun.Doc.code 'input.path-outside-repository' 'outside-repo: code'
Assert-True (-not ($outsideRun.Doc.PSObject.Properties.Name -ccontains 'sizes')) 'outside-repo: sizes omitted'

Write-Host 'PASS: Test-GetAffectedAgentsDocs'
