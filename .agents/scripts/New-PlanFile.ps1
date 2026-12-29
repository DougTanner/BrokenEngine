# Writes one executable Plan file with its byte-zero metadata marker and validates the tree afterwards.
# The body arrives as a file path so no transcript text is ever executed, and it is written verbatim
# except for rejecting an un-fenced `## Sweep` heading (sweep specifications live under Documents/Investigations/).
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $Area,
	[Parameter(Mandatory)][string] $Name,
	[Parameter(Mandatory)][string] $Body,
	[Parameter(Mandatory)][string] $Tier,
	[string[]] $DependsOn = @(),
	[string] $UserAuthorizedPriority,
	[string] $AgentCli,
	[string] $WorktreeCliExecutable
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1') -Force -DisableNameChecking

$script:MaximumDependsOn = 64
$script:MaximumDiagnostics = 16
$script:MaximumMessageLength = 256
$script:MaximumOutputBytes = 8192

$result = [ordered]@{
	schemaVersion = 'broken-engine-new-plan-file/v2'
	status = 'error'
	code = 'internal.error'
	message = 'Plan file creation did not run.'
	plan = $null
	createdUtc = $null
	tier = $null
	dependsOn = @()
	written = $false
	validation = $null
	truncated = $false
}

function Write-PlanFileDiagnostic([string] $Message) { [Console]::Error.WriteLine("NewPlanFile: $Message") }

function Limit-PlanFileText([string] $Value) {
	if ($null -eq $Value) { return '' }
	$text = $Value.Trim()
	if ($text.Length -le $script:MaximumMessageLength) { return $text }
	$result.truncated = $true
	return $text.Substring(0, $script:MaximumMessageLength)
}

function Complete-PlanFile([int] $ExitCode, [string] $Status, [string] $Code, [string] $Message) {
	$result.status = $Status
	$result.code = $Code
	$result.message = Limit-PlanFileText $Message
	$json = $result | ConvertTo-Json -Depth 32 -Compress
	if ([Text.Encoding]::UTF8.GetByteCount($json) -gt $script:MaximumOutputBytes) {
		$result.truncated = $true
		if ($null -ne $result.validation) {
			foreach ($detailKey in @('diagnostics', 'notices')) {
				if ($result.validation.Contains($detailKey)) {
					$result.validation[$detailKey] = @()
				}
			}
			$json = $result | ConvertTo-Json -Depth 32 -Compress
		}
		if ([Text.Encoding]::UTF8.GetByteCount($json) -gt $script:MaximumOutputBytes -and @($result.dependsOn).Count -gt 0) {
			$allDependsOn = [string[]] @($result.dependsOn)
			$low = 0
			$high = $allDependsOn.Count - 1
			$bestCount = 0
			while ($low -le $high) {
				$mid = [int][Math]::Floor(($low + $high) / 2)
				if ($mid -gt 0) {
					$result.dependsOn = [string[]] @($allDependsOn[0..($mid - 1)])
				} else {
					$result.dependsOn = [string[]] @()
				}
				$candidateJson = $result | ConvertTo-Json -Depth 32 -Compress
				if ([Text.Encoding]::UTF8.GetByteCount($candidateJson) -le $script:MaximumOutputBytes) {
					$bestCount = $mid
					$low = $mid + 1
				} else {
					$high = $mid - 1
				}
			}
			if ($bestCount -gt 0) {
				$result.dependsOn = [string[]] @($allDependsOn[0..($bestCount - 1)])
			} else {
				$result.dependsOn = [string[]] @()
			}
			$json = $result | ConvertTo-Json -Depth 32 -Compress
		}
		if ([Text.Encoding]::UTF8.GetByteCount($json) -gt $script:MaximumOutputBytes) {
			$result.validation = $null
			$json = $result | ConvertTo-Json -Depth 32 -Compress
		}
	}
	[Console]::Out.Write($json)
	exit $ExitCode
}

