# Capture one or more ModelViewer PNGs without showing or activating the viewer: start the Debug viewer hidden
# in agent mode on loopback port 27103 with a fresh app-data directory, verify PID ownership and wait for
# initial streaming via status, optionally enter autonomous flight, capture requested orbit/check-view/animation
# frames over the length-prefixed JSON channel, and close cleanly via quit with exact-PID fallback.
# The viewer binds loopback port 27103 and takes no harness lock, but shares every game client's native mutex.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $RepositoryRoot,
	# Absolute and must not exist; the script creates it, so the viewer starts from compiled defaults.
	[Parameter(Mandatory)][string] $AppDataDirectory,
	[ValidateNotNullOrEmpty()][string] $ModelPath,
	[switch] $Flight,
	[switch] $CheckView,
	[ValidateNotNullOrEmpty()][string] $DataDirectory,
	[ValidateSet('top-down', 'three-quarter', 'side', 'front')][string[]] $Views,
	[ValidateNotNullOrEmpty()][string] $OutputDirectory,
	[ValidateNotNullOrEmpty()][string] $Animation,
	[double[]] $AnimationTimes,
	[double[]] $AnimationFractions
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$MaximumMessageLength = 256
# Matches AgentCommandServer::kiMaximumRequestBytes (1 MiB) and kiMaximumResponseBytes (16 MiB).
$MaximumRequestBytes = 1048576
$MaximumResponseBytes = 16777216
# Launch through capture completion, sized for a Debug cold start on a fresh app-data directory.
$CaptureTimeoutSeconds = 180
# Covers the longest leg across one cell at the body's cruise speed.
$FlightSeconds = 60
if ($Flight) { $CaptureTimeoutSeconds += $FlightSeconds }
$CheckViewSize = '3840x2160'
# Names the viewer's capture command parses; each says where the nose points, north being up in the picture.
$CheckViews = @('check-east', 'check-north', 'check-west', 'check-south')
$CloseTimeoutSeconds = 60
$PollMilliseconds = 250
# Dedicated loopback port for ModelViewer agent mode, clear of Invoke-HarnessLaunch.ps1's server and client $RolePorts.
$AgentPort = 27103
$WindowClass = 'Broken Engine Model Viewer'
$Utf8NoBom = [Text.UTF8Encoding]::new($false)
$CodeExits = @{
	'ok' = 0
	'capture.failed' = 1
	'internal.error' = 1
	'capture.executable-missing' = 2
	'capture.mutex-held' = 2
	'capture.timeout' = 2
	'process.unexpected-exit' = 2
	'close.forced' = 2
}

$result = [ordered]@{
	schemaVersion = 'broken-engine-model-viewer-capture/v3'
	status = 'error'
	code = 'internal.error'
	message = 'ModelViewer capture did not run.'
	pid = $null
	exitCode = $null
	dataDirectory = $null
	modelPath = $null
	captures = [Collections.Generic.List[object]]::new()
	windowVisible = $false
	logFile = $null
	crashReports = @()
}

function Limit-Text([string] $Value, [int] $Maximum) {
	$normalized = ([string]$Value).Trim()
	if ($normalized.Length -le $Maximum) { return $normalized }
	return $normalized.Substring(0, $Maximum - 3) + '...'
}

function Complete-ModelViewerCapture([string] $Code, [string] $Message) {
	$exitCode = $CodeExits[$Code]
	$result.status = @('pass', 'error', 'blocked')[$exitCode]
	$result.code = $Code
	$result.message = Limit-Text $Message $MaximumMessageLength
	[Console]::Out.Write(($result | ConvertTo-Json -Depth 8 -Compress))
	exit $exitCode
}

function New-Outcome([string] $Code, [string] $Message) {
	return [pscustomobject]@{ Code = $Code; Message = $Message }
}

function Test-JsonProperty($Object, [string] $Name) {
	return $null -ne $Object -and $null -ne $Object.PSObject.Properties[$Name]
}

function Get-JsonField($Object, [string] $Name) {
	if (Test-JsonProperty $Object $Name) { return $Object.PSObject.Properties[$Name].Value }
	return $null
}

function Format-QuotedArgument([string] $Value) {
	return '"' + ($Value -replace '(\\+)$', '$1$1') + '"'
}

