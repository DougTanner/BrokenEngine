# Unified Gaea 2 / Gaea 3 runner for /gaea-run: supports headless Swarm builds,
# GUI launch/screenshot/log capture with bounded PID teardown, and Temp/ output
# directory comparison. Emits one broken-engine-gaea-run/v1 JSON envelope on stdout.
[CmdletBinding()]
param(
	[Parameter(Mandatory)]
	[ValidateSet('Swarm', 'Gui', 'Compare')]
	[string] $Mode,
	[Nullable[int]] $Version = $null,
	[string] $TerrainPath = '',
	[string] $BuildPath = '',
	[string] $NodeId = '',
	[Nullable[int]] $Resolution = $null,
	[string] $VarsPath = '',
	[Nullable[int]] $Seed = $null,
	[switch] $Silent,
	[string] $OutputDir = '',
	[int] $TimeoutSeconds = 0,
	[switch] $KeepOpen,
	[string] $LeftPath = '',
	[string] $RightPath = ''
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:MaximumOutputCharacters = 8192
$script:RepositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..\..'))
$script:TempRoot = [IO.Path]::GetFullPath((Join-Path $script:RepositoryRoot 'Temp'))
$script:TempPrefix = $script:TempRoot.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

$result = [ordered]@{
	schemaVersion = 'broken-engine-gaea-run/v1'
	status = 'error'
	code = 'internal.error'
	message = 'Gaea run did not execute.'
	mode = $Mode
	version = $Version
	workingDirectory = $script:RepositoryRoot
	truncated = $false
}

function Complete-GaeaRun([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message) {
	$result.status = $Status
	$result.code = $Code
	$result.message = $Message
	[Console]::Out.Write(($result | ConvertTo-Json -Depth 32 -Compress))
	exit $ExitCode
}

function Get-CappedText([string] $Text) {
	if ([string]::IsNullOrEmpty($Text)) { return '' }
	if ($Text.Length -le $script:MaximumOutputCharacters) { return $Text }
	$result.truncated = $true
	return $Text.Substring(0, $script:MaximumOutputCharacters)
}

function Resolve-RepoPath([string] $Path) {
	if ([IO.Path]::IsPathRooted($Path)) {
		return [IO.Path]::GetFullPath($Path)
	}
	return [IO.Path]::GetFullPath((Join-Path $script:RepositoryRoot $Path))
}

function Resolve-TempPath([string] $Path, [string] $ParameterName, [string] $DefaultSubdir) {
	if ([string]::IsNullOrWhiteSpace($Path)) {
		if ([string]::IsNullOrWhiteSpace($DefaultSubdir)) {
			Complete-GaeaRun 1 'error' 'input.invalid' "Parameter -$ParameterName is required."
		}
		return [IO.Path]::GetFullPath((Join-Path $script:TempRoot $DefaultSubdir))
	}
	$full = Resolve-RepoPath $Path
	if (-not $full.StartsWith($script:TempPrefix, [StringComparison]::OrdinalIgnoreCase)) {
		Complete-GaeaRun 1 'error' 'path.outside-temp' "Parameter -$ParameterName must resolve inside '$($script:TempRoot)' (got '$full')."
	}
	return $full
}

function Format-CliArg([string] $Value) {
	if ($Value -match '[\s"]') {
		$escaped = $Value -replace '(\\*)"', '$1$1\"'
		$escaped = $escaped -replace '(\\+)$', '$1$1'
		return '"' + $escaped + '"'
	}
	return $Value
}

function Resolve-GaeaInstall([int] $GaeaVersion, [string] $ExecutableName) {
	$envName = if ($GaeaVersion -eq 2) { 'GAEA2_PATH' } else { 'GAEA3_PATH' }
	$defaultDir = if ($GaeaVersion -eq 2) { 'C:\Program Files\QuadSpinner\Gaea 2' } else { 'C:\Program Files\QuadSpinner\Gaea 3' }
	$envValue = [Environment]::GetEnvironmentVariable($envName)

	$installDir = $defaultDir
	if (-not [string]::IsNullOrWhiteSpace($envValue)) {
		$trimmed = $envValue.Trim().Trim('"')
		if ([IO.Path]::GetExtension($trimmed) -ieq '.exe' -or (Test-Path -LiteralPath $trimmed -PathType Leaf)) {
			$installDir = [IO.Path]::GetDirectoryName($trimmed)
		}
		else {
			$installDir = $trimmed
		}
	}

	if ([string]::IsNullOrWhiteSpace($installDir)) {
		Complete-GaeaRun 2 'blocked' 'install.not-found' "Gaea $GaeaVersion install directory could not be resolved from $envName."
	}
	$exePath = Join-Path $installDir $ExecutableName
	if (-not (Test-Path -LiteralPath $exePath -PathType Leaf)) {
		Complete-GaeaRun 2 'blocked' 'install.not-found' "Gaea $GaeaVersion executable not found at '$exePath'. Set $envName or install Gaea $GaeaVersion."
	}
	return [pscustomobject]@{
		InstallDir = [IO.Path]::GetFullPath($installDir)
		Executable = [IO.Path]::GetFullPath($exePath)
	}
}

function Get-GaeaLogRoot([int] $GaeaVersion) {
	if ($GaeaVersion -eq 2) {
		return Join-Path $env:APPDATA 'QuadSpinner\Gaea\2.0\Logs'
	}
	return Join-Path $env:LOCALAPPDATA 'QuadSpinner\Gaea\3.0\Logs'
}

function Get-LogSnapshot([string] $LogRoot) {
	$map = @{}
	if (-not (Test-Path -LiteralPath $LogRoot -PathType Container)) { return $map }
	foreach ($file in (Get-ChildItem -LiteralPath $LogRoot -Filter '*.txt' -File -ErrorAction SilentlyContinue)) {
		if ($file.Name -ieq 'Devices.txt') { continue }
		$map[$file.FullName] = $file.LastWriteTimeUtc
	}
	return $map
}

function Find-PostLaunchLog([string] $LogRoot, [hashtable] $BeforeSnapshot, [bool] $PreferSwarm) {
	if (-not (Test-Path -LiteralPath $LogRoot -PathType Container)) { return $null }
	$candidates = @(
		Get-ChildItem -LiteralPath $LogRoot -Filter '*.txt' -File -ErrorAction SilentlyContinue |
			Where-Object {
				if ($_.Name -ieq 'Devices.txt') { return $false }
				if (-not $BeforeSnapshot.ContainsKey($_.FullName)) { return $true }
				return $_.LastWriteTimeUtc -gt $BeforeSnapshot[$_.FullName]
			} |
			Sort-Object LastWriteTimeUtc -Descending
	)
	if ($candidates.Count -eq 0) { return $null }
	if ($PreferSwarm) {
		$swarmMatch = $candidates | Where-Object { $_.Name -imatch 'swarm' } | Select-Object -First 1
		if ($null -ne $swarmMatch) { return $swarmMatch.FullName }
	}
	else {
		$nonSwarmMatch = $candidates | Where-Object { $_.Name -inotmatch 'swarm' } | Select-Object -First 1
		if ($null -ne $nonSwarmMatch) { return $nonSwarmMatch.FullName }
	}
	return $candidates[0].FullName
}

function Read-LogTail([string] $LogPath, [int] $MaxLines = 80) {
	if ([string]::IsNullOrWhiteSpace($LogPath) -or -not (Test-Path -LiteralPath $LogPath -PathType Leaf)) {
		return ''
	}
	$stream = $null
	$reader = $null
	try {
		$stream = [IO.File]::Open($LogPath, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
		$reader = [IO.StreamReader]::new($stream, [Text.Encoding]::UTF8, $true)
		$lines = [Collections.Generic.Queue[string]]::new()
		while ($null -ne ($line = $reader.ReadLine())) {
			$lines.Enqueue($line)
			if ($lines.Count -gt $MaxLines) { [void] $lines.Dequeue() }
		}
		return Get-CappedText ($lines -join "`n")
	}
	catch {
		return ''
	}
	finally {
		if ($null -ne $reader) { $reader.Dispose() }
		elseif ($null -ne $stream) { $stream.Dispose() }
	}
}

function Invoke-GaeaLogDecode([int] $GaeaVersion, [string] $LogPath) {
	if ([string]::IsNullOrWhiteSpace($LogPath)) {
		return [pscustomobject]@{
			DecodedErrors = ''
			LogDecodeError = $null
		}
	}
	$decodeEnv = Invoke-Gaea2PythonEnvelope -Script 'decode_gaea_err.py' -Arguments @('--version', "$GaeaVersion", '--log', $LogPath)
	if ($decodeEnv.truncated) { $result.truncated = $true }
	if ($decodeEnv.status -ceq 'pass') {
		return [pscustomobject]@{
			DecodedErrors = Get-CappedText $decodeEnv.stdout
			LogDecodeError = $null
		}
	}
	return [pscustomobject]@{
		DecodedErrors = ''
		LogDecodeError = [ordered]@{
			status = $decodeEnv.status
			code = $decodeEnv.code
			message = $decodeEnv.message
			probeLine = $decodeEnv.probeLine
			installCommand = $decodeEnv.installCommand
			stderr = Get-CappedText $decodeEnv.stderr
		}
	}
}

function Test-EmptyVarsJson([string] $Path) {
	$raw = Get-Content -LiteralPath $Path -Raw -ErrorAction Stop
	if ([string]::IsNullOrWhiteSpace($raw)) { return $true }
	$parsed = ConvertFrom-Json -InputObject $raw -Depth 32 -NoEnumerate
	if ($null -eq $parsed) { return $true }
	if ($parsed -is [pscustomobject]) {
		return @($parsed.PSObject.Properties).Count -eq 0
	}
	return $false
}

function Get-Gaea3BetaNotice([string] $InstallDir, [string] $LogTail) {
	$matchedLog = $false
	if (-not [string]::IsNullOrWhiteSpace($LogTail) -and $LogTail -imatch 'Export temporarily disabled|public beta|export.*disabled') {
		$matchedLog = $true
	}
	$guidePath = Join-Path $InstallDir 'Resources\Documentation\guide.html'
	$matchedGuide = $false
	$guideSnippet = ''
	if (Test-Path -LiteralPath $guidePath -PathType Leaf) {
		$guideContent = Get-Content -LiteralPath $guidePath -Raw -ErrorAction SilentlyContinue
		if (-not [string]::IsNullOrWhiteSpace($guideContent)) {
			if ($guideContent -imatch 'id="public-beta-notice"' -or $guideContent -imatch 'Export temporarily disabled') {
				$matchedGuide = $true
				if ($guideContent -imatch 'Export temporarily disabled[^<]*') {
					$guideSnippet = $Matches[0].Trim()
				}
				else {
					$guideSnippet = 'public-beta-notice present in guide.html'
				}
			}
		}
	}
	return [ordered]@{
		guidePath = $guidePath
		matchedGuide = $matchedGuide
		matchedLog = $matchedLog
		snippet = $guideSnippet
	}
}

function Ensure-WindowCaptureType {
	if (-not ('GaeaWindowNative' -as [type])) {
		Add-Type -AssemblyName System.Drawing
		Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class GaeaWindowNative
{
	[StructLayout(LayoutKind.Sequential)]
	public struct RECT
	{
		public int Left;
		public int Top;
		public int Right;
		public int Bottom;
	}

	[DllImport("user32.dll")]
	public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);

	[DllImport("user32.dll")]
	public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint nFlags);

	[DllImport("user32.dll")]
	public static extern bool IsWindowVisible(IntPtr hWnd);

	private delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);

	[DllImport("user32.dll")]
	private static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);

	[DllImport("user32.dll")]
	private static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);

	public static IntPtr FindLargestVisibleWindow(int processId, out int bestWidth, out int bestHeight)
	{
		IntPtr bestHwnd = IntPtr.Zero;
		long bestArea = 0;
		bestWidth = 0;
		bestHeight = 0;
		int outW = 0;
		int outH = 0;
		EnumWindows((hWnd, lParam) =>
		{
			uint pid;
			GetWindowThreadProcessId(hWnd, out pid);
			if ((int)pid != processId || !IsWindowVisible(hWnd))
				return true;
			RECT r;
			if (!GetWindowRect(hWnd, out r))
				return true;
			int w = r.Right - r.Left;
			int h = r.Bottom - r.Top;
			long area = (long)w * h;
			if (w > 0 && h > 0 && area > bestArea)
			{
				bestArea = area;
				bestHwnd = hWnd;
				outW = w;
				outH = h;
			}
			return true;
		}, IntPtr.Zero);
		bestWidth = outW;
		bestHeight = outH;
		return bestHwnd;
	}
}
'@
	}
}

