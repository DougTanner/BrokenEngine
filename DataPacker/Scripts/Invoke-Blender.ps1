# Runs the installed Blender 5.2 headless with the given arguments behind fixed flags, one at a time on this computer
# and below normal priority. Agents and DataPacker (BlenderExport.cpp) start every headless Blender here. Start it with
# `pwsh -File`: `&` would remove the bare `--`, and a param block would bind Blender's own arguments. A change of the
# version or the flags that alters a converted GLB needs a new kiBlenderExportVersion, because the .BlenderExport recipe
# does not hash this file.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Import-Module (Join-Path $PSScriptRoot '../../.agents/scripts/WorktreeCliSessionExclusion.psm1')

[string[]] $folders = @(Get-Item "$env:ProgramFiles\Blender Foundation\*", "$env:LOCALAPPDATA\Programs\Blender Foundation\*" -Force -ErrorAction Ignore | ForEach-Object { $_.FullName })
[Array]::Sort($folders, [StringComparer]::Ordinal)
$folders += $env:PATH -split ';' -replace '^"(.*)"$', '$1' -ne ''
# A hidden blender.exe counts as not found, because Invoke-WorktreeCliTrackedProcess cannot open one.
$blender = $folders | ForEach-Object { Get-Item -LiteralPath "$_\blender.exe" -ErrorAction Ignore } |
	Where-Object { $_ -is [IO.FileInfo] -and $_.VersionInfo.FileMajorPart -eq 5 -and $_.VersionInfo.FileMinorPart -eq 2 } | Select-Object -First 1
if ($null -eq $blender) {
	[Console]::Error.WriteLine('Blender 5.2 LTS was not found in installed programs or PATH')
	exit 1
}

(Get-Process -Id $PID).PriorityClass = 'BelowNormal'
# Every Windows account shares this file. Opening it for reading is all an account may do with a file another one made.
# Blender inherits the handle (Invoke-WorktreeCliTrackedProcess passes inheritable handles on), because it can outlive a
# killed launcher for a moment. Windows closes the file when the last of the two processes has ended.
$lockPath = "$env:ProgramData\BrokenEngineLocks\Blender.lock"
[void] [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($lockPath))
$lock = $null
$told = $false
while ($null -eq $lock) {
	try { $lock = [IO.File]::Open($lockPath, 'OpenOrCreate', 'Read', 'Inheritable') }
	catch [IO.IOException] {
		if ($_.Exception.GetBaseException().HResult -ne 0x80070020) { throw }
		if (-not $told) { [Console]::Error.WriteLine('Another Blender is running, waiting...'); $told = $true }
		Start-Sleep -Milliseconds 250
	}
}
exit (Invoke-WorktreeCliTrackedProcess -Executable $blender.FullName -ArgumentList (@('--background', '--factory-startup', '--disable-autoexec', '--python-exit-code', '1') + $args))
