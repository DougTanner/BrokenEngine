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

function Ensure-WindowCaptureType {
	if (-not ('GaeaWindowNative' -as [type])) {
		Add-Type -AssemblyName System.Drawing
		Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class GaeaWindowNative
{
	private const int SW_RESTORE = 9;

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

	[DllImport("user32.dll")]
	public static extern bool IsIconic(IntPtr hWnd);

	[DllImport("user32.dll")]
	public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);

	[DllImport("user32.dll")]
	public static extern bool SetForegroundWindow(IntPtr hWnd);

	[DllImport("user32.dll", CharSet = CharSet.Unicode)]
	private static extern int GetWindowTextLength(IntPtr hWnd);

	[DllImport("user32.dll", CharSet = CharSet.Unicode)]
	private static extern int GetWindowText(IntPtr hWnd, StringBuilder lpString, int nMaxCount);

	private delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);

	[DllImport("user32.dll")]
	private static extern bool EnumWindows(EnumWindowsProc lpEnumFunc, IntPtr lParam);

	[DllImport("user32.dll")]
	private static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint lpdwProcessId);

	public static string GetWindowTitle(IntPtr hWnd)
	{
		if (hWnd == IntPtr.Zero) return string.Empty;
		int len = GetWindowTextLength(hWnd);
		if (len <= 0) return string.Empty;
		var sb = new StringBuilder(len + 1);
		int copied = GetWindowText(hWnd, sb, sb.Capacity);
		return copied > 0 ? sb.ToString(0, copied) : string.Empty;
	}

	public static bool IsSplashTitle(string title)
	{
		if (string.IsNullOrEmpty(title)) return false;
		return title.IndexOf("Please wait", StringComparison.OrdinalIgnoreCase) >= 0;
	}

	public static void BringToForeground(IntPtr hWnd)
	{
		if (hWnd == IntPtr.Zero) return;
		if (IsIconic(hWnd))
		{
			ShowWindow(hWnd, SW_RESTORE);
		}
		SetForegroundWindow(hWnd);
	}

	public static IntPtr FindLargestVisibleWindow(int processId, out int bestWidth, out int bestHeight, out string bestTitle)
	{
		IntPtr bestHwnd = IntPtr.Zero;
		long bestArea = 0;
		bestWidth = 0;
		bestHeight = 0;
		bestTitle = string.Empty;
		int outW = 0;
		int outH = 0;
		string outTitle = string.Empty;
		EnumWindows((hWnd, lParam) =>
		{
			uint pid;
			GetWindowThreadProcessId(hWnd, out pid);
			if ((int)pid != processId || !IsWindowVisible(hWnd))
				return true;
			string title = GetWindowTitle(hWnd);
			if (IsSplashTitle(title))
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
				outTitle = title;
			}
			return true;
		}, IntPtr.Zero);
		bestWidth = outW;
		bestHeight = outH;
		bestTitle = outTitle;
		return bestHwnd;
	}
}
'@
	}
}