function Find-ViewerWindow([int] $ProcessId) {
	$candidate = [IntPtr]::Zero
	while ($true) {
		# NullString: PowerShell would pass $null to a string parameter as '', matching only untitled windows.
		$candidate = [BrokenEngineHarness.ModelViewerWindow]::FindWindowEx([IntPtr]::Zero, $candidate, $WindowClass, [NullString]::Value)
		if ($candidate -eq [IntPtr]::Zero) { return [IntPtr]::Zero }
		$ownerId = [uint32]0
		[void][BrokenEngineHarness.ModelViewerWindow]::GetWindowThreadProcessId($candidate, [ref]$ownerId)
		if ($ownerId -eq $ProcessId) { return $candidate }
	}
}

function Update-WindowVisibility([int] $ProcessId) {
	if ($script:Window -eq [IntPtr]::Zero) {
		$script:Window = Find-ViewerWindow $ProcessId
	}
	if ($script:Window -ne [IntPtr]::Zero -and [BrokenEngineHarness.ModelViewerWindow]::IsWindowVisible($script:Window)) {
		$result.windowVisible = $true
	}
}

function Get-DeadlineOutcome {
	return New-Outcome 'capture.timeout' "The capture did not finish within $CaptureTimeoutSeconds s."
}

function Get-ExitOutcome($Process) {
	return New-Outcome 'process.unexpected-exit' "The viewer exited with code $($Process.ExitCode) before the capture finished."
}

function Get-SanitizedClipSegment([string] $ClipName) {
	$safe = [regex]::Replace($ClipName, '[^A-Za-z0-9._-]+', '_')
	$safe = $safe.Trim('_', '.')
	if ($safe.Length -gt 64) { $safe = $safe.Substring(0, 64).TrimEnd('_', '.') }
	if ([string]::IsNullOrEmpty($safe)) { return 'clip' }
	return $safe
}

function Get-CaptureEntries(
	[string] $TargetOutputDirectory,
	[bool] $UseDefaultFilename,
	[object[]] $CaptureViews,
	[object[]] $AnimationSamples,
	[bool] $HasAnimation,
	[string] $AnimationName
) {
	$entries = [Collections.Generic.List[object]]::new()
	$usedPaths = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
	$safeClip = if ($HasAnimation) { Get-SanitizedClipSegment $AnimationName } else { '' }
	foreach ($view in $CaptureViews) {
		$viewLabel = if ($null -eq $view) { 'flight' } else { [string]$view }
		foreach ($sample in $AnimationSamples) {
			if ($UseDefaultFilename) {
				$baseName = 'viewer_1'
			}
			elseif (-not $HasAnimation) {
				$baseName = $viewLabel
			}
			elseif ($sample.Mode -ceq 'time') {
				$msValue = [Math]::Round($sample.Value * 1000.0)
				if ([double]::IsFinite($msValue) -and $msValue -lt [double][int64]::MaxValue) {
					$ms = [int64]$msValue
					$baseName = "${viewLabel}_${safeClip}_t${ms}ms"
				}
				else {
					$secLabel = $sample.Value.ToString('G17', [Globalization.CultureInfo]::InvariantCulture).Replace('+', '').ToLowerInvariant()
					$baseName = "${viewLabel}_${safeClip}_t${secLabel}s"
				}
			}
			else {
				$permille = [int64][Math]::Round($sample.Value * 1000.0)
				$baseName = "${viewLabel}_${safeClip}_f${permille}"
			}
			$candidatePath = Join-Path $TargetOutputDirectory "$baseName.png"
			$suffix = 2
			while ((Test-Path -LiteralPath $candidatePath) -or (-not $usedPaths.Add($candidatePath))) {
				$candidatePath = Join-Path $TargetOutputDirectory "${baseName}_${suffix}.png"
				$suffix++
			}
			$params = [ordered]@{ path = $candidatePath }
			if ($null -ne $view) { $params['view'] = [string]$view }
			if ($HasAnimation) {
				$params['animation'] = $AnimationName
				if ($sample.Mode -ceq 'time') { $params['animationTime'] = $sample.Value }
				elseif ($sample.Mode -ceq 'fraction') { $params['animationFraction'] = $sample.Value }
			}
			$entries.Add($params)
		}
	}
	return $entries
}

