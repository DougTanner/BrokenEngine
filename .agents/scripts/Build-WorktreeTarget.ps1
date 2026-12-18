[CmdletBinding()]
param(
	[Parameter(Mandatory = $true)]
	[string] $Worktree,
	[Parameter(Mandatory = $true)]
	[string] $WorktreeCliExecutable,
	[Parameter(Mandatory = $true)]
	[string] $PrimaryCheckout
)

$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1') -Force

# DataPacker is not symlinked, so each worktree owns its own Output. Rather than compile DataPacker
# from scratch at session setup, seed the worktree Output by copying the primary bootstrap prebuild
# (Bootstrap-AgentTools.ps1) when a stamp proves the primary exe was built from the exact trees this
# clean worktree holds. The copy runs outside the bootstrap mutex, so the copied exe is re-hashed
# against the stamp to close torn-read races against a concurrent primary rebuild or user VS build.
# Any failure removes the files this run copied, warns with the reason, and falls through to the
# local DataPacker build below. The tree list matches Bootstrap-AgentTools.ps1's, in stamp order.
# ThirdParty is included because directly tracked files under it are on the include path; the
# tree-hash check only catches committed drift, so uncommitted edits need the clean gate.
$trees = @('DataPacker', 'Common', 'ThirdParty')
$outputDirectory = Join-Path $Worktree 'DataPacker\Platforms\VisualStudio2026\Output'
$worktreeExe = Join-Path $outputDirectory 'DataPacker.exe'
$worktreePdb = Join-Path $outputDirectory 'DataPacker.pdb'
$primaryOutput = Join-Path $PrimaryCheckout 'DataPacker\Platforms\VisualStudio2026\Output'
$stampPath = Join-Path $primaryOutput 'DataPackerPrebuildStamp.txt'
$copiedFiles = [Collections.Generic.List[string]]::new()
$seeded = $false
try {
	if (-not (Test-Path -LiteralPath $stampPath -PathType Leaf)) { throw "No DataPacker prebuild stamp at '$stampPath'." }
	$stampLines = @([IO.File]::ReadAllText($stampPath).Replace("`r", '').Split("`n") | Where-Object { $_.Length -ne 0 })
	if ($stampLines.Count -ne $trees.Count + 2) { throw "DataPacker prebuild stamp is malformed: '$stampPath'." }
	$stampTreeHashes = $stampLines[0..($trees.Count - 1)]
	$stampExeHash = $stampLines[$trees.Count]
	$stampExeLength = [long] $stampLines[$trees.Count + 1]

	$treeNames = ($trees | ForEach-Object { "$_/" }) -join ', '
	$dirty = @(Invoke-AgentGit (@('-C', $Worktree, 'status', '--porcelain', '--untracked-files=all', '--') + $trees))
	if ($dirty.Count -ne 0) { throw "Worktree has uncommitted changes under $($treeNames): $($dirty -join '; ')." }
	$worktreeTreeHashes = @(Invoke-AgentGit (@('-C', $Worktree, 'rev-parse') + @($trees | ForEach-Object { "HEAD:$_" })))
	if (($worktreeTreeHashes -join "`n") -cne ($stampTreeHashes -join "`n")) { throw "Worktree $treeNames trees differ from the primary DataPacker prebuild stamp." }

	$primaryExe = Join-Path $primaryOutput 'DataPacker.exe'
	$primaryPdb = Join-Path $primaryOutput 'DataPacker.pdb'
	if (-not (Test-Path -LiteralPath $primaryExe -PathType Leaf)) { throw "Primary DataPacker executable is missing: '$primaryExe'." }
	New-Item -ItemType Directory -Path $outputDirectory -Force | Out-Null
	# Each file is recorded before its copy starts, so the failure path also removes a partial copy and
	# keeps any worktree file this run never overwrote.
	$copiedFiles.Add($worktreeExe)
	Copy-Item -LiteralPath $primaryExe -Destination $worktreeExe -Force
	if (Test-Path -LiteralPath $primaryPdb -PathType Leaf) {
		$copiedFiles.Add($worktreePdb)
		Copy-Item -LiteralPath $primaryPdb -Destination $worktreePdb -Force
	}

	$copiedBytes = [IO.File]::ReadAllBytes($worktreeExe)
	$copiedHash = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($copiedBytes)).ToLowerInvariant()
	if ($copiedBytes.Length -ne $stampExeLength -or $copiedHash -cne $stampExeHash) { throw 'Copied DataPacker executable does not match the primary prebuild stamp.' }
	$seeded = $true
	Write-Host "Seeded from primary prebuilt DataPacker at '$primaryOutput' for '$Worktree'."
}
catch {
	foreach ($copiedFile in $copiedFiles) { Remove-Item -LiteralPath $copiedFile -Force -ErrorAction SilentlyContinue }
	Write-Warning "Could not seed worktree DataPacker from the primary prebuild, building locally: $($_.Exception.Message)"
}
if ($seeded) { return }

# WorktreeCli serializes the target inside this private worktree, so there is no cross-session
# contention here. A nonzero exit hard-fails fresh-session setup; the message
# names the local build, not the shared-executable wrap-up-sessions guidance, which does not apply
# to a private compile.
$solution = Join-Path $Worktree 'DataPacker\Platforms\VisualStudio2026\DataPacker.sln'
& $WorktreeCliExecutable build $solution '/p:Configuration=Release' '/p:Platform=x64' '/p:EnableClangTidyCodeAnalysis=false' '/p:RunCodeAnalysis=false' '/verbosity:minimal'
if ($LASTEXITCODE -ne 0) { throw "Worktree DataPacker Release build failed with exit code $LASTEXITCODE for '$Worktree'. Fix the local DataPacker sources so they compile, then retry." }
