# Shared PowerShell 7 helpers for Gaea 3 .terrain loading, passthrough
# preservation, PC-local cache management, and version/documentation drift
# detection. Never executes Gaea.exe or Gaea.Swarm.exe.

Set-StrictMode -Version Latest

$script:Gaea3ExePath = 'C:\Program Files\QuadSpinner\Gaea 3\Gaea.exe'
$script:Gaea3NodesDocPath = 'C:\Program Files\QuadSpinner\Gaea 3\Resources\Documentation\Nodes.json'

$script:NodeStructuralKeys = [System.Collections.Generic.HashSet[string]]::new(
	[string[]]@('$id', '$type', 'Id', 'Name', 'Position', 'Ports', 'Modifiers', 'Directives'),
	[System.StringComparer]::Ordinal
)

$script:Gaea3RequiredInputTypes = [System.Collections.Generic.HashSet[string]]::new(
	[string[]]@(
		'Slope', 'Height', 'SatMap', 'TextureBase', 'HSL', 'Tint', 'Curve', 'Clamp',
		'Autolevel', 'Adjust', 'Combine', 'Mixer', 'Transform', 'Erosion2', 'Thermal2',
		'Sea', 'Snowfield', 'Snow', 'Warp', 'LightX', 'Sandstone'
	),
	[System.StringComparer]::Ordinal
)

$script:MinimumNodeId = 100
$script:MaximumValidationEntries = 64
$script:MaximumValidationMessageLength = 256
$script:MaximumValidationEnvelopeCharacters = 7168

$script:CompactJsonOptions = [System.Text.Json.JsonSerializerOptions]::new()
$script:CompactJsonOptions.WriteIndented = $false
$script:CompactJsonOptions.Encoder = [System.Text.Encodings.Web.JavaScriptEncoder]::UnsafeRelaxedJsonEscaping

$script:IndentedJsonOptions = [System.Text.Json.JsonSerializerOptions]::new()
$script:IndentedJsonOptions.WriteIndented = $true
$script:IndentedJsonOptions.Encoder = [System.Text.Encodings.Web.JavaScriptEncoder]::UnsafeRelaxedJsonEscaping

$script:TolerantDocOptions = [System.Text.Json.JsonDocumentOptions]::new()
$script:TolerantDocOptions.AllowTrailingCommas = $true

$script:Utf8NoBom = [System.Text.UTF8Encoding]::new($false)

function Get-Gaea3NodesDocPath {
	return $script:Gaea3NodesDocPath
}

function Get-Gaea3CacheDirectory {
	[CmdletBinding()]
	param()

	$localAppData = $env:LOCALAPPDATA
	if ([string]::IsNullOrWhiteSpace($localAppData)) {
		throw 'LOCALAPPDATA is missing; cannot resolve shared Gaea 3 cache.'
	}
	$cacheDir = Join-Path $localAppData 'BrokenEngine\AgentCache\Gaea3'
	[void][IO.Directory]::CreateDirectory($cacheDir)
	if (-not (Test-Path -LiteralPath $cacheDir -PathType Container)) {
		throw "Shared Gaea 3 cache path is not a directory: '$cacheDir'."
	}
	return $cacheDir
}

function Get-Gaea3CacheFilePath {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory)]
		[string] $Name
	)

	return Join-Path (Get-Gaea3CacheDirectory) $Name
}

function Write-Gaea3FileAtomic {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory)]
		[string] $Destination,
		[Parameter(Mandatory)]
		[string] $Content
	)

	$fullDest = [IO.Path]::GetFullPath($Destination)
	$dir = [IO.Path]::GetDirectoryName($fullDest)
	if (-not [string]::IsNullOrEmpty($dir)) {
		[void][IO.Directory]::CreateDirectory($dir)
	}
	$fileName = [IO.Path]::GetFileName($fullDest)
	$tempPath = Join-Path $dir (".$fileName.$([Guid]::NewGuid().ToString('N')).tmp")
	$bytes = $script:Utf8NoBom.GetBytes($Content)
	$stream = $null
	try {
		$stream = [IO.FileStream]::new(
			$tempPath,
			[IO.FileMode]::CreateNew,
			[IO.FileAccess]::Write,
			[IO.FileShare]::None
		)
		$stream.Write($bytes, 0, $bytes.Length)
		$stream.Flush($true)
		$stream.Dispose()
		$stream = $null
		[IO.File]::Move($tempPath, $fullDest, $true)
	}
	catch {
		if ($null -ne $stream) {
			try { $stream.Dispose() } catch { }
		}
		if (Test-Path -LiteralPath $tempPath) {
			try { [IO.File]::Delete($tempPath) } catch { }
		}
		throw
	}
}

function Read-Gaea3TerrainJson {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory)]
		[string] $Path
	)

	$raw = [IO.File]::ReadAllText($Path)
	$parsed = [System.Text.Json.Nodes.JsonNode]::Parse($raw, $null, $script:TolerantDocOptions)
	if ($null -eq $parsed -or $parsed -isnot [System.Text.Json.Nodes.JsonObject]) {
		throw "Terrain file '$Path' did not parse to a JSON object."
	}
	return , ([System.Text.Json.Nodes.JsonObject] $parsed)
}

function Get-Gaea3NodesFingerprint {
	param(
		[Parameter(Mandatory)]
		[string] $Version
	)

	if (-not (Test-Path -LiteralPath $script:Gaea3NodesDocPath -PathType Leaf)) {
		throw "Gaea 3 Nodes.json not found at '$script:Gaea3NodesDocPath'."
	}
	$bytes = [IO.File]::ReadAllBytes($script:Gaea3NodesDocPath)
	$hashBytes = [Security.Cryptography.SHA256]::HashData($bytes)
	$sha256 = [BitConverter]::ToString($hashBytes).Replace('-', '').ToLowerInvariant()

	$raw = [IO.File]::ReadAllText($script:Gaea3NodesDocPath)
	$parsed = [System.Text.Json.Nodes.JsonNode]::Parse($raw, $null, $script:TolerantDocOptions)
	if ($null -eq $parsed -or $parsed -isnot [System.Text.Json.Nodes.JsonArray]) {
		throw "Gaea 3 Nodes.json did not parse to a JSON array."
	}
	$names = [System.Collections.Generic.List[string]]::new()
	foreach ($entry in $parsed) {
		if ($entry -is [System.Text.Json.Nodes.JsonObject] -and $entry.ContainsKey('Name') -and $null -ne $entry['Name']) {
			$names.Add($entry['Name'].GetValue[string]())
		}
	}
	$sortedNames = [string[]]$names.ToArray()
	[Array]::Sort($sortedNames, [System.StringComparer]::Ordinal)

	$nodeNamesArray = [System.Text.Json.Nodes.JsonArray]::new()
	foreach ($name in $sortedNames) {
		$nodeNamesArray.Add([System.Text.Json.Nodes.JsonValue]::Create($name))
	}
	$fpObj = [System.Text.Json.Nodes.JsonObject]::new()
	$fpObj['version'] = [System.Text.Json.Nodes.JsonValue]::Create($Version)
	$fpObj['entryCount'] = [System.Text.Json.Nodes.JsonValue]::Create($parsed.Count)
	$fpObj['sha256'] = [System.Text.Json.Nodes.JsonValue]::Create($sha256)
	$fpObj['nodeNames'] = $nodeNamesArray

	return [pscustomobject]@{
		EntryCount = $parsed.Count
		Sha256 = $sha256
		NodeNames = $sortedNames
		Json = $fpObj.ToJsonString($script:IndentedJsonOptions) + "`n"
	}
}

function Get-Gaea3VersionDrift {
	[CmdletBinding()]
	param()

	if (-not (Test-Path -LiteralPath $script:Gaea3ExePath -PathType Leaf)) {
		return [ordered]@{
			state = 'undetected'
			notice = "Could not determine Gaea 3 version: '$script:Gaea3ExePath' not found."
		}
	}

	try {
		$rawProductVersion = (Get-Item -LiteralPath $script:Gaea3ExePath).VersionInfo.ProductVersion
	}
	catch {
		return [ordered]@{
			state = 'undetected'
			notice = "Could not read Gaea 3 version from '$script:Gaea3ExePath': $($_.Exception.Message)"
		}
	}

	if ([string]::IsNullOrWhiteSpace($rawProductVersion)) {
		return [ordered]@{
			state = 'undetected'
			notice = "Gaea 3 ProductVersion is empty on '$script:Gaea3ExePath'."
		}
	}
	$currentVersion = ($rawProductVersion -split '\+', 2)[0].Trim()
	if ([string]::IsNullOrWhiteSpace($currentVersion)) {
		return [ordered]@{
			state = 'undetected'
			notice = "Gaea 3 ProductVersion is empty after stripping build metadata."
		}
	}

	try {
		$versionFile = Get-Gaea3CacheFilePath -Name 'gaea3-version.txt'
		$fingerprintFile = Get-Gaea3CacheFilePath -Name 'gaea3-nodes-fingerprint.json'
		$cachedVersion = $null
		if (Test-Path -LiteralPath $versionFile -PathType Leaf) {
			$text = [IO.File]::ReadAllText($versionFile).Trim()
			if (-not [string]::IsNullOrEmpty($text)) {
				$cachedVersion = $text
			}
		}

		if ($null -eq $cachedVersion) {
			$fp = Get-Gaea3NodesFingerprint -Version $currentVersion
			Write-Gaea3FileAtomic -Destination $fingerprintFile -Content $fp.Json
			Write-Gaea3FileAtomic -Destination $versionFile -Content ($currentVersion + "`n")
			return [ordered]@{
				state = 'baseline-cached'
				notice = "First version probe: cached Gaea 3 $currentVersion ($($fp.EntryCount) nodes in Nodes.json)."
			}
		}

		if ($cachedVersion -ceq $currentVersion) {
			return [ordered]@{
				state = 'unchanged'
				notice = "Gaea 3 version unchanged: $currentVersion."
			}
		}

		$prevNames = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::Ordinal)
		$prevSha = $null
		if (Test-Path -LiteralPath $fingerprintFile -PathType Leaf) {
			try {
				$prevObj = [System.Text.Json.Nodes.JsonNode]::Parse(
					[IO.File]::ReadAllText($fingerprintFile),
					$null,
					$script:TolerantDocOptions
				)
				if ($prevObj -is [System.Text.Json.Nodes.JsonObject]) {
					if ($prevObj.ContainsKey('sha256') -and $null -ne $prevObj['sha256']) {
						$prevSha = $prevObj['sha256'].GetValue[string]()
					}
					if ($prevObj.ContainsKey('nodeNames') -and $prevObj['nodeNames'] -is [System.Text.Json.Nodes.JsonArray]) {
						foreach ($item in $prevObj['nodeNames']) {
							if ($null -ne $item) {
								[void]$prevNames.Add($item.GetValue[string]())
							}
						}
					}
				}
			}
			catch {
				$prevNames.Clear()
				$prevSha = $null
			}
		}

		$fp = Get-Gaea3NodesFingerprint -Version $currentVersion
		$currNames = [System.Collections.Generic.HashSet[string]]::new(
			$fp.NodeNames,
			[System.StringComparer]::Ordinal
		)
		$added = [System.Collections.Generic.List[string]]::new()
		foreach ($n in $fp.NodeNames) {
			if (-not $prevNames.Contains($n)) { $added.Add($n) }
		}
		$removed = [System.Collections.Generic.List[string]]::new()
		foreach ($n in $prevNames) {
			if (-not $currNames.Contains($n)) { $removed.Add($n) }
		}
		$removedArr = [string[]]$removed.ToArray()
		[Array]::Sort($removedArr, [System.StringComparer]::Ordinal)

		Write-Gaea3FileAtomic -Destination $fingerprintFile -Content $fp.Json
		Write-Gaea3FileAtomic -Destination $versionFile -Content ($currentVersion + "`n")

		$diffParts = [System.Collections.Generic.List[string]]::new()
		if ($added.Count -gt 0) {
			$diffParts.Add("added nodes ($($added.Count)): $($added -join ', ')")
		}
		if ($removedArr.Count -gt 0) {
			$diffParts.Add("removed nodes ($($removedArr.Count)): $($removedArr -join ', ')")
		}
		if ($diffParts.Count -eq 0) {
			if ($null -ne $prevSha -and $prevSha -cne $fp.Sha256) {
				$diffParts.Add('Nodes.json content changed with no node-name additions or removals')
			}
			else {
				$diffParts.Add('no Nodes.json changes')
			}
		}
		return [ordered]@{
			state = 'changed'
			notice = "Gaea 3 version changed: $cachedVersion -> $currentVersion ($($diffParts -join '; '))."
		}
	}
	catch {
		return [ordered]@{
			state = 'undetected'
			notice = "Could not probe Gaea 3 version or Nodes.json fingerprint: $($_.Exception.Message)"
		}
	}
}