function Save-WindowScreenshot([IntPtr] $Hwnd, [string] $OutputPath) {
	if ($Hwnd -eq [IntPtr]::Zero -or -not [GaeaWindowNative]::IsWindowVisible($Hwnd)) {
		return [pscustomobject]@{ Captured = $false; Width = 0; Height = 0 }
	}
	$rect = New-Object GaeaWindowNative+RECT
	if (-not [GaeaWindowNative]::GetWindowRect($Hwnd, [ref]$rect)) {
		return [pscustomobject]@{ Captured = $false; Width = 0; Height = 0 }
	}
	$width = $rect.Right - $rect.Left
	$height = $rect.Bottom - $rect.Top
	if ($width -le 0 -or $height -le 0) {
		return [pscustomobject]@{ Captured = $false; Width = 0; Height = 0 }
	}

	$bmp = [System.Drawing.Bitmap]::new($width, $height)
	try {
		$g = [System.Drawing.Graphics]::FromImage($bmp)
		try {
			$hdc = $g.GetHdc()
			try {
				# PW_RENDERFULLCONTENT = 2 captures hardware-accelerated WPF/DX windows.
				$captured = [GaeaWindowNative]::PrintWindow($Hwnd, $hdc, 2)
			}
			finally {
				$g.ReleaseHdc($hdc)
			}
			if (-not $captured) {
				$g.CopyFromScreen($rect.Left, $rect.Top, 0, 0, [System.Drawing.Size]::new($width, $height))
				$captured = $true
			}
		}
		finally {
			$g.Dispose()
		}
		$bmp.Save($OutputPath, [System.Drawing.Imaging.ImageFormat]::Png)
		return [pscustomobject]@{ Captured = $captured; Width = $width; Height = $height }
	}
	finally {
		$bmp.Dispose()
	}
}