function Connect-ViewerAgent([Diagnostics.Process] $Process, [Diagnostics.Stopwatch] $Clock, [TimeSpan] $Deadline) {
	while ($true) {
		if ($Process.HasExited) { return [pscustomobject]@{ Client = $null; Outcome = (Get-ExitOutcome $Process) } }
		$remainingMs = [int][Math]::Floor(($Deadline - $Clock.Elapsed).TotalMilliseconds)
		if ($remainingMs -le 0) {
			return [pscustomobject]@{ Client = $null; Outcome = (New-Outcome 'capture.timeout' "Could not connect to ModelViewer agent port $AgentPort within $CaptureTimeoutSeconds s.") }
		}
		$client = [Net.Sockets.TcpClient]::new()
		$client.NoDelay = $true
		$cts = [Threading.CancellationTokenSource]::new()
		try {
			$cts.CancelAfter([Math]::Min($remainingMs, 1000))
			[void]$client.ConnectAsync([Net.IPAddress]::Loopback, $AgentPort, $cts.Token).GetAwaiter().GetResult()
			return [pscustomobject]@{ Client = $client; Outcome = $null }
		}
		catch {
			$client.Dispose()
			if ($Process.HasExited) { return [pscustomobject]@{ Client = $null; Outcome = (Get-ExitOutcome $Process) } }
			$remainingAfter = [int][Math]::Floor(($Deadline - $Clock.Elapsed).TotalMilliseconds)
			if ($remainingAfter -le 0) {
				return [pscustomobject]@{ Client = $null; Outcome = (New-Outcome 'capture.timeout' "Could not connect to ModelViewer agent port $AgentPort within $CaptureTimeoutSeconds s.") }
			}
			Start-Sleep -Milliseconds ([Math]::Min($PollMilliseconds, $remainingAfter))
		}
		finally {
			$cts.Dispose()
		}
	}
}

function Write-ExactBytes([Net.Sockets.NetworkStream] $Stream, [byte[]] $Buffer, [Diagnostics.Stopwatch] $Clock, [TimeSpan] $Deadline) {
	$remainingMs = [int][Math]::Floor(($Deadline - $Clock.Elapsed).TotalMilliseconds)
	if ($remainingMs -le 0) {
		return [pscustomobject]@{ Ok = $false; TimedOut = $true; Error = 'Timed out writing request frame.' }
	}
	$cts = [Threading.CancellationTokenSource]::new()
	try {
		$cts.CancelAfter($remainingMs)
		[void]$Stream.WriteAsync($Buffer, 0, $Buffer.Length, $cts.Token).GetAwaiter().GetResult()
		return [pscustomobject]@{ Ok = $true; TimedOut = $false; Error = $null }
	}
	catch [OperationCanceledException] {
		return [pscustomobject]@{ Ok = $false; TimedOut = $true; Error = 'Timed out writing request frame.' }
	}
	catch {
		if ($cts.IsCancellationRequested -or $Clock.Elapsed -ge $Deadline) {
			return [pscustomobject]@{ Ok = $false; TimedOut = $true; Error = 'Timed out writing request frame.' }
		}
		return [pscustomobject]@{ Ok = $false; TimedOut = $false; Error = $_.Exception.Message }
	}
	finally {
		$cts.Dispose()
	}
}

function Read-ExactBytes([Net.Sockets.NetworkStream] $Stream, [byte[]] $Buffer, [Diagnostics.Stopwatch] $Clock, [TimeSpan] $Deadline) {
	$offset = 0
	while ($offset -lt $Buffer.Length) {
		$remainingMs = [int][Math]::Floor(($Deadline - $Clock.Elapsed).TotalMilliseconds)
		if ($remainingMs -le 0) {
			return [pscustomobject]@{ Ok = $false; TimedOut = $true; Error = 'Timed out reading response frame.' }
		}
		$cts = [Threading.CancellationTokenSource]::new()
		try {
			$cts.CancelAfter($remainingMs)
			$read = $Stream.ReadAsync($Buffer, $offset, $Buffer.Length - $offset, $cts.Token).GetAwaiter().GetResult()
			if ($read -le 0) {
				return [pscustomobject]@{ Ok = $false; TimedOut = $false; Error = 'Connection closed before response completed.' }
			}
			$offset += $read
		}
		catch [OperationCanceledException] {
			return [pscustomobject]@{ Ok = $false; TimedOut = $true; Error = 'Timed out reading response frame.' }
		}
		catch {
			if ($cts.IsCancellationRequested -or $Clock.Elapsed -ge $Deadline) {
				return [pscustomobject]@{ Ok = $false; TimedOut = $true; Error = 'Timed out reading response frame.' }
			}
			return [pscustomobject]@{ Ok = $false; TimedOut = $false; Error = $_.Exception.Message }
		}
		finally {
			$cts.Dispose()
		}
	}
	return [pscustomobject]@{ Ok = $true; TimedOut = $false; Error = $null }
}