function Get-Gaea3ShortType {
	[CmdletBinding()]
	param(
		[AllowEmptyString()]
		[string] $TypeFqn
	)

	if ([string]::IsNullOrEmpty($TypeFqn)) {
		return ''
	}
	$head = ($TypeFqn -split ',', 2)[0].Trim()
	$prefix = 'QuadSpinner.Gaea.'
	if ($head.StartsWith($prefix, [StringComparison]::Ordinal)) {
		$head = $head.Substring($prefix.Length)
	}
	while ($head.StartsWith('Nodes.', [StringComparison]::Ordinal)) {
		$head = $head.Substring(6)
	}
	if ($head.StartsWith('V3.', [StringComparison]::Ordinal)) {
		$head = $head.Substring(3)
	}
	return $head
}

function Format-Gaea3StringScalar {
	param(
		[AllowEmptyString()]
		[string] $Value
	)

	$needsQuote = (
		$Value.Length -eq 0 -or
		$Value.IndexOfAny([char[]]@(':', '#', "`n", "`r", '"')) -ge 0 -or
		$Value.Trim() -cne $Value -or
		$Value -cin @('true', 'false', 'null', 'nan', 'inf', '-inf') -or
		$Value.StartsWith('[', [StringComparison]::Ordinal) -or
		$Value.StartsWith('{', [StringComparison]::Ordinal) -or
		$Value -cmatch '^[+-]?(\d+(\.\d*)?|\.\d+)([eE][+-]?\d+)?$'
	)
	if ($needsQuote) {
		return [System.Text.Json.Nodes.JsonValue]::Create($Value).ToJsonString($script:CompactJsonOptions)
	}
	return $Value
}

function Format-Gaea3JsonNode {
	param(
		[AllowNull()]
		[System.Text.Json.Nodes.JsonNode] $Node
	)

	if ($null -eq $Node) {
		return 'null'
	}
	if ($Node -is [System.Text.Json.Nodes.JsonObject] -or $Node -is [System.Text.Json.Nodes.JsonArray]) {
		return $Node.ToJsonString($script:CompactJsonOptions)
	}
	$val = [System.Text.Json.Nodes.JsonValue] $Node
	switch ($val.GetValueKind()) {
		([System.Text.Json.JsonValueKind]::True) { return 'true' }
		([System.Text.Json.JsonValueKind]::False) { return 'false' }
		([System.Text.Json.JsonValueKind]::Null) { return 'null' }
		([System.Text.Json.JsonValueKind]::Number) { return $val.ToJsonString($script:CompactJsonOptions) }
		([System.Text.Json.JsonValueKind]::String) { return Format-Gaea3StringScalar -Value ($val.GetValue[string]()) }
		default { return $val.ToJsonString($script:CompactJsonOptions) }
	}
}

function Get-Gaea3JsonProperty {
	param(
		[AllowNull()]
		[System.Text.Json.Nodes.JsonNode] $Object,
		[Parameter(Mandatory)]
		[string] $Key
	)

	if ($Object -is [System.Text.Json.Nodes.JsonObject] -and $Object.ContainsKey($Key)) {
		return , $Object[$Key]
	}
	return $null
}

function Get-Gaea3StringOrDefault {
	param(
		[AllowNull()]
		[System.Text.Json.Nodes.JsonNode] $Object,
		[Parameter(Mandatory)]
		[string] $Key,
		[string] $Default = ''
	)

	$val = Get-Gaea3JsonProperty -Object $Object -Key $Key
	if ($val -is [System.Text.Json.Nodes.JsonValue] -and $val.GetValueKind() -eq [System.Text.Json.JsonValueKind]::String) {
		return $val.GetValue[string]()
	}
	return $Default
}

function Format-Gaea3PositionPair {
	param(
		[AllowNull()]
		[System.Text.Json.Nodes.JsonNode] $PosObj,
		[string] $DefaultX = '0.0',
		[string] $DefaultY = '0.0'
	)

	$xNode = Get-Gaea3JsonProperty -Object $PosObj -Key 'X'
	$yNode = Get-Gaea3JsonProperty -Object $PosObj -Key 'Y'
	$xStr = if ($null -ne $xNode) { Format-Gaea3JsonNode -Node $xNode } else { $DefaultX }
	$yStr = if ($null -ne $yNode) { Format-Gaea3JsonNode -Node $yNode } else { $DefaultY }
	return "$xStr, $yStr"
}

function Copy-Gaea3JsonNode {
	param(
		[AllowNull()]
		[System.Text.Json.Nodes.JsonNode] $Node
	)

	if ($null -eq $Node) {
		return $null
	}
	return , $Node.DeepClone()
}

