# Bounded wait for a daemon launch receipt file written by Invoke-HarnessLaunch.ps1.
# Returns exit 0 with the validated launch receipt JSON once present and valid, exit 2 on timeout,
# or exit 1 on an invalid path or internal error.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $ReceiptPath,
	# The default exceeds $NamedMutexWaitSeconds in AgentScriptCommon.psm1 and $PingTimeoutSeconds in
	# Invoke-HarnessLaunch.ps1 together, the two waits a launch can spend before it writes its receipt.
	[ValidateRange(1, 600)][int] $TimeoutSeconds = 390,
	[ValidateRange(10, 5000)][int] $PollMilliseconds = 250
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$MaximumMessageLength = 256
$utf8 = [Text.UTF8Encoding]::new($false)

function Limit-Text([string] $Value, [int] $Maximum) {
	$normalized = ([string]$Value).Trim()
	if ($normalized.Length -le $Maximum) { return $normalized }
	return $normalized.Substring(0, $Maximum - 3) + '...'
}

function Complete-ReceiptWait([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message, [int] $ElapsedMilliseconds = 0, $ReceiptElement = $null) {
	$buffer = [IO.MemoryStream]::new()
	$writerOptions = [Text.Json.JsonWriterOptions]@{
		Encoder = [Text.Encodings.Web.JavaScriptEncoder]::UnsafeRelaxedJsonEscaping
	}
	$writer = [Text.Json.Utf8JsonWriter]::new($buffer, $writerOptions)
	try {
		$writer.WriteStartObject()
		$writer.WriteString('schemaVersion', 'broken-engine-harness-receipt-wait/v1')
		$writer.WriteString('status', $Status)
		$writer.WriteString('code', $Code)
		$writer.WriteString('message', (Limit-Text $Message $MaximumMessageLength))
		$writer.WriteString('receiptPath', $ReceiptPath)
		$writer.WriteNumber('timeoutSeconds', $TimeoutSeconds)
		$writer.WriteNumber('elapsedMilliseconds', $ElapsedMilliseconds)
		$writer.WritePropertyName('receipt')
		if ($null -ne $ReceiptElement) {
			$ReceiptElement.WriteTo($writer)
		}
		else {
			$writer.WriteNullValue()
		}
		$writer.WriteEndObject()
		$writer.Flush()
		$bytes = $buffer.ToArray()
	}
	finally {
		$writer.Dispose()
		$buffer.Dispose()
	}
	$stdout = [Console]::OpenStandardOutput()
	$stdout.Write($bytes, 0, $bytes.Length)
	$stdout.Flush()
	exit $ExitCode
}

try {
	if (-not [IO.Path]::IsPathFullyQualified($ReceiptPath)) {
		Complete-ReceiptWait 1 'error' 'receipt.path-invalid' "ReceiptPath must be fully qualified: '$ReceiptPath'."
	}

	$timeoutMilliseconds = [long]$TimeoutSeconds * 1000L
	$stopwatch = [Diagnostics.Stopwatch]::StartNew()
	$lastError = $null
	while ($true) {
		if ($stopwatch.ElapsedMilliseconds -ge $timeoutMilliseconds) {
			$detail = if ($lastError) { " Last error: $lastError" } else { '' }
			Complete-ReceiptWait 2 'blocked' 'receipt.timeout' "Launch receipt did not arrive at '$ReceiptPath' within $TimeoutSeconds s.$detail" ([int]$stopwatch.ElapsedMilliseconds)
		}
		try {
			if (Test-Path -LiteralPath $ReceiptPath -PathType Leaf) {
				$raw = [IO.File]::ReadAllText($ReceiptPath, $utf8)
				if (-not [string]::IsNullOrWhiteSpace($raw)) {
					$doc = [Text.Json.JsonDocument]::Parse($raw)
					try {
						$root = $doc.RootElement
						$schemaProp = [Text.Json.JsonElement]::new()
						$statusProp = [Text.Json.JsonElement]::new()
						$codeProp = [Text.Json.JsonElement]::new()
						$isValid = $root.ValueKind -eq [Text.Json.JsonValueKind]::Object -and
							$root.TryGetProperty('schemaVersion', [ref]$schemaProp) -and
							$schemaProp.ValueKind -eq [Text.Json.JsonValueKind]::String -and
							$schemaProp.GetString() -ceq 'broken-engine-harness-launch/v1' -and
							$root.TryGetProperty('status', [ref]$statusProp) -and
							$statusProp.ValueKind -eq [Text.Json.JsonValueKind]::String -and
							-not [string]::IsNullOrWhiteSpace($statusProp.GetString()) -and
							$root.TryGetProperty('code', [ref]$codeProp) -and
							$codeProp.ValueKind -eq [Text.Json.JsonValueKind]::String -and
							-not [string]::IsNullOrWhiteSpace($codeProp.GetString())
						if ($isValid) {
							$elapsed = $stopwatch.ElapsedMilliseconds
							if ($elapsed -ge $timeoutMilliseconds) {
								Complete-ReceiptWait 2 'blocked' 'receipt.timeout' "Launch receipt did not arrive at '$ReceiptPath' within $TimeoutSeconds s." ([int]$elapsed)
							}
							Complete-ReceiptWait 0 'pass' 'ok' "Launch receipt arrived at '$ReceiptPath'." ([int]$elapsed) $root
						}
						$lastError = "Receipt JSON does not match schemaVersion 'broken-engine-harness-launch/v1' with non-empty status and code."
					}
					finally {
						$doc.Dispose()
					}
				}
			}
		}
		catch {
			$lastError = $_.Exception.Message
		}
		$remaining = $timeoutMilliseconds - $stopwatch.ElapsedMilliseconds
		if ($remaining -le 0) {
			$detail = if ($lastError) { " Last error: $lastError" } else { '' }
			Complete-ReceiptWait 2 'blocked' 'receipt.timeout' "Launch receipt did not arrive at '$ReceiptPath' within $TimeoutSeconds s.$detail" ([int]$stopwatch.ElapsedMilliseconds)
		}
		$sleepMilliseconds = [int][Math]::Min([long]$PollMilliseconds, $remaining)
		Start-Sleep -Milliseconds $sleepMilliseconds
	}
}
catch {
	Complete-ReceiptWait 1 'error' 'internal.error' $_.Exception.Message
}
