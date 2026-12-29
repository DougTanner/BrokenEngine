# Runs the installed Blender 5.2, one at a time on this computer and below normal priority: headless with the given
# arguments behind fixed flags, or, with `--window` as the only argument, as an empty window for the Blender MCP server.
# `--end-window <launch identity>` ends the launch that printed that identity, waiting or open, and its Blender.
# Agents and DataPacker (BlenderExport.cpp) start every Blender here. Start it with `pwsh -File`: `&` would remove the
# bare `--`, and a param block would bind Blender's own arguments. A change of the version or the headless flags that
# alters a converted GLB needs a new kiBlenderExportVersion, because the .BlenderExport recipe does not hash this file.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# The start time tells a launch from a later process with the same number.
function Get-LaunchIdentity([Diagnostics.Process] $Process) { "$($Process.Id)-$($Process.StartTime.ToFileTimeUtc())" }

if ($args.Count -eq 2 -and $args[0] -ceq '--end-window') {
	$identity = $args[1]
	# Reading Handle opens the process, so Windows cannot give its number to another one before it is stopped.
	Get-Process pwsh | Where-Object { $_.Handle -and (Get-LaunchIdentity $_) -eq $identity } | Stop-Process
	exit 0
}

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

$arguments = @('--background', '--factory-startup', '--disable-autoexec', '--python-exit-code', '1') + $args
if ("$args" -ceq '--window') {
	# Blender inherits the variable.
	$env:BLENDER_LAUNCH = Get-LaunchIdentity (Get-Process -Id $PID)
	[Console]::Out.WriteLine("Launch identity: $env:BLENDER_LAUNCH")
	# Reports from inside the window, because its add-on never starts a server while another window holds the port.
	$arguments = @('--python-expr', @'
import bpy, time
bpy.data.batch_remove(bpy.data.objects)
end = time.monotonic() + 30
def report():
    server = getattr(bpy.types, 'blendermcp_server', None)
    if server and server.is_serving():
        print('Blender window ready', flush=True)
    elif time.monotonic() < end:
        return 0.5
    else:
        raise SystemExit('The Blender MCP add-on did not start its server')
bpy.app.timers.register(report)
'@)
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
exit (Invoke-WorktreeCliTrackedProcess -Executable $blender.FullName -ArgumentList $arguments)