function Resolve-TransportFailure([string] $Command, $IoResult, [Diagnostics.Stopwatch] $Clock, [TimeSpan] $Deadline, [Diagnostics.Process] $Process) {
	if ($IoResult.TimedOut) { return Get-DeadlineOutcome }
	if ($Command -cne 'quit' -and -not $Process.HasExited) {
		$remainingMs = [int][Math]::Floor(($Deadline - $Clock.Elapsed).TotalMilliseconds)
		if ($remainingMs -gt 0) { [void]$Process.WaitForExit([Math]::Min(250, $remainingMs)) }
	}
	if ($Process.HasExited) { return Get-ExitOutcome $Process }
	return New-Outcome 'capture.failed' "Agent transport failed during '$Command': $($IoResult.Error)"
}

function Invoke-AgentCommand(
	[string] $Command,
	[Collections.IDictionary] $Params,
	[Diagnostics.Stopwatch] $Clock,
	[TimeSpan] $Deadline,
	[Diagnostics.Process] $Process
) {
	$script:NextRequestId++
	$requestId = $script:NextRequestId
	$requestJson = [ordered]@{ id = $requestId; cmd = $Command; params = $Params } | ConvertTo-Json -Depth 8 -Compress
	$payloadBytes = $Utf8NoBom.GetBytes($requestJson)
	if ($payloadBytes.Length -gt $MaximumRequestBytes) {
		return [pscustomobject]@{ Ok = $false; Result = $null; Outcome = (New-Outcome 'capture.failed' "Request '$Command' exceeded $MaximumRequestBytes bytes.") }
	}
	$lengthBytes = [BitConverter]::GetBytes([uint32]$payloadBytes.Length)
	if (-not [BitConverter]::IsLittleEndian) { [Array]::Reverse($lengthBytes) }
	$frame = [byte[]]::new(4 + $payloadBytes.Length)
	[Buffer]::BlockCopy($lengthBytes, 0, $frame, 0, 4)
	[Buffer]::BlockCopy($payloadBytes, 0, $frame, 4, $payloadBytes.Length)

	$stream = $script:TcpClient.GetStream()
	$writeIo = Write-ExactBytes $stream $frame $Clock $Deadline
	if (-not $writeIo.Ok) {
		return [pscustomobject]@{ Ok = $false; Result = $null; Outcome = (Resolve-TransportFailure $Command $writeIo $Clock $Deadline $Process) }
	}

	$headerBytes = [byte[]]::new(4)
	$headerIo = Read-ExactBytes $stream $headerBytes $Clock $Deadline
	if (-not $headerIo.Ok) {
		return [pscustomobject]@{ Ok = $false; Result = $null; Outcome = (Resolve-TransportFailure $Command $headerIo $Clock $Deadline $Process) }
	}
	if (-not [BitConverter]::IsLittleEndian) { [Array]::Reverse($headerBytes) }
	$responseLength = [BitConverter]::ToUInt32($headerBytes, 0)
	if ($responseLength -eq 0 -or $responseLength -gt $MaximumResponseBytes) {
		return [pscustomobject]@{ Ok = $false; Result = $null; Outcome = (New-Outcome 'capture.failed' "Agent response length $responseLength is out of range (1..$MaximumResponseBytes).") }
	}

	$responseBytes = [byte[]]::new($responseLength)
	$bodyIo = Read-ExactBytes $stream $responseBytes $Clock $Deadline
	if (-not $bodyIo.Ok) {
		return [pscustomobject]@{ Ok = $false; Result = $null; Outcome = (Resolve-TransportFailure $Command $bodyIo $Clock $Deadline $Process) }
	}

	$response = $null
	try {
		$response = $Utf8NoBom.GetString($responseBytes) | ConvertFrom-Json -Depth 16 -DateKind String
	}
	catch {
		return [pscustomobject]@{ Ok = $false; Result = $null; Outcome = (New-Outcome 'capture.failed' "Agent response for '$Command' was not valid JSON: $($_.Exception.Message)") }
	}

	$responseId = Get-JsonField $response 'id'
	if (($responseId -isnot [int] -and $responseId -isnot [long]) -or [int64]$responseId -ne $requestId) {
		return [pscustomobject]@{ Ok = $false; Result = $null; Outcome = (New-Outcome 'capture.failed' "Agent response id mismatch for '$Command': expected $requestId, got '$responseId'.") }
	}
	$okValue = Get-JsonField $response 'ok'
	if ($okValue -isnot [bool]) {
		return [pscustomobject]@{ Ok = $false; Result = $null; Outcome = (New-Outcome 'capture.failed' "Agent response for '$Command' did not include a boolean ok field.") }
	}
	if (-not $okValue) {
		$errorText = [string](Get-JsonField $response 'error')
		if ([string]::IsNullOrWhiteSpace($errorText)) { $errorText = 'unknown error' }
		$prefix = if ($Command -ceq 'capture') { 'Capture failed' } else { "Command '$Command' failed" }
		return [pscustomobject]@{ Ok = $false; Result = $null; Outcome = (New-Outcome 'capture.failed' "${prefix}: $errorText") }
	}
	return [pscustomobject]@{ Ok = $true; Result = (Get-JsonField $response 'result'); Outcome = $null }
}