function Get-PlanFileRelativePath([string] $FullPath, [string] $Root) {
	$rootWithSeparator = $Root.TrimEnd([IO.Path]::DirectorySeparatorChar, [IO.Path]::AltDirectorySeparatorChar) + [IO.Path]::DirectorySeparatorChar
	return $FullPath.Substring($rootWithSeparator.Length).Replace([IO.Path]::DirectorySeparatorChar, '/').Replace([IO.Path]::AltDirectorySeparatorChar, '/')
}

function Test-PlanFileContained([string] $FullPath, [string] $Root) {
	$rootWithSeparator = $Root.TrimEnd([IO.Path]::DirectorySeparatorChar, [IO.Path]::AltDirectorySeparatorChar) + [IO.Path]::DirectorySeparatorChar
	return $FullPath.StartsWith($rootWithSeparator, [StringComparison]::OrdinalIgnoreCase)
}

function Invoke-PlanFileProcess([string] $Executable, [string[]] $Arguments, [string] $WorkingDirectory) {
	$encoding = [Text.UTF8Encoding]::new($false)
	$start = [Diagnostics.ProcessStartInfo]::new()
	$start.FileName = $Executable
	$start.WorkingDirectory = $WorkingDirectory
	$start.UseShellExecute = $false
	$start.CreateNoWindow = $true
	$start.RedirectStandardOutput = $true
	$start.RedirectStandardError = $true
	$start.StandardOutputEncoding = $encoding
	$start.StandardErrorEncoding = $encoding
	foreach ($argument in $Arguments) { [void] $start.ArgumentList.Add($argument) }
	$process = [Diagnostics.Process]::new()
	$process.StartInfo = $start
	if (-not $process.Start()) { throw "Could not start '$Executable'." }
	$stdoutTask = $process.StandardOutput.ReadToEndAsync()
	$stderrTask = $process.StandardError.ReadToEndAsync()
	$process.WaitForExit()
	$response = [pscustomobject]@{ ExitCode = $process.ExitCode; Stdout = $stdoutTask.GetAwaiter().GetResult(); Stderr = $stderrTask.GetAwaiter().GetResult() }
	$process.Dispose()
	return $response
}