function Test-BitmapContent([System.Drawing.Bitmap] $Bitmap) {
	$width = $Bitmap.Width
	$height = $Bitmap.Height
	$gridN = 16
	$insetX = [Math]::Min([int]($width / 4), [Math]::Max(8, [int]($width * 0.08)))
	$insetY = [Math]::Min([int]($height / 4), [Math]::Max(8, [int]($height * 0.08)))
	$minX = [Math]::Min($width - 1, [Math]::Max(0, $insetX))
	$maxX = [Math]::Max($minX, $width - 1 - $insetX)
	$minY = [Math]::Min($height - 1, [Math]::Max(0, $insetY))
	$maxY = [Math]::Max($minY, $height - 1 - $insetY)

	$sampleCount = $gridN * $gridN
	$signature = New-Object byte[] $sampleCount
	$nonBlack = 0
	$minR = 255; $maxR = 0
	$minG = 255; $maxG = 0
	$minB = 255; $maxB = 0
	$lumSum = 0.0
	$lumSqSum = 0.0
	$idx = 0

	for ($gy = 0; $gy -lt $gridN; $gy++) {
		$y = if ($gridN -gt 1) { $minY + [int][Math]::Round((($maxY - $minY) * $gy) / ($gridN - 1.0)) } else { $minY }
		for ($gx = 0; $gx -lt $gridN; $gx++) {
			$x = if ($gridN -gt 1) { $minX + [int][Math]::Round((($maxX - $minX) * $gx) / ($gridN - 1.0)) } else { $minX }
			$px = $Bitmap.GetPixel($x, $y)
			$r = [int]$px.R
			$g = [int]$px.G
			$b = [int]$px.B
			if ($r -gt 8 -or $g -gt 8 -or $b -gt 8) { $nonBlack++ }
			if ($r -lt $minR) { $minR = $r }; if ($r -gt $maxR) { $maxR = $r }
			if ($g -lt $minG) { $minG = $g }; if ($g -gt $maxG) { $maxG = $g }
			if ($b -lt $minB) { $minB = $b }; if ($b -gt $maxB) { $maxB = $b }
			$lum = (0.299 * $r) + (0.587 * $g) + (0.114 * $b)
			$lumSum += $lum
			$lumSqSum += ($lum * $lum)
			# Quantize to 3-3-2 RGB so minor dithering does not defeat frame stability.
			$signature[$idx] = [byte](($r -band 0xE0) -bor (($g -band 0xE0) -shr 3) -bor ($b -shr 6))
			$idx++
		}
	}

	$lumMean = $lumSum / $sampleCount
	$lumVariance = ($lumSqSum / $sampleCount) - ($lumMean * $lumMean)
	$isNearBlack = ($nonBlack -lt 8)
	$isUniform = ((($maxR - $minR) -le 12 -and ($maxG - $minG) -le 12 -and ($maxB - $minB) -le 12) -or ($lumVariance -lt 16.0))
	return [pscustomobject]@{
		IsBlank = ($isNearBlack -or $isUniform)
		Signature = $signature
	}
}

function Test-FrameSignatureMatch([byte[]] $Left, [byte[]] $Right) {
	if ($null -eq $Left -or $null -eq $Right -or $Left.Length -ne $Right.Length) { return $false }
	$diffCount = 0
	for ($i = 0; $i -lt $Left.Length; $i++) {
		if ($Left[$i] -ne $Right[$i]) {
			$diffCount++
			if ($diffCount -gt 2) { return $false }
		}
	}
	return $true
}

function Convert-BitmapToPngBytes([System.Drawing.Bitmap] $Bitmap) {
	$ms = [IO.MemoryStream]::new()
	try {
		$Bitmap.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
		return $ms.ToArray()
	}
	finally {
		$ms.Dispose()
	}
}

function Wait-Bounded([System.Diagnostics.Process] $Proc, [DateTime] $Deadline, [int] $Milliseconds) {
	$remainingMs = [int][Math]::Floor(($Deadline - [DateTime]::UtcNow).TotalMilliseconds)
	$sleepMs = [Math]::Min($Milliseconds, $remainingMs)
	if ($sleepMs -le 0) { return }
	[void] $Proc.WaitForExit($sleepMs)
}

