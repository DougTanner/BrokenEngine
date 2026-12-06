# Records one row in Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md, whose header above `## Entries`
# owns the key rules, so the caller never reads the table rows. -Owner, -Symptom, -Date, -SessionBranch, and -Evidence
# are the row's cells: -Owner and -SessionBranch are first trimmed of spaces and backticks, then every cell has `|`
# replaced by `;` and whitespace runs (newlines included) collapsed to one space; the owner is written in one pair of
# backticks. Rows match on the static-checks `workflow-incidents` normalization (owner and branch trimmed of spaces and
# backticks, symptom whitespace-collapsed, all lowercased). First match wins: a row with the same owner, symptom, and
# branch gets `; <evidence>` appended to its Evidence cell (`updated`); rows with the same owner and symptom on other
# branches get a new last table row reusing their stored symptom text (`added`); with no such row, -NewSymptom adds a new
# last table row (`added`); otherwise nothing is written (`unmatched`). The ledger is written back UTF-8 without BOM with
# LF endings, changing only that one line. Stdout is one compact JSON object: `action`, `rowCount` (the key's rows after
# the run, 0 for `unmatched`), `symptoms` (`unmatched` only: the distinct symptom texts of the owner's rows), and `rows`
# (only when `rowCount` is 3 or more: the key's row lines in table order). Exit 0 on every outcome, 1 on an error.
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

function Format-IncidentCell([string] $Value) {
	return (($Value -replace '\|', ';') -replace '\s+', ' ').Trim()
}

function Split-IncidentRow([string] $Line) {
	$trimmed = $Line.Trim()
	if ($trimmed.Length -lt 2 -or -not $trimmed.StartsWith('|') -or -not $trimmed.EndsWith('|')) { return $null }
	$rawCells = $trimmed.Substring(1, $trimmed.Length - 2).Split('|')
	$cells = [string[]]::new($rawCells.Length)
	for ($c = 0; $c -lt $rawCells.Length; $c++) { $cells[$c] = $rawCells[$c].Trim() }
	return , $cells
}

# The same three key lines as Invoke-StaticChecks.ps1's workflow-incidents row.
function Get-OwnerKey([string] $Value) { return $Value.Trim().Trim('`').Trim().ToLowerInvariant() }
function Get-SymptomKey([string] $Value) { return ($Value.Trim() -replace '\s+', ' ').ToLowerInvariant() }
function Get-BranchKey([string] $Value) { return $Value.Trim().Trim('`').Trim().ToLowerInvariant() }

try {
	if ([string]::IsNullOrWhiteSpace($RepositoryRoot)) {
		$topLevel = @(& git rev-parse --show-toplevel 2>$null)
		if ($LASTEXITCODE -ne 0 -or $topLevel.Count -eq 0 -or [string]::IsNullOrWhiteSpace([string] $topLevel[0])) {
			throw 'The current directory is not inside a Git repository and no -RepositoryRoot was supplied.'
		}
		$RepositoryRoot = ([string] $topLevel[0]).Trim()
	}
	$path = Join-Path ([IO.Path]::GetFullPath($RepositoryRoot)) 'Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md'
	$encoding = [Text.UTF8Encoding]::new($false, $true)
	$lines = [Collections.Generic.List[string]]::new([IO.File]::ReadAllText($path, $encoding).Split("`n"))

	$ownerCell = Format-IncidentCell $Owner.Trim().Trim('`').Trim()
	$symptomCell = Format-IncidentCell $Symptom
	$dateCell = Format-IncidentCell $Date
	$branchCell = Format-IncidentCell $SessionBranch.Trim().Trim('`').Trim()
	$evidenceCell = Format-IncidentCell $Evidence
	$ownerKey = Get-OwnerKey $ownerCell
	$symptomKey = Get-SymptomKey $symptomCell
	$branchKey = Get-BranchKey $branchCell

	$entriesIndex = -1
	for ($i = 0; $i -lt $lines.Count; $i++) {
		if ($lines[$i] -cmatch '^## Entries$') { $entriesIndex = $i; break }
	}
	if ($entriesIndex -lt 0) { throw "'$path' has no '## Entries' heading." }

	# The first two `|` lines after the heading are the header and separator; every later `|` line before the next
	# `## ` heading is a row.
	$tableLines = 0
	$lastTableIndex = -1
	$rows = [Collections.Generic.List[object]]::new()
	for ($i = $entriesIndex + 1; $i -lt $lines.Count; $i++) {
		if ($lines[$i] -cmatch '^## ') { break }
		if ($lines[$i] -notmatch '^\s*\|') { continue }
		$tableLines++
		$lastTableIndex = $i
		if ($tableLines -le 2) { continue }
		$cells = Split-IncidentRow $lines[$i]
		if ($null -eq $cells -or $cells.Length -ne 5) { continue }
		$rows.Add([pscustomobject]@{
				Index = $i
				Symptom = $cells[1]
				OwnerKey = Get-OwnerKey $cells[0]
				SymptomKey = Get-SymptomKey $cells[1]
				BranchKey = Get-BranchKey $cells[3]
			})
	}
	if ($tableLines -lt 2) { throw "'$path' has no '## Entries' table header and separator." }

	$keyRows = @($rows | Where-Object { $_.OwnerKey -ceq $ownerKey -and $_.SymptomKey -ceq $symptomKey })
	$sameRow = @($keyRows | Where-Object { $_.BranchKey -ceq $branchKey }) | Select-Object -First 1
	$result = [ordered]@{ action = $null; rowCount = 0 }
	$keyIndexes = [Collections.Generic.List[int]]::new()
	foreach ($row in $keyRows) { $keyIndexes.Add($row.Index) }

	if ($null -ne $sameRow) {
		$line = $lines[$sameRow.Index].TrimEnd()
		$lines[$sameRow.Index] = $line.Substring(0, $line.Length - 1).TrimEnd() + "; $evidenceCell |"
		$result.action = 'updated'
	}
	elseif ($keyRows.Count -gt 0 -or $NewSymptom) {
		$writtenSymptom = if ($keyRows.Count -gt 0) { $keyRows[0].Symptom } else { $symptomCell }
		$insertIndex = $lastTableIndex + 1
		$lines.Insert($insertIndex, "| ``$ownerCell`` | $writtenSymptom | $dateCell | $branchCell | $evidenceCell |")
		$keyIndexes.Add($insertIndex)
		$result.action = 'added'
	}
	else {
		$seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		$symptoms = [Collections.Generic.List[string]]::new()
		foreach ($row in $rows) {
			if ($row.OwnerKey -ceq $ownerKey -and $seen.Add($row.SymptomKey)) { $symptoms.Add($row.Symptom) }
		}
		$result.action = 'unmatched'
		$result.symptoms = [string[]] $symptoms.ToArray()
	}

	if ($result.action -cne 'unmatched') {
		[IO.File]::WriteAllText($path, ($lines -join "`n"), $encoding)
		$result.rowCount = $keyIndexes.Count
		if ($keyIndexes.Count -ge 3) {
			$result.rows = [string[]] @($keyIndexes | Sort-Object | ForEach-Object { $lines[$_] })
		}
	}
	[Console]::Out.Write(($result | ConvertTo-Json -Depth 4 -Compress))
	exit 0
}
catch {
	[Console]::Error.WriteLine("Add-WorkflowIncident: $($_.Exception.Message)")
	exit 1
}