function Export-Gaea3TerrainView {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory)]
		[string] $InputPath,
		[Parameter(Mandatory)]
		[string] $MarkdownPath,
		[Parameter(Mandatory)]
		[string] $PassthroughPath
	)

	$warnings = [System.Collections.Generic.List[string]]::new()
	$root = Read-Gaea3TerrainJson -Path $InputPath

	$assetsNode = Get-Gaea3JsonProperty -Object $root -Key 'Assets'
	$assetsValues = Get-Gaea3JsonProperty -Object $assetsNode -Key '$values'
	if ($assetsValues -isnot [System.Text.Json.Nodes.JsonArray] -or $assetsValues.Count -eq 0) {
		throw "No Assets found in '$InputPath'."
	}
	if ($assetsValues.Count -gt 1) {
		$warnings.Add("$($assetsValues.Count) assets found; only the first will be editable.")
	}

	$asset = $assetsValues[0]
	if ($asset -isnot [System.Text.Json.Nodes.JsonObject]) {
		throw "First Assets entry in '$InputPath' is not a JSON object."
	}
	$terrain = Get-Gaea3JsonProperty -Object $asset -Key 'Terrain'
	if ($terrain -isnot [System.Text.Json.Nodes.JsonObject]) {
		throw "Asset is missing Terrain object in '$InputPath'."
	}

	$nodesObj = Get-Gaea3JsonProperty -Object $terrain -Key 'Nodes'
	$mdNodeEntries = [System.Collections.Generic.List[object]]::new()
	$edges = [System.Collections.Generic.List[object]]::new()

	if ($nodesObj -is [System.Text.Json.Nodes.JsonObject]) {
		foreach ($kv in $nodesObj) {
			if ($kv.Key.StartsWith('$', [StringComparison]::Ordinal)) { continue }
			$node = $kv.Value
			if ($node -isnot [System.Text.Json.Nodes.JsonObject]) { continue }

			$idNode = Get-Gaea3JsonProperty -Object $node -Key 'Id'
			$nid = if ($null -ne $idNode) { $idNode.ToJsonString($script:CompactJsonOptions) } else { $kv.Key }
			$typeFqn = Get-Gaea3StringOrDefault -Object $node -Key '$type' -Default ''
			$shortType = Get-Gaea3ShortType -TypeFqn $typeFqn
			$nodeName = Get-Gaea3StringOrDefault -Object $node -Key 'Name' -Default $shortType
			$posObj = Get-Gaea3JsonProperty -Object $node -Key 'Position'
			$directivesNode = Get-Gaea3JsonProperty -Object $node -Key 'Directives'

			$sectionLines = [System.Collections.Generic.List[string]]::new()
			$sectionLines.Add("### n${nid}: $shortType")
			if (-not [string]::IsNullOrEmpty($nodeName) -and $nodeName -cne $shortType) {
				$sectionLines.Add("name: $(Format-Gaea3StringScalar -Value $nodeName)")
			}
			if ($posObj -is [System.Text.Json.Nodes.JsonObject]) {
				$sectionLines.Add("position: $(Format-Gaea3PositionPair -PosObj $posObj)")
			}
			if ($directivesNode -is [System.Text.Json.Nodes.JsonArray] -and $directivesNode.Count -gt 0) {
				$sectionLines.Add("directives: $($directivesNode.ToJsonString($script:CompactJsonOptions))")
			}
			foreach ($prop in $node) {
				if ($script:NodeStructuralKeys.Contains($prop.Key)) { continue }
				$sectionLines.Add("$($prop.Key): $(Format-Gaea3JsonNode -Node $prop.Value)")
			}
			$mdNodeEntries.Add([pscustomobject]@{
				Id = $nid
				Type = $shortType
				Lines = $sectionLines
			})

			$portsObj = Get-Gaea3JsonProperty -Object $node -Key 'Ports'
			$portsValues = Get-Gaea3JsonProperty -Object $portsObj -Key '$values'
			if ($portsValues -is [System.Text.Json.Nodes.JsonArray]) {
				foreach ($port in $portsValues) {
					if ($port -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
					$rec = Get-Gaea3JsonProperty -Object $port -Key 'Record'
					if ($rec -is [System.Text.Json.Nodes.JsonObject]) {
						$fromNode = Get-Gaea3JsonProperty -Object $rec -Key 'From'
						$toNode = Get-Gaea3JsonProperty -Object $rec -Key 'To'
						$edges.Add([pscustomobject]@{
							FromId = if ($null -ne $fromNode) { $fromNode.ToJsonString($script:CompactJsonOptions) } else { '' }
							FromPort = Get-Gaea3StringOrDefault -Object $rec -Key 'FromPort' -Default ''
							ToId = if ($null -ne $toNode) { $toNode.ToJsonString($script:CompactJsonOptions) } else { '' }
							ToPort = Get-Gaea3StringOrDefault -Object $rec -Key 'ToPort' -Default ''
						})
					}
				}
			}
		}
	}

	# Frontmatter: Terrain.Metadata if present, else fall back to root.Metadata.
	$terrainMetadata = Get-Gaea3JsonProperty -Object $terrain -Key 'Metadata'
	$rootMetadata = Get-Gaea3JsonProperty -Object $root -Key 'Metadata'
	$activeMetadata = $null
	if ($terrainMetadata -is [System.Text.Json.Nodes.JsonObject]) {
		$activeMetadata = $terrainMetadata
	}
	elseif ($rootMetadata -is [System.Text.Json.Nodes.JsonObject]) {
		$activeMetadata = $rootMetadata
	}

	$fmLines = [System.Collections.Generic.List[string]]::new()
	$fmLines.Add("gaea_version: $(Format-Gaea3StringScalar -Value (Get-Gaea3StringOrDefault -Object $activeMetadata -Key 'Version'))")
	$fmLines.Add("modified_version: $(Format-Gaea3StringScalar -Value (Get-Gaea3StringOrDefault -Object $activeMetadata -Key 'ModifiedVersion'))")
	$edition = Get-Gaea3StringOrDefault -Object $activeMetadata -Key 'Edition'
	if (-not [string]::IsNullOrEmpty($edition)) {
		$fmLines.Add("edition: $(Format-Gaea3StringScalar -Value $edition)")
	}
	$fmLines.Add("terrain_id: $(Format-Gaea3StringScalar -Value (Get-Gaea3StringOrDefault -Object $terrain -Key 'Id'))")
	$fmLines.Add("file_id: $(Format-Gaea3StringScalar -Value (Get-Gaea3StringOrDefault -Object $root -Key 'Id'))")
	$branchNode = Get-Gaea3JsonProperty -Object $root -Key 'Branch'
	$fmLines.Add("branch: $(if ($null -ne $branchNode) { Format-Gaea3JsonNode -Node $branchNode } else { '1' })")
	$fmLines.Add("name: $(Format-Gaea3StringScalar -Value (Get-Gaea3StringOrDefault -Object $activeMetadata -Key 'Name'))")
	$fmLines.Add("description: $(Format-Gaea3StringScalar -Value (Get-Gaea3StringOrDefault -Object $activeMetadata -Key 'Description'))")
	$fmLines.Add("date_created: $(Format-Gaea3StringScalar -Value (Get-Gaea3StringOrDefault -Object $activeMetadata -Key 'DateCreated'))")
	$fmLines.Add("date_last_built: $(Format-Gaea3StringScalar -Value (Get-Gaea3StringOrDefault -Object $activeMetadata -Key 'DateLastBuilt'))")
	$fmLines.Add("date_last_saved: $(Format-Gaea3StringScalar -Value (Get-Gaea3StringOrDefault -Object $activeMetadata -Key 'DateLastSaved'))")
	$widthNode = Get-Gaea3JsonProperty -Object $terrain -Key 'Width'
	$heightNode = Get-Gaea3JsonProperty -Object $terrain -Key 'Height'
	$ratioNode = Get-Gaea3JsonProperty -Object $terrain -Key 'Ratio'
	$fmLines.Add("width: $(if ($null -ne $widthNode) { Format-Gaea3JsonNode -Node $widthNode } else { '5000.0' })")
	$fmLines.Add("height: $(if ($null -ne $heightNode) { Format-Gaea3JsonNode -Node $heightNode } else { '2500.0' })")
	$fmLines.Add("ratio: $(if ($null -ne $ratioNode) { Format-Gaea3JsonNode -Node $ratioNode } else { '0.5' })")

	$buildDef = Get-Gaea3JsonProperty -Object $asset -Key 'BuildDefinition'
	$sizing = Get-Gaea3JsonProperty -Object $buildDef -Key 'Sizing'
	$buildRes = Get-Gaea3JsonProperty -Object $sizing -Key 'Resolution'
	if ($null -ne $buildRes) {
		$fmLines.Add("build_resolution: $(Format-Gaea3JsonNode -Node $buildRes)")
	}

	# Mermaid topology
	$arrow = [char]0x2192
	$mermaidLines = [System.Collections.Generic.List[string]]::new()
	$mermaidLines.Add('```mermaid')
	$mermaidLines.Add('flowchart TD')
	foreach ($entry in $mdNodeEntries) {
		$escapedLabel = $entry.Type.Replace('"', '\"')
		$mermaidLines.Add("  n$($entry.Id)[`"$escapedLabel`"]")
	}
	foreach ($edge in $edges) {
		if ($edge.FromPort -ceq 'Out' -and $edge.ToPort -ceq 'In') {
			$mermaidLines.Add("  n$($edge.FromId) --> n$($edge.ToId)")
		}
		else {
			$label = "$($edge.FromPort) $arrow $($edge.ToPort)"
			$mermaidLines.Add("  n$($edge.FromId) -- `"$label`" --> n$($edge.ToId)")
		}
	}
	$mermaidLines.Add('```')

	# Notes
	$notesLines = [System.Collections.Generic.List[string]]::new()
	$notesObj = Get-Gaea3JsonProperty -Object $terrain -Key 'Notes'
	if ($notesObj -is [System.Text.Json.Nodes.JsonObject]) {
		foreach ($nkv in $notesObj) {
			if ($nkv.Key.StartsWith('$', [StringComparison]::Ordinal)) { continue }
			$note = $nkv.Value
			if ($note -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
			$noteIdNode = Get-Gaea3JsonProperty -Object $note -Key 'Id'
			$noteId = if ($null -ne $noteIdNode) { $noteIdNode.ToJsonString($script:CompactJsonOptions) } else { $nkv.Key }
			$notesLines.Add("### note$noteId")
			$notesLines.Add("name: $(Format-Gaea3StringScalar -Value (Get-Gaea3StringOrDefault -Object $note -Key 'Name' -Default 'Note'))")
			$notesLines.Add("color: $(Format-Gaea3StringScalar -Value (Get-Gaea3StringOrDefault -Object $note -Key 'Color' -Default 'Gray'))")
			$notesLines.Add("position: $(Format-Gaea3PositionPair -PosObj (Get-Gaea3JsonProperty -Object $note -Key 'Position'))")
			$notesLines.Add("size: $(Format-Gaea3PositionPair -PosObj (Get-Gaea3JsonProperty -Object $note -Key 'Size') -DefaultX '200.0' -DefaultY '100.0')")
			$notesLines.Add("type: $(Format-Gaea3StringScalar -Value (Get-Gaea3StringOrDefault -Object $note -Key 'Type' -Default 'OnlyText'))")
			$notesLines.Add('markdown: |')
			$noteMd = (Get-Gaea3StringOrDefault -Object $note -Key 'Markdown' -Default '').Replace("`r`n", "`n")
			foreach ($ml in ($noteMd -split "`n")) {
				$notesLines.Add("  $ml")
			}
			$notesLines.Add('')
		}
	}

	# Variables
	$automation = Get-Gaea3JsonProperty -Object $asset -Key 'Automation'
	$varsLines = [System.Collections.Generic.List[string]]::new()
	$varsObj = Get-Gaea3JsonProperty -Object $automation -Key 'Variables'
	if ($varsObj -is [System.Text.Json.Nodes.JsonObject]) {
		foreach ($vkv in $varsObj) {
			if ($vkv.Key.StartsWith('$', [StringComparison]::Ordinal)) { continue }
			$varsLines.Add("$($vkv.Key): $(Format-Gaea3JsonNode -Node $vkv.Value)")
		}
	}

	# Assemble Markdown
	$title = [IO.Path]::GetFileNameWithoutExtension($InputPath)
	$mdLines = [System.Collections.Generic.List[string]]::new()
	$mdLines.Add('---')
	foreach ($fl in $fmLines) { $mdLines.Add($fl) }
	$mdLines.Add('---')
	$mdLines.Add('')
	$mdLines.Add("# $title")
	$mdLines.Add('')
	$mdLines.Add('## Topology')
	$mdLines.Add('')
	foreach ($ml in $mermaidLines) { $mdLines.Add($ml) }
	$mdLines.Add('')
	$mdLines.Add('## Nodes')
	$mdLines.Add('')
	foreach ($entry in $mdNodeEntries) {
		foreach ($nl in $entry.Lines) { $mdLines.Add($nl) }
		$mdLines.Add('')
	}
	$mdLines.Add('## Notes')
	$mdLines.Add('')
	if ($notesLines.Count -gt 0) {
		$notesText = ($notesLines -join "`n").TrimEnd()
		$mdLines.Add($notesText)
	}
	else {
		$mdLines.Add('(none)')
	}
	$mdLines.Add('')
	$mdLines.Add('## Variables')
	$mdLines.Add('')
	if ($varsLines.Count -gt 0) {
		foreach ($vl in $varsLines) { $mdLines.Add($vl) }
	}
	else {
		$mdLines.Add('(none)')
	}
	$mdLines.Add('')

	# Assemble passthrough JSON (gaea3-passthrough-v2)
	$pt = [System.Text.Json.Nodes.JsonObject]::new()
	$pt['__schema'] = [System.Text.Json.Nodes.JsonValue]::Create('gaea3-passthrough-v2')
	$pt['__warning'] = [System.Text.Json.Nodes.JsonValue]::Create('Do not hand-edit. Regenerated by gaea3-load.')
	$pt['original_file'] = [System.Text.Json.Nodes.JsonValue]::Create([IO.Path]::GetFullPath($InputPath))
	$pt['source_terrain'] = $root

	Write-Gaea3FileAtomic -Destination $MarkdownPath -Content ($mdLines -join "`n")
	Write-Gaea3FileAtomic -Destination $PassthroughPath -Content ($pt.ToJsonString($script:IndentedJsonOptions) + "`n")

	return , [string[]]$warnings.ToArray()
}

function ConvertFrom-Gaea3Scalar {
	param(
		[AllowEmptyString()]
		[string] $Text
	)

	if ($Text.Length -eq 0) {
		return , ([System.Text.Json.Nodes.JsonValue]::Create(''))
	}
	if ($Text.StartsWith('"', [StringComparison]::Ordinal) -and $Text.EndsWith('"', [StringComparison]::Ordinal) -and $Text.Length -ge 2) {
		try {
			$parsed = [System.Text.Json.Nodes.JsonNode]::Parse($Text)
			if ($parsed -is [System.Text.Json.Nodes.JsonValue] -and $parsed.GetValueKind() -eq [System.Text.Json.JsonValueKind]::String) {
				# Keep quoted "nan"/"inf"/"-inf" as JSON strings (System.Text.Json rejects non-finite double JsonValues).
				return , $parsed
			}
		}
		catch {
		}
		return , ([System.Text.Json.Nodes.JsonValue]::Create($Text.Substring(1, $Text.Length - 2)))
	}
	if ($Text -ceq 'true') {
		return , ([System.Text.Json.Nodes.JsonValue]::Create($true))
	}
	if ($Text -ceq 'false') {
		return , ([System.Text.Json.Nodes.JsonValue]::Create($false))
	}
	if ($Text -ceq 'null') {
		return $null
	}
	if ($Text.StartsWith('[', [StringComparison]::Ordinal) -or $Text.StartsWith('{', [StringComparison]::Ordinal)) {
		try {
			$parsed = [System.Text.Json.Nodes.JsonNode]::Parse($Text, $null, $script:TolerantDocOptions)
			return , $parsed
		}
		catch {
			return , ([System.Text.Json.Nodes.JsonValue]::Create($Text))
		}
	}
	# Reject underscore-digit literals (e.g. "1_000") so they survive as strings.
	if ($Text.Contains('_')) {
		return , ([System.Text.Json.Nodes.JsonValue]::Create($Text))
	}
	if ($Text -cmatch '^-?(?:0|[1-9]\d*)(?:\.\d+)?(?:[eE][+-]?\d+)?$') {
		try {
			$parsedNum = [System.Text.Json.Nodes.JsonNode]::Parse($Text)
			if ($parsedNum -is [System.Text.Json.Nodes.JsonValue] -and $parsedNum.GetValueKind() -eq [System.Text.Json.JsonValueKind]::Number) {
				return , $parsedNum
			}
		}
		catch {
		}
	}
	if ($Text -cmatch '^[+-]?\d+$') {
		[long] $longVal = 0
		if ([long]::TryParse($Text, [System.Globalization.NumberStyles]::AllowLeadingSign, [System.Globalization.CultureInfo]::InvariantCulture, [ref]$longVal)) {
			if ($longVal -ge [int]::MinValue -and $longVal -le [int]::MaxValue) {
				return , ([System.Text.Json.Nodes.JsonValue]::Create([int]$longVal))
			}
			return , ([System.Text.Json.Nodes.JsonValue]::Create($longVal))
		}
	}
	elseif ($Text -cmatch '^[+-]?(\d+(\.\d*)?|\.\d+)([eE][+-]?\d+)?$') {
		[double] $dblVal = 0.0
		$styles = [System.Globalization.NumberStyles]::AllowLeadingSign -bor [System.Globalization.NumberStyles]::AllowDecimalPoint -bor [System.Globalization.NumberStyles]::AllowExponent
		if ([double]::TryParse($Text, $styles, [System.Globalization.CultureInfo]::InvariantCulture, [ref]$dblVal) -and -not [double]::IsNaN($dblVal) -and -not [double]::IsInfinity($dblVal)) {
			return , ([System.Text.Json.Nodes.JsonValue]::Create($dblVal))
		}
	}
	return , ([System.Text.Json.Nodes.JsonValue]::Create($Text))
}

function ConvertFrom-Gaea3PositionPair {
	param(
		[Parameter(Mandatory)]
		[string] $Text,
		[string] $DefaultX = '0.0',
		[string] $DefaultY = '0.0'
	)

	$parts = $Text -split ',', 2
	$xText = if ($parts.Length -ge 1 -and -not [string]::IsNullOrWhiteSpace($parts[0])) { $parts[0].Trim() } else { $DefaultX }
	$yText = if ($parts.Length -ge 2 -and -not [string]::IsNullOrWhiteSpace($parts[1])) { $parts[1].Trim() } else { $DefaultY }
	$xNode = ConvertFrom-Gaea3Scalar -Text $xText
	$yNode = ConvertFrom-Gaea3Scalar -Text $yText
	if ($xNode -isnot [System.Text.Json.Nodes.JsonValue] -or $xNode.GetValueKind() -ne [System.Text.Json.JsonValueKind]::Number) {
		$xNode = [System.Text.Json.Nodes.JsonNode]::Parse($DefaultX)
	}
	if ($yNode -isnot [System.Text.Json.Nodes.JsonValue] -or $yNode.GetValueKind() -ne [System.Text.Json.JsonValueKind]::Number) {
		$yNode = [System.Text.Json.Nodes.JsonNode]::Parse($DefaultY)
	}
	return @($xNode, $yNode)
}

function ConvertFrom-Gaea3Frontmatter {
	param(
		[Parameter(Mandatory)]
		[string] $MarkdownText
	)

	$fm = [ordered]@{}
	if (-not $MarkdownText.StartsWith('---', [StringComparison]::Ordinal)) {
		return [pscustomobject]@{ Frontmatter = $fm; Body = $MarkdownText }
	}
	$end = $MarkdownText.IndexOf("`n---", 3, [StringComparison]::Ordinal)
	if ($end -lt 0) {
		return [pscustomobject]@{ Frontmatter = $fm; Body = $MarkdownText }
	}
	$yamlBlock = $MarkdownText.Substring(3, $end - 3).Trim()
	$body = $MarkdownText.Substring($end + 4).TrimStart("`n")
	foreach ($line in ($yamlBlock -split "`n")) {
		$trimmed = $line.Trim()
		if ($trimmed.Length -eq 0 -or $trimmed.StartsWith('#', [StringComparison]::Ordinal)) { continue }
		if ($line -cmatch '^([^:]+):\s*(.*)$') {
			$key = $Matches[1].Trim()
			$val = $Matches[2].Trim()
			$fm[$key] = ConvertFrom-Gaea3Scalar -Text $val
		}
	}
	return [pscustomobject]@{ Frontmatter = $fm; Body = $body }
}

function ConvertFrom-Gaea3Mermaid {
	param(
		[Parameter(Mandatory)]
		[string] $Body
	)

	$m = [regex]::Match($Body, '```mermaid\n([\s\S]*?)\n```')
	if (-not $m.Success) {
		return [pscustomobject]@{
			Found = $false
			Ids = [System.Collections.Generic.List[int]]::new()
			Types = [ordered]@{}
			Edges = [System.Collections.Generic.List[object]]::new()
		}
	}
	$ids = [System.Collections.Generic.List[int]]::new()
	$types = [ordered]@{}
	$edges = [System.Collections.Generic.List[object]]::new()
	$arrow = [char]0x2192
	foreach ($rawLine in ($m.Groups[1].Value -split "`n")) {
		$line = $rawLine.Trim()
		if ($line -cmatch '^n(\d+)\["(.*)"\]$') {
			$nid = [int]$Matches[1]
			$nidKey = $nid.ToString([System.Globalization.CultureInfo]::InvariantCulture)
			$label = $Matches[2].Replace('\"', '"')
			$ids.Add($nid)
			if (-not $types.Contains($nidKey)) {
				$types[$nidKey] = $label
			}
			continue
		}
		if ($line -cmatch '^n(\d+)\s+--\s+"([^"]+)"\s+-->\s+n(\d+)') {
			$parts = $Matches[2].Split($arrow)
			$fromPort = if ($parts.Length -ge 1) { $parts[0].Trim() } else { 'Out' }
			$toPort = if ($parts.Length -ge 2) { $parts[1].Trim() } else { 'In' }
			$edges.Add([pscustomobject]@{
				FromId = [int]$Matches[1]
				FromPort = $fromPort
				ToPort = $toPort
				ToId = [int]$Matches[3]
			})
			continue
		}
		if ($line -cmatch '^n(\d+)\s+-->\s+n(\d+)') {
			$edges.Add([pscustomobject]@{
				FromId = [int]$Matches[1]
				FromPort = 'Out'
				ToPort = 'In'
				ToId = [int]$Matches[2]
			})
		}
	}
	return [pscustomobject]@{
		Found = $true
		Ids = $ids
		Types = $types
		Edges = $edges
	}
}

function ConvertFrom-Gaea3NodeSections {
	param(
		[Parameter(Mandatory)]
		[string] $Body
	)

	$m = [regex]::Match($Body, '##\s*Nodes\s*\n([\s\S]*?)(?=\n##\s|\z)')
	if (-not $m.Success) {
		return [pscustomobject]@{
			Found = $false
			Headings = [System.Collections.Generic.List[object]]::new()
			Sections = [ordered]@{}
		}
	}
	$chunks = [regex]::Split($m.Groups[1].Value, '(?m)^###\s+n(\d+):\s*([^\n]+?)\s*$')
	$headings = [System.Collections.Generic.List[object]]::new()
	$sections = [ordered]@{}
	for ($i = 1; $i -lt $chunks.Length; $i += 3) {
		$nid = [int]$chunks[$i]
		$nidKey = $nid.ToString([System.Globalization.CultureInfo]::InvariantCulture)
		$sectionType = $chunks[$i + 1].Trim()
		$headings.Add([pscustomobject]@{ Id = $nid; Type = $sectionType })
		if ($sections.Contains($nidKey)) { continue }

		$bodyText = if ($i + 2 -lt $chunks.Length) { $chunks[$i + 2] } else { '' }
		$props = [ordered]@{}
		$rawProps = [ordered]@{}
		$hasName = $false
		$nameVal = $null
		$hasPosition = $false
		$posPair = $null
		$hasDirectives = $false
		$directivesRaw = $null
		$directivesNode = $null

		foreach ($rawLine in ($bodyText -split "`n")) {
			$line = $rawLine.TrimEnd()
			if ([string]::IsNullOrWhiteSpace($line)) { continue }
			if ($line -cmatch '^([^:]+):\s*(.*)$') {
				$key = $Matches[1].Trim()
				$valText = $Matches[2].Trim()
				if ($key -ceq 'name') {
					$hasName = $true
					$parsedName = ConvertFrom-Gaea3Scalar -Text $valText
					if ($parsedName -is [System.Text.Json.Nodes.JsonValue] -and $parsedName.GetValueKind() -eq [System.Text.Json.JsonValueKind]::String) {
						$nameVal = $parsedName.GetValue[string]()
					}
					elseif ($null -ne $parsedName) {
						$nameVal = $parsedName.ToJsonString($script:CompactJsonOptions)
					}
					else {
						$nameVal = ''
					}
				}
				elseif ($key -ceq 'position') {
					$hasPosition = $true
					$posPair = ConvertFrom-Gaea3PositionPair -Text $valText
				}
				elseif ($key -ceq 'directives') {
					$hasDirectives = $true
					$directivesRaw = $valText
					$directivesNode = ConvertFrom-Gaea3Scalar -Text $valText
				}
				else {
					$rawProps[$key] = $valText
					$props[$key] = ConvertFrom-Gaea3Scalar -Text $valText
				}
			}
		}

		$sections[$nidKey] = [pscustomobject]@{
			Id = $nid
			Type = $sectionType
			HasName = $hasName
			Name = $nameVal
			HasPosition = $hasPosition
			Position = $posPair
			HasDirectives = $hasDirectives
			DirectivesRaw = $directivesRaw
			Directives = $directivesNode
			RawProperties = $rawProps
			Properties = $props
		}
	}

	return [pscustomobject]@{
		Found = $true
		Headings = $headings
		Sections = $sections
	}
}

function ConvertFrom-Gaea3Notes {
	param(
		[Parameter(Mandatory)]
		[string] $Body
	)

	$notes = [ordered]@{}
	$m = [regex]::Match($Body, '##\s*Notes\s*\n([\s\S]*?)(?=\n##\s|\z)')
	if (-not $m.Success) { return $notes }
	$section = $m.Groups[1].Value.Trim()
	if ([string]::IsNullOrEmpty($section) -or $section -ceq '(none)') { return $notes }

	$chunks = [regex]::Split("`n$section", '\n###\s+note(\d+)\s*(?:\n|\z)')
	for ($i = 1; $i -lt $chunks.Length; $i += 2) {
		$nid = [int]$chunks[$i]
		$nidKey = $nid.ToString([System.Globalization.CultureInfo]::InvariantCulture)
		$bodyText = if ($i + 1 -lt $chunks.Length) { $chunks[$i + 1] } else { '' }
		$note = [ordered]@{}
		$lines = $bodyText -split "`n"
		$idx = 0
		while ($idx -lt $lines.Length) {
			$line = $lines[$idx]
			if ($line -cmatch '^([^:]+):\s*(.*)$') {
				$k = $Matches[1].Trim()
				$v = $Matches[2].Trim()
				if ($v -ceq '|') {
					$mdLines = [System.Collections.Generic.List[string]]::new()
					$idx++
					while ($idx -lt $lines.Length) {
						$nxt = $lines[$idx]
						if ($nxt.StartsWith('  ', [StringComparison]::Ordinal)) {
							$mdLines.Add($nxt.Substring(2))
							$idx++
						}
						elseif ([string]::IsNullOrWhiteSpace($nxt)) {
							$mdLines.Add('')
							$idx++
						}
						else {
							break
						}
					}
					while ($mdLines.Count -gt 0 -and $mdLines[$mdLines.Count - 1].Length -eq 0) {
						$mdLines.RemoveAt($mdLines.Count - 1)
					}
					$note[$k] = [System.Text.Json.Nodes.JsonValue]::Create(($mdLines -join "`r`n"))
					continue
				}
				if ($k -ceq 'position') {
					$note[$k] = ConvertFrom-Gaea3PositionPair -Text $v -DefaultX '0.0' -DefaultY '0.0'
				}
				elseif ($k -ceq 'size') {
					$note[$k] = ConvertFrom-Gaea3PositionPair -Text $v -DefaultX '200.0' -DefaultY '100.0'
				}
				else {
					$note[$k] = ConvertFrom-Gaea3Scalar -Text $v
				}
			}
			$idx++
		}
		$notes[$nidKey] = $note
	}
	return $notes
}

function ConvertFrom-Gaea3Variables {
	param(
		[Parameter(Mandatory)]
		[string] $Body
	)

	$vars = [ordered]@{}
	$m = [regex]::Match($Body, '##\s*Variables\s*\n([\s\S]*?)(?=\n##\s|\z)')
	if (-not $m.Success) { return $vars }
	$section = $m.Groups[1].Value.Trim()
	if ([string]::IsNullOrEmpty($section) -or $section -ceq '(none)') { return $vars }

	foreach ($rawLine in ($section -split "`n")) {
		$line = $rawLine.TrimEnd()
		$trimmed = $line.Trim()
		if ($trimmed.Length -eq 0 -or $trimmed.StartsWith('#', [StringComparison]::Ordinal)) { continue }
		if ($line -cmatch '^([^:]+):\s*(.*)$') {
			$vars[$Matches[1].Trim()] = ConvertFrom-Gaea3Scalar -Text ($Matches[2].Trim())
		}
	}
	return $vars
}

function Read-Gaea3PassthroughV2 {
	param(
		[Parameter(Mandatory)]
		[string] $Path
	)

	try {
		$raw = [IO.File]::ReadAllText($Path)
	}
	catch {
		return [pscustomobject]@{
			Ok = $false
			Code = 'passthrough.unreadable'
			Message = "${Path}: $($_.Exception.Message)"
		}
	}

	try {
		$parsed = [System.Text.Json.Nodes.JsonNode]::Parse($raw, $null, $script:TolerantDocOptions)
	}
	catch {
		return [pscustomobject]@{
			Ok = $false
			Code = 'passthrough.unreadable'
			Message = "$Path is not valid JSON: $($_.Exception.Message)"
		}
	}

	if ($parsed -isnot [System.Text.Json.Nodes.JsonObject]) {
		return [pscustomobject]@{
			Ok = $false
			Code = 'passthrough.unreadable'
			Message = "$Path did not parse to a JSON object."
		}
	}

	$schema = Get-Gaea3StringOrDefault -Object $parsed -Key '__schema' -Default ''
	if ($schema -cne 'gaea3-passthrough-v2') {
		return [pscustomobject]@{
			Ok = $false
			Code = 'passthrough.unreadable'
			Message = "$Path has unsupported __schema '$schema' (expected 'gaea3-passthrough-v2'); re-run /gaea3-load."
		}
	}

	$sourceTerrain = Get-Gaea3JsonProperty -Object $parsed -Key 'source_terrain'
	if ($sourceTerrain -isnot [System.Text.Json.Nodes.JsonObject]) {
		return [pscustomobject]@{
			Ok = $false
			Code = 'passthrough.unreadable'
			Message = "$Path is missing 'source_terrain' object."
		}
	}

	$assetsNode = Get-Gaea3JsonProperty -Object $sourceTerrain -Key 'Assets'
	$assetsValues = Get-Gaea3JsonProperty -Object $assetsNode -Key '$values'
	if ($assetsValues -isnot [System.Text.Json.Nodes.JsonArray] -or $assetsValues.Count -eq 0 -or $assetsValues[0] -isnot [System.Text.Json.Nodes.JsonObject]) {
		return [pscustomobject]@{
			Ok = $false
			Code = 'passthrough.unreadable'
			Message = "$Path is missing 'source_terrain.Assets.`$values[0]' object."
		}
	}
	$asset = [System.Text.Json.Nodes.JsonObject]$assetsValues[0]
	$terrain = Get-Gaea3JsonProperty -Object $asset -Key 'Terrain'
	if ($terrain -isnot [System.Text.Json.Nodes.JsonObject]) {
		return [pscustomobject]@{
			Ok = $false
			Code = 'passthrough.unreadable'
			Message = "$Path is missing 'source_terrain.Assets.`$values[0].Terrain' object."
		}
	}
	$nodesObj = Get-Gaea3JsonProperty -Object $terrain -Key 'Nodes'
	if ($nodesObj -isnot [System.Text.Json.Nodes.JsonObject]) {
		return [pscustomobject]@{
			Ok = $false
			Code = 'passthrough.unreadable'
			Message = "$Path is missing 'source_terrain.Assets.`$values[0].Terrain.Nodes' object."
		}
	}

	return [pscustomobject]@{
		Ok = $true
		Passthrough = $parsed
		SourceTerrain = $sourceTerrain
		Asset = $asset
		Terrain = $terrain
		Nodes = $nodesObj
	}
}

function New-Gaea3ValidationEntry {
	param(
		[int] $NodeId,
		[string] $Rule,
		[string] $Message
	)

	return [ordered]@{
		nodeId = $NodeId
		rule = $Rule
		message = $Message
	}
}

function Resolve-Gaea3MarkdownPath {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory)]
		[string] $InputPath,
		[string] $RepositoryRoot = ''
	)

	$resolved = $InputPath
	if ([string]::IsNullOrEmpty([IO.Path]::GetDirectoryName($resolved))) {
		if ([IO.Path]::GetExtension($resolved) -ine '.md') {
			$resolved = "$resolved.md"
		}
		if (-not [string]::IsNullOrWhiteSpace($RepositoryRoot)) {
			$resolved = Join-Path $RepositoryRoot (Join-Path 'Temp' $resolved)
		}
		else {
			$resolved = Join-Path 'Temp' $resolved
		}
	}
	elseif (-not [IO.Path]::IsPathRooted($resolved) -and -not [string]::IsNullOrWhiteSpace($RepositoryRoot)) {
		$resolved = Join-Path $RepositoryRoot $resolved
	}
	return [IO.Path]::GetFullPath($resolved)
}