function Invoke-ViewerCapture([Diagnostics.Process] $Process, [Diagnostics.Stopwatch] $Clock, [object[]] $CaptureEntries) {
	$deadline = [TimeSpan]::FromSeconds($CaptureTimeoutSeconds)
	$connect = Connect-ViewerAgent $Process $Clock $deadline
	if ($null -ne $connect.Outcome) { return $connect.Outcome }
	$script:TcpClient = $connect.Client

	while ($true) {
		$statusReply = Invoke-AgentCommand -Command 'status' -Params ([ordered]@{}) -Clock $Clock -Deadline $deadline -Process $Process
		if (-not $statusReply.Ok) { return $statusReply.Outcome }
		$statusResult = $statusReply.Result
		if (-not $script:PidVerified) {
			$reportedPid = Get-JsonField $statusResult 'pid'
			if (($reportedPid -isnot [int] -and $reportedPid -isnot [long]) -or [int64]$reportedPid -ne [int64]$Process.Id) {
				# Do not send quit to a port owned by a different process; close socket and clean up only our PID.
				try { $script:TcpClient.Dispose() } catch { }
				$script:TcpClient = $null
				return New-Outcome 'capture.failed' "Agent port $AgentPort answered with PID '$reportedPid' instead of launched PID $($Process.Id)."
			}
			$script:PidVerified = $true
		}
		$initialStreamingDone = Get-JsonField $statusResult 'initialStreamingDone'
		if ($initialStreamingDone -is [bool] -and $initialStreamingDone) {
			$result.dataDirectory = Get-JsonField $statusResult 'dataDirectory'
			$result.modelPath = Get-JsonField $statusResult 'modelPath'
			Update-WindowVisibility $Process.Id
			break
		}
		if ($Process.HasExited) { return Get-ExitOutcome $Process }
		$remainingMs = [int][Math]::Floor(($deadline - $Clock.Elapsed).TotalMilliseconds)
		if ($remainingMs -le 0) {
			return New-Outcome 'capture.timeout' "The viewer did not report initial streaming done within $CaptureTimeoutSeconds s."
		}
		Start-Sleep -Milliseconds ([Math]::Min($PollMilliseconds, $remainingMs))
	}

	if ($Flight) {
		$flightReply = Invoke-AgentCommand -Command 'flight' -Params ([ordered]@{ enabled = $true }) -Clock $Clock -Deadline $deadline -Process $Process
		if (-not $flightReply.Ok) { return $flightReply.Outcome }
		$flightEnd = $Clock.Elapsed + [TimeSpan]::FromSeconds($FlightSeconds)
		while ($Clock.Elapsed -lt $flightEnd) {
			if ($Process.HasExited) { return Get-ExitOutcome $Process }
			$remainingFlightMs = ($flightEnd - $Clock.Elapsed).TotalMilliseconds
			$remainingDeadlineMs = ($deadline - $Clock.Elapsed).TotalMilliseconds
			if ($remainingDeadlineMs -le 0) { return Get-DeadlineOutcome }
			$sleepMs = [int][Math]::Min($PollMilliseconds, [Math]::Max(1, [Math]::Ceiling([Math]::Min($remainingFlightMs, $remainingDeadlineMs))))
			Start-Sleep -Milliseconds $sleepMs
		}
		if ($Process.HasExited) { return Get-ExitOutcome $Process }
	}

	foreach ($entry in $CaptureEntries) {
		$captureReply = Invoke-AgentCommand -Command 'capture' -Params $entry -Clock $Clock -Deadline $deadline -Process $Process
		if (-not $captureReply.Ok) { return $captureReply.Outcome }
		$cap = $captureReply.Result
		$capturedPath = [string](Get-JsonField $cap 'path')
		if ([string]::IsNullOrWhiteSpace($capturedPath) -or -not (Test-Path -LiteralPath $capturedPath -PathType Leaf)) {
			return New-Outcome 'capture.failed' "Capture succeeded without creating PNG '$capturedPath'."
		}
		$hash = (Get-FileHash -LiteralPath $capturedPath -Algorithm SHA256).Hash
		$cameraField = Get-JsonField $cap 'camera'
		$cameraObj = $null
		if ($null -ne $cameraField) {
			$cameraObj = [ordered]@{
				right = @(Get-JsonField $cameraField 'right')
				up = @(Get-JsonField $cameraField 'up')
				toEye = @(Get-JsonField $cameraField 'toEye')
			}
		}
		$result.captures.Add([ordered]@{
			path = $capturedPath
			width = Get-JsonField $cap 'width'
			height = Get-JsonField $cap 'height'
			sha256 = $hash
			view = Get-JsonField $cap 'view'
			camera = $cameraObj
			animation = Get-JsonField $cap 'animation'
			animationIndex = Get-JsonField $cap 'animationIndex'
			animationTime = Get-JsonField $cap 'animationTime'
			animationDuration = Get-JsonField $cap 'animationDuration'
		})
		Update-WindowVisibility $Process.Id
	}

	$count = $result.captures.Count
	$noun = if ($count -eq 1) { 'PNG' } else { 'PNGs' }
	return New-Outcome 'ok' "Captured $count $noun from PID $($Process.Id)."
}