function Save-WindowScreenshot([IntPtr] $Hwnd, [DateTime] $Deadline, [System.Diagnostics.Process] $Proc) {
	$empty = [pscustomobject]@{
		Captured = $false
		IsBlank = $true
		Method = 'None'
		Width = 0
		Height = 0
		Signature = $null
		PngBytes = $null
	}
	if ($Hwnd -eq [IntPtr]::Zero -or -not [GaeaWindowNative]::IsWindowVisible($Hwnd)) {
		return $empty
	}
	$rect = New-Object GaeaWindowNative+RECT
	if (-not [GaeaWindowNative]::GetWindowRect($Hwnd, [ref]$rect)) {
		return $empty
	}
	$width = $rect.Right - $rect.Left
	$height = $rect.Bottom - $rect.Top
	if ($width -le 0 -or $height -le 0) {
		return $empty
	}

	# Attempt PrintWindow first so occluded windows do not steal focus unnecessarily.
	$bmp = [System.Drawing.Bitmap]::new($width, $height)
	try {
		$g = [System.Drawing.Graphics]::FromImage($bmp)
		try {
			$hdc = $g.GetHdc()
			try {
				# PW_RENDERFULLCONTENT = 2 captures hardware-accelerated WPF/DX windows.
				$pwOk = [GaeaWindowNative]::PrintWindow($Hwnd, $hdc, 2)
			}
			finally {
				$g.ReleaseHdc($hdc)
			}
		}
		finally {
			$g.Dispose()
		}
		if ($pwOk) {
			$sample = Test-BitmapContent $bmp
			if (-not $sample.IsBlank) {
				$pngBytes = Convert-BitmapToPngBytes $bmp
				return [pscustomobject]@{
					Captured = $true
					IsBlank = $false
					Method = 'PrintWindow'
					Width = $width
					Height = $height
					Signature = $sample.Signature
					PngBytes = $pngBytes
				}
			}
		}
	}
	finally {
		$bmp.Dispose()
	}

	# PrintWindow failed or produced a blank frame; restore and capture from screen.
	if ($Proc.HasExited) { return $empty }
	if ([DateTime]::UtcNow -ge $Deadline) { return $empty }
	[GaeaWindowNative]::BringToForeground($Hwnd)
	Wait-Bounded $Proc $Deadline 250
	if ($Proc.HasExited) { return $empty }
	if (-not [GaeaWindowNative]::IsWindowVisible($Hwnd)) { return $empty }

	$rect = New-Object GaeaWindowNative+RECT
	if (-not [GaeaWindowNative]::GetWindowRect($Hwnd, [ref]$rect)) { return $empty }
	$width = $rect.Right - $rect.Left
	$height = $rect.Bottom - $rect.Top
	if ($width -le 0 -or $height -le 0) { return $empty }

	$bmp = [System.Drawing.Bitmap]::new($width, $height)
	try {
		$g = [System.Drawing.Graphics]::FromImage($bmp)
		try {
			$g.CopyFromScreen($rect.Left, $rect.Top, 0, 0, [System.Drawing.Size]::new($width, $height))
		}
		finally {
			$g.Dispose()
		}
		$sample = Test-BitmapContent $bmp
		if (-not $sample.IsBlank) {
			$pngBytes = Convert-BitmapToPngBytes $bmp
			return [pscustomobject]@{
				Captured = $true
				IsBlank = $false
				Method = 'CopyFromScreen'
				Width = $width
				Height = $height
				Signature = $sample.Signature
				PngBytes = $pngBytes
			}
		}
		return [pscustomobject]@{
			Captured = $false
			IsBlank = $true
			Method = 'CopyFromScreen'
			Width = $width
			Height = $height
			Signature = $null
			PngBytes = $null
		}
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

		$timedOut = $false
		$exitCode = $null
		$cliOutput = ''

		if ($Version -eq 2) {
			# Launch in a hidden new console without redirected stdio so Gaea.Swarm.exe
			# gets a valid console handle (matching CREATE_NEW_CONSOLE + SW_HIDE).
			$quotedArgLine = ($rawArgs | ForEach-Object { Format-CliArg $_ }) -join ' '
			$proc = Start-Process -FilePath $install.Executable -ArgumentList $quotedArgLine -WindowStyle Hidden -PassThru
			$result.pid = $proc.Id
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
		}
		else {
			$utf8 = [Text.UTF8Encoding]::new($false)
			$psi = [System.Diagnostics.ProcessStartInfo]::new()
			$psi.FileName = $install.Executable
			$psi.UseShellExecute = $false
			$psi.CreateNoWindow = $true
			$psi.RedirectStandardOutput = $true
			$psi.RedirectStandardError = $true
			$psi.StandardOutputEncoding = $utf8
			$psi.StandardErrorEncoding = $utf8
			foreach ($arg in $rawArgs) { [void] $psi.ArgumentList.Add($arg) }

			$proc = [System.Diagnostics.Process]::new()
			$proc.StartInfo = $psi
			try {
				if (-not $proc.Start()) {
					throw "Could not start '$($install.Executable)'."
				}
				$result.pid = $proc.Id
				$stdoutTask = $proc.StandardOutput.ReadToEndAsync()
				$stderrTask = $proc.StandardError.ReadToEndAsync()
				if (-not $proc.WaitForExit($timeout * 1000)) {
					$timedOut = $true
					Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
					[void] $proc.WaitForExit(5000)
				}
				$exitCode = if ($timedOut) { $null } else { $proc.ExitCode }
				try {
					[void] [System.Threading.Tasks.Task]::WaitAll([System.Threading.Tasks.Task[]]@($stdoutTask, $stderrTask), 5000)
				}
				catch {
				}
				$cliParts = [Collections.Generic.List[string]]::new()
				if ($stdoutTask.IsCompletedSuccessfully -and -not [string]::IsNullOrWhiteSpace($stdoutTask.Result)) {
					$cliParts.Add($stdoutTask.Result.Trim())
				}
				if ($stderrTask.IsCompletedSuccessfully -and -not [string]::IsNullOrWhiteSpace($stderrTask.Result)) {
					$cliParts.Add($stderrTask.Result.Trim())
				}
				if ($cliParts.Count -gt 0) {
					$cliOutput = $cliParts -join "`n"
				}
			}
			finally {
				$proc.Dispose()
			}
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

		if ($Version -eq 3 -and $exitCode -eq 45) {
			$detail = Get-CappedText $cliOutput
			$editionMessage = if (-not [string]::IsNullOrWhiteSpace($detail)) {
				"Gaea 3 Swarm exited with code 45 (edition-gated): $detail"
			}
			else {
				'Gaea 3 Swarm exited with code 45 (CLI export requires Professional Edition).'
			}
			Complete-GaeaRun 2 'blocked' 'swarm.edition-gated' $editionMessage
		}

		if ($exitCode -eq 0) {
			Complete-GaeaRun 0 'pass' 'ok' "Gaea $Version Swarm completed with $($produced.Count) produced file(s)."
		}

		$failMessage = "Gaea $Version Swarm exited with code $exitCode."
		if ($Version -eq 3 -and -not [string]::IsNullOrWhiteSpace($cliOutput)) {
			$failMessage = "$failMessage $(Get-CappedText $cliOutput)"
		}
		Complete-GaeaRun 1 'error' 'swarm.failed' $failMessage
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
			$winTitle = ''
			$terrainLeaf = [IO.Path]::GetFileName($resolvedTerrain)
			$terrainLoadPattern = "Loading Baked Cache|Opening\s+.*$([regex]::Escape($terrainLeaf))"
			$windowReadyAt = $null
			$logWaitCapAt = $null
			$phase1Ready = $false

			# Phase 1: wait for a non-splash main window and terrain-load log milestone.
			while ([DateTime]::UtcNow -lt $deadline) {
				if ($proc.HasExited) { break }
				$proc.Refresh()
				$candidateHwnd = [GaeaWindowNative]::FindLargestVisibleWindow($proc.Id, [ref]$winW, [ref]$winH, [ref]$winTitle)
				if ($candidateHwnd -ne [IntPtr]::Zero -and $winW -ge 400 -and $winH -ge 300) {
					$hwnd = $candidateHwnd
					$mainWindowTitle = if (-not [string]::IsNullOrWhiteSpace($winTitle)) { $winTitle } else { $proc.MainWindowTitle }
					if ($null -eq $windowReadyAt) {
						$windowReadyAt = [DateTime]::UtcNow
						$remainingSec = [Math]::Max(0.0, ($deadline - $windowReadyAt).TotalSeconds)
						$logWaitCapAt = $windowReadyAt.AddSeconds([Math]::Min(15.0, $remainingSec * 0.5))
					}
					$liveLogPath = Find-PostLaunchLog $logRoot $beforeLogs $false
					$liveLogTail = Read-LogTail $liveLogPath
					if (($liveLogTail -imatch $terrainLoadPattern) -or ([DateTime]::UtcNow -ge $logWaitCapAt)) {
						$phase1Ready = $true
						break
					}
				}
				else {
					$mainWindowTitle = $proc.MainWindowTitle
				}
				Wait-Bounded $proc $deadline 500
			}

			# Phase 2: allow cook start, then wait for CPU quiescence and 2 consecutive stable non-blank frames.
			if ($phase1Ready -and -not $proc.HasExited -and [DateTime]::UtcNow -lt $deadline) {
				Wait-Bounded $proc $deadline 2000
				if (-not $proc.HasExited -and [DateTime]::UtcNow -lt $deadline) {
					$proc.Refresh()
					$prevCpuSec = $null
					try {
						$prevCpuSec = $proc.TotalProcessorTime.TotalSeconds
					}
					catch [InvalidOperationException] {
						if ($proc.HasExited) { $prevCpuSec = $null } else { throw }
					}
					$prevSampleAt = [DateTime]::UtcNow
					$prevSignature = $null

					while ($null -ne $prevCpuSec -and [DateTime]::UtcNow -lt $deadline) {
						Wait-Bounded $proc $deadline 1000
						if ($proc.HasExited -or [DateTime]::UtcNow -ge $deadline) { break }
						$proc.Refresh()
						$currCpuSec = $null
						try {
							$currCpuSec = $proc.TotalProcessorTime.TotalSeconds
						}
						catch [InvalidOperationException] {
							if ($proc.HasExited) { break } else { throw }
						}
						$now = [DateTime]::UtcNow
						$elapsedSec = [Math]::Max(0.1, ($now - $prevSampleAt).TotalSeconds)
						$cpuDeltaPerSec = ($currCpuSec - $prevCpuSec) / $elapsedSec
						$prevCpuSec = $currCpuSec
						$prevSampleAt = $now

						$refreshedHwnd = [GaeaWindowNative]::FindLargestVisibleWindow($proc.Id, [ref]$winW, [ref]$winH, [ref]$winTitle)
						if ($refreshedHwnd -eq [IntPtr]::Zero -or $winW -lt 400 -or $winH -lt 300) {
							$prevSignature = $null
							continue
						}
						$hwnd = $refreshedHwnd
						if (-not [string]::IsNullOrWhiteSpace($winTitle)) { $mainWindowTitle = $winTitle }

						# Multi-core terrain cooking exceeds 1 CPU-sec/sec; Gaea 3's idle 3D viewport loop sits around 0.3-0.5.
						if ($cpuDeltaPerSec -ge 0.85) {
							$prevSignature = $null
							continue
						}

						$shot = Save-WindowScreenshot -Hwnd $hwnd -Deadline $deadline -Proc $proc
						if ($proc.HasExited) { break }
						if ($shot.Captured -and -not $shot.IsBlank) {
							if ($null -ne $prevSignature -and (Test-FrameSignatureMatch $prevSignature $shot.Signature)) {
								[IO.File]::WriteAllBytes($screenshotPath, $shot.PngBytes)
								$captured = $true
								$captureWidth = $shot.Width
								$captureHeight = $shot.Height
								break
							}
							$prevSignature = $shot.Signature
						}
						else {
							$prevSignature = $null
						}
					}
				}
			}

			if (-not $captured -and -not $proc.HasExited -and [DateTime]::UtcNow -ge $deadline) {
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