function Get-PngDimensions([string] $FilePath) {
	$stream = $null
	try {
		$stream = [IO.File]::OpenRead($FilePath)
		$header = New-Object byte[] 24
		$read = $stream.Read($header, 0, 24)
		if ($read -lt 24) { return $null }
		# Verify 8-byte PNG signature and IHDR chunk type.
		if ($header[0] -ne 0x89 -or $header[1] -ne 0x50 -or $header[2] -ne 0x4E -or $header[3] -ne 0x47 -or
			$header[4] -ne 0x0D -or $header[5] -ne 0x0A -or $header[6] -ne 0x1A -or $header[7] -ne 0x0A -or
			$header[12] -ne 0x49 -or $header[13] -ne 0x48 -or $header[14] -ne 0x44 -or $header[15] -ne 0x52) {
			return $null
		}
		$width = ([int]$header[16] -shl 24) -bor ([int]$header[17] -shl 16) -bor ([int]$header[18] -shl 8) -bor [int]$header[19]
		$height = ([int]$header[20] -shl 24) -bor ([int]$header[21] -shl 16) -bor ([int]$header[22] -shl 8) -bor [int]$header[23]
		return [ordered]@{ width = $width; height = $height }
	}
	catch {
		return $null
	}
	finally {
		if ($null -ne $stream) { $stream.Dispose() }
	}
}