try {
	if (-not [IO.Path]::IsPathRooted($AppDataDirectory)) { throw "AppDataDirectory must be absolute: '$AppDataDirectory'." }

	$sharedScripts = Join-Path $PSScriptRoot '..\..\..\scripts'
	if (-not (Test-Path -LiteralPath (Join-Path $sharedScripts 'AgentScriptCommon.psm1'))) {
		$sharedScripts = Join-Path $PSScriptRoot '..\..\..\..\.agents\scripts'
	}
	Import-Module (Join-Path $sharedScripts 'AgentScriptCommon.psm1') -Force

	$hasDataDirectory = $PSBoundParameters.ContainsKey('DataDirectory')
	$hasViews = $PSBoundParameters.ContainsKey('Views')
	$hasOutputDirectory = $PSBoundParameters.ContainsKey('OutputDirectory')
	$hasAnimation = $PSBoundParameters.ContainsKey('Animation')
	$hasAnimationTimes = $PSBoundParameters.ContainsKey('AnimationTimes')
	$hasAnimationFractions = $PSBoundParameters.ContainsKey('AnimationFractions')

	# Upfront parameter validation fails fast before launching ModelViewer.
	$dataRoot = $null
	if ($hasDataDirectory) {
		$dataRoot = Get-AgentCanonicalPath $DataDirectory
		if (-not (Test-Path -LiteralPath $dataRoot -PathType Container)) {
			Complete-ModelViewerCapture 'capture.failed' "DataDirectory does not exist: '$dataRoot'."
		}
	}
	if ($Flight -and $hasViews) {
		Complete-ModelViewerCapture 'capture.failed' '-Flight and -Views cannot be combined.'
	}
	if ($CheckView -and ($hasViews -or $Flight)) {
		Complete-ModelViewerCapture 'capture.failed' '-CheckView cannot be combined with -Views or -Flight.'
	}
	$normalizedViews = @()
	if ($hasViews) {
		if ($Views.Count -eq 0) {
			Complete-ModelViewerCapture 'capture.failed' '-Views must contain at least one view preset.'
		}
		$normalizedViews = @($Views | ForEach-Object { $_.ToLowerInvariant() })
	}
	if ($hasAnimationTimes -and $hasAnimationFractions) {
		Complete-ModelViewerCapture 'capture.failed' '-AnimationTimes and -AnimationFractions are mutually exclusive.'
	}
	if (($hasAnimationTimes -or $hasAnimationFractions) -and -not $hasAnimation) {
		Complete-ModelViewerCapture 'capture.failed' '-AnimationTimes and -AnimationFractions require -Animation.'
	}
	$animationSamples = [Collections.Generic.List[object]]::new()
	if (-not $hasAnimation) {
		$animationSamples.Add([pscustomobject]@{ Mode = 'rest'; Value = $null })
	}
	elseif ($hasAnimationTimes) {
		if ($AnimationTimes.Count -eq 0) {
			Complete-ModelViewerCapture 'capture.failed' '-AnimationTimes must contain at least one finite non-negative time.'
		}
		foreach ($timeValue in $AnimationTimes) {
			if (-not [double]::IsFinite($timeValue) -or $timeValue -lt 0.0) {
				Complete-ModelViewerCapture 'capture.failed' "Invalid -AnimationTimes value '$timeValue': must be finite and >= 0."
			}
			$animationSamples.Add([pscustomobject]@{ Mode = 'time'; Value = [double]$timeValue })
		}
	}
	elseif ($hasAnimationFractions) {
		if ($AnimationFractions.Count -eq 0) {
			Complete-ModelViewerCapture 'capture.failed' '-AnimationFractions must contain at least one value in [0, 1].'
		}
		foreach ($fractionValue in $AnimationFractions) {
			if (-not [double]::IsFinite($fractionValue) -or $fractionValue -lt 0.0 -or $fractionValue -gt 1.0) {
				Complete-ModelViewerCapture 'capture.failed' "Invalid -AnimationFractions value '$fractionValue': must be finite and in [0, 1]."
			}
			$animationSamples.Add([pscustomobject]@{ Mode = 'fraction'; Value = [double]$fractionValue })
		}
	}
	else {
		$animationSamples.Add([pscustomobject]@{ Mode = 'time'; Value = 0.0 })
	}

	$outputRoot = $null
	if ($hasOutputDirectory) {
		if (-not [IO.Path]::IsPathFullyQualified($OutputDirectory)) {
			Complete-ModelViewerCapture 'capture.failed' "OutputDirectory must be absolute: '$OutputDirectory'."
		}
		$outputRoot = Get-AgentCanonicalPath $OutputDirectory
		if (Test-Path -LiteralPath $outputRoot -PathType Leaf) {
			Complete-ModelViewerCapture 'capture.failed' "OutputDirectory points to an existing file: '$outputRoot'."
		}
	}

	$root = Get-AgentCanonicalPath $RepositoryRoot
	$executable = Join-Path $root 'Projects\ModelViewer\Platforms\VisualStudio2026\Output\ModelViewer.Debug.exe'
	if (-not (Test-Path -LiteralPath $executable -PathType Leaf)) {
		Complete-ModelViewerCapture 'capture.executable-missing' "The ModelViewer Debug executable is missing: '$executable'."
	}

	Add-Type -Namespace BrokenEngineHarness -Name ModelViewerWindow -MemberDefinition @'
[DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr childAfter, string className, string windowName);
[DllImport("user32.dll")]
public static extern uint GetWindowThreadProcessId(IntPtr window, out uint processId);
[DllImport("user32.dll")]
[return: MarshalAs(UnmanagedType.Bool)]
public static extern bool IsWindowVisible(IntPtr window);
'@

	# Canonical paths carry no trailing separator except drive roots, which Format-QuotedArgument escapes.
	$appDataRoot = Get-AgentCanonicalPath $AppDataDirectory
	$logPath = Join-Path $appDataRoot 'ModelViewer.log'
	# No -Force: an existing directory throws here, before any process starts, so the run starts from clean defaults.
	[void](New-Item -ItemType Directory -Path $appDataRoot)

	# The viewer refuses to run beside a holder of its single-instance mutex, another viewer or any game's client, so wait a
	# bounded time for that holder to exit. The capture's own time limit starts only after this wait.
	$heldName = Wait-AgentNamedMutexAbsent (Get-AgentInstanceMutexName 'client')
	if ($null -ne $heldName) {
		Complete-ModelViewerCapture 'capture.mutex-held' "The '$heldName' single-instance mutex, shared by every game, did not become free within the bounded wait: a game client or ModelViewer is already running, so the viewer was not started."
	}

	$targetOutputDirectory = if ($null -ne $outputRoot) { $outputRoot } else { Join-Path $appDataRoot 'Screenshots' }
	[void](New-Item -ItemType Directory -Path $targetOutputDirectory -Force)

	# Assign inside each branch; capturing an if-expression unwraps 1-element @($null) to scalar $null.
	if ($hasViews) {
		$captureViews = [object[]]@($normalizedViews)
	}
	elseif ($CheckView) {
		$captureViews = [object[]]$CheckViews
	}
	elseif ($Flight) {
		$captureViews = [object[]]@($null)
	}
	else {
		$captureViews = [object[]]@('top-down')
	}
	$useDefaultFilename = (-not $hasOutputDirectory) -and (-not $hasViews) -and (-not $CheckView) -and (-not $hasAnimation)
	$captureEntries = @(Get-CaptureEntries $targetOutputDirectory $useDefaultFilename $captureViews @($animationSamples) $hasAnimation $(if ($hasAnimation) { $Animation } else { '' }))

	$script:Window = [IntPtr]::Zero
	$script:TcpClient = $null
	$script:PidVerified = $false
	$script:NextRequestId = 0
	$outcome = $null
	$clock = [Diagnostics.Stopwatch]::StartNew()
	# Start-Process joins ArgumentList items, so every path-valued argument is quoted.
	$viewerArguments = @(
		'--agent-port', "$AgentPort",
		'--log-file', (Format-QuotedArgument $logPath),
		'--app-data-directory', (Format-QuotedArgument $appDataRoot)
		if ($null -ne $dataRoot) {
			'--data-directory', (Format-QuotedArgument $dataRoot)
		}
		if ($PSBoundParameters.ContainsKey('ModelPath')) {
			'--scene-path', (Format-QuotedArgument $ModelPath)
		}
		if ($CheckView) {
			'--windowed', $CheckViewSize
		})
	$process = Start-Process -FilePath $executable -ArgumentList $viewerArguments -WorkingDirectory $appDataRoot -WindowStyle Hidden -PassThru
	try {
		$result.pid = $process.Id
		# Set only here: a result whose viewer never started names no log.
		$result.logFile = $logPath
		# Holding the handle from the start keeps the exit code readable after the process ends.
		[void]$process.Handle
		$outcome = Invoke-ViewerCapture $process $clock $captureEntries
	}
	catch {
		$outcome = New-Outcome 'internal.error' $_.Exception.Message
	}
	finally {
		$closed = $false
		try {
			if (-not $process.HasExited -and $script:PidVerified -and $null -ne $script:TcpClient -and $script:TcpClient.Connected) {
				$closeClock = [Diagnostics.Stopwatch]::StartNew()
				$closeDeadline = [TimeSpan]::FromSeconds($CloseTimeoutSeconds)
				$quitReply = Invoke-AgentCommand -Command 'quit' -Params ([ordered]@{}) -Clock $closeClock -Deadline $closeDeadline -Process $process
				try { $script:TcpClient.Dispose() } catch { }
				$script:TcpClient = $null
				if ($quitReply.Ok) {
					$remainingCloseMs = [int][Math]::Max(1, [Math]::Floor(($closeDeadline - $closeClock.Elapsed).TotalMilliseconds))
					$closed = $process.WaitForExit($remainingCloseMs)
				}
			}
		}
		catch {
			# Fall through to exact-PID Stop-Process below.
		}
		finally {
			if ($null -ne $script:TcpClient) {
				try { $script:TcpClient.Dispose() } catch { }
				$script:TcpClient = $null
			}
		}
		if (-not $closed -and -not $process.HasExited) {
			# The viewer can exit between the wait and the stop; the held handle keeps its PID from reuse.
			try {
				Stop-Process -Id $process.Id
			}
			catch {
				if (-not $process.HasExited) { throw }
			}
			$process.WaitForExit()
			if ($null -ne $outcome -and $outcome.Code -ceq 'ok') {
				$outcome = New-Outcome 'close.forced' "The viewer did not close within $CloseTimeoutSeconds s of quit; stopped PID $($process.Id)."
			}
		}
		elseif (-not $closed -and $null -ne $outcome -and $outcome.Code -ceq 'ok') {
			$outcome = New-Outcome 'process.unexpected-exit' "The viewer exited with code $($process.ExitCode) before quit completed."
		}
		$result.exitCode = $process.ExitCode
		$process.Dispose()
	}

	$result.crashReports = @(
		(Join-Path $appDataRoot 'Broken Engine Model Viewer\Broken-Engine-Model-Viewer-Crash-Report.txt'),
		(Join-Path $appDataRoot 'Crash-Report.txt') | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf })
	Complete-ModelViewerCapture $outcome.Code $outcome.Message
}
catch {
	Complete-ModelViewerCapture 'internal.error' $_.Exception.Message
}