function Test-Gaea3MarkdownView {
	[CmdletBinding()]
	param(
		[AllowEmptyString()]
		[string] $InputPath = '',
		[string] $RepositoryRoot = ''
	)

	$envelope = [ordered]@{
		schemaVersion = 'broken-engine-gaea3-markdown/v1'
		status = 'error'
		code = 'internal.error'
		message = 'Markdown validation did not run.'
		payload = [ordered]@{
			markdownPath = $null
			passthroughPath = $null
			nodeCount = 0
			edgeCount = 0
			entryCount = 0
			entriesTruncated = $false
			entries = @()
		}
	}

	$complete = {
		param([int]$ExitCode, [string]$Status, [string]$Code, [string]$Message)
		$envelope.status = $Status
		$envelope.code = $Code
		$envelope.message = $Message
		$entriesList = [System.Collections.Generic.List[object]]::new()
		foreach ($item in $envelope.payload.entries) { $entriesList.Add($item) }
		$envelope.payload.entries = @($entriesList.ToArray())
		$json = $envelope | ConvertTo-Json -Depth 32 -Compress
		while ($json.Length -gt $script:MaximumValidationEnvelopeCharacters -and $entriesList.Count -gt 0) {
			$entriesList.RemoveAt($entriesList.Count - 1)
			$envelope.payload.entriesTruncated = $true
			$envelope.payload.entries = @($entriesList.ToArray())
			$json = $envelope | ConvertTo-Json -Depth 32 -Compress
		}
		return [pscustomobject]@{
			ExitCode = $ExitCode
			Envelope = $envelope
			Json = $json
		}
	}

	try {
		if ([string]::IsNullOrWhiteSpace($InputPath)) {
			return (& $complete 2 'blocked' 'input.invalid' 'Expected the path to a loaded Gaea 3 Markdown file.')
		}
		$markdownPath = Resolve-Gaea3MarkdownPath -InputPath $InputPath -RepositoryRoot $RepositoryRoot
		if ([IO.Path]::GetExtension($markdownPath) -ine '.md') {
			return (& $complete 2 'blocked' 'input.invalid' "Not a Markdown file: $markdownPath")
		}
		$passthroughPath = $markdownPath.Substring(0, $markdownPath.Length - 3) + '.passthrough.json'
		$envelope.payload.markdownPath = $markdownPath
		$envelope.payload.passthroughPath = $passthroughPath

		if (-not (Test-Path -LiteralPath $markdownPath -PathType Leaf)) {
			return (& $complete 2 'blocked' 'markdown.missing' "Markdown file not found: $markdownPath")
		}
		if (-not (Test-Path -LiteralPath $passthroughPath -PathType Leaf)) {
			return (& $complete 2 'blocked' 'passthrough.missing' "Sidecar not found: $passthroughPath")
		}

		try {
			$mdRaw = [IO.File]::ReadAllText($markdownPath)
		}
		catch {
			return (& $complete 2 'blocked' 'markdown.unreadable' "${markdownPath}: $($_.Exception.Message)")
		}

		$mdText = $mdRaw.Replace("`r`n", "`n").Replace("`r", "`n")
		$fmParsed = ConvertFrom-Gaea3Frontmatter -MarkdownText $mdText
		$mermaid = ConvertFrom-Gaea3Mermaid -Body $fmParsed.Body
		if (-not $mermaid.Found) {
			return (& $complete 2 'blocked' 'markdown.structure-unparsed' 'No ```mermaid topology block found.')
		}
		$nodeSections = ConvertFrom-Gaea3NodeSections -Body $fmParsed.Body
		if (-not $nodeSections.Found) {
			return (& $complete 2 'blocked' 'markdown.structure-unparsed' "No '## Nodes' section found.")
		}

		$ptData = Read-Gaea3PassthroughV2 -Path $passthroughPath
		if (-not $ptData.Ok) {
			return (& $complete 2 'blocked' $ptData.Code $ptData.Message)
		}

		# Build string-keyed map of passthrough nodes from source_terrain.Assets.$values[0].Terrain.Nodes
		$ptNodes = @{}
		foreach ($kv in $ptData.Nodes) {
			if ($kv.Key.StartsWith('$', [StringComparison]::Ordinal)) { continue }
			if ($kv.Value -is [System.Text.Json.Nodes.JsonObject]) {
				$ptNodes[$kv.Key] = $kv.Value
			}
		}

		$mermaidIds = $mermaid.Ids
		$edges = $mermaid.Edges
		$sectionHeadings = $nodeSections.Headings
		$sections = $nodeSections.Sections

		$mermaidIdSet = [System.Collections.Generic.HashSet[int]]::new()
		foreach ($id in $mermaidIds) { [void]$mermaidIdSet.Add($id) }
		$sectionIdSet = [System.Collections.Generic.HashSet[int]]::new()
		foreach ($id in $sections.Keys) { [void]$sectionIdSet.Add([int]$id) }

		$entries = [System.Collections.Generic.List[object]]::new()

		# 1. mermaid-node-without-section / section-without-mermaid-node
		$onlyMermaid = [System.Collections.Generic.List[int]]::new()
		foreach ($id in $mermaidIdSet) {
			if (-not $sectionIdSet.Contains($id)) { $onlyMermaid.Add($id) }
		}
		$onlyMermaid.Sort()
		foreach ($nid in $onlyMermaid) {
			$entries.Add((New-Gaea3ValidationEntry -NodeId $nid -Rule 'mermaid-node-without-section' -Message "Mermaid declares n$nid but no '### n${nid}:' section exists."))
		}
		$onlySection = [System.Collections.Generic.List[int]]::new()
		foreach ($id in $sectionIdSet) {
			if (-not $mermaidIdSet.Contains($id)) { $onlySection.Add($id) }
		}
		$onlySection.Sort()
		foreach ($nid in $onlySection) {
			$entries.Add((New-Gaea3ValidationEntry -NodeId $nid -Rule 'section-without-mermaid-node' -Message "Section '### n${nid}:' has no n$nid node in the Mermaid block."))
		}

		# 2. duplicate-node-id
		$sectionIdList = [System.Collections.Generic.List[int]]::new()
		foreach ($h in $sectionHeadings) { $sectionIdList.Add($h.Id) }
		foreach ($pair in @(@('section', $sectionIdList), @('Mermaid', $mermaidIds))) {
			$listName = $pair[0]
			$idList = $pair[1]
			$counts = @{}
			$order = [System.Collections.Generic.List[int]]::new()
			foreach ($nid in $idList) {
				if (-not $counts.ContainsKey($nid)) {
					$counts[$nid] = 1
					$order.Add($nid)
				}
				else {
					$counts[$nid]++
				}
			}
			foreach ($nid in $order) {
				if ($counts[$nid] -gt 1) {
					$entries.Add((New-Gaea3ValidationEntry -NodeId $nid -Rule 'duplicate-node-id' -Message "Node id $nid is declared $($counts[$nid]) times in the $listName list."))
				}
			}
		}

		# 3. new-node-id-below-100
		$newNodeIds = [System.Collections.Generic.List[int]]::new()
		foreach ($nid in $sectionIdSet) {
			if (-not $ptNodes.ContainsKey("$nid")) {
				$newNodeIds.Add($nid)
			}
		}
		$newNodeIds.Sort()
		foreach ($nid in $newNodeIds) {
			if ($nid -lt $script:MinimumNodeId) {
				$entries.Add((New-Gaea3ValidationEntry -NodeId $nid -Rule 'new-node-id-below-100' -Message "Added node n$nid has an id below $script:MinimumNodeId; Gaea loads it deactivated."))
			}
		}

		# 4. edge-endpoint-missing / edge-port-catalogue-missing / edge-port-invalid
		$knownIds = [System.Collections.Generic.HashSet[int]]::new($sectionIdSet)
		foreach ($id in $mermaidIdSet) { [void]$knownIds.Add($id) }
		foreach ($e in $edges) {
			$endpoints = @(
				@('source', $e.FromId, $e.FromPort, 'Out', 'output'),
				@('target', $e.ToId, $e.ToPort, 'In', 'input')
			)
			foreach ($ep in $endpoints) {
				$role = $ep[0]
				$nid = [int]$ep[1]
				$portName = [string]$ep[2]
				$dirToken = [string]$ep[3]
				$dirLabel = [string]$ep[4]
				if (-not $knownIds.Contains($nid)) {
					$entries.Add((New-Gaea3ValidationEntry -NodeId $nid -Rule 'edge-endpoint-missing' -Message "Edge n$($e.FromId) --> n$($e.ToId) names $role node n$nid, which does not exist."))
					continue
				}
				if (-not $ptNodes.ContainsKey("$nid")) {
					$entries.Add((New-Gaea3ValidationEntry -NodeId $nid -Rule 'edge-port-catalogue-missing' -Message "Edge n$($e.FromId) --> n$($e.ToId) names $role node n$nid, which has no passthrough port catalogue."))
					continue
				}
				$ptNode = $ptNodes["$nid"]
				$portsObj = Get-Gaea3JsonProperty -Object $ptNode -Key 'Ports'
				$portsValues = Get-Gaea3JsonProperty -Object $portsObj -Key '$values'
				$portList = [System.Collections.Generic.List[System.Text.Json.Nodes.JsonObject]]::new()
				if ($portsValues -is [System.Text.Json.Nodes.JsonArray]) {
					foreach ($p in $portsValues) {
						if ($p -is [System.Text.Json.Nodes.JsonObject]) { $portList.Add($p) }
					}
				}
				$valid = $false
				if ($role -ceq 'source') {
					foreach ($p in $portList) {
						$pName = Get-Gaea3StringOrDefault -Object $p -Key 'Name'
						$pType = Get-Gaea3StringOrDefault -Object $p -Key 'Type'
						if ($pName -ceq $portName -and $pType.Contains($dirToken, [StringComparison]::Ordinal)) {
							$valid = $true
							break
						}
					}
				}
				else {
					$firstMatch = $null
					foreach ($p in $portList) {
						$pName = Get-Gaea3StringOrDefault -Object $p -Key 'Name'
						if ($pName -ceq $portName) {
							$firstMatch = $p
							break
						}
					}
					if ($null -ne $firstMatch) {
						$pType = Get-Gaea3StringOrDefault -Object $firstMatch -Key 'Type'
						$valid = $pType.Contains($dirToken, [StringComparison]::Ordinal)
					}
				}
				if (-not $valid) {
					$entries.Add((New-Gaea3ValidationEntry -NodeId $nid -Rule 'edge-port-invalid' -Message "Edge n$($e.FromId) --> n$($e.ToId) names $role port '$portName', which is not an $dirLabel port on n$nid."))
				}
			}
		}

		# 5. required-input-unwired
		$wired = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::Ordinal)
		foreach ($e in $edges) {
			[void]$wired.Add("$($e.ToId)|$($e.ToPort)")
		}
		foreach ($nidKey in $sections.Keys) {
			$sec = $sections[$nidKey]
			$nid = $sec.Id
			$reqPorts = [System.Collections.Generic.List[string]]::new()
			if ($ptNodes.ContainsKey($nidKey)) {
				$portsObj = Get-Gaea3JsonProperty -Object $ptNodes[$nidKey] -Key 'Ports'
				$portsValues = Get-Gaea3JsonProperty -Object $portsObj -Key '$values'
				if ($portsValues -is [System.Text.Json.Nodes.JsonArray]) {
					foreach ($p in $portsValues) {
						if ($p -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
						$pType = Get-Gaea3StringOrDefault -Object $p -Key 'Type'
						if ($pType.Contains('Required', [StringComparison]::Ordinal)) {
							$pName = Get-Gaea3StringOrDefault -Object $p -Key 'Name'
							if (-not [string]::IsNullOrEmpty($pName)) { $reqPorts.Add($pName) }
						}
					}
				}
			}
			else {
				if ($script:Gaea3RequiredInputTypes.Contains($sec.Type)) {
					$reqPorts.Add('In')
				}
			}
			foreach ($port in $reqPorts) {
				if (-not $wired.Contains("$nid|$port")) {
					$entries.Add((New-Gaea3ValidationEntry -NodeId $nid -Rule 'required-input-unwired' -Message "$($sec.Type) node n$nid has required input port '$port' unwired; it loads deactivated."))
				}
			}
		}

		# 6. input-port-multiple-producers
		$producers = @{}
		foreach ($e in $edges) {
			$key = "$($e.ToId)|$($e.ToPort)"
			if (-not $producers.ContainsKey($key)) {
				$producers[$key] = [pscustomobject]@{
					ToId = $e.ToId
					ToPort = $e.ToPort
					Sources = [System.Collections.Generic.List[int]]::new()
				}
			}
			$producers[$key].Sources.Add($e.FromId)
		}
		$sortedProducerGroups = $producers.Values | Sort-Object -Property ToId, ToPort
		foreach ($grp in $sortedProducerGroups) {
			if ($grp.Sources.Count -gt 1) {
				$listed = ($grp.Sources | ForEach-Object { "n$_" }) -join ', '
				$entries.Add((New-Gaea3ValidationEntry -NodeId $grp.ToId -Rule 'input-port-multiple-producers' -Message "Input port '$($grp.ToPort)' on n$($grp.ToId) is fed by $($grp.Sources.Count) producers ($listed); Gaea allows one."))
			}
		}

		# 7. no-path-to-output
		$anchors = [System.Collections.Generic.HashSet[int]]::new()
		foreach ($nidKey in $sections.Keys) {
			$sec = $sections[$nidKey]
			if ($sec.Type -ceq 'Export' -or $sec.RawProperties.Contains('SaveDefinition')) {
				[void]$anchors.Add($sec.Id)
			}
		}
		if ($anchors.Count -gt 0) {
			$downstream = @{}
			foreach ($e in $edges) {
				if (-not $downstream.ContainsKey($e.FromId)) {
					$downstream[$e.FromId] = [System.Collections.Generic.List[int]]::new()
				}
				$downstream[$e.FromId].Add($e.ToId)
			}
			foreach ($nidKey in $sections.Keys) {
				$sec = $sections[$nidKey]
				$nid = $sec.Id
				if ($sec.RawProperties.Contains('Marked') -and $sec.RawProperties['Marked'] -ceq 'true') {
					continue
				}
				$reached = $false
				$seen = [System.Collections.Generic.HashSet[int]]::new()
				[void]$seen.Add($nid)
				$stack = [System.Collections.Generic.Stack[int]]::new()
				$stack.Push($nid)
				while ($stack.Count -gt 0 -and -not $reached) {
					$curr = $stack.Pop()
					if ($anchors.Contains($curr)) {
						$reached = $true
						break
					}
					if ($downstream.ContainsKey($curr)) {
						foreach ($nxt in $downstream[$curr]) {
							if ($seen.Add($nxt)) {
								$stack.Push($nxt)
							}
						}
					}
				}
				if (-not $reached) {
					$entries.Add((New-Gaea3ValidationEntry -NodeId $nid -Rule 'no-path-to-output' -Message "Node n$nid has no downstream path to an Export or SaveDefinition node and is not Marked; it will not bake."))
				}
			}
		}

		# 8. passthrough-type-mismatch
		foreach ($h in $sectionHeadings) {
			$nid = $h.Id
			$actual = $h.Type
			if (-not $ptNodes.ContainsKey("$nid")) { continue }
			$typeFqn = Get-Gaea3StringOrDefault -Object $ptNodes["$nid"] -Key '$type'
			if ([string]::IsNullOrEmpty($typeFqn)) { continue }
			$expected = Get-Gaea3ShortType -TypeFqn $typeFqn
			if ($actual -cne $expected) {
				$entries.Add((New-Gaea3ValidationEntry -NodeId $nid -Rule 'passthrough-type-mismatch' -Message "Node n$nid heading type '$actual' differs from passthrough type '$expected'; save pins `$type from passthrough."))
			}
		}

		# 9. directives-passthrough-mismatch
		foreach ($nidKey in $sections.Keys) {
			$sec = $sections[$nidKey]
			$nid = $sec.Id
			if (-not $ptNodes.ContainsKey($nidKey)) { continue }
			$ptDirectives = Get-Gaea3JsonProperty -Object $ptNodes[$nidKey] -Key 'Directives'
			$expectedArr = $null
			if ($ptDirectives -is [System.Text.Json.Nodes.JsonArray]) {
				$expectedArr = $ptDirectives
			}
			$expectedJson = if ($null -ne $expectedArr) { $expectedArr.ToJsonString($script:CompactJsonOptions) } else { '[]' }
			$hasNonEmptyExpected = ($null -ne $expectedArr -and $expectedArr.Count -gt 0)

			$mismatch = $false
			$actualDesc = '(omitted)'
			if ($sec.HasDirectives) {
				if ($sec.Directives -is [System.Text.Json.Nodes.JsonArray]) {
					$actualDesc = $sec.Directives.ToJsonString($script:CompactJsonOptions)
					if ($actualDesc -cne $expectedJson) {
						$mismatch = $true
					}
				}
				else {
					$actualDesc = $sec.DirectivesRaw
					$mismatch = $true
				}
			}
			elseif ($hasNonEmptyExpected) {
				$mismatch = $true
			}

			if ($mismatch) {
				$entries.Add((New-Gaea3ValidationEntry -NodeId $nid -Rule 'directives-passthrough-mismatch' -Message "Node n$nid directives '$actualDesc' differs from passthrough Directives '$expectedJson'; directives are read-only and preserved from passthrough."))
			}
		}

		$envelope.payload.nodeCount = $sections.Count
		$envelope.payload.edgeCount = $edges.Count
		$envelope.payload.entryCount = $entries.Count
		$envelope.payload.entriesTruncated = ($entries.Count -gt $script:MaximumValidationEntries)
		$capped = [System.Collections.Generic.List[object]]::new()
		$limit = [Math]::Min($entries.Count, $script:MaximumValidationEntries)
		for ($i = 0; $i -lt $limit; $i++) {
			$item = $entries[$i]
			$msg = [string]$item.message
			$item['messageTruncated'] = ($msg.Length -gt $script:MaximumValidationMessageLength)
			if ($msg.Length -gt $script:MaximumValidationMessageLength) {
				$item['message'] = $msg.Substring(0, $script:MaximumValidationMessageLength)
			}
			$capped.Add($item)
		}
		$envelope.payload.entries = @($capped.ToArray())

		if ($entries.Count -gt 0) {
			return (& $complete 0 'pass' 'markdown.entries-reported' "Reported $($entries.Count) validation entries.")
		}
		return (& $complete 0 'pass' 'ok' 'No validation entries.')
	}
	catch {
		return (& $complete 1 'error' 'internal.error' "$($_.Exception.GetType().Name): $($_.Exception.Message)")
	}
}