try {
	Import-Module -Name (Join-Path $PSScriptRoot 'Gaea2PythonCommon.psm1') -Force

	if ($TimeoutSeconds -lt 0) {
		Complete-GaeaRun 1 'error' 'input.invalid' 'Parameter -TimeoutSeconds must be non-negative.'
	}

	if ($Mode -ceq 'Compare') {
		$leftDir = Resolve-TempPath $LeftPath 'LeftPath' ''
		$rightDir = Resolve-TempPath $RightPath 'RightPath' ''
		$result.leftPath = $leftDir
		$result.rightPath = $rightDir
		if (-not (Test-Path -LiteralPath $leftDir -PathType Container)) {
			Complete-GaeaRun 1 'error' 'input.not-found' "Left directory not found: '$leftDir'."
		}
		if (-not (Test-Path -LiteralPath $rightDir -PathType Container)) {
			Complete-GaeaRun 1 'error' 'input.not-found' "Right directory not found: '$rightDir'."
		}

		$leftMap = @{}
		foreach ($f in (Get-ChildItem -LiteralPath $leftDir -File -Recurse)) {
			$rel = [IO.Path]::GetRelativePath($leftDir, $f.FullName) -replace '\\', '/'
			$leftMap[$rel.ToLowerInvariant()] = [pscustomobject]@{ Rel = $rel; File = $f }
		}
		$rightMap = @{}
		foreach ($f in (Get-ChildItem -LiteralPath $rightDir -File -Recurse)) {
			$rel = [IO.Path]::GetRelativePath($rightDir, $f.FullName) -replace '\\', '/'
			$rightMap[$rel.ToLowerInvariant()] = [pscustomobject]@{ Rel = $rel; File = $f }
		}

		$leftOnly = [Collections.Generic.List[string]]::new()
		$rightOnly = [Collections.Generic.List[string]]::new()
		$common = [Collections.Generic.List[object]]::new()
		$identicalCount = 0
		$differentCount = 0

		foreach ($key in ($leftMap.Keys | Sort-Object)) {
			if (-not $rightMap.ContainsKey($key)) {
				$leftOnly.Add($leftMap[$key].Rel)
				continue
			}
			$lf = $leftMap[$key].File
			$rf = $rightMap[$key].File
			$leftHash = (Get-FileHash -LiteralPath $lf.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
			$rightHash = (Get-FileHash -LiteralPath $rf.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
			$sizeMatch = ($lf.Length -eq $rf.Length)
			$hashMatch = ($leftHash -ceq $rightHash)
			if ($hashMatch) { $identicalCount++ } else { $differentCount++ }

			$entry = [ordered]@{
				path = $leftMap[$key].Rel
				leftBytes = $lf.Length
				rightBytes = $rf.Length
				sizeMatch = $sizeMatch
				leftSha256 = $leftHash
				rightSha256 = $rightHash
				hashMatch = $hashMatch
			}
			if ([IO.Path]::GetExtension($lf.Name) -ieq '.png') {
				$lDim = Get-PngDimensions $lf.FullName
				$rDim = Get-PngDimensions $rf.FullName
				$entry.leftPngDimensions = $lDim
				$entry.rightPngDimensions = $rDim
				$entry.dimensionsMatch = ($null -ne $lDim -and $null -ne $rDim -and $lDim.width -eq $rDim.width -and $lDim.height -eq $rDim.height)
			}
			$common.Add($entry)
		}
		foreach ($key in ($rightMap.Keys | Sort-Object)) {
			if (-not $leftMap.ContainsKey($key)) {
				$rightOnly.Add($rightMap[$key].Rel)
			}
		}

		$result.leftOnly = @($leftOnly)
		$result.rightOnly = @($rightOnly)
		$result.common = @($common)
		$result.summary = [ordered]@{
			leftCount = $leftMap.Count
			rightCount = $rightMap.Count
			commonCount = $common.Count
			identicalCount = $identicalCount
			differentCount = $differentCount
			parityMatch = ($leftOnly.Count -eq 0 -and $rightOnly.Count -eq 0)
		}
		Complete-GaeaRun 0 'pass' 'ok' "Compared $($leftMap.Count) left and $($rightMap.Count) right files."
	}

	if ($null -eq $Version -or ($Version -ne 2 -and $Version -ne 3)) {
		Complete-GaeaRun 1 'error' 'input.invalid' "Parameter -Version must be 2 or 3 for -Mode $Mode."
	}
	if ([string]::IsNullOrWhiteSpace($TerrainPath)) {
		Complete-GaeaRun 1 'error' 'input.invalid' "Parameter -TerrainPath is required for -Mode $Mode."
	}
	$resolvedTerrain = Resolve-RepoPath $TerrainPath
	$result.terrainPath = $resolvedTerrain
	if (-not (Test-Path -LiteralPath $resolvedTerrain -PathType Leaf)) {
		Complete-GaeaRun 1 'error' 'input.not-found' "Terrain file not found: '$resolvedTerrain'."
	}

	$logRoot = Get-GaeaLogRoot $Version
	$timestampTag = (Get-Date).ToString('yyyyMMdd-HHmmss')

	if ($Mode -ceq 'Swarm') {
		$install = Resolve-GaeaInstall $Version 'Gaea.Swarm.exe'
		$resolvedBuild = Resolve-TempPath $BuildPath 'BuildPath' "gaea-run/swarm-v$Version-$timestampTag"
		[void] (New-Item -ItemType Directory -Path $resolvedBuild -Force)

		$rawArgs = [Collections.Generic.List[string]]::new()
		$rawArgs.Add('--Filename')
		$rawArgs.Add($resolvedTerrain)
		$swarmFlags = if ($Version -eq 2) {
			@{
				BuildPath = '--buildpath'
				Node = '--node'
				Resolution = '--resolution'
				Vars = '--vars'
				Seed = '--seed'
				Silent = '--silent'
			}
		}
		else {
			@{
				BuildPath = '--BuildPath'
				Node = '--TargetNode'
				Resolution = '--Resolution'
				Vars = '--Vars'
				Seed = '--Seed'
				Silent = '--Silent'
			}
		}
		$rawArgs.Add($swarmFlags.BuildPath)
		$rawArgs.Add($resolvedBuild)
		if (-not [string]::IsNullOrWhiteSpace($NodeId)) {
			$rawArgs.Add($swarmFlags.Node)
			$rawArgs.Add($NodeId)
		}
		if ($null -ne $Resolution) {
			$rawArgs.Add($swarmFlags.Resolution)
			$rawArgs.Add("$Resolution")
		}
		if (-not [string]::IsNullOrWhiteSpace($VarsPath)) {
			$resolvedVars = Resolve-RepoPath $VarsPath
			if (-not (Test-Path -LiteralPath $resolvedVars -PathType Leaf)) {
				Complete-GaeaRun 1 'error' 'input.not-found' "Vars file not found: '$resolvedVars'."
			}
			if (-not (Test-EmptyVarsJson $resolvedVars)) {
				$rawArgs.Add($swarmFlags.Vars)
				$rawArgs.Add($resolvedVars)
			}
		}
		if ($null -ne $Seed) {
			$rawArgs.Add($swarmFlags.Seed)
			$rawArgs.Add("$Seed")
		}
		if ($Silent) { $rawArgs.Add($swarmFlags.Silent) }

		$result.executable = $install.Executable
		$result.arguments = @($rawArgs)
		$result.buildPath = $resolvedBuild

		$timeout = if ($TimeoutSeconds -gt 0) { $TimeoutSeconds } else { 300 }
		$beforeLogs = Get-LogSnapshot $logRoot

		# Launch in a hidden new console without redirected stdio so Gaea.Swarm.exe
		# gets a valid console handle (matching CREATE_NEW_CONSOLE + SW_HIDE).
		$quotedArgLine = ($rawArgs | ForEach-Object { Format-CliArg $_ }) -join ' '
		$proc = Start-Process -FilePath $install.Executable -ArgumentList $quotedArgLine -WindowStyle Hidden -PassThru
		$result.pid = $proc.Id
		$timedOut = $false
		try {
			if (-not $proc.WaitForExit($timeout * 1000)) {
				$timedOut = $true
				Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
				[void] $proc.WaitForExit(5000)
			}
			$exitCode = if ($timedOut) { $null } else { $proc.ExitCode }
		}
		finally {
			$proc.Dispose()
		}

		$result.timedOut = $timedOut
		$result.exitCode = $exitCode

		$produced = @(
			Get-ChildItem -LiteralPath $resolvedBuild -File -Recurse -ErrorAction SilentlyContinue |
				Sort-Object FullName |
				ForEach-Object {
					[ordered]@{
						path = ([IO.Path]::GetRelativePath($resolvedBuild, $_.FullName) -replace '\\', '/')
						bytes = $_.Length
					}
				}
		)
		$result.producedFiles = $produced

		$logPath = Find-PostLaunchLog $logRoot $beforeLogs $true
		$result.logPath = $logPath
		$logTail = Read-LogTail $logPath
		$result.logTail = $logTail
		$decoded = Invoke-GaeaLogDecode $Version $logPath
		$result.decodedErrors = $decoded.DecodedErrors
		$result.logDecodeError = $decoded.LogDecodeError

		if ($timedOut) {
			Complete-GaeaRun 1 'error' 'swarm.timeout' "Gaea $Version Swarm timed out after $timeout seconds."
		}

		if ($Version -eq 3 -and ($produced.Count -eq 0 -or $exitCode -ne 0)) {
			$betaNotice = Get-Gaea3BetaNotice $install.InstallDir $logTail
			if ($betaNotice.matchedLog -or ($produced.Count -eq 0 -and $betaNotice.matchedGuide)) {
				$result.betaNotice = $betaNotice
				Complete-GaeaRun 2 'blocked' 'beta-export-disabled' "Gaea 3 export is disabled in Public Beta ($($betaNotice.snippet))."
			}
		}

		if ($exitCode -eq 0) {
			Complete-GaeaRun 0 'pass' 'ok' "Gaea $Version Swarm completed with $($produced.Count) produced file(s)."
		}
		Complete-GaeaRun 1 'error' 'swarm.failed' "Gaea $Version Swarm exited with code $exitCode."
	}

	if ($Mode -ceq 'Gui') {
		foreach ($disallowed in @('Seed', 'Silent', 'NodeId', 'Resolution', 'VarsPath', 'BuildPath')) {
			if ($PSBoundParameters.ContainsKey($disallowed)) {
				Complete-GaeaRun 1 'error' 'input.invalid' "Parameter -$disallowed is not supported in -Mode Gui."
			}
		}

		$install = Resolve-GaeaInstall $Version 'Gaea.exe'
		$resolvedOutput = Resolve-TempPath $OutputDir 'OutputDir' "gaea-run/gui-v$Version-$timestampTag"
		[void] (New-Item -ItemType Directory -Path $resolvedOutput -Force)

		$result.executable = $install.Executable
		$result.arguments = @($resolvedTerrain)
		$result.outputDir = $resolvedOutput
		$result.keptOpen = [bool] $KeepOpen

		$timeout = if ($TimeoutSeconds -gt 0) { $TimeoutSeconds } else { 45 }
		$beforeLogs = Get-LogSnapshot $logRoot

		Ensure-WindowCaptureType

		$proc = Start-Process -FilePath $install.Executable -ArgumentList (Format-CliArg $resolvedTerrain) -PassThru
		$result.pid = $proc.Id
		$screenshotPath = Join-Path $resolvedOutput "gaea-v$Version-window.png"
		$captured = $false
		$captureWidth = 0
		$captureHeight = 0
		$mainWindowTitle = ''
		$timedOut = $false

		try {
			$deadline = [DateTime]::UtcNow.AddSeconds($timeout)
			$hwnd = [IntPtr]::Zero
			$winW = 0
			$winH = 0
			while ([DateTime]::UtcNow -lt $deadline) {
				if ($proc.HasExited) { break }
				$proc.Refresh()
				$mainWindowTitle = $proc.MainWindowTitle
				$candidateHwnd = [GaeaWindowNative]::FindLargestVisibleWindow($proc.Id, [ref]$winW, [ref]$winH)
				if ($candidateHwnd -ne [IntPtr]::Zero) {
					$hwnd = $candidateHwnd
					if ($winW -ge 400 -and $winH -ge 300) {
						break
					}
				}
				elseif ($proc.MainWindowHandle -ne [IntPtr]::Zero) {
					$hwnd = $proc.MainWindowHandle
				}
				Start-Sleep -Milliseconds 500
			}

			if ($hwnd -ne [IntPtr]::Zero -and -not $proc.HasExited) {
				# Allow brief render settle before capturing, bounded by remaining timeout.
				$remainingMs = [int][Math]::Max(0, ($deadline - [DateTime]::UtcNow).TotalMilliseconds)
				$settleMs = [Math]::Min(5000, $remainingMs)
				if ($settleMs -gt 0) { Start-Sleep -Milliseconds $settleMs }
				if (-not $proc.HasExited) {
					$proc.Refresh()
					$mainWindowTitle = $proc.MainWindowTitle
					$refreshedHwnd = [GaeaWindowNative]::FindLargestVisibleWindow($proc.Id, [ref]$winW, [ref]$winH)
					if ($refreshedHwnd -ne [IntPtr]::Zero) { $hwnd = $refreshedHwnd }
					$shot = Save-WindowScreenshot $hwnd $screenshotPath
					$captured = $shot.Captured
					$captureWidth = $shot.Width
					$captureHeight = $shot.Height
				}
			}
			elseif (-not $proc.HasExited) {
				$timedOut = $true
			}
		}
		finally {
			if (-not $KeepOpen) {
				try {
					if (-not $proc.HasExited) {
						[void] $proc.CloseMainWindow()
						if (-not $proc.WaitForExit(5000)) {
							Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
							[void] $proc.WaitForExit(5000)
						}
					}
				}
				catch {
					Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
				}
			}
			$exitedAfter = $proc.HasExited
			$exitCodeAfter = if ($exitedAfter) { $proc.ExitCode } else { $null }
			$proc.Dispose()
		}

		$result.timedOut = $timedOut
		$result.exitCode = $exitCodeAfter
		$result.processExited = $exitedAfter
		$result.mainWindowTitle = $mainWindowTitle
		$result.screenshotPath = if ($captured -and (Test-Path -LiteralPath $screenshotPath -PathType Leaf)) { $screenshotPath } else { $null }
		$result.screenshotDimensions = if ($captured) { [ordered]@{ width = $captureWidth; height = $captureHeight } } else { $null }

		$logPath = Find-PostLaunchLog $logRoot $beforeLogs $false
		$result.logPath = $logPath
		$result.logTail = Read-LogTail $logPath
		$decoded = Invoke-GaeaLogDecode $Version $logPath
		$result.decodedErrors = $decoded.DecodedErrors
		$result.logDecodeError = $decoded.LogDecodeError

		if ($timedOut) {
			Complete-GaeaRun 1 'error' 'gui.timeout' "Gaea $Version GUI window did not become ready within $timeout seconds."
		}
		if (-not $captured) {
			Complete-GaeaRun 1 'error' 'gui.capture-failed' "Gaea $Version GUI launched (PID $($result.pid)) but window screenshot capture failed."
		}
		Complete-GaeaRun 0 'pass' 'ok' "Gaea $Version GUI captured '$screenshotPath' (${captureWidth}x${captureHeight})."
	}
}
catch {
	Complete-GaeaRun 1 'error' 'internal.error' $_.Exception.Message
}
