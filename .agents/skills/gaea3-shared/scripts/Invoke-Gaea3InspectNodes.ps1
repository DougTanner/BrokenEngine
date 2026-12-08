# Strictly read-only Gaea 3 node and .terrain schema inspector: queries
# Nodes.json (via Get-Gaea3NodesDocPath from Gaea3Common.psm1) and extracts
# observed $type strings, port catalogues, directives, and property shapes
# from reference Gaea 3 .terrain files without invoking Gaea binaries.
[CmdletBinding()]
param(
	[switch] $ListTypes,
	[string] $Type = '',
	[string] $Search = '',
	[string[]] $TerrainPath = @()
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

Import-Module -Name (Join-Path $PSScriptRoot 'Gaea3Common.psm1') -Force

$script:StructuralKeys = [System.Collections.Generic.HashSet[string]]::new(
	[string[]]@('$id', '$type', 'Id', 'Name', 'Position', 'Ports', 'Modifiers', 'Directives'),
	[System.StringComparer]::Ordinal
)

$script:CompactJson = [System.Text.Json.JsonSerializerOptions]::new()
$script:CompactJson.WriteIndented = $false
$script:CompactJson.Encoder = [System.Text.Encodings.Web.JavaScriptEncoder]::UnsafeRelaxedJsonEscaping

function Get-JsonString {
	param(
		[AllowNull()]
		[System.Text.Json.Nodes.JsonNode] $Object,
		[Parameter(Mandatory)]
		[string] $Key
	)

	if ($Object -is [System.Text.Json.Nodes.JsonObject] -and $Object.ContainsKey($Key)) {
		$val = $Object[$Key]
		if ($val -is [System.Text.Json.Nodes.JsonValue] -and $val.GetValueKind() -eq [System.Text.Json.JsonValueKind]::String) {
			return $val.GetValue[string]()
		}
	}
	return ''
}

function Get-JsonValueKindLabel {
	param(
		[AllowNull()]
		[System.Text.Json.Nodes.JsonNode] $Node
	)

	if ($null -eq $Node) { return 'Null' }
	if ($Node -is [System.Text.Json.Nodes.JsonObject]) { return 'Object' }
	if ($Node -is [System.Text.Json.Nodes.JsonArray]) { return 'Array' }
	$val = [System.Text.Json.Nodes.JsonValue] $Node
	switch ($val.GetValueKind()) {
		([System.Text.Json.JsonValueKind]::String) { return 'String' }
		([System.Text.Json.JsonValueKind]::Number) { return 'Number' }
		([System.Text.Json.JsonValueKind]::True) { return 'Boolean' }
		([System.Text.Json.JsonValueKind]::False) { return 'Boolean' }
		([System.Text.Json.JsonValueKind]::Null) { return 'Null' }
		default { return 'Value' }
	}
}

function Format-CompactSample {
	param(
		[AllowNull()]
		[System.Text.Json.Nodes.JsonNode] $Node
	)

	if ($null -eq $Node) { return 'null' }
	$raw = $Node.ToJsonString($script:CompactJson)
	if ($raw.Length -gt 80) {
		return $raw.Substring(0, 77) + '...'
	}
	return $raw
}

function Read-Gaea3NodesCatalog {
	param(
		[Parameter(Mandatory)]
		[string] $Path
	)

	$raw = [IO.File]::ReadAllText($Path)
	$opts = [System.Text.Json.JsonDocumentOptions]::new()
	$opts.AllowTrailingCommas = $true
	$parsed = [System.Text.Json.Nodes.JsonNode]::Parse($raw, $null, $opts)
	if ($null -eq $parsed -or $parsed -isnot [System.Text.Json.Nodes.JsonArray]) {
		throw "Nodes.json at '$Path' did not parse to a JSON array."
	}

	$entries = [System.Collections.Generic.List[System.Text.Json.Nodes.JsonObject]]::new()
	$byName = [System.Collections.Generic.Dictionary[string, System.Text.Json.Nodes.JsonObject]]::new(
		[StringComparer]::OrdinalIgnoreCase
	)
	foreach ($item in $parsed) {
		if ($item -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
		$name = Get-JsonString -Object $item -Key 'Name'
		if ([string]::IsNullOrEmpty($name)) { continue }
		$entries.Add($item)
		if (-not $byName.ContainsKey($name)) {
			$byName[$name] = $item
		}
	}
	return [pscustomobject]@{
		Path = $Path
		Entries = $entries
		ByName = $byName
	}
}

function Write-FlubsTree {
	param(
		[AllowNull()]
		[System.Text.Json.Nodes.JsonNode] $FlubsNode,
		[int] $IndentLevel = 1
	)

	if ($FlubsNode -isnot [System.Text.Json.Nodes.JsonArray]) { return }
	$prefix = '  ' * $IndentLevel
	foreach ($flub in $FlubsNode) {
		if ($flub -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
		$fName = Get-JsonString -Object $flub -Key 'Name'
		$fType = Get-JsonString -Object $flub -Key 'Type'
		$fDesc = (Get-JsonString -Object $flub -Key 'Description').Trim()
		$typePart = if (-not [string]::IsNullOrEmpty($fType)) { " [$fType]" } else { '' }
		$descPart = if (-not [string]::IsNullOrEmpty($fDesc)) { " - $fDesc" } else { '' }
		[Console]::Out.WriteLine("$prefix- $fName$typePart$descPart")
		if ($flub.ContainsKey('Flubs') -and $null -ne $flub['Flubs']) {
			Write-FlubsTree -FlubsNode $flub['Flubs'] -IndentLevel ($IndentLevel + 1)
		}
	}
}

function Find-FlubMatches {
	param(
		[AllowNull()]
		[System.Text.Json.Nodes.JsonNode] $FlubsNode,
		[Parameter(Mandatory)]
		[regex] $Pattern,
		[string] $ParentPath = '',
		[Parameter(Mandatory)]
		[AllowEmptyCollection()]
		[System.Collections.Generic.List[string]] $Hits
	)

	if ($FlubsNode -isnot [System.Text.Json.Nodes.JsonArray]) { return }
	foreach ($flub in $FlubsNode) {
		if ($flub -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
		$fName = Get-JsonString -Object $flub -Key 'Name'
		$fType = Get-JsonString -Object $flub -Key 'Type'
		$fDesc = Get-JsonString -Object $flub -Key 'Description'
		$path = if ([string]::IsNullOrEmpty($ParentPath)) { $fName } else { "$ParentPath.$fName" }
		if ($Pattern.IsMatch($fName) -or $Pattern.IsMatch($fDesc)) {
			$typeTag = if (-not [string]::IsNullOrEmpty($fType)) { " [$fType]" } else { '' }
			$Hits.Add("$path$typeTag")
		}
		if ($flub.ContainsKey('Flubs') -and $null -ne $flub['Flubs']) {
			Find-FlubMatches -FlubsNode $flub['Flubs'] -Pattern $Pattern -ParentPath $path -Hits $Hits
		}
	}
}

function Read-TerrainNodeSchemas {
	param(
		[Parameter(Mandatory)]
		[string[]] $Paths,
		[AllowNull()]
		[System.Collections.Generic.Dictionary[string, System.Text.Json.Nodes.JsonObject]] $CatalogByName
	)

	$schemas = [System.Collections.Generic.Dictionary[string, object]]::new(
		[StringComparer]::OrdinalIgnoreCase
	)

	foreach ($p in $Paths) {
		$fullPath = [IO.Path]::GetFullPath($p)
		if (-not (Test-Path -LiteralPath $fullPath -PathType Leaf)) {
			throw "Terrain file not found: '$fullPath'."
		}
		$root = Read-Gaea3TerrainJson -Path $fullPath
		if (-not $root.ContainsKey('Assets') -or $root['Assets'] -isnot [System.Text.Json.Nodes.JsonObject]) {
			continue
		}
		$assetsObj = $root['Assets']
		if (-not $assetsObj.ContainsKey('$values') -or $assetsObj['$values'] -isnot [System.Text.Json.Nodes.JsonArray]) {
			continue
		}
		foreach ($asset in $assetsObj['$values']) {
			if ($asset -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
			if (-not $asset.ContainsKey('Terrain') -or $asset['Terrain'] -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
			$terrain = $asset['Terrain']
			if (-not $terrain.ContainsKey('Nodes') -or $terrain['Nodes'] -isnot [System.Text.Json.Nodes.JsonObject]) { continue }

			foreach ($kv in $terrain['Nodes']) {
				if ($kv.Key.StartsWith('$', [StringComparison]::Ordinal)) { continue }
				$node = $kv.Value
				if ($node -isnot [System.Text.Json.Nodes.JsonObject]) { continue }

				$typeFqn = Get-JsonString -Object $node -Key '$type'
				$shortType = Get-Gaea3ShortType -TypeFqn $typeFqn
				if ([string]::IsNullOrEmpty($shortType)) {
					$shortType = Get-JsonString -Object $node -Key 'Name'
				}
				if ([string]::IsNullOrEmpty($shortType)) { continue }

				if (-not $schemas.ContainsKey($shortType)) {
					$inCatalog = ($null -ne $CatalogByName) -and $CatalogByName.ContainsKey($shortType)
					$schemas[$shortType] = [pscustomobject]@{
						ShortType = $shortType
						InNodesJson = $inCatalog
						InstanceCount = 0
						TypeFqns = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
						Directives = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
						Ports = [System.Collections.Specialized.OrderedDictionary]::new([StringComparer]::Ordinal)
						Properties = [System.Collections.Specialized.OrderedDictionary]::new([StringComparer]::Ordinal)
					}
				}
				$entry = $schemas[$shortType]
				$entry.InstanceCount++
				if (-not [string]::IsNullOrEmpty($typeFqn)) {
					[void]$entry.TypeFqns.Add($typeFqn)
				}

				if ($node.ContainsKey('Directives') -and $node['Directives'] -is [System.Text.Json.Nodes.JsonArray]) {
					foreach ($d in $node['Directives']) {
						if ($d -is [System.Text.Json.Nodes.JsonValue] -and $d.GetValueKind() -eq [System.Text.Json.JsonValueKind]::String) {
							[void]$entry.Directives.Add($d.GetValue[string]())
						}
					}
				}

				if ($node.ContainsKey('Ports') -and $node['Ports'] -is [System.Text.Json.Nodes.JsonObject]) {
					$portsObj = $node['Ports']
					if ($portsObj.ContainsKey('$values') -and $portsObj['$values'] -is [System.Text.Json.Nodes.JsonArray]) {
						foreach ($port in $portsObj['$values']) {
							if ($port -isnot [System.Text.Json.Nodes.JsonObject]) { continue }
							$pName = Get-JsonString -Object $port -Key 'Name'
							if ([string]::IsNullOrEmpty($pName)) { continue }
							$pDisplay = Get-JsonString -Object $port -Key 'DisplayName'
							$pType = Get-JsonString -Object $port -Key 'Type'
							if (-not $entry.Ports.Contains($pName)) {
								$entry.Ports[$pName] = [pscustomobject]@{
									Name = $pName
									DisplayNames = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
									Types = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
								}
							}
							$pInfo = $entry.Ports[$pName]
							if (-not [string]::IsNullOrEmpty($pDisplay)) { [void]$pInfo.DisplayNames.Add($pDisplay) }
							if (-not [string]::IsNullOrEmpty($pType)) { [void]$pInfo.Types.Add($pType) }
						}
					}
				}

				foreach ($prop in $node) {
					if ($script:StructuralKeys.Contains($prop.Key)) { continue }
					$kind = Get-JsonValueKindLabel -Node $prop.Value
					$sample = Format-CompactSample -Node $prop.Value
					if (-not $entry.Properties.Contains($prop.Key)) {
						$entry.Properties[$prop.Key] = [pscustomobject]@{
							Name = $prop.Key
							Kinds = [System.Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
							Samples = [System.Collections.Generic.List[string]]::new()
						}
					}
					$propInfo = $entry.Properties[$prop.Key]
					[void]$propInfo.Kinds.Add($kind)
					if ($propInfo.Samples.Count -lt 3 -and -not $propInfo.Samples.Contains($sample)) {
						$propInfo.Samples.Add($sample)
					}
				}
			}
		}
	}

	return $schemas
}

function Write-TerrainSchemaEntry {
	param(
		[Parameter(Mandatory)]
		[object] $Entry
	)

	$catalogNote = if ($Entry.InNodesJson) { 'in Nodes.json' } else { 'absent from Nodes.json' }
	[Console]::Out.WriteLine("## $($Entry.ShortType) (Terrain reference; $catalogNote; $($Entry.InstanceCount) instance(s))")
	foreach ($fqn in ($Entry.TypeFqns | Sort-Object)) {
		[Console]::Out.WriteLine("  `$type: $fqn")
	}
	if ($Entry.Directives.Count -gt 0) {
		[Console]::Out.WriteLine("  Directives: $(($Entry.Directives | Sort-Object) -join ', ')")
	}
	if ($Entry.Ports.Count -gt 0) {
		[Console]::Out.WriteLine('  Ports:')
		foreach ($pKey in $Entry.Ports.Keys) {
			$p = $Entry.Ports[$pKey]
			$dnList = @($p.DisplayNames | Sort-Object)
			$tList = @($p.Types | Sort-Object)
			$dnPart = if ($dnList.Count -gt 0) { " (DisplayName: $($dnList -join ' | '))" } else { '' }
			$tPart = if ($tList.Count -gt 0) { " [$($tList -join ' | ')]" } else { '' }
			[Console]::Out.WriteLine("    - $($p.Name)$dnPart$tPart")
		}
	}
	if ($Entry.Properties.Count -gt 0) {
		[Console]::Out.WriteLine('  Observed properties:')
		foreach ($propKey in $Entry.Properties.Keys) {
			$pr = $Entry.Properties[$propKey]
			$kindsStr = ($pr.Kinds | Sort-Object) -join '|'
			$samplesStr = $pr.Samples -join ', '
			[Console]::Out.WriteLine("    - $($pr.Name) [$kindsStr]: $samplesStr")
		}
	}
}

try {
	$hasTerrain = ($null -ne $TerrainPath -and $TerrainPath.Count -gt 0)
	$hasQuery = $ListTypes.IsPresent -or (-not [string]::IsNullOrWhiteSpace($Type)) -or (-not [string]::IsNullOrWhiteSpace($Search))
	if (-not $hasQuery -and -not $hasTerrain) {
		[Console]::Error.WriteLine('Error: Specify at least one of -ListTypes, -Type <name>, -Search <pattern>, or -TerrainPath <path[]>.')
		exit 1
	}

	$resolvedNodesDoc = Get-Gaea3NodesDocPath

	$catalog = $null
	if (Test-Path -LiteralPath $resolvedNodesDoc -PathType Leaf) {
		$catalog = Read-Gaea3NodesCatalog -Path $resolvedNodesDoc
	}
	elseif (-not $hasTerrain) {
		[Console]::Error.WriteLine("Error: Gaea 3 Nodes.json not found at '$resolvedNodesDoc'.")
		exit 1
	}
	else {
		[Console]::Error.WriteLine("Warning: Nodes.json not found at '$resolvedNodesDoc'; inspecting -TerrainPath only.")
	}

	$terrainSchemas = $null
	if ($hasTerrain) {
		$catalogMap = if ($null -ne $catalog) { $catalog.ByName } else { $null }
		$terrainSchemas = Read-TerrainNodeSchemas -Paths $TerrainPath -CatalogByName $catalogMap
	}

	if ($ListTypes) {
		if ($null -ne $catalog) {
			[Console]::Out.WriteLine("# Nodes.json ($($catalog.Entries.Count) entries): $($catalog.Path)")
			$sortedDocNames = $catalog.Entries | ForEach-Object { Get-JsonString -Object $_ -Key 'Name' } | Sort-Object
			foreach ($name in $sortedDocNames) {
				[Console]::Out.WriteLine($name)
			}
		}
		if ($null -ne $terrainSchemas) {
			$absentTypes = @($terrainSchemas.Values | Where-Object { -not $_.InNodesJson } | ForEach-Object { $_.ShortType } | Sort-Object)
			[Console]::Out.WriteLine("# Terrain node types ($($terrainSchemas.Count) unique, $($absentTypes.Count) absent from Nodes.json):")
			foreach ($key in ($terrainSchemas.Keys | Sort-Object)) {
				$e = $terrainSchemas[$key]
				$fqns = ($e.TypeFqns | Sort-Object) -join ' | '
				$tag = if ($e.InNodesJson) { '' } else { ' [absent from Nodes.json]' }
				[Console]::Out.WriteLine("$($e.ShortType)$tag ($($e.InstanceCount)) - $fqns")
			}
		}
		exit 0
	}

	if (-not [string]::IsNullOrWhiteSpace($Type)) {
		$queryType = $Type.Trim()
		$shortQuery = Get-Gaea3ShortType -TypeFqn $queryType
		$foundAny = $false

		if ($null -ne $catalog) {
			$docEntry = $null
			if ($catalog.ByName.ContainsKey($queryType)) {
				$docEntry = $catalog.ByName[$queryType]
			}
			elseif (-not [string]::IsNullOrEmpty($shortQuery) -and $catalog.ByName.ContainsKey($shortQuery)) {
				$docEntry = $catalog.ByName[$shortQuery]
			}
			if ($null -ne $docEntry) {
				$foundAny = $true
				$dName = Get-JsonString -Object $docEntry -Key 'Name'
				$dDesc = (Get-JsonString -Object $docEntry -Key 'Description').Trim()
				[Console]::Out.WriteLine("## $dName (Nodes.json)")
				if (-not [string]::IsNullOrEmpty($dDesc)) {
					[Console]::Out.WriteLine("Description: $dDesc")
				}
				if ($docEntry.ContainsKey('Flubs') -and $docEntry['Flubs'] -is [System.Text.Json.Nodes.JsonArray] -and $docEntry['Flubs'].Count -gt 0) {
					[Console]::Out.WriteLine('Properties:')
					Write-FlubsTree -FlubsNode $docEntry['Flubs'] -IndentLevel 1
				}
			}
		}

		if ($null -ne $terrainSchemas) {
			$tEntry = $null
			if ($terrainSchemas.ContainsKey($queryType)) {
				$tEntry = $terrainSchemas[$queryType]
			}
			elseif (-not [string]::IsNullOrEmpty($shortQuery) -and $terrainSchemas.ContainsKey($shortQuery)) {
				$tEntry = $terrainSchemas[$shortQuery]
			}
			if ($null -ne $tEntry) {
				if ($foundAny) { [Console]::Out.WriteLine('') }
				$foundAny = $true
				Write-TerrainSchemaEntry -Entry $tEntry
			}
		}

		if (-not $foundAny) {
			$suggestions = [System.Collections.Generic.List[string]]::new()
			if ($null -ne $catalog) {
				foreach ($k in $catalog.ByName.Keys) {
					if ($k.IndexOf($queryType, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
						$suggestions.Add($k)
					}
				}
			}
			if ($null -ne $terrainSchemas) {
				foreach ($k in $terrainSchemas.Keys) {
					if ($k.IndexOf($queryType, [StringComparison]::OrdinalIgnoreCase) -ge 0 -and -not $suggestions.Contains($k)) {
						$suggestions.Add($k)
					}
				}
			}
			$msg = "Error: Node type '$queryType' not found."
			if ($suggestions.Count -gt 0) {
				$msg += " Similar: $(($suggestions | Sort-Object) -join ', ')."
			}
			[Console]::Error.WriteLine($msg)
			exit 1
		}
		exit 0
	}

	if (-not [string]::IsNullOrWhiteSpace($Search)) {
		$regex = $null
		try {
			$regex = [regex]::new($Search, [System.Text.RegularExpressions.RegexOptions]::IgnoreCase)
		}
		catch {
			[Console]::Error.WriteLine("Error: Invalid -Search regex '$Search': $($_.Exception.Message)")
			exit 1
		}

		$matchCount = 0
		if ($null -ne $catalog) {
			$docMatches = [System.Collections.Generic.List[string]]::new()
			foreach ($item in $catalog.Entries) {
				$name = Get-JsonString -Object $item -Key 'Name'
				$desc = Get-JsonString -Object $item -Key 'Description'
				$flubHits = [System.Collections.Generic.List[string]]::new()
				if ($item.ContainsKey('Flubs') -and $null -ne $item['Flubs']) {
					Find-FlubMatches -FlubsNode $item['Flubs'] -Pattern $regex -Hits $flubHits
				}
				$nameMatch = $regex.IsMatch($name)
				$descMatch = $regex.IsMatch($desc)
				if ($nameMatch -or $descMatch -or $flubHits.Count -gt 0) {
					$details = [System.Collections.Generic.List[string]]::new()
					if ($nameMatch) { $details.Add('name') }
					if ($descMatch) { $details.Add('description') }
					if ($flubHits.Count -gt 0) { $details.Add("flubs: $($flubHits -join ', ')") }
					$docMatches.Add("$name ($($details -join '; '))")
				}
			}
			if ($docMatches.Count -gt 0) {
				$matchCount += $docMatches.Count
				[Console]::Out.WriteLine("# Nodes.json matches ($($docMatches.Count)):")
				foreach ($line in ($docMatches | Sort-Object)) {
					[Console]::Out.WriteLine("  - $line")
				}
			}
		}

		if ($null -ne $terrainSchemas) {
			$tMatches = [System.Collections.Generic.List[string]]::new()
			foreach ($key in ($terrainSchemas.Keys | Sort-Object)) {
				$e = $terrainSchemas[$key]
				$hits = [System.Collections.Generic.List[string]]::new()
				if ($regex.IsMatch($e.ShortType)) { $hits.Add('type') }
				foreach ($fqn in $e.TypeFqns) {
					if ($regex.IsMatch($fqn)) { $hits.Add("`$type: $fqn"); break }
				}
				foreach ($pKey in $e.Ports.Keys) {
					$p = $e.Ports[$pKey]
					$pMatched = $regex.IsMatch($p.Name)
					if (-not $pMatched) {
						foreach ($dn in $p.DisplayNames) {
							if ($regex.IsMatch($dn)) { $pMatched = $true; break }
						}
					}
					if ($pMatched) { $hits.Add("port: $($p.Name)") }
				}
				foreach ($d in $e.Directives) {
					if ($regex.IsMatch($d)) { $hits.Add("directive: $d") }
				}
				foreach ($propKey in $e.Properties.Keys) {
					if ($regex.IsMatch($propKey)) { $hits.Add("prop: $propKey") }
				}
				if ($hits.Count -gt 0) {
					$tag = if ($e.InNodesJson) { '' } else { ' [absent from Nodes.json]' }
					$tMatches.Add("$($e.ShortType)$tag ($($hits -join '; '))")
				}
			}
			if ($tMatches.Count -gt 0) {
				$matchCount += $tMatches.Count
				[Console]::Out.WriteLine("# Terrain reference matches ($($tMatches.Count)):")
				foreach ($line in $tMatches) {
					[Console]::Out.WriteLine("  - $line")
				}
			}
		}

		if ($matchCount -eq 0) {
			[Console]::Out.WriteLine("# No matches for pattern '$Search'.")
		}
		exit 0
	}

	# -TerrainPath provided without -ListTypes/-Type/-Search: dump full observed terrain node catalog.
	$absentList = @($terrainSchemas.Values | Where-Object { -not $_.InNodesJson } | ForEach-Object { $_.ShortType } | Sort-Object)
	[Console]::Out.WriteLine("# Terrain inspection ($($TerrainPath.Count) file(s), $($terrainSchemas.Count) unique node types, $($absentList.Count) absent from Nodes.json)")
	if ($absentList.Count -gt 0) {
		[Console]::Out.WriteLine("# Absent from Nodes.json: $($absentList -join ', ')")
	}
	$sortedKeys = @($terrainSchemas.Keys | Sort-Object)
	for ($i = 0; $i -lt $sortedKeys.Count; $i++) {
		[Console]::Out.WriteLine('')
		Write-TerrainSchemaEntry -Entry $terrainSchemas[$sortedKeys[$i]]
	}
	exit 0
}
catch {
	[Console]::Error.WriteLine("Error: $($_.Exception.Message)")
	exit 1
}
