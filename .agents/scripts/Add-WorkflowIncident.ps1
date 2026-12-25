# Records one per-entry JSON file under Documents/Investigations/ChangeWorkflow/WorkflowIncidents/<hash16>.json
# (or Projects/<Name>/Documents/Investigations/ChangeWorkflow/WorkflowIncidents/<hash16>.json when -Owner targets a
# nested private project repo under Projects/<Name>), whose key rules live in
# Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md. -Owner, -Symptom, -Date,
# -SessionBranch, and -Evidence are formatted as single-line strings (-Owner and -SessionBranch are trimmed of
# whitespace and surrounding backticks, and every field has whitespace runs collapsed to one space and trimmed); any
# empty or whitespace-only formatted field throws and exits 1. Entries match on the static-checks `workflow-incidents`
# normalization (owner and branch trimmed of whitespace and backticks, symptom whitespace-collapsed, all lowercased) and
# map deterministically to the first 16 lowercase hex chars of SHA-256("$ownerKey\0$symptomKey\0$branchKey") + ".json".
# First match wins: an existing entry with the same owner, symptom, and branch gets `; <evidence>` appended to its
# evidence field (`updated`); entries with the same owner and symptom on other branches produce a new file reusing the
# first ordinally sorted match's stored symptom text (`added`); with no such entry, -NewSymptom writes a new file
# (`added`); otherwise nothing is written (`unmatched`). Files are written UTF-8 without BOM with LF endings and a
# single trailing newline. Stdout is one compact JSON object: `action`, `path` (omitted on `unmatched`), `entryCount`
# (the key's entries after the run, 0 for `unmatched`), `symptoms` (`unmatched` only: distinct owner symptoms sorted
# ordinally), and `entries` (only when `entryCount` is 3 or more: `{ path, owner, symptom, date, sessionBranch,
# evidence }` sorted ordinally by `(date, sessionBranch, path)`). Exit 0 on every outcome, 1 on an error.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $Owner,
	[Parameter(Mandatory)][string] $Symptom,
	[Parameter(Mandatory)][string] $Date,
	[Parameter(Mandatory)][string] $SessionBranch,
	[Parameter(Mandatory)][string] $Evidence,
	[switch] $NewSymptom,
	[string] $RepositoryRoot
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1')

$script:IncidentsRelDir = 'Documents/Investigations/ChangeWorkflow/WorkflowIncidents/'
$script:RequiredFields = @('owner', 'symptom', 'date', 'sessionBranch', 'evidence')
$script:StrictUtf8 = [Text.UTF8Encoding]::new($false, $true)

function Format-IncidentText([string] $Value) {
	return ($Value -replace '\s+', ' ').Trim()
}

function Format-IncidentIdentifier([string] $Value) {
	return (($Value.Trim().Trim('`').Trim()) -replace '\s+', ' ').Trim()
}

# The same three key lines as Invoke-StaticChecks.ps1's workflow-incidents row.
function Get-OwnerKey([string] $Value) { return $Value.Trim().Trim('`').Trim().ToLowerInvariant() }
function Get-SymptomKey([string] $Value) { return ($Value.Trim() -replace '\s+', ' ').ToLowerInvariant() }
function Get-BranchKey([string] $Value) { return $Value.Trim().Trim('`').Trim().ToLowerInvariant() }

function Get-IncidentFileName([string] $OwnerKey, [string] $SymptomKey, [string] $BranchKey) {
	$bytes = $script:StrictUtf8.GetBytes("$OwnerKey`0$SymptomKey`0$BranchKey")
	return [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($bytes)).ToLowerInvariant().Substring(0, 16) + '.json'
}

function Sort-IncidentEntries([Collections.Generic.List[object]] $Entries) {
	$Entries.Sort([Comparison[object]] {
		param($left, $right)
		$cmp = [StringComparer]::Ordinal.Compare($left.Date, $right.Date)
		if ($cmp -ne 0) { return $cmp }
		$cmp = [StringComparer]::Ordinal.Compare($left.SessionBranch, $right.SessionBranch)
		if ($cmp -ne 0) { return $cmp }
		return [StringComparer]::Ordinal.Compare($left.Path, $right.Path)
	})
}