function Set-Gaea3PortRecord {
	param(
		[Parameter(Mandatory)]
		[System.Text.Json.Nodes.JsonObject] $Port,
		[Parameter(Mandatory)]
		[System.Text.Json.Nodes.JsonObject] $Record
	)

	if ($Port.ContainsKey('Record')) {
		$Port['Record'] = $Record
		return
	}
	# Insert Record in canonical slot (right after Type, before IsExporting/Parent).
	$entries = [System.Collections.Generic.List[object]]::new()
	foreach ($kv in $Port) {
		$entries.Add(@($kv.Key, $kv.Value))
	}
	$Port.Clear()
	$inserted = $false
	foreach ($pair in $entries) {
		$k = $pair[0]
		$v = $pair[1]
		if (-not $inserted -and ($k -ceq 'IsExporting' -or $k -ceq 'Parent')) {
			$Port['Record'] = $Record
			$inserted = $true
		}
		$Port[$k] = $v
		if (-not $inserted -and $k -ceq 'Type') {
			$Port['Record'] = $Record
			$inserted = $true
		}
	}
	if (-not $inserted) {
		$Port['Record'] = $Record
	}
}

function Invoke-Gaea3RenumberIds {
	param(
		[Parameter(Mandatory)]
		[System.Text.Json.Nodes.JsonObject] $Root,
		[Parameter(Mandatory)]
		[System.Text.Json.Nodes.JsonObject] $Terrain
	)

	$counter = [ref]0
	$remap = @{}

	function Reassign-Node([System.Text.Json.Nodes.JsonNode] $Node) {
		if ($Node -is [System.Text.Json.Nodes.JsonObject]) {
			if ($Node.ContainsKey('$ref') -and -not $Node.ContainsKey('$id')) {
				return
			}
			$counter.Value++
			$newId = $counter.Value.ToString([System.Globalization.CultureInfo]::InvariantCulture)
			if ($Node.ContainsKey('$id')) {
				$oldNode = $Node['$id']
				if ($oldNode -is [System.Text.Json.Nodes.JsonValue] -and $oldNode.GetValueKind() -eq [System.Text.Json.JsonValueKind]::String) {
					$remap[$oldNode.GetValue[string]()] = $newId
				}
			}

			# Enforce $id as the first property key on every non-$ref JsonObject.
			$firstKey = $null
			foreach ($kv in $Node) {
				$firstKey = $kv.Key
				break
			}
			if ($firstKey -ceq '$id') {
				$Node['$id'] = [System.Text.Json.Nodes.JsonValue]::Create($newId)
			}
			else {
				$pairs = [System.Collections.Generic.List[object]]::new()
				foreach ($kv in $Node) {
					if ($kv.Key -ceq '$id') { continue }
					$pairs.Add(@($kv.Key, $kv.Value))
				}
				$Node.Clear()
				$Node['$id'] = [System.Text.Json.Nodes.JsonValue]::Create($newId)
				foreach ($pair in $pairs) {
					$Node[$pair[0]] = $pair[1]
				}
			}

			foreach ($kv in $Node) {
				if ($kv.Key -ceq '$id') { continue }
				if ($null -ne $kv.Value) {
					Reassign-Node $kv.Value
				}
			}
		}
		elseif ($Node -is [System.Text.Json.Nodes.JsonArray]) {
			foreach ($item in $Node) {
				if ($null -ne $item) {
					Reassign-Node $item
				}
			}
		}
	}

	function Fixup-Refs([System.Text.Json.Nodes.JsonNode] $Node) {
		if ($Node -is [System.Text.Json.Nodes.JsonObject]) {
			if ($Node.ContainsKey('$ref')) {
				$refVal = $Node['$ref']
				if ($refVal -is [System.Text.Json.Nodes.JsonValue] -and $refVal.GetValueKind() -eq [System.Text.Json.JsonValueKind]::String) {
					$oldRef = $refVal.GetValue[string]()
					if ($remap.ContainsKey($oldRef)) {
						$Node['$ref'] = [System.Text.Json.Nodes.JsonValue]::Create($remap[$oldRef])
					}
				}
			}
			foreach ($kv in $Node) {
				if ($kv.Key -ceq '$ref') { continue }
				if ($null -ne $kv.Value) {
					Fixup-Refs $kv.Value
				}
			}
		}
		elseif ($Node -is [System.Text.Json.Nodes.JsonArray]) {
			foreach ($item in $Node) {
				if ($null -ne $item) {
					Fixup-Refs $item
				}
			}
		}
	}

	Reassign-Node $Root
	Fixup-Refs $Root

	$nodesObj = Get-Gaea3JsonProperty -Object $Terrain -Key 'Nodes'
	if ($nodesObj -is [System.Text.Json.Nodes.JsonObject]) {
		foreach ($kv in $nodesObj) {
			if ($kv.Key.StartsWith('$', [StringComparison]::Ordinal)) { continue }
			$node = $kv.Value
			if ($node -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
			$nodeIdStr = Get-Gaea3StringOrDefault -Object $node -Key '$id'
			if ([string]::IsNullOrEmpty($nodeIdStr)) { continue }
			$portsObj = Get-Gaea3JsonProperty -Object $node -Key 'Ports'
			$portsValues = Get-Gaea3JsonProperty -Object $portsObj -Key '$values'
			if ($portsValues -is [System.Text.Json.Nodes.JsonArray]) {
				foreach ($port in $portsValues) {
					if ($port -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
					$parentRef = [System.Text.Json.Nodes.JsonObject]::new()
					$parentRef['$ref'] = [System.Text.Json.Nodes.JsonValue]::Create($nodeIdStr)
					$port['Parent'] = $parentRef
				}
			}
		}
	}
}

function Assert-Gaea3SavedTerrainInvariants {
	param(
		[Parameter(Mandatory)]
		[System.Text.Json.Nodes.JsonObject] $Root,
		[Parameter(Mandatory)]
		[System.Text.Json.Nodes.JsonObject] $Terrain
	)

	$expectedId = [ref]0

	function Test-IdOrder([System.Text.Json.Nodes.JsonNode] $Node) {
		if ($Node -is [System.Text.Json.Nodes.JsonObject]) {
			if ($Node.ContainsKey('$ref')) {
				if ($Node.ContainsKey('$id')) {
					throw 'Post-save invariant failed: a $ref object also carries $id.'
				}
				return
			}
			$expectedId.Value++
			$expectedStr = $expectedId.Value.ToString([System.Globalization.CultureInfo]::InvariantCulture)
			$firstKey = $null
			foreach ($kv in $Node) {
				$firstKey = $kv.Key
				break
			}
			if ($firstKey -cne '$id') {
				throw "Post-save invariant failed: expected first key '`$id' = '$expectedStr', found '$firstKey'."
			}
			$idVal = $Node['$id']
			$actualId = if ($idVal -is [System.Text.Json.Nodes.JsonValue] -and $idVal.GetValueKind() -eq [System.Text.Json.JsonValueKind]::String) {
				$idVal.GetValue[string]()
			}
			else {
				$null
			}
			if ($actualId -cne $expectedStr) {
				throw "Post-save invariant failed: expected '`$id' = '$expectedStr', found '$actualId'."
			}
			foreach ($kv in $Node) {
				if ($kv.Key -ceq '$id') { continue }
				if ($null -ne $kv.Value) {
					Test-IdOrder $kv.Value
				}
			}
		}
		elseif ($Node -is [System.Text.Json.Nodes.JsonArray]) {
			foreach ($item in $Node) {
				if ($null -ne $item) {
					Test-IdOrder $item
				}
			}
		}
	}

	Test-IdOrder $Root

	$nodesObj = Get-Gaea3JsonProperty -Object $Terrain -Key 'Nodes'
	if ($nodesObj -isnot [System.Text.Json.Nodes.JsonObject]) {
		throw 'Post-save invariant failed: Terrain.Nodes is not a JSON object.'
	}
	foreach ($kv in $nodesObj) {
		if ($kv.Key.StartsWith('$', [StringComparison]::Ordinal)) { continue }
		$node = $kv.Value
		if ($node -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
		$nodeIdStr = Get-Gaea3StringOrDefault -Object $node -Key '$id'
		if ([string]::IsNullOrEmpty($nodeIdStr)) {
			throw "Post-save invariant failed: node n$($kv.Key) is missing `$id."
		}
		$portsObj = Get-Gaea3JsonProperty -Object $node -Key 'Ports'
		$portsValues = Get-Gaea3JsonProperty -Object $portsObj -Key '$values'
		if ($portsValues -isnot [System.Text.Json.Nodes.JsonArray]) { continue }
		foreach ($port in $portsValues) {
			if ($port -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
			$portName = Get-Gaea3StringOrDefault -Object $port -Key 'Name'
			$parentObj = Get-Gaea3JsonProperty -Object $port -Key 'Parent'
			$parentRef = if ($parentObj -is [System.Text.Json.Nodes.JsonObject]) {
				Get-Gaea3StringOrDefault -Object $parentObj -Key '$ref'
			}
			else {
				''
			}
			if ($parentRef -cne $nodeIdStr) {
				throw "Post-save invariant failed: node n$($kv.Key) port '$portName' Parent.`$ref ('$parentRef') does not match owning node `$id ('$nodeIdStr')."
			}
			if ($port.ContainsKey('Record') -and $null -ne $port['Record']) {
				$rec = $port['Record']
				$isValidNode = if ($rec -is [System.Text.Json.Nodes.JsonObject]) {
					Get-Gaea3JsonProperty -Object $rec -Key 'IsValid'
				}
				else {
					$null
				}
				if ($isValidNode -isnot [System.Text.Json.Nodes.JsonValue] -or $isValidNode.GetValueKind() -ne [System.Text.Json.JsonValueKind]::True) {
					throw "Post-save invariant failed: node n$($kv.Key) port '$portName' bound Record is missing IsValid: true."
				}
			}
		}
	}
}

function Save-Gaea3TerrainView {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory)]
		[string] $MarkdownPath,
		[Parameter(Mandatory)]
		[string] $PassthroughPath,
		[Parameter(Mandatory)]
		[string] $OutputPath
	)

	$ptData = Read-Gaea3PassthroughV2 -Path $PassthroughPath
	if (-not $ptData.Ok) {
		throw $ptData.Message
	}

	$mdRaw = [IO.File]::ReadAllText($MarkdownPath)
	$mdText = $mdRaw.Replace("`r`n", "`n").Replace("`r", "`n")
	$fmParsed = ConvertFrom-Gaea3Frontmatter -MarkdownText $mdText
	$fm = $fmParsed.Frontmatter
	$body = $fmParsed.Body
	$mermaid = ConvertFrom-Gaea3Mermaid -Body $body
	$nodeSections = ConvertFrom-Gaea3NodeSections -Body $body
	$parsedNotes = ConvertFrom-Gaea3Notes -Body $body
	$parsedVariables = ConvertFrom-Gaea3Variables -Body $body

	$warnings = [System.Collections.Generic.List[string]]::new()

	# Deep-clone source_terrain so every unedited Gaea 3 structure survives untouched.
	$root = [System.Text.Json.Nodes.JsonObject]($ptData.SourceTerrain.DeepClone())
	$asset = [System.Text.Json.Nodes.JsonObject]($root['Assets']['$values'][0])
	$terrain = [System.Text.Json.Nodes.JsonObject]($asset['Terrain'])

	# 1. Frontmatter patching
	if ($fm.Contains('file_id')) { $root['Id'] = Copy-Gaea3JsonNode $fm['file_id'] }
	if ($fm.Contains('branch')) { $root['Branch'] = Copy-Gaea3JsonNode $fm['branch'] }
	if ($fm.Contains('terrain_id')) { $terrain['Id'] = Copy-Gaea3JsonNode $fm['terrain_id'] }
	if ($fm.Contains('width')) { $terrain['Width'] = Copy-Gaea3JsonNode $fm['width'] }
	if ($fm.Contains('height')) { $terrain['Height'] = Copy-Gaea3JsonNode $fm['height'] }
	if ($fm.Contains('ratio')) { $terrain['Ratio'] = Copy-Gaea3JsonNode $fm['ratio'] }
	if ($fm.Contains('build_resolution')) {
		$buildDef = Get-Gaea3JsonProperty -Object $asset -Key 'BuildDefinition'
		$sizing = Get-Gaea3JsonProperty -Object $buildDef -Key 'Sizing'
		if ($sizing -is [System.Text.Json.Nodes.JsonObject]) {
			$sizing['Resolution'] = Copy-Gaea3JsonNode $fm['build_resolution']
		}
	}

	$metaOverlay = [ordered]@{
		Version = 'gaea_version'
		ModifiedVersion = 'modified_version'
		Edition = 'edition'
		Name = 'name'
		Description = 'description'
		DateCreated = 'date_created'
		DateLastBuilt = 'date_last_built'
		DateLastSaved = 'date_last_saved'
	}
	foreach ($metaTarget in @(
		(Get-Gaea3JsonProperty -Object $terrain -Key 'Metadata'),
		(Get-Gaea3JsonProperty -Object $root -Key 'Metadata')
	)) {
		if ($metaTarget -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
		foreach ($metaKey in $metaOverlay.Keys) {
			$fmKey = $metaOverlay[$metaKey]
			if ($fm.Contains($fmKey) -and $metaTarget.ContainsKey($metaKey)) {
				$metaTarget[$metaKey] = Copy-Gaea3JsonNode $fm[$fmKey]
			}
		}
	}

	# 2. Nodes patching
	$nodesObj = [System.Text.Json.Nodes.JsonObject]($terrain['Nodes'])
	$siblingTypes = @{}
	foreach ($kv in $nodesObj) {
		if ($kv.Key.StartsWith('$', [StringComparison]::Ordinal)) { continue }
		if ($kv.Value -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
		$fqn = Get-Gaea3StringOrDefault -Object $kv.Value -Key '$type'
		if (-not [string]::IsNullOrEmpty($fqn)) {
			$st = Get-Gaea3ShortType -TypeFqn $fqn
			if (-not [string]::IsNullOrEmpty($st) -and -not $siblingTypes.ContainsKey($st)) {
				$siblingTypes[$st] = $fqn
			}
		}
	}

	$parsedSections = $nodeSections.Sections
	$removedNodeKeys = [System.Collections.Generic.List[string]]::new()
	foreach ($kv in $nodesObj) {
		if ($kv.Key.StartsWith('$', [StringComparison]::Ordinal)) { continue }
		if (-not $parsedSections.Contains($kv.Key)) {
			$removedNodeKeys.Add($kv.Key)
		}
	}
	foreach ($rk in $removedNodeKeys) {
		[void]$nodesObj.Remove($rk)
	}

	foreach ($nidStr in $parsedSections.Keys) {
		$mdNode = $parsedSections[$nidStr]
		$nid = $mdNode.Id

		if ($nodesObj.ContainsKey($nidStr) -and $nodesObj[$nidStr] -is [System.Text.Json.Nodes.JsonObject]) {
			$existing = [System.Text.Json.Nodes.JsonObject]$nodesObj[$nidStr]
			$existingShortType = Get-Gaea3ShortType -TypeFqn (Get-Gaea3StringOrDefault -Object $existing -Key '$type')
			if ($mdNode.HasName) {
				$existing['Name'] = [System.Text.Json.Nodes.JsonValue]::Create([string]$mdNode.Name)
			}
			else {
				$existing['Name'] = [System.Text.Json.Nodes.JsonValue]::Create($existingShortType)
			}
			if ($mdNode.HasPosition) {
				$posObj = Get-Gaea3JsonProperty -Object $existing -Key 'Position'
				if ($posObj -isnot [System.Text.Json.Nodes.JsonObject]) {
					$posObj = [System.Text.Json.Nodes.JsonObject]::new()
					$existing['Position'] = $posObj
				}
				$posObj['X'] = Copy-Gaea3JsonNode $mdNode.Position[0]
				$posObj['Y'] = Copy-Gaea3JsonNode $mdNode.Position[1]
			}

			# Remove non-structural keys absent from Markdown.
			$keysToDelete = [System.Collections.Generic.List[string]]::new()
			foreach ($prop in $existing) {
				if ($script:NodeStructuralKeys.Contains($prop.Key)) { continue }
				if (-not $mdNode.Properties.Contains($prop.Key)) {
					$keysToDelete.Add($prop.Key)
				}
			}
			foreach ($dk in $keysToDelete) {
				[void]$existing.Remove($dk)
			}

			# Patch non-structural properties in-place.
			foreach ($pk in $mdNode.Properties.Keys) {
				if ($script:NodeStructuralKeys.Contains($pk)) { continue }
				$existing[$pk] = Copy-Gaea3JsonNode $mdNode.Properties[$pk]
			}
		}
		else {
			$warnings.Add("WARNING: node n$nid ($($mdNode.Type)) has no passthrough entry; type FQN and ports will be synthesized — Gaea may reject it")
			$sectionType = [string]$mdNode.Type
			$typeFqn = $null
			if ($siblingTypes.ContainsKey($sectionType)) {
				$typeFqn = $siblingTypes[$sectionType]
			}
			elseif ($sectionType.StartsWith('V3.', [StringComparison]::Ordinal)) {
				$typeFqn = "QuadSpinner.Gaea.Nodes.Nodes.V3.$($sectionType.Substring(3)), Gaea.Nodes"
			}
			else {
				$typeFqn = "QuadSpinner.Gaea.Nodes.$sectionType, Gaea.Nodes"
				$warnings.Add("WARNING: n$nid ($sectionType) missing type_fqn; synthesized as $typeFqn (assumes Nodes namespace; automation/exporter types live elsewhere)")
			}

			$newShortType = Get-Gaea3ShortType -TypeFqn $typeFqn
			$newNode = [System.Text.Json.Nodes.JsonObject]::new()
			$newNode['$type'] = [System.Text.Json.Nodes.JsonValue]::Create($typeFqn)
			foreach ($pk in $mdNode.Properties.Keys) {
				if ($script:NodeStructuralKeys.Contains($pk)) { continue }
				$newNode[$pk] = Copy-Gaea3JsonNode $mdNode.Properties[$pk]
			}
			$newNode['Id'] = [System.Text.Json.Nodes.JsonValue]::Create($nid)
			$newNode['Name'] = [System.Text.Json.Nodes.JsonValue]::Create($(if ($mdNode.HasName) { [string]$mdNode.Name } else { $newShortType }))
			$posObj = [System.Text.Json.Nodes.JsonObject]::new()
			$posObj['X'] = if ($mdNode.HasPosition) { Copy-Gaea3JsonNode $mdNode.Position[0] } else { [System.Text.Json.Nodes.JsonNode]::Parse('0.0') }
			$posObj['Y'] = if ($mdNode.HasPosition) { Copy-Gaea3JsonNode $mdNode.Position[1] } else { [System.Text.Json.Nodes.JsonNode]::Parse('0.0') }
			$newNode['Position'] = $posObj
			$newNode['Directives'] = [System.Text.Json.Nodes.JsonArray]::new()
			$portsObj = [System.Text.Json.Nodes.JsonObject]::new()
			$portsObj['$values'] = [System.Text.Json.Nodes.JsonArray]::new()
			$newNode['Ports'] = $portsObj
			$modsObj = [System.Text.Json.Nodes.JsonObject]::new()
			$modsObj['$values'] = [System.Text.Json.Nodes.JsonArray]::new()
			$newNode['Modifiers'] = $modsObj
			$nodesObj[$nidStr] = $newNode
		}
	}

	# 3. Mermaid edges patching
	$edges = $mermaid.Edges
	$consumedEdges = [System.Collections.Generic.HashSet[int]]::new()
	$wiredEdgeCount = 0
	$nodeCount = 0

	foreach ($kv in $nodesObj) {
		if ($kv.Key.StartsWith('$', [StringComparison]::Ordinal)) { continue }
		$node = $kv.Value
		if ($node -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
		$nodeCount++
		[int] $nid = 0
		if (-not [int]::TryParse($kv.Key, [ref]$nid)) { continue }

		$portsObj = Get-Gaea3JsonProperty -Object $node -Key 'Ports'
		$portsValues = Get-Gaea3JsonProperty -Object $portsObj -Key '$values'
		if ($portsValues -isnot [System.Text.Json.Nodes.JsonArray]) { continue }

		foreach ($port in $portsValues) {
			if ($port -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
			$portName = Get-Gaea3StringOrDefault -Object $port -Key 'Name'
			$portType = Get-Gaea3StringOrDefault -Object $port -Key 'Type'
			$isInputCapable = ([string]::IsNullOrEmpty($portType) -or $portType.Contains('In', [StringComparison]::Ordinal))

			$matchedIdx = -1
			if ($isInputCapable) {
				for ($ei = 0; $ei -lt $edges.Count; $ei++) {
					if ($consumedEdges.Contains($ei)) { continue }
					$e = $edges[$ei]
					if ($e.ToId -eq $nid -and $e.ToPort -ceq $portName) {
						$matchedIdx = $ei
						break
					}
				}
			}

			if ($matchedIdx -ge 0) {
				$e = $edges[$matchedIdx]
				$rec = [System.Text.Json.Nodes.JsonObject]::new()
				$rec['From'] = [System.Text.Json.Nodes.JsonValue]::Create([int]$e.FromId)
				$rec['To'] = [System.Text.Json.Nodes.JsonValue]::Create([int]$e.ToId)
				$rec['FromPort'] = [System.Text.Json.Nodes.JsonValue]::Create([string]$e.FromPort)
				$rec['ToPort'] = [System.Text.Json.Nodes.JsonValue]::Create([string]$e.ToPort)
				$rec['IsValid'] = [System.Text.Json.Nodes.JsonValue]::Create($true)
				Set-Gaea3PortRecord -Port $port -Record $rec
				[void]$consumedEdges.Add($matchedIdx)
				$wiredEdgeCount++
			}
			elseif ($port.ContainsKey('Record')) {
				[void]$port.Remove('Record')
			}
		}
	}

	for ($ei = 0; $ei -lt $edges.Count; $ei++) {
		if (-not $consumedEdges.Contains($ei)) {
			$e = $edges[$ei]
			$warnings.Add("WARNING: edge n$($e.FromId) -> n$($e.ToId) (port '$($e.ToPort)') not wired — no matching input port on target")
		}
	}

	# 4. Notes patching
	$notesObj = Get-Gaea3JsonProperty -Object $terrain -Key 'Notes'
	if ($notesObj -isnot [System.Text.Json.Nodes.JsonObject]) {
		$notesObj = [System.Text.Json.Nodes.JsonObject]::new()
		$terrain['Notes'] = $notesObj
	}
	$removedNoteKeys = [System.Collections.Generic.List[string]]::new()
	foreach ($kv in $notesObj) {
		if ($kv.Key.StartsWith('$', [StringComparison]::Ordinal)) { continue }
		if (-not $parsedNotes.Contains($kv.Key)) {
			$removedNoteKeys.Add($kv.Key)
		}
	}
	foreach ($rk in $removedNoteKeys) {
		[void]$notesObj.Remove($rk)
	}
	foreach ($noteKey in $parsedNotes.Keys) {
		$noteId = [int]$noteKey
		$n = $parsedNotes[$noteKey]
		$noteObj = $null
		if ($notesObj.ContainsKey($noteKey) -and $notesObj[$noteKey] -is [System.Text.Json.Nodes.JsonObject]) {
			$noteObj = [System.Text.Json.Nodes.JsonObject]$notesObj[$noteKey]
		}
		else {
			$noteObj = [System.Text.Json.Nodes.JsonObject]::new()
			$notesObj[$noteKey] = $noteObj
		}
		$noteObj['Id'] = [System.Text.Json.Nodes.JsonValue]::Create($noteId)
		$noteObj['Name'] = if ($n.Contains('name')) { Copy-Gaea3JsonNode $n['name'] } else { [System.Text.Json.Nodes.JsonValue]::Create('Note') }
		$noteObj['Markdown'] = if ($n.Contains('markdown')) { Copy-Gaea3JsonNode $n['markdown'] } else { [System.Text.Json.Nodes.JsonValue]::Create('') }
		$noteObj['Color'] = if ($n.Contains('color')) { Copy-Gaea3JsonNode $n['color'] } else { [System.Text.Json.Nodes.JsonValue]::Create('Gray') }

		$posObj = Get-Gaea3JsonProperty -Object $noteObj -Key 'Position'
		if ($posObj -isnot [System.Text.Json.Nodes.JsonObject]) {
			$posObj = [System.Text.Json.Nodes.JsonObject]::new()
			$noteObj['Position'] = $posObj
		}
		$posPair = if ($n.Contains('position')) { $n['position'] } else { @([System.Text.Json.Nodes.JsonNode]::Parse('0.0'), [System.Text.Json.Nodes.JsonNode]::Parse('0.0')) }
		$posObj['X'] = Copy-Gaea3JsonNode $posPair[0]
		$posObj['Y'] = Copy-Gaea3JsonNode $posPair[1]

		$sizeObj = Get-Gaea3JsonProperty -Object $noteObj -Key 'Size'
		if ($sizeObj -isnot [System.Text.Json.Nodes.JsonObject]) {
			$sizeObj = [System.Text.Json.Nodes.JsonObject]::new()
			$noteObj['Size'] = $sizeObj
		}
		$sizePair = if ($n.Contains('size')) { $n['size'] } else { @([System.Text.Json.Nodes.JsonNode]::Parse('200.0'), [System.Text.Json.Nodes.JsonNode]::Parse('100.0')) }
		$sizeObj['X'] = Copy-Gaea3JsonNode $sizePair[0]
		$sizeObj['Y'] = Copy-Gaea3JsonNode $sizePair[1]

		$noteObj['Type'] = if ($n.Contains('type')) { Copy-Gaea3JsonNode $n['type'] } else { [System.Text.Json.Nodes.JsonValue]::Create('OnlyText') }
	}
	$noteCount = $parsedNotes.Count

	# 5. Variables patching
	$automation = Get-Gaea3JsonProperty -Object $asset -Key 'Automation'
	if ($automation -is [System.Text.Json.Nodes.JsonObject]) {
		$varsObj = Get-Gaea3JsonProperty -Object $automation -Key 'Variables'
		if ($varsObj -isnot [System.Text.Json.Nodes.JsonObject] -and $parsedVariables.Count -gt 0) {
			$varsObj = [System.Text.Json.Nodes.JsonObject]::new()
			$automation['Variables'] = $varsObj
		}
		if ($varsObj -is [System.Text.Json.Nodes.JsonObject]) {
			$removedVarKeys = [System.Collections.Generic.List[string]]::new()
			foreach ($kv in $varsObj) {
				if ($kv.Key.StartsWith('$', [StringComparison]::Ordinal)) { continue }
				if (-not $parsedVariables.Contains($kv.Key)) {
					$removedVarKeys.Add($kv.Key)
				}
			}
			foreach ($rk in $removedVarKeys) {
				[void]$varsObj.Remove($rk)
			}
			foreach ($vk in $parsedVariables.Keys) {
				$varsObj[$vk] = Copy-Gaea3JsonNode $parsedVariables[$vk]
			}
		}
	}

	# Renumber $id (first key on every non-$ref JsonObject), remap $ref, fixup Port.Parent.
	Invoke-Gaea3RenumberIds -Root $root -Terrain $terrain
	Assert-Gaea3SavedTerrainInvariants -Root $root -Terrain $terrain

	Write-Gaea3FileAtomic -Destination $OutputPath -Content ($root.ToJsonString($script:IndentedJsonOptions) + "`n")

	return [pscustomobject]@{
		OutputPath = $OutputPath
		NodeCount = $nodeCount
		EdgeCount = $wiredEdgeCount
		NoteCount = $noteCount
		Warnings = [string[]]$warnings.ToArray()
	}
}

Export-ModuleMember -Function @(
	'Get-Gaea3NodesDocPath',
	'Get-Gaea3CacheDirectory',
	'Get-Gaea3CacheFilePath',
	'Write-Gaea3FileAtomic',
	'Read-Gaea3TerrainJson',
	'Get-Gaea3VersionDrift',
	'Get-Gaea3ShortType',
	'Export-Gaea3TerrainView',
	'Resolve-Gaea3MarkdownPath',
	'Test-Gaea3MarkdownView',
	'Save-Gaea3TerrainView'
)