try {
	$repositoryRoot = Get-AgentCanonicalPath (Join-Path $PSScriptRoot '..\..')
	$plansRoot = Get-AgentCanonicalPath (Join-Path $repositoryRoot 'Documents\Plans')

	if ([IO.Path]::GetFileName($Name) -cne $Name -or $Name -cmatch '[\\/]') {
		Complete-PlanFile 1 'error' 'input.name-directory-component' "Plan -Name must be a bare filename with no directory component: '$Name'."
	}
	if ($Name -cnotmatch '^[A-Z][A-Za-z0-9]*\.md$') {
		Complete-PlanFile 1 'error' 'input.name-invalid' "Plan -Name must match '^[A-Z][A-Za-z0-9]*\.md$': '$Name'."
	}
	if ($PSBoundParameters.ContainsKey('AgentCli') -and -not ([string]::Equals($AgentCli, 'claude', [StringComparison]::Ordinal) -or [string]::Equals($AgentCli, 'codex', [StringComparison]::Ordinal) -or [string]::Equals($AgentCli, 'agy', [StringComparison]::Ordinal))) {
		Complete-PlanFile 1 'error' 'input.agent-cli-invalid' "Plan -AgentCli must be one of 'claude', 'codex', or 'agy': '$AgentCli'."
	}
	if ($Tier -cnotin '1', '2', '3') {
		Complete-PlanFile 1 'error' 'input.tier-invalid' "Plan -Tier must be 1, 2, or 3: '$Tier'."
	}
	[long] $priority = 0
	if ($PSBoundParameters.ContainsKey('UserAuthorizedPriority') -and -not [long]::TryParse($UserAuthorizedPriority, [Globalization.NumberStyles]::None, [Globalization.CultureInfo]::InvariantCulture, [ref] $priority)) {
		Complete-PlanFile 1 'error' 'input.priority-invalid' "Plan -UserAuthorizedPriority must be a whole number from 0 to $([long]::MaxValue): '$UserAuthorizedPriority'."
	}

	# Each session private project clone carries a Plans root, Projects/<Name>/Documents/Plans (Documents/Plans/AGENTS.md).
	$privateRepos = @(@(Get-AgentPrivateProjectRepositories $repositoryRoot) | ForEach-Object {
		[pscustomobject]@{
			Name = $_.Name
			Prefix = $_.Prefix
			Root = $_.Root
			PlansRoot = Get-AgentCanonicalPath (Join-Path $_.Root 'Documents\Plans')
		}
	})
	$primaryWorktreeRoot = $repositoryRoot
	$worktreeList = @(Invoke-AgentGit @('-C', $repositoryRoot, 'worktree', 'list', '--porcelain'))
	foreach ($wtLine in $worktreeList) {
		if ($wtLine.StartsWith('worktree ', [StringComparison]::Ordinal)) {
			$primaryWorktreeRoot = Get-AgentCanonicalPath $wtLine.Substring('worktree '.Length).Trim()
			break
		}
	}
	$primaryPrivateRepos = if ($primaryWorktreeRoot.Equals($repositoryRoot, [StringComparison]::OrdinalIgnoreCase)) {
		@()
	} else {
		@(Get-AgentPrivateProjectRepositories $primaryWorktreeRoot)
	}
	$depPrivateRepos = [Collections.Generic.List[object]]::new()
	$depPrivateByName = [Collections.Generic.Dictionary[string, object]]::new([StringComparer]::OrdinalIgnoreCase)
	foreach ($repo in $privateRepos) {
		$entry = [pscustomobject]@{
			Name = $repo.Name
			Prefix = $repo.Prefix
			PlansRoots = [Collections.Generic.List[string]]::new([string[]]@($repo.PlansRoot))
		}
		$depPrivateRepos.Add($entry)
		$depPrivateByName[$repo.Name] = $entry
	}
	foreach ($repo in $primaryPrivateRepos) {
		$primaryPlansRoot = Get-AgentCanonicalPath (Join-Path $repo.Root 'Documents\Plans')
		if ($depPrivateByName.ContainsKey($repo.Name)) {
			$existing = $depPrivateByName[$repo.Name]
			if (-not ($existing.PlansRoots | Where-Object { $_.Equals($primaryPlansRoot, [StringComparison]::OrdinalIgnoreCase) })) {
				$existing.PlansRoots.Add($primaryPlansRoot)
			}
		} else {
			$expectedPlansRoot = Get-AgentCanonicalPath (Join-Path $repositoryRoot "Projects\$($repo.Name)\Documents\Plans")
			$roots = [Collections.Generic.List[string]]::new([string[]]@($expectedPlansRoot))
			if (-not $primaryPlansRoot.Equals($expectedPlansRoot, [StringComparison]::OrdinalIgnoreCase)) {
				$roots.Add($primaryPlansRoot)
			}
			$entry = [pscustomobject]@{
				Name = $repo.Name
				Prefix = $repo.Prefix
				PlansRoots = $roots
			}
			$depPrivateRepos.Add($entry)
			$depPrivateByName[$repo.Name] = $entry
		}
	}

	$areaInput = $Area.Replace('\', '/').Trim()
	$areaFull = if ([IO.Path]::IsPathFullyQualified($areaInput)) {
		Get-AgentCanonicalPath $areaInput
	} elseif ($areaInput -ceq 'Documents/Plans' -or $areaInput.StartsWith('Documents/Plans/', [StringComparison]::Ordinal) -or $areaInput -cmatch '^Projects/[^/]+/Documents/Plans(?:/|$)') {
		Get-AgentCanonicalPath (Join-Path $repositoryRoot $areaInput)
	} else {
		Get-AgentCanonicalPath (Join-Path $plansRoot $areaInput)
	}
	$targetPrivateRepo = $null
	foreach ($repo in $privateRepos) {
		if (Test-PlanFileContained $areaFull $repo.PlansRoot) { $targetPrivateRepo = $repo; break }
	}
	$areaPlansRoot = if ($null -ne $targetPrivateRepo) { $targetPrivateRepo.PlansRoot } else { $plansRoot }
	if (-not (Test-PlanFileContained $areaFull $areaPlansRoot)) {
		Complete-PlanFile 1 'error' 'input.area-outside-plans' "Plan -Area must resolve beneath Documents/Plans, or beneath a private project's Projects/<Name>/Documents/Plans: '$Area'."
	}
	if (-not (Test-Path -LiteralPath $areaFull -PathType Container)) {
		# Git keeps no empty directory, so a documented area loses its directory with its last Plan.
		$documentedAreas = [Collections.Generic.List[string]]::new()
		$inPlanFiles = $false
		foreach ($line in [IO.File]::ReadAllLines((Join-Path $plansRoot 'AGENTS.md'))) {
			if ($line -ceq '## Plan files') { $inPlanFiles = $true; continue }
			if (-not $inPlanFiles) { continue }
			if ($line.StartsWith('## ', [StringComparison]::Ordinal)) { break }
			if ($line -cmatch '^- `([A-Za-z0-9]+)/`') { $documentedAreas.Add($Matches[1]) }
		}
		# Case-sensitive, so a wrongly cased directory is never created for Git to track under that name.
		if (-not ($documentedAreas -ccontains (Get-PlanFileRelativePath $areaFull $areaPlansRoot))) {
			Complete-PlanFile 1 'error' 'input.area-not-found' "Plan -Area must be an existing directory or an area Documents/Plans/AGENTS.md '## Plan files' lists: '$Area'."
		}
	}

	$targetFull = Join-Path $areaFull $Name
	if (Test-Path -LiteralPath $targetFull) {
		Complete-PlanFile 1 'error' 'target.exists' "A path already exists at the plan target and is never overwritten: '$(Get-PlanFileRelativePath $targetFull $repositoryRoot)'."
	}
	$result.plan = Get-PlanFileRelativePath $targetFull $repositoryRoot

	$bodyFull = if ([IO.Path]::IsPathFullyQualified($Body)) { Get-AgentCanonicalPath $Body } else { Get-AgentCanonicalPath (Join-Path $repositoryRoot $Body) }
	if (-not (Test-Path -LiteralPath $bodyFull -PathType Leaf)) {
		Complete-PlanFile 1 'error' 'input.body-not-found' "Plan -Body must be an existing file holding the plan text below the marker: '$Body'."
	}
	$bodyText = [IO.File]::ReadAllText($bodyFull)
	foreach ($line in ((Get-AgentMarkdownSearchText $bodyText -KeepInlineCode) -split "\r\n|\n|\r")) {
		if ($line -imatch '^##[ \t]+Sweep[ \t]*$') {
			Complete-PlanFile 1 'error' 'input.sweep-not-allowed' "Sweep specifications are not executable Plans; save them under Documents/Investigations/ or a private project's Documents/Investigations/ instead of Documents/Plans/."
		}
	}

	$normalized = [Collections.Generic.List[string]]::new()
	$rawDependencies = @($DependsOn)
	foreach ($dependency in $rawDependencies) {
		if ([string]::IsNullOrWhiteSpace($dependency)) {
			Complete-PlanFile 1 'error' 'input.depends-on-invalid' 'Every -DependsOn entry must be a Documents/Plans/**/*.md path; a blank entry is not one.'
		}
		$dependencyInput = $dependency.Replace('\', '/').Trim()
		$dependencyFull = if ([IO.Path]::IsPathFullyQualified($dependencyInput)) { Get-AgentCanonicalPath $dependencyInput } else { Get-AgentCanonicalPath (Join-Path $repositoryRoot $dependencyInput) }
		# A private project Plan may depend on an engine Plan or any private project's Plan, but an engine Plan's marker never names a private project Plan.
		$depPrivateRepo = $null
		$depMatchedPlansRoot = $null
		if ($null -ne $targetPrivateRepo) {
			foreach ($repo in $depPrivateRepos) {
				foreach ($candidateRoot in $repo.PlansRoots) {
					if (Test-PlanFileContained $dependencyFull $candidateRoot) {
						$depPrivateRepo = $repo
						$depMatchedPlansRoot = $candidateRoot
						break
					}
				}
				if ($null -ne $depPrivateRepo) { break }
			}
		}
		if (($null -eq $depPrivateRepo -and -not (Test-PlanFileContained $dependencyFull $plansRoot)) -or [IO.Path]::GetExtension($dependencyFull) -cne '.md') {
			Complete-PlanFile 1 'error' 'input.depends-on-invalid' "Every -DependsOn entry must be a Documents/Plans/**/*.md path, or for a private project area also a Projects/<Name>/Documents/Plans/**/*.md path: '$dependency'."
		}
		# Resolving a path preserves the caller's casing, so the canonical prefix is prepended rather than carried
		# over from the input; the remainder names a real file whose casing the caller owns.
		$relative = if ($null -ne $depPrivateRepo) { "$($depPrivateRepo.Prefix)Documents/Plans/" + (Get-PlanFileRelativePath $dependencyFull $depMatchedPlansRoot) } else { 'Documents/Plans/' + (Get-PlanFileRelativePath $dependencyFull $plansRoot) }
		if (-not $normalized.Contains($relative)) { [void] $normalized.Add($relative) }
	}

	$suppliedWorktreeCli = $PSBoundParameters.ContainsKey('WorktreeCliExecutable')
	$worktreeCli = if (-not $suppliedWorktreeCli) {
		Join-Path $repositoryRoot 'Tools\WorktreeCli\Platforms\VisualStudio2026\Output\WorktreeCli.exe'
	} elseif ([IO.Path]::IsPathFullyQualified($WorktreeCliExecutable)) {
		Get-AgentCanonicalPath $WorktreeCliExecutable
	} else {
		Get-AgentCanonicalPath (Join-Path $repositoryRoot $WorktreeCliExecutable)
	}
	if (-not (Test-Path -LiteralPath $worktreeCli -PathType Leaf)) {
		Complete-PlanFile 2 'blocked' 'worktree-cli.missing' "The WorktreeCli is missing, so plan validation could not run: '$worktreeCli'."
	}
	$commonDirectory = (Invoke-AgentGit @('-C', $repositoryRoot, 'rev-parse', '--path-format=absolute', '--git-common-dir') | Select-Object -First 1).ToString().Trim()

	$normalized.Sort([StringComparer]::Ordinal)
	# Statement assignment, never an `if` expression: an if-expression sends its value through the
	# pipeline, which unrolls an empty list into a null payload.
	$reported = [string[]] @($normalized)
	if ($reported.Count -gt $script:MaximumDependsOn) {
		$result.truncated = $true
		$reported = [string[]] $reported[0..($script:MaximumDependsOn - 1)]
	}
	$result.dependsOn = $reported

	$createdUtc = [DateTime]::UtcNow.ToString("yyyy-MM-dd'T'HH:mm:ss.fff'Z'", [Globalization.CultureInfo]::InvariantCulture)
	$result.createdUtc = $createdUtc
	$result.tier = [int] $Tier
	$dependsOnJson = (@($normalized) | ForEach-Object { ConvertTo-Json $_ -Compress }) -join ','
	$priorityJson = if ($PSBoundParameters.ContainsKey('UserAuthorizedPriority')) { ',"priority":' + $priority } else { '' }
	$agentCliJson = if ($PSBoundParameters.ContainsKey('AgentCli')) { ',"agentCli":"' + $AgentCli + '"' } else { '' }
	$marker = '<!-- broken-engine-plan/v3 {"createdUtc":"' + $createdUtc + '","dependsOn":[' + $dependsOnJson + '],"tier":' + $Tier + $priorityJson + $agentCliJson + '} -->'
	[void] [IO.Directory]::CreateDirectory($areaFull)
	# The marker must occupy byte zero, so the file is written with an explicit BOM-less UTF-8 encoding.
	[IO.File]::WriteAllText($targetFull, $marker + "`n" + $bodyText, [Text.UTF8Encoding]::new($false))
	$result.written = $true
	# WorktreeCli's Plan inventory is Git-backed, so stage only this new Plan while preserving every other index and worktree path.
	if ($null -ne $targetPrivateRepo) {
		Invoke-AgentGit @('-C', $targetPrivateRepo.Root, 'add', '--', (':(literal)' + (Get-PlanFileRelativePath $targetFull $targetPrivateRepo.Root))) | Out-Null
	} else {
		Invoke-AgentGit @('-C', $repositoryRoot, 'add', '--', (':(literal)' + $result.plan)) | Out-Null
	}

	# A supplied binary runs with --lint-only, so it never takes the scheduler guard or heals claims.
	$validateArguments = if ($suppliedWorktreeCli) { @('plan', 'validate', '--lint-only') } else { @('plan', 'validate') }
	$validate = Invoke-PlanFileProcess $worktreeCli ($validateArguments + @('--repo', $commonDirectory, '--worktree', $repositoryRoot, '--plan', $result.plan)) $repositoryRoot
	$validation = $null
	if (-not [string]::IsNullOrWhiteSpace($validate.Stdout)) {
		try { $validation = $validate.Stdout.Trim() | ConvertFrom-Json -Depth 32 -ErrorAction Stop } catch { Write-PlanFileDiagnostic "plan validate did not return one JSON value: $($_.Exception.Message)" }
	}
	$projection = [ordered]@{ exitCode = $validate.ExitCode }
	foreach ($name in @('status', 'code', 'message')) {
		if ($null -ne $validation -and $validation.PSObject.Properties.Name -ccontains $name) { $projection[$name] = Limit-PlanFileText ([string] $validation.$name) }
	}
	foreach ($name in @('diagnostics', 'notices')) {
		if ($null -ne $validation -and $validation.PSObject.Properties.Name -ccontains $name) {
			$entries = @($validation.$name)
			if ($entries.Count -gt $script:MaximumDiagnostics) { $result.truncated = $true; $entries = $entries[0..($script:MaximumDiagnostics - 1)] }
			$projection[$name] = $entries
		}
	}
	$result.validation = $projection
	$validationStatus = if ($null -ne $validation -and $validation.PSObject.Properties.Name -ccontains 'status') { [string] $validation.status } else { '' }
	$validationCode = if ($null -ne $validation -and $validation.PSObject.Properties.Name -ccontains 'code') { [string] $validation.code } else { '' }
	$validationPassed = $validate.ExitCode -eq 0 -and $validationStatus -ceq 'valid' -and $validationCode -ceq 'ok'
	if (-not $validationPassed) {
		$detail = Limit-PlanFileText ((($validate.Stderr, $validate.Stdout) -join ' ').Trim())
		if ($validate.ExitCode -ne 0) {
			Write-PlanFileDiagnostic "plan validate exited $($validate.ExitCode): $detail"
		} else {
			Write-PlanFileDiagnostic "plan validate returned status '$validationStatus' and code '$validationCode', expected 'valid' and 'ok': $detail"
		}
		# A scheduler guard outcome is a lock problem, not a metadata one, so it never sends the caller to edit a correct body.
		if ($validate.ExitCode -eq 2 -and $validationCode -ceq 'busy') {
			Complete-PlanFile 2 'blocked' 'scheduler.busy' 'Another session held the plan scheduler for the full wait; the Plan file was written and left staged, and its body is not the problem. Tell the user and retry validation later.'
		}
		if ($validate.ExitCode -eq 1 -and $validationCode -ceq 'guard-unavailable') {
			Complete-PlanFile 1 'error' 'scheduler.guard-unavailable' 'The plan scheduler lock storage is unusable; the Plan file was written and left staged. Tell the user - this is not a Plan metadata problem and re-running will not help.'
		}
		# The written Plan stays staged and in place so the caller never has to write its text again.
		$exit = if ($validate.ExitCode -eq 2) { 2 } else { 1 }
		Complete-PlanFile $exit $(if ($exit -eq 2) { 'blocked' } else { 'error' }) 'plan.validation-failed' "Plan file was written and left staged, but 'plan validate' did not pass. For validation.code 'invalid-plans', fix only the metadata causing validation.diagnostics and revalidate; tell the user about a cause metadata edits cannot fix, or any other failure."
	}
	Complete-PlanFile 0 'pass' 'ok' 'Plan file written and validated.'
}
catch {
	Write-PlanFileDiagnostic $_.Exception.Message
	Complete-PlanFile 1 'error' 'internal.error' $_.Exception.Message
}
