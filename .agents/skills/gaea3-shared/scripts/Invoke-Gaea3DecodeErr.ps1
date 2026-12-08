# Strictly read-only Gaea 3 log decoder: locates the newest UI or Swarm log
# under %LOCALAPPDATA%\QuadSpinner\Gaea\3.0\Logs (or an explicit -LogPath /
# -Blob), extracts the Serilog version banner, and decodes plain-text and
# base64+gzip ERR payloads without invoking Gaea binaries or writing files.
[CmdletBinding()]
param(
	[switch] $Latest,
	[Alias('Swarm')]
	[switch] $LatestSwarm,
	[string] $LogPath = '',
	[string] $Blob = '',
	[string] $LogDir = '',
	[switch] $Full
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

function Decode-Gaea3ErrBlob {
	param(
		[Parameter(Mandatory)]
		[string] $Payload
	)

	$raw = [Convert]::FromBase64String($Payload)
	if ($raw.Length -lt 14) {
		throw "Blob too short ($($raw.Length) bytes; need >= 14)."
	}
	if ($raw[4] -ne 0x1F -or $raw[5] -ne 0x8B) {
		throw 'Missing gzip header magic (expected 1F 8B at offset 4).'
	}

	# Payload layout: <4-byte LE uncompressed length><10-byte gzip header><raw deflate stream>.
	# Decompress raw deflate from offset 14 to skip truncated or padded gzip footers.
	$inputStream = $null
	$deflateStream = $null
	$outputStream = $null
	try {
		$inputStream = [IO.MemoryStream]::new($raw, 14, $raw.Length - 14, $false)
		$deflateStream = [IO.Compression.DeflateStream]::new(
			$inputStream,
			[IO.Compression.CompressionMode]::Decompress,
			$true
		)
		$outputStream = [IO.MemoryStream]::new()
		$deflateStream.CopyTo($outputStream)
		$utf8 = [Text.UTF8Encoding]::new($false, $false)
		return $utf8.GetString($outputStream.ToArray())
	}
	finally {
		if ($null -ne $outputStream) { $outputStream.Dispose() }
		if ($null -ne $deflateStream) { $deflateStream.Dispose() }
		if ($null -ne $inputStream) { $inputStream.Dispose() }
	}
}

function Format-Gaea3ErrText {
	param(
		[Parameter(Mandatory)]
		[AllowEmptyString()]
		[string] $Text,
		[switch] $IncludeFull
	)

	if ($IncludeFull) {
		return $Text
	}
	$lines = $Text -split "\r?\n"
	$out = [System.Collections.Generic.List[string]]::new()
	foreach ($line in $lines) {
		if ($line.TrimStart().StartsWith('at ', [StringComparison]::Ordinal)) {
			$out.Add('   ... (stack trace omitted; pass -Full to see it)')
			break
		}
		$out.Add($line)
	}
	return ($out -join "`n")
}

function Find-Gaea3LatestLog {
	param(
		[Parameter(Mandatory)]
		[string] $Directory,
		[bool] $IsSwarm
	)

	if (-not (Test-Path -LiteralPath $Directory -PathType Container)) {
		throw "Gaea 3 log directory not found: '$Directory'. Gaea 3 writes logs under %LOCALAPPDATA%\QuadSpinner\Gaea\3.0\Logs."
	}
	$candidates = Get-ChildItem -LiteralPath $Directory -Filter '*.txt' -File | Where-Object {
		($_.Name.IndexOf('swarm', [StringComparison]::OrdinalIgnoreCase) -ge 0) -eq $IsSwarm
	} | Sort-Object -Property @(
		@{ Expression = 'LastWriteTimeUtc'; Descending = $true },
		@{ Expression = 'Name'; Descending = $true }
	)
	$first = $candidates | Select-Object -First 1
	if ($null -eq $first) {
		$kind = if ($IsSwarm) { 'Swarm' } else { 'UI' }
		throw "No $kind log files (*.txt) found in '$Directory'."
	}
	return $first.FullName
}

function Read-Gaea3LogLines {
	param(
		[Parameter(Mandatory)]
		[string] $Path
	)

	$lines = [System.Collections.Generic.List[string]]::new()
	$fs = $null
	$reader = $null
	try {
		$fs = [IO.FileStream]::new(
			$Path,
			[IO.FileMode]::Open,
			[IO.FileAccess]::Read,
			[IO.FileShare]::ReadWrite
		)
		$reader = [IO.StreamReader]::new($fs, [Text.UTF8Encoding]::new($false, $false), $true)
		while ($null -ne ($line = $reader.ReadLine())) {
			$lines.Add($line)
		}
	}
	finally {
		if ($null -ne $reader) { $reader.Dispose() }
		if ($null -ne $fs) { $fs.Dispose() }
	}
	return , [string[]]$lines.ToArray()
}

try {
	$sourceCount = 0
	if ($Latest) { $sourceCount++ }
	if ($LatestSwarm) { $sourceCount++ }
	if (-not [string]::IsNullOrWhiteSpace($LogPath)) { $sourceCount++ }
	if (-not [string]::IsNullOrWhiteSpace($Blob)) { $sourceCount++ }

	if ($sourceCount -gt 1) {
		[Console]::Error.WriteLine('Error: Specify at most one of -Latest, -LatestSwarm (-Swarm), -LogPath, or -Blob.')
		exit 1
	}

	if (-not [string]::IsNullOrWhiteSpace($Blob)) {
		try {
			$decoded = Decode-Gaea3ErrBlob -Payload $Blob.Trim()
		}
		catch {
			[Console]::Error.WriteLine("Error: Failed to decode -Blob payload: $($_.Exception.Message)")
			exit 1
		}
		[Console]::Out.WriteLine((Format-Gaea3ErrText -Text $decoded -IncludeFull:$Full))
		exit 0
	}

	if ($sourceCount -eq 0) {
		$Latest = $true
	}

	$targetLogPath = $LogPath
	if ($Latest -or $LatestSwarm) {
		$resolvedLogDir = $LogDir
		if ([string]::IsNullOrWhiteSpace($resolvedLogDir)) {
			if ([string]::IsNullOrWhiteSpace($env:LOCALAPPDATA)) {
				[Console]::Error.WriteLine('Error: LOCALAPPDATA is not set; pass -LogDir or -LogPath explicitly.')
				exit 1
			}
			$resolvedLogDir = Join-Path $env:LOCALAPPDATA 'QuadSpinner\Gaea\3.0\Logs'
		}
		$targetLogPath = Find-Gaea3LatestLog -Directory $resolvedLogDir -IsSwarm:$LatestSwarm.IsPresent
	}
	else {
		$targetLogPath = [IO.Path]::GetFullPath($targetLogPath)
		if (-not (Test-Path -LiteralPath $targetLogPath -PathType Leaf)) {
			[Console]::Error.WriteLine("Error: Log file not found: '$targetLogPath'.")
			exit 1
		}
	}

	$lines = Read-Gaea3LogLines -Path $targetLogPath
	$versionBanner = $null
	$wrnCount = 0
	$errEntries = [System.Collections.Generic.List[object]]::new()

	foreach ($line in $lines) {
		if ([string]::IsNullOrWhiteSpace($line)) { continue }

		if ($line -cmatch '^\[([\d:.]+)\s+(INF|WRN|ERR)\]\s*(.*)$') {
			$ts = $Matches[1]
			$level = $Matches[2]
			$msg = $Matches[3].Trim()
			if ($level -ceq 'INF') {
				if ($null -eq $versionBanner -and $msg -cmatch '^Version\s+\S+') {
					$versionBanner = $msg
				}
			}
			elseif ($level -ceq 'WRN') {
				$wrnCount++
			}
			elseif ($level -ceq 'ERR') {
				if (-not [string]::IsNullOrEmpty($msg)) {
					$errEntries.Add([pscustomobject]@{
						Timestamp = $ts
						Payload = $msg
					})
				}
			}
		}
	}

	[Console]::Out.WriteLine("# Log: $targetLogPath")
	if ($null -ne $versionBanner) {
		[Console]::Out.WriteLine("# $versionBanner")
	}
	if ($lines.Length -eq 0) {
		[Console]::Out.WriteLine('# Log file is empty (0 lines, 0 ERR).')
		exit 0
	}
	if ($wrnCount -gt 0) {
		[Console]::Out.WriteLine("# Warnings: $wrnCount")
	}
	if ($errEntries.Count -eq 0) {
		[Console]::Out.WriteLine('# No ERR lines found in this log.')
		exit 0
	}

	[Console]::Out.WriteLine("# ERR entries: $($errEntries.Count)")
	for ($i = 0; $i -lt $errEntries.Count; $i++) {
		$entry = $errEntries[$i]
		if ($i -gt 0) {
			[Console]::Out.WriteLine('---')
		}
		[Console]::Out.WriteLine("# [$($entry.Timestamp)]")
		$decoded = $null
		try {
			$decoded = Decode-Gaea3ErrBlob -Payload $entry.Payload
		}
		catch {
			$decoded = $null
		}
		if ($null -ne $decoded) {
			[Console]::Out.WriteLine((Format-Gaea3ErrText -Text $decoded -IncludeFull:$Full))
		}
		else {
			[Console]::Out.WriteLine($entry.Payload)
		}
	}
	exit 0
}
catch {
	[Console]::Error.WriteLine("Error: $($_.Exception.Message)")
	exit 1
}