function Write-IncidentEntryFile([string] $FullPath, [string] $OwnerValue, [string] $SymptomValue, [string] $DateValue, [string] $BranchValue, [string] $EvidenceValue) {
	$payload = [ordered]@{
		owner = $OwnerValue
		symptom = $SymptomValue
		date = $DateValue
		sessionBranch = $BranchValue
		evidence = $EvidenceValue
	}
	$json = ($payload | ConvertTo-Json -Depth 2).Replace("`r`n", "`n").Replace("`r", "`n").TrimEnd("`n") + "`n"
	[IO.File]::WriteAllText($FullPath, $json, $script:StrictUtf8)
}

try {
	if ([string]::IsNullOrWhiteSpace($RepositoryRoot)) {
		$topLevel = @(& git rev-parse --show-toplevel 2>$null)
		if ($LASTEXITCODE -ne 0 -or $topLevel.Count -eq 0 -or [string]::IsNullOrWhiteSpace([string] $topLevel[0])) {
			throw 'The current directory is not inside a Git repository and no -RepositoryRoot was supplied.'
		}
		$RepositoryRoot = ([string] $topLevel[0]).Trim()
	}

	$ownerValue = Format-IncidentIdentifier $Owner
	$symptomValue = Format-IncidentText $Symptom
	$dateValue = Format-IncidentText $Date
	$branchValue = Format-IncidentIdentifier $SessionBranch
	$evidenceValue = Format-IncidentText $Evidence
	foreach ($pair in @(
		@{ Name = 'Owner'; Value = $ownerValue }
		@{ Name = 'Symptom'; Value = $symptomValue }
		@{ Name = 'Date'; Value = $dateValue }
		@{ Name = 'SessionBranch'; Value = $branchValue }
		@{ Name = 'Evidence'; Value = $evidenceValue }
	)) {
		if ([string]::IsNullOrEmpty($pair.Value)) {
			throw "Parameter -$($pair.Name) must be non-empty after formatting."
		}
	}

	$ownerKey = Get-OwnerKey $ownerValue
	$symptomKey = Get-SymptomKey $symptomValue
	$branchKey = Get-BranchKey $branchValue

	$repoRoot = [IO.Path]::GetFullPath($RepositoryRoot)
	$normalizedOwner = ($ownerValue -replace '\\', '/') -replace '^(?:\./)+', ''
	$storeRelDir = $script:IncidentsRelDir
	foreach ($repo in @(Get-AgentPrivateProjectRepositories $repoRoot)) {
		if ($normalizedOwner.StartsWith($repo.Prefix, [StringComparison]::OrdinalIgnoreCase) -or
			$normalizedOwner -ieq $repo.Prefix.TrimEnd('/')) {
			$storeRelDir = "$($repo.Prefix)$($script:IncidentsRelDir)"
			break
		}
	}
	$incidentsDir = Join-Path $repoRoot ($storeRelDir.TrimEnd('/') -replace '/', [IO.Path]::DirectorySeparatorChar)
	$entries = [Collections.Generic.List[object]]::new()

	if ([IO.Directory]::Exists($incidentsDir)) {
		foreach ($filePath in [IO.Directory]::GetFiles($incidentsDir, '*.json', [IO.SearchOption]::TopDirectoryOnly)) {
			$leaf = [IO.Path]::GetFileName($filePath)
			$relPath = "$storeRelDir$leaf"
			$parsed = $null
			try {
				$raw = [IO.File]::ReadAllText($filePath, $script:StrictUtf8)
				if ([string]::IsNullOrWhiteSpace($raw)) { throw 'empty file' }
				$parsed = ConvertFrom-Json -InputObject $raw -ErrorAction Stop
			}
			catch {
				throw "Malformed incident JSON in '$relPath': $($_.Exception.Message)"
			}
			if ($null -eq $parsed -or $parsed -isnot [System.Management.Automation.PSCustomObject]) {
				throw "Malformed incident JSON in '$relPath': root value must be a JSON object."
			}
			$props = [Collections.Generic.Dictionary[string, object]]::new([StringComparer]::Ordinal)
			foreach ($prop in $parsed.PSObject.Properties) { $props[$prop.Name] = $prop.Value }
			foreach ($field in $script:RequiredFields) {
				if (-not $props.ContainsKey($field) -or $props[$field] -isnot [string] -or
					[string]::IsNullOrWhiteSpace($props[$field]) -or
					$props[$field].IndexOfAny([char[]]@("`r", "`n")) -ge 0) {
					throw "Incident file '$relPath' is missing or has an invalid required field '$field'."
				}
			}
			$entryOwnerKey = Get-OwnerKey ([string] $props['owner'])
			$entrySymptomKey = Get-SymptomKey ([string] $props['symptom'])
			$entryBranchKey = Get-BranchKey ([string] $props['sessionBranch'])
			if ([string]::IsNullOrEmpty($entryOwnerKey) -or [string]::IsNullOrEmpty($entrySymptomKey) -or [string]::IsNullOrEmpty($entryBranchKey)) {
				throw "Incident file '$relPath' has an empty normalized key."
			}
			$entries.Add([pscustomobject]@{
				Path = $relPath
				FullPath = $filePath
				Owner = [string] $props['owner']
				Symptom = [string] $props['symptom']
				Date = [string] $props['date']
				SessionBranch = [string] $props['sessionBranch']
				Evidence = [string] $props['evidence']
				OwnerKey = $entryOwnerKey
				SymptomKey = $entrySymptomKey
				BranchKey = $entryBranchKey
			})
		}
	}

	Sort-IncidentEntries $entries

	$keyEntries = [Collections.Generic.List[object]]::new()
	foreach ($entry in $entries) {
		if ($entry.OwnerKey -ceq $ownerKey -and $entry.SymptomKey -ceq $symptomKey) {
			$keyEntries.Add($entry)
		}
	}
	$sameEntry = $null
	foreach ($entry in $keyEntries) {
		if ($entry.BranchKey -ceq $branchKey) {
			$sameEntry = $entry
			break
		}
	}

	$result = [ordered]@{}
	if ($null -ne $sameEntry) {
		$sameEntry.Evidence = "$($sameEntry.Evidence); $evidenceValue"
		Write-IncidentEntryFile $sameEntry.FullPath $sameEntry.Owner $sameEntry.Symptom $sameEntry.Date $sameEntry.SessionBranch $sameEntry.Evidence
		$result.action = 'updated'
		$result.path = $sameEntry.Path
		$result.entryCount = $keyEntries.Count
	}
	elseif ($keyEntries.Count -gt 0 -or $NewSymptom) {
		$writtenSymptom = if ($keyEntries.Count -gt 0) { $keyEntries[0].Symptom } else { $symptomValue }
		$leaf = Get-IncidentFileName $ownerKey $symptomKey $branchKey
		$relPath = "$storeRelDir$leaf"
		$fullPath = Join-Path $incidentsDir $leaf
		[void] [IO.Directory]::CreateDirectory($incidentsDir)
		Write-IncidentEntryFile $fullPath $ownerValue $writtenSymptom $dateValue $branchValue $evidenceValue
		$keyEntries.Add([pscustomobject]@{
			Path = $relPath
			FullPath = $fullPath
			Owner = $ownerValue
			Symptom = $writtenSymptom
			Date = $dateValue
			SessionBranch = $branchValue
			Evidence = $evidenceValue
			OwnerKey = $ownerKey
			SymptomKey = $symptomKey
			BranchKey = $branchKey
		})
		Sort-IncidentEntries $keyEntries
		$result.action = 'added'
		$result.path = $relPath
		$result.entryCount = $keyEntries.Count
	}
	else {
		$seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		$symptoms = [Collections.Generic.List[string]]::new()
		foreach ($entry in $entries) {
			if ($entry.OwnerKey -ceq $ownerKey -and $seen.Add($entry.SymptomKey)) {
				$symptoms.Add($entry.Symptom)
			}
		}
		[string[]] $sortedSymptoms = $symptoms.ToArray()
		[Array]::Sort($sortedSymptoms, [StringComparer]::Ordinal)
		$result.action = 'unmatched'
		$result.entryCount = 0
		$result.symptoms = $sortedSymptoms
	}

	if ($result.action -cne 'unmatched' -and $keyEntries.Count -ge 3) {
		$entryObjects = [Collections.Generic.List[object]]::new()
		foreach ($entry in $keyEntries) {
			$entryObjects.Add([ordered]@{
				path = $entry.Path
				owner = $entry.Owner
				symptom = $entry.Symptom
				date = $entry.Date
				sessionBranch = $entry.SessionBranch
				evidence = $entry.Evidence
			})
		}
		$result.entries = [object[]] $entryObjects.ToArray()
	}

	[Console]::Out.Write(($result | ConvertTo-Json -Depth 4 -Compress))
	exit 0
}
catch {
	[Console]::Error.WriteLine("Add-WorkflowIncident: $($_.Exception.Message)")
	exit 1
}
