# Deterministic session change inventory module shared by the CLI wrapper, workflow scripts, and
# read-only review workers: one read-only in-process answer to "what changed between the session
# baseline and the head side, and what artifact type is each change". Writes nothing to stdout,
# stderr, or disk, and performs no JSON serialization (GIT_OPTIONAL_LOCKS=0 keeps Git from
# refreshing the index). Each session private project clone at Projects/<Name> is inventoried by
# the same pipeline in that repository, from the merge base of its HEAD and upstream, and its rows
# are merged under that prefix; a review-round snapshot head carrying
# Private-Project: <Name> <snapshotSha> <baselineSha> lines freezes both the private-project
# membership and each listed clone's head and baseline. A -Landing run's
# -LandedPrivateProjectCommit <Name>=<sha> entries, each matching that clone's head, replace that
# clone's baseline with the commit's parent.
# Get-ReviewRoundState and Test-ReviewRoundCoverage read the review-round chain the
# Get-ChangeWorkflowSteps.ps1 header documents, and Get-SessionSyncRequirement evaluates
# whether primary or private-project movement requires a session branch sync.

Set-StrictMode -Version Latest
Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1')
Import-Module (Join-Path $PSScriptRoot 'AgentWorktreeSession.psm1') -DisableNameChecking
Import-Module (Join-Path $PSScriptRoot 'SourceAffinity.psm1')

$script:MaximumSymbolLength = 96
$script:MaximumMessageLength = 256

# GLSL source extensions, matching the list in .agents/skills/glsl-review/SKILL.md.
$script:ShaderExtensions = @('.vert', '.frag', '.comp', '.geom', '.tesc', '.tese', '.glsl', '.mesh', '.task', '.rgen', '.rmiss', '.rchit', '.rahit', '.rint', '.rcall')
# C++ reachability follows PCH -> project ShaderLayouts.h -> engine ShaderLayoutsBase.h -> nested layout headers; ShaderLayoutsBase.h's branch-specific bridge setup precedes those includes, which are outside its BT_ENGINE branch.
$script:DualLanguageHeaders = @('shaderlayouts.h', 'shaderlayoutsbase.h', 'shadergloballayout.h', 'shadermainlayout.h', 'shaderwaterlayout.h')
$script:CppClasses = @('cpp', 'dual-language-header')
# The classes whose addition, deletion, rename, or type change can move a project item.
$script:SourceMembershipClasses = @('cpp', 'dual-language-header', 'glsl')
# The changed-file classes that make a landing owe its Review and resolve correctness /coherence-review row: every
# class but the C++, GLSL, and Plan ones. A Plan is reviewed when claimed, not in the session that files or edits it.
$script:CoherenceReviewClasses = @('doc', 'script', 'skill', 'vcxproj', 'binary', 'other')
# One BLOCKED acceptance row per triggered check in this set; this order is the emitted row order.
$script:AcceptanceSkeletonChecks = [ordered]@{
	coherenceReview = '/coherence-review'
	codeStyleReview = '/code-style-review'
	commentReview = '/comment-review'
	updateVcxproj = '/update-vcxproj'
	validateSkill = '/external-skill-creator validate mode'
	updateClaudeDocs = '/update-claude-docs'
	progressiveDisclosureReview = '/progressive-disclosure-review'
}
$script:ClassNames = @('dual-language-header', 'glsl', 'cpp', 'skill', 'plan', 'script', 'vcxproj', 'doc', 'binary', 'other')
$script:ManifestModes = @('100644', '100755')
$script:ManifestRoots = @('Common', 'DataPacker', 'Engine', 'Projects', 'Tools')
# Engine planning-root prefixes accepted by -SavePlanPaths; private project planning roots match
# Projects/<Name>/Documents/(Plans|Features|Investigations)/. A rooted, UNC, or drive-qualified
# path cannot match after separator normalization and removing at most one leading './'.
$script:SavePlanRoots = @(
	'Documents/Plans/',
	'Documents/Features/',
	'Documents/Investigations/'
)
$script:ZeroOid = '0000000000000000000000000000000000000000'
$script:Utf8 = [Text.UTF8Encoding]::new($false)
$script:InventoryModulePath = Join-Path $PSScriptRoot 'SessionChangeInventory.psm1'
# The per-run state Get-SessionChangeInventory sets; the review-round gate saves and restores it around its own runs.
$script:Root = $null
$script:BaselineSha = ''
$script:HeadSha = ''
$script:HeadPaths = $null
$script:PrivateProjects = [ordered]@{}
$script:ActivePrivateProject = $null
$script:EngineSide = $null
# The batched object readers keyed by repository root, which the outermost exported call creates and closes.
$script:BatchReaders = $null
$script:ReviewRoundRef = 'refs/worktree/review-rounds'
# The review keys in the Get-ChangeWorkflowSteps.ps1 header: the group that decides the phase, and the inventory
# trigger that owes each key. /adversarial-review is owed at Tier 3 with any trigger, /verify-acceptance by the rules.
$script:ReviewRoundKeys = [ordered]@{
	'/repo-code-review' = @{ Group = 'code'; Trigger = 'repoCodeReview' }
	'/glsl-review' = @{ Group = 'code'; Trigger = 'glslReview' }
	'/comment-review' = @{ Group = 'words'; Trigger = 'commentReview' }
	'/progressive-disclosure-review' = @{ Group = 'words'; Trigger = 'progressiveDisclosureReview' }
	'/coherence-review' = @{ Group = 'neutral'; Trigger = 'coherenceReview' }
	'/external-skill-creator' = @{ Group = 'neutral'; Trigger = 'validateSkill' }
	'/adversarial-review' = @{ Group = 'neutral'; Trigger = $null }
	'/verify-acceptance' = @{ Group = 'acceptance'; Trigger = $null }
}
# The checks a Tier-1 combined /coherence-review row carries; a combined snapshot's Owes lines name the ones it carried.
$script:CombinedCarriedKeys = @('/external-skill-creator', '/progressive-disclosure-review', '/verify-acceptance')
$script:ReviewSeverityRank = @{ none = 0; Low = 1; Medium = 2; High = 3; Critical = 4 }
# The routing triggers a proven comment-text-only modification never fires on a -Since run.
$script:CodeOnlyTriggers = @('repoCodeReview', 'overEngineeringReview', 'glslReview', 'updateAffectedCode', 'updateClaudeDocs')
# The three landing-written code-quality history files excluded from sync relevance unless they overlap the session.
$script:LandingHistoryPaths = @(
	'.agents/skills/code-quality-metrics/references/history/CodeQualityMetricsHistory.jsonl',
	'.agents/skills/code-quality-metrics/references/history/CodeQualityMetricsHistory.svg',
	'.agents/skills/code-quality-metrics/references/history/CodeQualityMetricsHistoryOverlay.svg'
)

function Set-InventoryOutcome([pscustomobject] $Result, [string] $Status, [string] $Code, [string] $Message) {
	$text = if ($null -eq $Message) { '' } else { $Message }
	$Result.status = $Status
	$Result.code = $Code
	$Result.message = if ($text.Length -gt $script:MaximumMessageLength) { $text.Substring(0, $script:MaximumMessageLength) } else { $text }
	return $Result
}

function Invoke-InventoryGit([string[]] $Arguments, [bool] $AllowFailure = $false, [string] $StandardInput = '') {
	$start = [Diagnostics.ProcessStartInfo]::new()
	$start.FileName = 'git'
	$start.WorkingDirectory = $script:Root
	$start.UseShellExecute = $false
	$start.RedirectStandardInput = $StandardInput.Length -gt 0
	$start.RedirectStandardOutput = $true
	$start.RedirectStandardError = $true
	if ($start.RedirectStandardInput) { $start.StandardInputEncoding = $script:Utf8 }
	$start.StandardOutputEncoding = $script:Utf8
	$start.StandardErrorEncoding = $script:Utf8
	$start.Environment['GIT_OPTIONAL_LOCKS'] = '0'
	foreach ($argument in @('-C', $script:Root, '--no-pager') + $Arguments) { [void] $start.ArgumentList.Add($argument) }
	$process = [Diagnostics.Process]::new()
	$process.StartInfo = $start
	if (-not $process.Start()) { throw "Could not start git for: $($Arguments -join ' ')" }
	$stdoutTask = $process.StandardOutput.ReadToEndAsync()
	$stderrTask = $process.StandardError.ReadToEndAsync()
	# Written only once both reads run, so a long input cannot stall against two full output pipes.
	if ($start.RedirectStandardInput) {
		$process.StandardInput.Write($StandardInput)
		$process.StandardInput.Close()
	}
	$process.WaitForExit()
	$run = [pscustomobject] @{
		ExitCode = $process.ExitCode
		Stdout = $stdoutTask.GetAwaiter().GetResult()
		Stderr = $stderrTask.GetAwaiter().GetResult()
	}
	$process.Dispose()
	if (-not $AllowFailure -and $run.ExitCode -ne 0) { throw "git $($Arguments -join ' ') failed with exit $($run.ExitCode): $($run.Stderr.Trim())" }
	return $run
}

# Points every Git read and side variable at one private project clone, so the engine pipeline functions answer for it
# with unprefixed paths, until Exit-PrivateProjectSide puts the engine values back. Calls never nest.
function Enter-PrivateProjectSide([hashtable] $Project) {
	$script:EngineSide = @{ Root = $script:Root; BaselineSha = $script:BaselineSha; HeadSha = $script:HeadSha; HeadPaths = $script:HeadPaths }
	$script:ActivePrivateProject = $Project
	$script:Root = $Project.Root
	$script:BaselineSha = $Project.BaselineSha
	$script:HeadSha = $Project.HeadSha
	$script:HeadPaths = $Project.HeadPaths
}

function Exit-PrivateProjectSide() {
	$script:ActivePrivateProject.HeadPaths = $script:HeadPaths
	$script:ActivePrivateProject = $null
	$script:Root = $script:EngineSide.Root
	$script:BaselineSha = $script:EngineSide.BaselineSha
	$script:HeadSha = $script:EngineSide.HeadSha
	$script:HeadPaths = $script:EngineSide.HeadPaths
}

function Find-PrivateProjectForPath([string] $Path) {
	foreach ($project in $script:PrivateProjects.get_Values()) {
		if ($Path.StartsWith($project.Prefix, [StringComparison]::Ordinal)) { return $project }
	}
	return $null
}

function Add-PrivateProjectPrefix([object] $Entry, [string] $Prefix) {
	$Entry.Path = $Prefix + $Entry.Path
	if ($null -ne $Entry.OldPath) { $Entry.OldPath = $Prefix + $Entry.OldPath }
	return $Entry
}

function Get-InventoryHex([byte[]] $Hash) {
	return [Convert]::ToHexString($Hash).ToLowerInvariant()
}

# Creates the reader table unless an enclosing exported call already did; returns whether this call owns it.
function Enter-InventoryBatchScope() {
	if ($null -ne $script:BatchReaders) { return $false }
	$script:BatchReaders = @{}
	return $true
}

function Exit-InventoryBatchScope([bool] $Owner) {
	if (-not $Owner) { return }
	foreach ($root in @($script:BatchReaders.Keys)) { Close-InventoryBatchReader $root }
	$script:BatchReaders = $null
}

# Abandon stops a reader left mid-reply, which could otherwise block writing the unread rest of it. It kills the whole
# tree: the Git for Windows cmd\git.exe launcher runs the real Git as a child holding the inherited output pipes.
function Close-InventoryBatchReader([string] $Root, [bool] $Abandon = $false) {
	$reader = $script:BatchReaders[$Root]
	$script:BatchReaders.Remove($Root)
	# After a failed write, Close throws again flushing the buffered request, yet still closes the pipe.
	try { $reader.Process.StandardInput.Close() } catch [IO.IOException] { }
	if ($Abandon) { try { $reader.Process.Kill($true) } catch [InvalidOperationException] { } }
	$reader.Process.WaitForExit()
	[void] $reader.Stderr.GetAwaiter().GetResult()
	$reader.Replies.Dispose()
	$reader.Process.Dispose()
}

# One git cat-file --batch -Z process per repository root answers every object read of the outermost exported call.
# Under -Z, requests, reply headers ('<request> missing' included), and content terminators all end in NUL, so a path
# holding a line feed cannot split a reply. Returns the object's Type and Content bytes, or $null when it is missing.
# A failed read or malformed reply closes that root's reader, so the next request starts a new one, and throws.
function Read-InventoryBatchObject([string] $Root, [string] $Request) {
	$reader = $script:BatchReaders[$Root]
	if ($null -eq $reader) {
		$start = [Diagnostics.ProcessStartInfo]::new()
		$start.FileName = 'git'
		$start.WorkingDirectory = $Root
		$start.UseShellExecute = $false
		$start.RedirectStandardInput = $true
		$start.RedirectStandardOutput = $true
		$start.RedirectStandardError = $true
		$start.StandardInputEncoding = $script:Utf8
		$start.StandardErrorEncoding = $script:Utf8
		$start.Environment['GIT_OPTIONAL_LOCKS'] = '0'
		$start.Environment['GIT_NO_LAZY_FETCH'] = '1'
		foreach ($argument in @('-C', $Root, '--no-pager', 'cat-file', '--batch', '-Z')) { [void] $start.ArgumentList.Add($argument) }
		$process = [Diagnostics.Process]::new()
		$process.StartInfo = $start
		if (-not $process.Start()) { throw "Could not start git cat-file --batch in '$Root'." }
		$reader = [pscustomobject] @{ Process = $process; Stderr = $process.StandardError.ReadToEndAsync(); Replies = [IO.BufferedStream]::new($process.StandardOutput.BaseStream) }
		$script:BatchReaders[$Root] = $reader
	}
	try {
		$reader.Process.StandardInput.Write("$Request`0")
		$reader.Process.StandardInput.Flush()
		$line = [IO.MemoryStream]::new()
		while (($byte = $reader.Replies.ReadByte()) -ne 0) {
			if ($byte -lt 0) { throw "git cat-file --batch in '$Root' ended before replying to '$Request'." }
			$line.WriteByte($byte)
		}
		$header = $script:Utf8.GetString($line.ToArray())
		if ($header -ceq "$Request missing") { return $null }
		# A <rev>:<path> request naming a gitlink replies with its commit id alone, no size or content.
		if ($header -cmatch '^[0-9a-f]{40} submodule$') { return [pscustomobject] @{ Type = 'submodule'; Content = [byte[]] @() } }
		$reply = [regex]::Match($header, '^[0-9a-f]{40} ([a-z]+) ([0-9]+)$')
		if (-not $reply.Success) { throw "git cat-file --batch in '$Root' replied '$header' to '$Request'." }
		$content = [byte[]]::new([int] $reply.Groups[2].Value)
		$reader.Replies.ReadExactly($content)
		if ($reader.Replies.ReadByte() -ne 0) { throw "git cat-file --batch in '$Root' did not terminate its reply to '$Request'." }
		return [pscustomobject] @{ Type = $reply.Groups[1].Value; Content = $content }
	}
	catch {
		Close-InventoryBatchReader $Root $true
		throw
	}
}

function Get-InventoryBlobSha256([string] $Oid) {
	$object = Read-InventoryBatchObject $script:Root $Oid
	if ($null -eq $object -or $object.Type -cne 'blob') { throw "git cat-file --batch in '$($script:Root)' could not read blob $Oid." }
	return Get-InventoryHex ([Security.Cryptography.SHA256]::HashData($object.Content))
}

function Get-InventoryModuleSha256() {
	$stream = [IO.File]::Open($script:InventoryModulePath, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
	try { return Get-InventoryHex ([Security.Cryptography.SHA256]::HashData($stream)) }
	finally { $stream.Dispose() }
}

function Get-InventoryWorkingMode([string] $RelativePath) {
	$full = Join-Path $script:Root ($RelativePath -replace '/', [IO.Path]::DirectorySeparatorChar)
	$item = Get-Item -LiteralPath $full -Force -ErrorAction Stop
	if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { return '120000' }
	return '100644'
}

function Get-InventoryIdentity([string] $Mode) {
	if ($Mode -ceq '000000') { return $null }
	return [pscustomobject][ordered]@{ mode = $Mode }
}

function Get-PathClass([string] $Path, [string] $Mode, [bool] $IsBinary, [bool] $Deleted = $false) {
	# A gitlink is never a source artifact even when its path resembles one.
	if ($Mode -ceq '160000') { return 'other' }
	$leaf = $Path.Substring($Path.LastIndexOf('/') + 1)
	if ($leaf -ceq 'AGENTS.md') { return 'doc' }
	$extension = if ($leaf.Contains('.')) { $leaf.Substring($leaf.LastIndexOf('.')).ToLowerInvariant() } else { '' }
	$components = $Path -split '/'
	# A private project's Plans tree follows the engine Plans rules below its Projects/<Name>/ prefix.
	$planComponents = $components
	if ($components.Count -gt 3 -and $components[0] -ceq 'Projects' -and $components[2] -ceq 'Documents' -and $components[3] -ceq 'Plans' -and $script:PrivateProjects.Contains($components[1])) {
		$planComponents = @($components | Select-Object -Skip 2)
	}
	# A text file or deleted file in a Plan's support folder (Documents/Plans/<Area>/<Name>/) is Plan content whatever its extension.
	if ((-not $IsBinary -or $Deleted) -and $planComponents.Count -gt 4 -and $planComponents[0] -ceq 'Documents' -and $planComponents[1] -ceq 'Plans') { return 'plan' }
	if ($script:DualLanguageHeaders -ccontains $leaf.ToLowerInvariant()) { return 'dual-language-header' }
	$underShaders = $false
	for ($i = 0; $i -lt $components.Count - 2; $i++) {
		if ($components[$i] -ceq 'Data' -and $components[$i + 1] -ceq 'Shaders') { $underShaders = $true; break }
	}
	# The directory clause covers headers and shader sources only: other files under
	# Data/Shaders (tables) fall through to the later rules.
	if ($script:ShaderExtensions -ccontains $extension) { return 'glsl' }
	if ($underShaders -and $extension -ceq '.h') { return 'glsl' }
	if ($extension -cin @('.cpp', '.h', '.inl')) { return 'cpp' }
	if ($leaf -ceq 'SKILL.md' -and $components.Count -eq 4 -and $components[0] -ceq '.agents' -and $components[1] -ceq 'skills') { return 'skill' }
	if ($extension -ceq '.md' -and $planComponents.Count -gt 2 -and $planComponents[0] -ceq 'Documents' -and $planComponents[1] -ceq 'Plans') { return 'plan' }
	if ($extension -cin @('.ps1', '.psm1', '.py', '.sh')) { return 'script' }
	if ($extension -ceq '.vcxproj' -or $leaf.ToLowerInvariant().EndsWith('.vcxproj.filters')) { return 'vcxproj' }
	if ($extension -cin @('.md', '.txt')) { return 'doc' }
	if ($IsBinary) { return 'binary' }
	return 'other'
}

function Get-InventoryEntry([hashtable] $Row, [hashtable] $BinaryPaths) {
	# One raw-diff row becomes one entry: both sides' identities, and both sides' classes whenever the
	# row has a baseline side, so a rename crossing a class boundary and a type change between an
	# ordinary file and a gitlink both stay visible to routing and to target eligibility.
	$path = $Row.Path
	$oldPath = $Row.OldPath
	$isBinary = $BinaryPaths.ContainsKey($path) -or ($null -ne $oldPath -and $BinaryPaths.ContainsKey($oldPath))
	$baselinePath = if ($null -ne $oldPath) { $oldPath } else { $path }
	$currentMode = if ($Row.DestinationMode -cne '000000') { $Row.DestinationMode } else { $Row.SourceMode }
	$baseline = Get-InventoryIdentity $Row.SourceMode
	$current = Get-InventoryIdentity $Row.DestinationMode
	$deleted = $Row.Status -ceq 'D'
	$class = Get-PathClass $path $currentMode $isBinary $deleted
	$oldClass = if ($Row.SourceMode -ceq '000000') { $null } else { Get-PathClass $baselinePath $Row.SourceMode $isBinary $deleted }
	return [pscustomobject] @{
		Status = $Row.Status
		Path = $path
		OldPath = $oldPath
		Baseline = $baseline
		Current = $current
		Class = $class
		OldClass = $oldClass
		Untracked = $Row.Untracked
	}
}

function Test-ReviewExemptEntry([object] $Entry) {
	# A modified refactor-candidate log or per-entry workflow incident file owes no review: they are updated outside review.
	if ($Entry.Status -ceq 'M' -and $Entry.Path -ceq 'Documents/Investigations/Engine/RefactorCandidates.md') {
		return $true
	}
	$incidentPattern = '^(?:Projects/[A-Za-z0-9._-]+/)?Documents/Investigations/ChangeWorkflow/WorkflowIncidents/[0-9a-f]{16}\.json$'
	if ($Entry.Status -cin @('A', 'M', 'D') -and $Entry.Path -cmatch $incidentPattern) {
		return $true
	}
	if ($Entry.Status -ceq 'R' -and $Entry.Path -cmatch $incidentPattern -and
		-not [string]::IsNullOrEmpty($Entry.OldPath) -and $Entry.OldPath -cmatch $incidentPattern) {
		return $true
	}
	return $false
}

function Test-CoherenceReviewEntry([object] $Entry) {
	if (Test-ReviewExemptEntry $Entry) { return $false }
	return $script:CoherenceReviewClasses -ccontains $Entry.Class -or ($null -ne $Entry.OldClass -and $script:CoherenceReviewClasses -ccontains $Entry.OldClass)
}

function Test-InstructionDocPath([string] $Path) {
	$leaf = $Path.Substring($Path.LastIndexOf('/') + 1)
	if ($leaf -ceq 'AGENTS.md') { return $true }
	if (-not $leaf.ToLowerInvariant().EndsWith('.md')) { return $false }
	return $Path.StartsWith('.agents/skills/') -or $Path.StartsWith('.agents/references/') -or $Path.StartsWith('Documents/Architecture/')
}

function Test-InventoryHeadPath([string] $Path) {
	# A commit-valued head is answered from its tree, so a file the working tree happens to hold but
	# that commit does not is never treated as present.
	if ([string]::IsNullOrEmpty($script:HeadSha)) { return Test-Path -LiteralPath (Join-Path $script:Root ($Path -replace '/', [IO.Path]::DirectorySeparatorChar)) -PathType Leaf }
	if ($null -eq $script:HeadPaths) {
		$script:HeadPaths = [Collections.Generic.HashSet[string]]::new([string[]] @())
		foreach ($line in ((Invoke-InventoryGit @('ls-tree', '-r', '--name-only', '-z', $script:HeadSha)).Stdout -split "`0")) {
			if (-not [string]::IsNullOrEmpty($line)) { [void] $script:HeadPaths.Add($line) }
		}
	}
	return $script:HeadPaths.Contains($Path)
}

function Get-SkillPackageManifestPath([string] $Path) {
	# Every file under `.agents/skills/<package>/` belongs to that package; a path elsewhere has none.
	if ([string]::IsNullOrEmpty($Path)) { return $null }
	if ($Path -cmatch '^\.agents/skills/([^/]+)/') { return ".agents/skills/$($Matches[1])/SKILL.md" }
	return $null
}

function Get-InventorySideText([bool] $HeadSide, [string] $Path) {
	# A commit-valued side is read from the object database; the working-tree side is the file itself.
	# An unreadable side returns $null, which suppresses the guard candidate rather than guessing.
	# A private project path is read unprefixed in its clone at its own baseline or head.
	$privateProject = Find-PrivateProjectForPath $Path
	if ($null -ne $privateProject) {
		Enter-PrivateProjectSide $privateProject
		$Path = $Path.Substring($privateProject.Prefix.Length)
	}
	try {
		$revision = if ($HeadSide) { $script:HeadSha } else { $script:BaselineSha }
		if ([string]::IsNullOrEmpty($revision)) {
			$full = Join-Path $script:Root ($Path -replace '/', [IO.Path]::DirectorySeparatorChar)
			if (-not (Test-Path -LiteralPath $full -PathType Leaf)) { return $null }
			return [IO.File]::ReadAllText($full)
		}
		$object = Read-InventoryBatchObject $script:Root "$($revision):$Path"
		if ($null -eq $object -or $object.Type -cne 'blob') { return $null }
		# Decoded as Invoke-InventoryGit's redirected stdout is: UTF-8 unless a byte-order mark names another encoding.
		$text = [IO.StreamReader]::new([IO.MemoryStream]::new($object.Content), $script:Utf8, $true)
		try { return $text.ReadToEnd() }
		finally { $text.Dispose() }
	}
	finally { if ($null -ne $privateProject) { Exit-PrivateProjectSide } }
}

function Get-InventoryGuardSide([string] $Text) {
	# Only a proven whole-file client or server guard is one-sided; every other outcome collapses to
	# one value, so a candidate is emitted only where /update-vcxproj's own resolver also sees a move.
	if ($null -eq $Text) { return $null }
	$affinity = (Resolve-FileAffinity $Text).affinity
	if ($affinity -ceq 'client' -or $affinity -ceq 'server') { return $affinity }
	return 'not-one-sided'
}

function Get-RoutingTrigger([object[]] $Entries) {
	$classes = [Collections.Generic.HashSet[string]]::new([string[]] @())
	$membershipClasses = [Collections.Generic.HashSet[string]]::new([string[]] @())
	$coherenceReview = $false
	# Instruction docs span the doc and skill classes, so this one trigger is decided from the paths.
	$instructionDoc = $false
	# Any changed file inside a skill package that has a head-side SKILL.md can invalidate that package,
	# which the `skill` class (SKILL.md alone) does not cover, so this trigger is decided from the paths
	# too — both sides, because a rename out of a package can break the package it left. The trigger is the list of
	# those packages' SKILL.md paths, in order of first sight; an empty list does not fire.
	$validateSkill = [Collections.Generic.List[string]]::new()
	# The paths /update-vcxproj must re-resolve, with why: a membership move the class set already
	# counts, or a modification that flipped the file's whole-file client/server guard.
	$candidates = [Collections.Generic.List[object]]::new()
	$candidatePaths = [Collections.Generic.HashSet[string]]::new([string[]] @(), [StringComparer]::Ordinal)
	$guardCandidate = $false
	foreach ($entry in $Entries) {
		[void] $classes.Add($entry.Class)
		if ($null -ne $entry.OldClass) { [void] $classes.Add($entry.OldClass) }
		if (-not $coherenceReview -and (Test-CoherenceReviewEntry $entry)) { $coherenceReview = $true }
		if ($entry.Status -cin @('A', 'D', 'R', 'T')) {
			[void] $membershipClasses.Add($entry.Class)
			if ($null -ne $entry.OldClass) { [void] $membershipClasses.Add($entry.OldClass) }
			if ($script:SourceMembershipClasses -ccontains $entry.Class -or ($null -ne $entry.OldClass -and $script:SourceMembershipClasses -ccontains $entry.OldClass)) {
				foreach ($side in @($entry.Path, $entry.OldPath)) {
					if ($null -ne $side -and $candidatePaths.Add($side)) { $candidates.Add([pscustomobject][ordered]@{ path = $side; reason = 'membership' }) }
				}
			}
		}
		elseif ($entry.Status -ceq 'M' -and $script:CppClasses -ccontains $entry.Class) {
			$baselineSide = Get-InventoryGuardSide (Get-InventorySideText $false $entry.Path)
			$currentSide = Get-InventoryGuardSide (Get-InventorySideText $true $entry.Path)
			if ($null -ne $baselineSide -and $null -ne $currentSide -and $baselineSide -cne $currentSide) {
				$guardCandidate = $true
				if ($candidatePaths.Add($entry.Path)) { $candidates.Add([pscustomobject][ordered]@{ path = $entry.Path; reason = 'guard' }) }
			}
		}
		if (Test-InstructionDocPath $entry.Path) { $instructionDoc = $true }
		if ($null -ne $entry.OldPath -and (Test-InstructionDocPath $entry.OldPath)) { $instructionDoc = $true }
		foreach ($side in @($entry.Path, $entry.OldPath)) {
			$manifest = Get-SkillPackageManifestPath $side
			if ($null -ne $manifest -and -not $validateSkill.Contains($manifest) -and (Test-InventoryHeadPath $manifest)) { $validateSkill.Add($manifest) }
		}
	}
	$cpp = $classes.Contains('cpp') -or $classes.Contains('dual-language-header')
	$glsl = $classes.Contains('glsl') -or $classes.Contains('dual-language-header')
	$sourceMembership = @($script:SourceMembershipClasses | Where-Object { $membershipClasses.Contains($_) }).Count -gt 0
	return [pscustomobject][ordered]@{
		coherenceReview = $coherenceReview
		repoCodeReview = $cpp
		overEngineeringReview = $classes.Contains('cpp')
		glslReview = $glsl
		codeStyleReview = $cpp
		commentReview = $cpp -or $glsl
		updateAffectedCode = $cpp -or $glsl
		updateVcxproj = $sourceMembership -or $guardCandidate
		updateClaudeDocs = $cpp -or $glsl
		validateSkill = [string[]] $validateSkill.ToArray()
		progressiveDisclosureReview = $instructionDoc
		planTouched = $classes.Contains('plan')
		vcxprojCandidates = [object[]] $candidates.ToArray()
	}
}

function Get-InventoryCount([object[]] $Entries, [int] $UnlistedUntracked) {
	$counts = [ordered]@{ total = $Entries.Count }
	foreach ($name in $script:ClassNames) { $counts[$name] = @($Entries | Where-Object { $_.Class -ceq $name }).Count }
	$counts['unlistedUntracked'] = $UnlistedUntracked
	return [pscustomobject] $counts
}

function Get-InventoryDiffArgument([string] $BaselineSha, [string] $HeadSha) {
	if ([string]::IsNullOrEmpty($HeadSha)) { return @($BaselineSha) }
	return @($BaselineSha, $HeadSha)
}

function Get-InventoryRawRow([string] $BaselineSha, [string] $HeadSha) {
	$arguments = @('diff', '--raw', '--abbrev=40', '-M', '-z', '--no-color', '--no-ext-diff') + (Get-InventoryDiffArgument $BaselineSha $HeadSha) + @('--')
	$tokens = (Invoke-InventoryGit $arguments).Stdout -split "`0"
	$rows = [Collections.Generic.List[hashtable]]::new()
	$index = 0
	while ($index -lt $tokens.Count) {
		$token = $tokens[$index]
		if ([string]::IsNullOrEmpty($token)) { $index++; continue }
		$fields = $token.TrimStart(':') -split ' '
		$status = $fields[4].Substring(0, 1)
		$row = @{
			SourceMode = $fields[0]
			DestinationMode = $fields[1]
			SourceOid = $fields[2]
			Status = $status
			OldPath = $null
			Untracked = $false
		}
		if ($status -ceq 'R' -or $status -ceq 'C') {
			$row.OldPath = $tokens[$index + 1]
			$row.Path = $tokens[$index + 2]
			$index += 3
		}
		else {
			$row.Path = $tokens[$index + 1]
			$index += 2
		}
		$rows.Add($row)
	}
	return $rows
}

function Get-InventoryBinaryPath([string] $BaselineSha, [string] $HeadSha) {
	# Git's own numstat decides binary, so .gitattributes settings are honoured.
	$arguments = @('diff', '--numstat', '-M', '-z', '--no-color', '--no-ext-diff') + (Get-InventoryDiffArgument $BaselineSha $HeadSha) + @('--')
	$tokens = (Invoke-InventoryGit $arguments).Stdout -split "`0"
	$binary = @{}
	$index = 0
	while ($index -lt $tokens.Count) {
		$token = $tokens[$index]
		if ([string]::IsNullOrEmpty($token)) { $index++; continue }
		$fields = $token -split "`t"
		$isBinary = $fields[0] -ceq '-' -and $fields[1] -ceq '-'
		if ($fields.Count -ge 3 -and -not [string]::IsNullOrEmpty($fields[2])) {
			if ($isBinary) { $binary[$fields[2]] = $true }
			$index++
			continue
		}
		if ($isBinary) {
			$binary[$tokens[$index + 1]] = $true
			$binary[$tokens[$index + 2]] = $true
		}
		$index += 3
	}
	return $binary
}

function Test-InventoryUntrackedBinary([string] $RelativePath) {
	$nullDevice = if ($IsWindows) { 'NUL' } else { '/dev/null' }
	$run = Invoke-InventoryGit @('diff', '--no-index', '--numstat', '--no-color', '--no-ext-diff', '--', $nullDevice, $RelativePath) $true
	foreach ($line in ($run.Stdout -split "`n")) {
		if ($line.StartsWith("-`t-`t")) { return $true }
	}
	return $false
}

function ConvertTo-NormalizedPathFilter([string[]] $Values, [bool] $SplitCommas = $false) {
	$normalizedList = [Collections.Generic.List[string]]::new()
	if ($null -eq $Values) { return , $normalizedList }
	foreach ($item in $Values) {
		if ([string]::IsNullOrEmpty($item)) { continue }
		$parts = if ($SplitCommas) { @($item -split ',') } else { @($item) }
		foreach ($part in $parts) {
			$normalized = $part.Replace('\', '/')
			if ($SplitCommas) { $normalized = $normalized.Trim() }
			while ($normalized.StartsWith('./')) { $normalized = $normalized.Substring(2) }
			$normalized = $normalized.TrimEnd('/')
			if ($normalized.Length -gt 0) { $normalizedList.Add($normalized) }
		}
	}
	return , $normalizedList
}

function Test-InventoryPathInScope([string] $Path, [string[]] $Prefixes) {
	# A prefix names a whole path segment, so Engine/Source/Frame never matches Engine/Source/FrameX.
	foreach ($prefix in $Prefixes) {
		if ([string]::Equals($Path, $prefix, [StringComparison]::Ordinal) -or $Path.StartsWith($prefix + '/', [StringComparison]::Ordinal)) { return $true }
	}
	return $false
}

function Get-InventoryUntrackedEntry([bool] $ListAll, [bool] $HasUntrackedFilter, [Collections.Generic.List[string]] $UntrackedFilter, [string] $Prefix, [ref] $UnlistedCount) {
	$tracked = @((Invoke-InventoryGit @('ls-files', '--others', '--exclude-standard', '-z')).Stdout -split "`0" | Where-Object { -not [string]::IsNullOrEmpty($_) })
	$entries = [Collections.Generic.List[object]]::new()
	$unlisted = 0
	foreach ($path in $tracked) {
		$admit = if ($HasUntrackedFilter) { $null -ne $UntrackedFilter -and $UntrackedFilter.Count -gt 0 -and (Test-InventoryPathInScope ($Prefix + $path) $UntrackedFilter) } else { $ListAll }
		if (-not $admit) { $unlisted++; continue }
		$mode = Get-InventoryWorkingMode $path
		# The per-file Git probe only runs for a class binary content can change: `other`, and the
		# Plan support-folder `plan`, whose text rule requires non-binary content.
		$class = Get-PathClass $path $mode $false
		if ($class -cin @('other', 'plan') -and (Test-InventoryUntrackedBinary $path)) { $class = Get-PathClass $path $mode $true }
		$entries.Add([pscustomobject] @{
			Status = 'A'
			Path = $path
			OldPath = $null
			Baseline = $null
			Current = [pscustomobject][ordered]@{ mode = $mode }
			Class = $class
			OldClass = $null
			Untracked = $true
		})
	}
	$UnlistedCount.Value = $unlisted
	return $entries
}

function Get-RegionTable([string] $BaselineSha, [string] $HeadSha, [object[]] $UntrackedEntries) {
	$arguments = @('-c', 'core.quotepath=false', 'diff', '-U0', '-M', '--no-color', '--no-ext-diff', '--no-textconv') + (Get-InventoryDiffArgument $BaselineSha $HeadSha) + @('--')
	$lines = @((Invoke-InventoryGit $arguments).Stdout -split "`n")
	foreach ($entry in $UntrackedEntries) {
		$nullDevice = if ($IsWindows) { 'NUL' } else { '/dev/null' }
		$run = Invoke-InventoryGit @('-c', 'core.quotepath=false', 'diff', '--no-index', '-U0', '--no-color', '--no-ext-diff', '--no-textconv', '--', $nullDevice, $entry.Path) $true
		$lines += @($run.Stdout -split "`n")
	}
	$regions = [Collections.Generic.List[object]]::new()
	$oldPath = $null
	$newPath = $null
	foreach ($line in $lines) {
		if ($line.StartsWith('--- ')) {
			$value = $line.Substring(4).TrimEnd("`r").TrimEnd("`t")
			$oldPath = if ($value -ceq '/dev/null' -or $value -ceq 'NUL') { $null } else { $value.Substring(2) }
			continue
		}
		if ($line.StartsWith('+++ ')) {
			$value = $line.Substring(4).TrimEnd("`r").TrimEnd("`t")
			$newPath = if ($value -ceq '/dev/null' -or $value -ceq 'NUL') { $null } else { $value.Substring(2) }
			continue
		}
		if (-not $line.StartsWith('@@ ')) { continue }
		if ($line -cnotmatch '^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@ ?(.*)$') { continue }
		$oldStart = [int] $Matches[1]
		$oldCount = if ([string]::IsNullOrEmpty($Matches[2])) { 1 } else { [int] $Matches[2] }
		$newStart = [int] $Matches[3]
		$newCount = if ([string]::IsNullOrEmpty($Matches[4])) { 1 } else { [int] $Matches[4] }
		$symbol = $Matches[5].TrimEnd("`r").Trim()
		if ($symbol.Length -gt $script:MaximumSymbolLength) { $symbol = $symbol.Substring(0, $script:MaximumSymbolLength) }
		$kind = if ($oldCount -eq 0) { 'added' } elseif ($newCount -eq 0) { 'deleted' } else { 'modified' }
		# A non-null symbol is Git's preceding-context hint from the pre-change side (nearest preceding
		# unindented line, usually the enclosing declaration), never the region's own text, so it is emitted
		# only for the $script:SourceMembershipClasses classes; that set picks which regions carry one.
		# The fixed ordinary-file mode and $false are safe: Get-PathClass uses the mode only to divert a
		# gitlink, whose hunk header carries no context text, and the flag only to relabel 'other' as
		# 'binary' and to send a Plan support-folder file past the support-folder 'plan' rule to the
		# extension rules, while a binary path emits no @@ header at all.
		$regionPath = if ($null -ne $newPath) { $newPath } else { $oldPath }
		$carriesSymbol = $script:SourceMembershipClasses -ccontains (Get-PathClass $regionPath '100644' $false)
		$region = [ordered]@{
			path = $regionPath
			kind = $kind
			startLine = if ($newCount -eq 0) { $null } else { $newStart }
			endLine = if ($newCount -eq 0) { $null } else { $newStart + $newCount - 1 }
			oldStartLine = if ($oldCount -eq 0) { $null } else { $oldStart }
			oldEndLine = if ($oldCount -eq 0) { $null } else { $oldStart + $oldCount - 1 }
			addedLines = $newCount
			deletedLines = $oldCount
			symbol = if ($carriesSymbol -and -not [string]::IsNullOrEmpty($symbol)) { $symbol } else { $null }
		}
		# For a pure deletion Git's new start is the new-file line the deleted text follows, 0 at the start of the file.
		if ($newCount -eq 0) { $region.deletedAfterLine = $newStart }
		$regions.Add([pscustomobject] $region)
	}
	# Wrap so a zero- or one-element table stays a collection instead of unrolling (see
	# Find-SessionCandidates.ps1 Get-NewSideLine for the same pattern).
	return , $regions
}

function Get-SavePlanAuthorizedPaths([string[]] $RawPaths, [Collections.Generic.HashSet[string]] $PrivateProjectNames, [ref] $ErrorMessage) {
	if ($null -eq $RawPaths -or $RawPaths.Count -eq 0 -or ($RawPaths.Count -eq 1 -and [string]::IsNullOrWhiteSpace($RawPaths[0]))) {
		$ErrorMessage.Value = '-SavePlanPaths must contain at least one path under a planning root.'
		return $null
	}
	$segments = @($RawPaths)
	$authorized = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	foreach ($segment in $segments) {
		$trimmed = $segment.Trim()
		if ($trimmed.Length -eq 0) {
			$ErrorMessage.Value = '-SavePlanPaths must not contain an empty entry.'
			return $null
		}
		$normalized = $trimmed.Replace('\', '/')
		if ($normalized.StartsWith('./', [StringComparison]::Ordinal)) { $normalized = $normalized.Substring(2) }
		$parts = $normalized.Split('/')
		foreach ($part in $parts) {
			if ($part.Length -eq 0 -or $part -ceq '.' -or $part -ceq '..') {
				$ErrorMessage.Value = "Invalid -SavePlanPaths entry '$trimmed': empty, '.', or '..' path segments are not allowed."
				return $null
			}
		}
		$inPlanningRoot = $false
		if ($normalized -cmatch '^Projects/([^/]+)/Documents/(Plans|Features|Investigations)/') {
			$inPlanningRoot = ($null -ne $PrivateProjectNames -and $PrivateProjectNames.Contains($Matches[1]))
		}
		if (-not $inPlanningRoot) {
			foreach ($root in $script:SavePlanRoots) {
				if ($normalized.StartsWith($root, [StringComparison]::Ordinal)) {
					$inPlanningRoot = $true
					break
				}
			}
		}
		if (-not $inPlanningRoot) {
			$ErrorMessage.Value = "Invalid -SavePlanPaths entry '$trimmed': path must be under a planning root."
			return $null
		}
		if ($parts[-1].Equals('AGENTS.md', [StringComparison]::OrdinalIgnoreCase)) {
			$ErrorMessage.Value = "Invalid -SavePlanPaths entry '$trimmed': AGENTS.md is not allowed."
			return $null
		}
		[void] $authorized.Add($normalized)
	}
	# Wrap so a single-element HashSet is not unrolled into a string by the pipeline.
	return , $authorized
}

function Get-MappedDeferralPlanPaths([string[]] $RawPaths, [ref] $ErrorMessage) {
	if ($null -eq $RawPaths -or $RawPaths.Count -eq 0 -or ($RawPaths.Count -eq 1 -and [string]::IsNullOrWhiteSpace($RawPaths[0]))) {
		$ErrorMessage.Value = '-MappedDeferralPlanPaths must contain at least one tracked executable Plan path.'
		return $null
	}
	$seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	foreach ($segment in @($RawPaths)) {
		if ($null -eq $segment) {
			$ErrorMessage.Value = '-MappedDeferralPlanPaths must not contain an empty entry.'
			return $null
		}
		$trimmed = $segment.Trim()
		if ($trimmed.Length -eq 0) {
			$ErrorMessage.Value = '-MappedDeferralPlanPaths must not contain an empty entry.'
			return $null
		}
		$normalized = $trimmed.Replace('\', '/')
		if ($normalized.StartsWith('./', [StringComparison]::Ordinal)) { $normalized = $normalized.Substring(2) }
		$parts = $normalized.Split('/')
		foreach ($part in $parts) {
			if ($part.Length -eq 0 -or $part -ceq '.' -or $part -ceq '..') {
				$ErrorMessage.Value = "Invalid -MappedDeferralPlanPaths entry '$trimmed': empty, '.', or '..' path segments are not allowed."
				return $null
			}
		}
		if ($parts[-1].Equals('AGENTS.md', [StringComparison]::OrdinalIgnoreCase)) {
			$ErrorMessage.Value = "Invalid -MappedDeferralPlanPaths entry '$trimmed': AGENTS.md is not allowed."
			return $null
		}
		$isEnginePlan = ($normalized -cmatch '^Documents/Plans/.+\.md$') -and ($parts.Count -ge 4)
		$isPrivatePlan = ($normalized -cmatch '^Projects/([A-Za-z0-9._-]+)/Documents/Plans/.+\.md$') -and ($parts.Count -ge 6)
		if (-not $isEnginePlan -and -not $isPrivatePlan) {
			$ErrorMessage.Value = "Invalid -MappedDeferralPlanPaths entry '$trimmed': path must be a tracked executable Plan under Documents/Plans/<Area>/<Name>.md or Projects/<Project>/Documents/Plans/<Area>/<Name>.md."
			return $null
		}
		[void] $seen.Add($normalized)
	}
	$paths = [string[]]@($seen)
	[Array]::Sort($paths, [StringComparer]::Ordinal)
	return , $paths
}

function Test-GitRegularFileAtRevision([string] $Repository, [string] $Revision, [string] $RelativePath) {
	$run = Invoke-ReviewChainGit $Repository @('ls-tree', '-z', $Revision, '--', $RelativePath) $true
	if ($run.ExitCode -ne 0) {
		$detail = $run.Stderr.Trim()
		if ($detail.Length -eq 0) { $detail = "git ls-tree exited $($run.ExitCode)" }
		return "git ls-tree failed: $detail"
	}
	$records = @($run.Stdout.Split([char]0, [StringSplitOptions]::RemoveEmptyEntries))
	if ($records.Count -eq 0) {
		return 'path is absent from the tree'
	}
	if ($records.Count -ne 1) {
		return "expected 1 tree entry, found $($records.Count)"
	}
	$tab = $records[0].Split("`t", 2)
	if ($tab.Count -ne 2 -or $tab[1] -cne $RelativePath) {
		return 'tree entry path mismatch'
	}
	$header = $tab[0].Split(' ')
	if ($header.Count -ne 3) {
		return "unexpected ls-tree header '$($tab[0])'"
	}
	$mode = $header[0]
	$type = $header[1]
	if ($script:ManifestModes -cnotcontains $mode -or $type -cne 'blob') {
		return "found mode '$mode' type '$type'"
	}
	return $null
}

function Test-MappedDeferralPlans([string] $Root, [string] $PrimaryWorktree, [bool] $EngineInSet, [string] $EngineHead, [Collections.Generic.HashSet[string]] $InSetPrivateProjects, [string[]] $MappedDeferralPaths) {
	$primaryCache = $null
	function Resolve-PrimaryTarget {
		if ($null -ne $primaryCache) { return $primaryCache }
		if (-not [string]::IsNullOrWhiteSpace($PrimaryWorktree)) {
			$candidatePrimary = Get-AgentCanonicalPath $PrimaryWorktree
			if (-not (Test-Path -LiteralPath $candidatePrimary -PathType Container)) {
				return [pscustomobject]@{ Root = $null; PrivateByName = $null; Error = "primary worktree '$PrimaryWorktree' does not exist" }
			}
			$resolvedRoot = $candidatePrimary
		}
		else {
			$records = @(Get-AgentWorktreeRecords $Root)
			if ($records.Count -eq 0 -or -not (Test-Path -LiteralPath $records[0].Path -PathType Container)) {
				return [pscustomobject]@{ Root = $null; PrivateByName = $null; Error = "could not resolve primary worktree from '$Root'" }
			}
			$resolvedRoot = $records[0].Path
		}
		$privateByName = @{}
		foreach ($repo in @(Get-AgentPrivateProjectRepositories $resolvedRoot)) {
			$privateByName[$repo.Name] = $repo
		}
		return [pscustomobject]@{ Root = $resolvedRoot; PrivateByName = $privateByName; Error = $null }
	}

	foreach ($planPath in $MappedDeferralPaths) {
		if ($planPath -cmatch '^Projects/([A-Za-z0-9._-]+)/(.+)$') {
			$projName = $Matches[1]
			$relPath = $Matches[2]
			if ($null -ne $InSetPrivateProjects -and $InSetPrivateProjects.Contains($projName) -and $script:PrivateProjects.Contains($projName)) {
				$proj = $script:PrivateProjects[$projName]
				$reason = Test-GitRegularFileAtRevision $proj.Root $proj.HeadSha $relPath
				if ($null -ne $reason) {
					return [pscustomobject] @{ Code = 'inventory.mapped-deferral-plan-missing'; Message = "Mapped deferral Plan '$planPath' is not a regular file (100644/100755) at private project '$projName' candidate $($proj.HeadSha): $reason." }
				}
			}
			else {
				if ($null -eq $primaryCache) { $primaryCache = Resolve-PrimaryTarget }
				if ($null -ne $primaryCache.Error) {
					return [pscustomobject] @{ Code = 'inventory.mapped-deferral-plan-missing'; Message = "Mapped deferral Plan '$planPath' is not a regular file (100644/100755) at primary private project '$projName' HEAD: $($primaryCache.Error)." }
				}
				if (-not $primaryCache.PrivateByName.ContainsKey($projName)) {
					return [pscustomobject] @{ Code = 'inventory.mapped-deferral-plan-missing'; Message = "Mapped deferral Plan '$planPath' is not a regular file (100644/100755) at primary private project '$projName' HEAD: primary checkout does not contain private project '$projName'." }
				}
				$primaryRepo = $primaryCache.PrivateByName[$projName]
				$reason = Test-GitRegularFileAtRevision $primaryRepo.Root 'HEAD' $relPath
				if ($null -ne $reason) {
					return [pscustomobject] @{ Code = 'inventory.mapped-deferral-plan-missing'; Message = "Mapped deferral Plan '$planPath' is not a regular file (100644/100755) at primary private project '$projName' HEAD: $reason." }
				}
			}
		}
		else {
			if ($EngineInSet) {
				$reason = Test-GitRegularFileAtRevision $Root $EngineHead $planPath
				if ($null -ne $reason) {
					return [pscustomobject] @{ Code = 'inventory.mapped-deferral-plan-missing'; Message = "Mapped deferral Plan '$planPath' is not a regular file (100644/100755) at engine candidate ${EngineHead}: $reason." }
				}
			}
			else {
				if ($null -eq $primaryCache) { $primaryCache = Resolve-PrimaryTarget }
				if ($null -ne $primaryCache.Error) {
					return [pscustomobject] @{ Code = 'inventory.mapped-deferral-plan-missing'; Message = "Mapped deferral Plan '$planPath' is not a regular file (100644/100755) at engine primary HEAD: $($primaryCache.Error)." }
				}
				$reason = Test-GitRegularFileAtRevision $primaryCache.Root 'HEAD' $planPath
				if ($null -ne $reason) {
					return [pscustomobject] @{ Code = 'inventory.mapped-deferral-plan-missing'; Message = "Mapped deferral Plan '$planPath' is not a regular file (100644/100755) at engine primary HEAD: $reason." }
				}
			}
		}
	}
	return $null
}

function Test-SavePlanOnlyReviewedRows([Collections.Generic.List[object]] $Reviewed, [Collections.Generic.HashSet[string]] $AuthorizedPaths) {
	$paths = [Collections.Generic.List[string]]::new($Reviewed.Count)
	foreach ($row in $Reviewed) {
		if ($row.status -cne 'A' -or $script:ManifestModes -cnotcontains $row.currentMode) { return $false }
		$paths.Add([string] $row.path)
	}
	return $AuthorizedPaths.SetEquals($paths)
}

function Get-LandingState([string] $BaselineSha, [string] $HeadSha, [ref] $Truncation, [ref] $Refusal, [Collections.Generic.HashSet[string]] $SavePlanAuthorizedPaths = $null, [hashtable] $LandedPrivateBases = @{}, [string[]] $MappedDeferralPaths = $null) {
	# The reviewed diff is the session's own three-dot range, resolved to its merge base once so the
	# script's own entry pipeline answers it: `git diff A...B` is defined as the diff from
	# merge-base(A, B) to B, so the two-dot pair below compares the same two trees.
	$mergeBase = (Invoke-InventoryGit @('merge-base', $BaselineSha, $HeadSha)).Stdout.Trim()
	$reviewedBinaryPaths = Get-InventoryBinaryPath $mergeBase $HeadSha
	$reviewed = [Collections.Generic.List[object]]::new()
	$reviewedEntries = [Collections.Generic.List[object]]::new()
	$engineReviewedCount = 0
	foreach ($row in (Get-InventoryRawRow $mergeBase $HeadSha)) {
		$engineReviewedCount++
		$reviewedEntries.Add((Get-InventoryEntry $row $reviewedBinaryPaths))
		$reviewed.Add([pscustomobject][ordered]@{
			status = $row.Status
			path = $row.Path
			oldPath = $row.OldPath
			baselineMode = $row.SourceMode
			currentMode = $row.DestinationMode
		})
	}
	# Each private project's reviewed rows are the two-dot diff between the baseline and head
	# Get-SessionChangeInventory resolved.
	$privateCandidates = [ordered]@{}
	$changedPrivateProjects = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	foreach ($project in $script:PrivateProjects.get_Values()) {
		$privateCandidates[$project.Name] = $project.HeadSha
		Enter-PrivateProjectSide $project
		try {
			$projectBinaryPaths = Get-InventoryBinaryPath $script:BaselineSha $script:HeadSha
			foreach ($row in (Get-InventoryRawRow $script:BaselineSha $script:HeadSha)) {
				[void] $changedPrivateProjects.Add($project.Name)
				$reviewedEntries.Add((Add-PrivateProjectPrefix (Get-InventoryEntry $row $projectBinaryPaths) $project.Prefix))
				$reviewed.Add([pscustomobject][ordered]@{
					status = $row.Status
					path = $project.Prefix + $row.Path
					oldPath = if ($null -ne $row.OldPath) { $project.Prefix + $row.OldPath } else { $null }
					baselineMode = $row.SourceMode
					currentMode = $row.DestinationMode
				})
			}
		}
		finally { Exit-PrivateProjectSide }
	}
	# Routing reads a modified file's baseline side from $script:BaselineSha, whose reviewed-diff
	# value is the merge base; restore the module-scoped value afterwards so later helpers still see
	# the caller's baseline.
	$topLevelBaselineSha = $script:BaselineSha
	$script:BaselineSha = $mergeBase
	$reviewedTriggers = Get-RoutingTrigger ([object[]] $reviewedEntries.ToArray())
	$script:BaselineSha = $topLevelBaselineSha
	$porcelain = @((Invoke-InventoryGit @('status', '--porcelain=v2', '--untracked-files=all', '--ignored=matching')).Stdout -split "`n" | ForEach-Object { $_.TrimEnd("`r") } | Where-Object { -not [string]::IsNullOrEmpty($_) })
	# Uninitialized submodules are normal provisioning state, reported verbatim and never drift;
	# a repository whose gitlinks have no .gitmodules entry simply reports none.
	$submoduleRun = Invoke-InventoryGit @('submodule', 'status') $true
	$submodules = @()
	if ($submoduleRun.ExitCode -eq 0) { $submodules = @($submoduleRun.Stdout -split "`n" | ForEach-Object { $_.TrimEnd("`r") } | Where-Object { -not [string]::IsNullOrEmpty($_) }) }
	$planTouched = $false
	foreach ($row in $reviewed) {
		if ((Get-PathClass $row.path $row.currentMode $false) -ceq 'plan') { $planTouched = $true; break }
		if ($null -ne $row.oldPath -and (Get-PathClass $row.oldPath $row.baselineMode $false) -ceq 'plan') { $planTouched = $true; break }
	}
	if ($null -ne $SavePlanAuthorizedPaths -and (Test-SavePlanOnlyReviewedRows $reviewed $SavePlanAuthorizedPaths)) {
		$reviewedTriggers.coherenceReview = $false
	}
	$engineInSet = ($engineReviewedCount -gt 0 -or $changedPrivateProjects.Count -eq 0)
	$Refusal.Value = Get-ReviewRoundCoverageFailure $script:Root $BaselineSha $HeadSha $privateCandidates $SavePlanAuthorizedPaths $LandedPrivateBases $MappedDeferralPaths '' $engineInSet $changedPrivateProjects
	# The rows this landing owes, each left BLOCKED for the finalizer to fill with evidence. The
	# Executable Plan row is decided from the reviewed paths rather than from planTouched, whose
	# `plan` class deliberately excludes the Plans tree's own AGENTS.md.
	$skeleton = [Collections.Generic.List[object]]::new()
	foreach ($name in $script:AcceptanceSkeletonChecks.Keys) {
		if ($reviewedTriggers.$name) { $skeleton.Add([pscustomobject][ordered]@{ check = $script:AcceptanceSkeletonChecks[$name]; status = 'BLOCKED' }) }
	}
	foreach ($row in $reviewed) {
		$planPath = $false
		foreach ($side in @($row.path, $row.oldPath)) {
			if ($null -ne $side -and ($side.StartsWith('Documents/Plans/') -or ($side -cmatch '^Projects/([^/]+)/Documents/Plans/' -and $script:PrivateProjects.Contains($Matches[1])))) { $planPath = $true }
		}
		if ($planPath) {
			$skeleton.Add([pscustomobject][ordered]@{ check = 'Executable Plan check'; status = 'BLOCKED' })
			break
		}
	}
	$emittedReviewed = [object[]] $reviewed.ToArray()
	$emittedPorcelain = [string[]] $porcelain
	$emittedSubmodules = [string[]] $submodules
	$landingTruncation = [pscustomobject][ordered]@{
		reviewed = [pscustomobject][ordered]@{ full = $reviewed.Count; emitted = $emittedReviewed.Count }
		porcelain = [pscustomobject][ordered]@{ full = $porcelain.Count; emitted = $emittedPorcelain.Count }
		submodules = [pscustomobject][ordered]@{ full = $submodules.Count; emitted = $emittedSubmodules.Count }
	}
	$Truncation.Value = $landingTruncation
	return [pscustomobject][ordered]@{
		reviewed = $emittedReviewed
		porcelain = $emittedPorcelain
		submodules = $emittedSubmodules
		planTouched = $planTouched
		acceptanceSkeleton = [object[]] $skeleton.ToArray()
	}
}

function Save-InventoryState() {
	return @{ Root = $script:Root; BaselineSha = $script:BaselineSha; HeadSha = $script:HeadSha; HeadPaths = $script:HeadPaths; PrivateProjects = $script:PrivateProjects; ActivePrivateProject = $script:ActivePrivateProject; EngineSide = $script:EngineSide }
}

function Restore-InventoryState([hashtable] $State) {
	$script:Root = $State.Root
	$script:BaselineSha = $State.BaselineSha
	$script:HeadSha = $State.HeadSha
	$script:HeadPaths = $State.HeadPaths
	$script:PrivateProjects = $State.PrivateProjects
	$script:ActivePrivateProject = $State.ActivePrivateProject
	$script:EngineSide = $State.EngineSide
}

# A Git run in an explicit repository, so the review-round readers never depend on the per-run state.
function Invoke-ReviewChainGit([string] $Repository, [string[]] $Arguments, [bool] $AllowFailure = $true) {
	$run = Invoke-AgentProcess 'git' (@('-C', $Repository, '--no-pager') + $Arguments) $Repository
	if (-not $AllowFailure -and $run.ExitCode -ne 0) { throw "git $($Arguments -join ' ') failed with exit $($run.ExitCode): $($run.Stderr.Trim())" }
	return $run
}

# The fields of a review-round snapshot or close message in the Get-ChangeWorkflowSteps.ps1 header forms, or null
# when the subject is neither or any line breaks the form.
function ConvertFrom-ReviewRoundMessage([string] $Message) {
	$lines = [Collections.Generic.List[string]]::new([string[]] ($Message -split "`n"))
	while ($lines.Count -gt 0 -and $lines[$lines.Count - 1] -ceq '') { $lines.RemoveAt($lines.Count - 1) }
	if ($lines.Count -lt 3 -or $lines[1] -cne '') { return $null }
	$subject = [regex]::Match($lines[0], '^Review round ([1-9][0-9]{0,8})( closed)?$')
	if (-not $subject.Success) { return $null }
	$number = [int] $subject.Groups[1].Value
	$values = @{}
	for ($i = 2; $i -lt $lines.Count; $i++) {
		$line = [regex]::Match($lines[$i], '^([A-Za-z-]+): (\S(?:.*\S)?)$')
		if (-not $line.Success) { return $null }
		$name = $line.Groups[1].Value
		if (-not $values.ContainsKey($name)) { $values[$name] = [Collections.Generic.List[string]]::new() }
		$values[$name].Add($line.Groups[2].Value)
	}
	$single = { param([string] $Name) if ($values.ContainsKey($Name) -and $values[$Name].Count -eq 1) { $values[$Name][0] } else { $null } }
	if ($subject.Groups[2].Success) {
		foreach ($name in $values.Keys) { if ($name -cnotin @('Closes', 'Result', 'Next')) { return $null } }
		$next = & $single 'Next'
		if ((& $single 'Closes') -cne "$number" -or $next -cnotin @('repeat', 'check', 'done')) { return $null }
		$results = [Collections.Generic.List[object]]::new()
		$highest = 'none'
		if ($values.ContainsKey('Result')) {
			foreach ($value in $values['Result']) {
				$result = [regex]::Match($value, '^(\S+) (none|Low|Medium|High|Critical)$')
				if (-not $result.Success -or -not $script:ReviewRoundKeys.Contains($result.Groups[1].Value)) { return $null }
				if (@($results | Where-Object { $_.Key -ceq $result.Groups[1].Value }).Count -gt 0) { return $null }
				$results.Add([pscustomobject] @{ Key = $result.Groups[1].Value; Severity = $result.Groups[2].Value })
				if ($script:ReviewSeverityRank[$result.Groups[2].Value] -gt $script:ReviewSeverityRank[$highest]) { $highest = $result.Groups[2].Value }
			}
		}
		return [pscustomobject] @{ IsClose = $true; Number = $number; Results = [object[]] $results.ToArray(); Next = $next; Highest = $highest }
	}
	foreach ($name in $values.Keys) { if ($name -cnotin @('Round', 'Baseline', 'Phase', 'Kind', 'Tier', 'Owes', 'Private-Project')) { return $null } }
	$baseline = & $single 'Baseline'
	$phase = & $single 'Phase'
	$kind = & $single 'Kind'
	$tier = & $single 'Tier'
	if ((& $single 'Round') -cne "$number" -or $baseline -cnotmatch '^[0-9a-f]{40}$' -or $phase -cnotin @('code', 'words', 'combined', 'acceptance', 'sweep') -or $kind -cnotin @('ordinary', 'check')) { return $null }
	if ($values.ContainsKey('Tier') -eq ($phase -ceq 'sweep') -or ($phase -cne 'sweep' -and $tier -cnotin @('1', '2', '3'))) { return $null }
	$owes = [string[]] @()
	if ($values.ContainsKey('Owes')) { $owes = [string[]] $values['Owes'].ToArray() }
	foreach ($key in $owes) { if (-not $script:ReviewRoundKeys.Contains($key)) { return $null } }
	if (@($owes | Sort-Object -Unique -CaseSensitive).Count -ne $owes.Count -or (($phase -ceq 'sweep') -ne ($owes.Count -eq 0))) { return $null }
	$privateProjects = [ordered]@{}
	if ($values.ContainsKey('Private-Project')) {
		foreach ($value in $values['Private-Project']) {
			$match = [regex]::Match($value, '^(.+) ([0-9a-f]{40}) ([0-9a-f]{40})$')
			if (-not $match.Success) { return $null }
			$projName = $match.Groups[1].Value
			if ($projName -match '[/\\]' -or $projName -cne $projName.Trim() -or $privateProjects.Contains($projName)) { return $null }
			$privateProjects[$projName] = [pscustomobject] @{ Name = $projName; Snapshot = $match.Groups[2].Value; Baseline = $match.Groups[3].Value }
		}
	}
	return [pscustomobject] @{ IsClose = $false; Number = $number; Baseline = $baseline; Phase = $phase; Kind = $kind; Tier = $(if ($null -ne $tier) { [int] $tier } else { 0 }); Owes = $owes; PrivateProjects = $privateProjects }
}

# The engine chain by the reading rule, rounds oldest first: walking first parents from the ref tip, only the tip
# round may be open, every close sits on the snapshot of the round it names with that snapshot's tree, a result for
# each owed key and otherwise only /adversarial-review, and the Next its results and the snapshot's Kind give, a Tier
# line except on a sweep round, a sweep round is ordinary and closed with no result, numbers descend by one to round
# 1, and every Private-Project trailer's snapshot and baseline resolve in its clone. Anything else, a symbolic ref included, reads as no chain,
# never repaired. Tip is the ref's value as read here (the zero OID when absent), the old value of the compare-and-swap
# of a writer that planned from this read.
function Read-ReviewRoundChain([string] $Root) {
	$tip = Invoke-ReviewChainGit $Root @('rev-parse', '--verify', '--quiet', $script:ReviewRoundRef)
	$tipSha = if ($tip.ExitCode -eq 0) { $tip.Stdout.Trim() } else { $script:ZeroOid }
	$unreadable = [pscustomobject] @{ Readable = $false; Rounds = [object[]] @(); Tip = $tipSha }
	if ($tip.ExitCode -ne 0) { return $unreadable }
	if ((Invoke-ReviewChainGit $Root @('symbolic-ref', '--quiet', $script:ReviewRoundRef)).ExitCode -eq 0) { return $unreadable }
	$rounds = [Collections.Generic.List[object]]::new()
	$close = $null
	$sha = $tipSha
	# The root's batched reader reads every commit of the walk; a request that is not a commit replies 'missing'.
	try {
		while ($true) {
			$object = Read-InventoryBatchObject $Root "$sha^{commit}"
			if ($null -eq $object -or $object.Type -cne 'commit') { return $unreadable }
			$text = $script:Utf8.GetString($object.Content)
			$split = $text.IndexOf("`n`n")
			if ($split -lt 0) { return $unreadable }
			$header = $text.Substring(0, $split)
			$parent = [regex]::Match($header, '(?m)^parent ([0-9a-f]{40})$')
			$tree = [regex]::Match($header, '(?m)^tree ([0-9a-f]{40})$').Groups[1].Value
			$fields = ConvertFrom-ReviewRoundMessage $text.Substring($split + 2)
			if ($null -eq $fields) { return $unreadable }
			$expected = if ($null -ne $close) { $close.Number } elseif ($rounds.Count -gt 0) { $rounds[$rounds.Count - 1].Number - 1 } else { $fields.Number }
			if ($fields.Number -ne $expected) { return $unreadable }
			if ($fields.IsClose) {
				if ($null -ne $close) { return $unreadable }
				$close = [pscustomobject] @{ Commit = $sha; Tree = $tree; Number = $fields.Number; Results = $fields.Results; Next = $fields.Next; Highest = $fields.Highest }
			}
			else {
				if ($null -eq $close -and $rounds.Count -gt 0) { return $unreadable }
				if ($fields.Phase -ceq 'sweep' -and ($null -eq $close -or $fields.Kind -cne 'ordinary' -or $close.Results.Count -gt 0)) { return $unreadable }
				if ($null -ne $close) {
					# Only the close -CloseRound would write for this snapshot reads.
					$resultKeys = [string[]] @($close.Results | ForEach-Object { $_.Key })
					if ($close.Tree -cne $tree) { return $unreadable }
					if (@($fields.Owes | Where-Object { $resultKeys -cnotcontains $_ }).Count -gt 0) { return $unreadable }
					if (@($resultKeys | Where-Object { $fields.Owes -cnotcontains $_ -and $_ -cne '/adversarial-review' }).Count -gt 0) { return $unreadable }
					$next = if ($close.Highest -cin @('High', 'Critical')) { 'repeat' } elseif ($fields.Kind -ceq 'ordinary' -and $close.Highest -cin @('Medium', 'Low')) { 'check' } else { 'done' }
					if ($close.Next -cne $next) { return $unreadable }
				}
				$rounds.Add([pscustomobject] @{
					Number = $fields.Number; Snapshot = $sha; Baseline = $fields.Baseline; Phase = $fields.Phase; Kind = $fields.Kind; Tier = $fields.Tier; Owes = $fields.Owes
					Carried = [string[]] @(if ($fields.Phase -ceq 'combined') { $fields.Owes | Where-Object { $script:CombinedCarriedKeys -ccontains $_ } })
					PrivateProjects = $fields.PrivateProjects; Close = $close
				})
				$close = $null
				if ($fields.Number -eq 1) { break }
			}
			if (-not $parent.Success) { return $unreadable }
			$sha = $parent.Groups[1].Value
		}
	}
	# Any failure reading the replies, such as an early exit failing the next write or a size past Int32, reads as no
	# chain.
	catch { return $unreadable }
	$cloneMap = $null
	foreach ($round in $rounds) {
		if ($round.PrivateProjects.Count -eq 0) { continue }
		if ($null -eq $cloneMap) {
			$cloneMap = @{}
			foreach ($repo in @(Get-AgentPrivateProjectRepositories $Root)) { $cloneMap[$repo.Name] = $repo.Root }
		}
		foreach ($proj in $round.PrivateProjects.get_Values()) {
			if (-not $cloneMap.ContainsKey($proj.Name)) { return $unreadable }
			$cloneRoot = $cloneMap[$proj.Name]
			foreach ($revision in @($proj.Snapshot, $proj.Baseline)) {
				if ((Invoke-ReviewChainGit $cloneRoot @('cat-file', '-e', "$revision^{commit}")).ExitCode -ne 0) { return $unreadable }
			}
		}
	}
	$rounds.Reverse()
	return [pscustomobject] @{ Readable = $true; Rounds = [object[]] $rounds.ToArray(); Tip = $tipSha }
}

# Per review key over the closed rounds (oldest first; an open round has no close and clears DiagnosisKeys): Since, its
# S_k ('' for the session baseline); High, whether its latest result is Critical or High; and HighCount, its trailing
# run of Critical or High results, which a round with no result for the key, or a carried key's Critical or High copy
# of the /coherence-review result, neither adds to nor ends, and a result below High, carried copies included, or a
# sweep round resets. Also computes DiagnosisTriggers (count of closed non-sweep rounds in the chain where at least one
# non-carried key hit a Critical/High streak >= 3; preserved across clean closes and sweep rounds) and DiagnosisKeys
# (formatted "<key> (<count> in a row)" entries for the latest closed round, or empty when open, sweep, or none).
function Get-ReviewRoundKeyFold([object[]] $Rounds) {
	$since = @{}
	$high = @{}
	$count = @{}
	$diagnosisTriggers = 0
	$lastDiagnosisKeys = [string[]] @()
	foreach ($key in $script:ReviewRoundKeys.Keys) { $since[$key] = ''; $high[$key] = $false; $count[$key] = 0 }
	foreach ($round in $Rounds) {
		if ($null -eq $round.Close) { $lastDiagnosisKeys = [string[]] @(); continue }
		if ($round.Phase -ceq 'sweep') {
			foreach ($key in $script:ReviewRoundKeys.Keys) { $since[$key] = $round.Snapshot; $high[$key] = $false; $count[$key] = 0 }
			$lastDiagnosisKeys = [string[]] @()
			continue
		}
		$roundKeys = [Collections.Generic.List[string]]::new()
		foreach ($result in $round.Close.Results) {
			if ($result.Severity -cin @('High', 'Critical')) {
				$high[$result.Key] = $true
				if ($round.Carried -cnotcontains $result.Key) {
					$count[$result.Key]++
					if ($count[$result.Key] -ge 3) { $roundKeys.Add("$($result.Key) ($($count[$result.Key]) in a row)") }
				}
			}
			else { $high[$result.Key] = $false; $count[$result.Key] = 0; $since[$result.Key] = $round.Snapshot }
		}
		if ($roundKeys.Count -gt 0) { $diagnosisTriggers++ }
		$lastDiagnosisKeys = [string[]] $roundKeys.ToArray()
	}
	return [pscustomobject] @{ Since = $since; High = $high; HighCount = $count; DiagnosisTriggers = $diagnosisTriggers; DiagnosisKeys = $lastDiagnosisKeys }
}

function Get-ReviewRoundInventory([string] $Root, [string] $Baseline, [string] $Since, [string] $Head, [bool] $UseFrozenPrivateProjects = $false, [object[]] $FrozenPrivateProjects = @()) {
	$parameters = @{ RepositoryRoot = $Root; Baseline = $Baseline }
	if (-not [string]::IsNullOrEmpty($Since)) { $parameters.Since = $Since }
	if (-not [string]::IsNullOrEmpty($Head)) { $parameters.Head = $Head } else { $parameters.IncludeUntracked = $true }
	if ($UseFrozenPrivateProjects) { $parameters.FrozenPrivateProjects = $FrozenPrivateProjects }
	$document = Get-SessionChangeInventory @parameters
	if ($null -eq $document -or $document.status -cne 'pass') {
		$reason = if ($null -ne $document) { "$($document.code): $($document.message)" } else { 'no result returned' }
		$exception = [InvalidOperationException]::new("the session change inventory did not pass: $reason")
		$exception.Data['ReviewRoundInventory'] = $true
		throw $exception
	}
	return $document
}

# The next round after Rounds (oldest first, every one closed) by the Get-ChangeWorkflowSteps.ps1 header rules, from
# each key's diff D(S_k) to Head (the working tree when empty).
function Get-ReviewRoundPlan([string] $Root, [object[]] $Rounds, [string] $Head, [string] $Baseline, [int] $Tier, [bool] $Landing, [bool] $UseFrozenPrivateProjects = $false, [object[]] $FrozenPrivateProjects = @()) {
	$last = if ($Rounds.Count -gt 0) { $Rounds[$Rounds.Count - 1] } else { $null }
	$fold = Get-ReviewRoundKeyFold $Rounds
	$since = $fold.Since
	$high = $fold.High
	$bSince = if ($null -ne $last) { $last.Snapshot } else { '' }
	$docs = @{}
	foreach ($point in @(@($since.Values) + @($bSince) | Sort-Object -Unique -CaseSensitive)) { $docs[$point] = Get-ReviewRoundInventory $Root $Baseline $point $Head $UseFrozenPrivateProjects $FrozenPrivateProjects }
	$owed = [ordered]@{}
	$reviewTriggers = @($script:ReviewRoundKeys.Values | Where-Object { $null -ne $_.Trigger } | ForEach-Object { $_.Trigger })
	$anyFires = { param($Triggers) @($reviewTriggers | Where-Object { $Triggers.$_ }).Count -gt 0 }
	foreach ($key in $script:ReviewRoundKeys.Keys) {
		$t = $docs[$since[$key]].triggers
		$trigger = $script:ReviewRoundKeys[$key].Trigger
		$adversarial = $key -ceq '/adversarial-review'
		$fires = if ($adversarial) { $Tier -eq 3 -and (& $anyFires $t) } elseif ($null -ne $trigger) { [bool] $t.$trigger } else { $false }
		if (($fires -or $high[$key]) -and ($adversarial -or $null -ne $trigger) -and -not $docs.ContainsKey('')) { $docs[''] = Get-ReviewRoundInventory $Root $Baseline '' $Head $UseFrozenPrivateProjects $FrozenPrivateProjects }
		$owed[$key] = ($fires -or $high[$key]) -and $(if ($adversarial) { & $anyFires $docs[''].triggers } else { $null -eq $trigger -or [bool] $docs[''].triggers.$trigger })
	}
	$db = $docs[$bSince]
	$keysIn = { param([string] $Group) [string[]] @($owed.Keys | Where-Object { $owed[$_] -and $script:ReviewRoundKeys[$_].Group -ceq $Group }) }
	$code = @(& $keysIn 'code')
	$words = @(& $keysIn 'words')
	$neutral = @(& $keysIn 'neutral')
	# SkillPackages: the whole-session SKILL.md paths the /external-skill-creator rows print, one row each.
	$plan = [pscustomobject] @{
		Done = $false; Phase = ''; Kind = 'ordinary'
		Keys = [string[]] @(); Carried = [string[]] @(); OverEngineering = [bool] $db.triggers.overEngineeringReview; DB = $db; DW = $docs[$since['/comment-review']]
		IncrementalKeys = [string[]] @(if ($null -ne $last) { $since.Keys | Where-Object { $since[$_] -ceq $last.Snapshot } })
		SkillPackages = [string[]] @(if ($owed['/external-skill-creator']) { $docs[''].triggers.validateSkill })
	}
	# T1: no words key prints while a code key is owed; a withheld key keeps its S_k.
	if ($code.Count -gt 0) { $plan.Phase = 'code'; $plan.Keys = $code + $neutral }
	elseif ($words.Count -gt 0) { $plan.Phase = 'words'; $plan.Keys = $words + $neutral }
	elseif ($neutral.Count -gt 0) { $plan.Phase = 'code'; $plan.Keys = $neutral }
	elseif (-not $Landing -and ($owed['/verify-acceptance'] -or $null -eq $last -or $since['/verify-acceptance'] -cne $last.Snapshot)) {
		$plan.Phase = 'acceptance'
		$plan.Keys = [string[]] @('/verify-acceptance')
	}
	else {
		$plan.Done = $true
		return $plan
	}
	if ($Tier -eq 1 -and $plan.Keys -ccontains '/coherence-review' -and @($plan.Keys | Where-Object { $_ -cin @('/repo-code-review', '/glsl-review', '/comment-review') }).Count -eq 0) {
		$plan.Phase = 'combined'
		$plan.Carried = [string[]] @(@('/external-skill-creator', '/progressive-disclosure-review') | Where-Object { $plan.Keys -ccontains $_ }) + @(if (-not $Landing) { '/verify-acceptance' })
		$plan.Keys = [string[]] @(@('/coherence-review') + @($plan.Keys | Where-Object { $_ -ceq '/adversarial-review' }))
	}
	# The round after a check close is that close's check pass, whichever keys it prints.
	if ($null -ne $last -and $last.Close.Next -ceq 'check') { $plan.Kind = 'check' }
	return $plan
}

# The engine review-round chain and, unless -ChainOnly, the round it owes next from the diffs to -Head (the working
# tree when omitted): an open last round is owed again as recorded. -Baseline defaults to the last round's. -Chain
# takes the state an earlier -ChainOnly call returned instead of reading the ref again, so a writer plans from the
# same read whose Tip it compares and swaps. Failure names an inventory that did not pass; Plan.Done means the loop is
# done.
function Get-ReviewRoundState {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory)][string] $RepositoryRoot,
		[string] $Baseline,
		[string] $Head,
		[ValidateRange(0, 3)][int] $Tier = 0,
		[switch] $Landing,
		[switch] $ChainOnly,
		[object] $Chain,
		[object[]] $FrozenPrivateProjects
	)

	$ErrorActionPreference = 'Stop'
	$ownsReaders = Enter-InventoryBatchScope
	try {
		$root = Get-AgentCanonicalPath $RepositoryRoot
		if ($null -eq $Chain) { $Chain = Read-ReviewRoundChain $root }
		$rounds = [object[]] $Chain.Rounds
		$last = if ($rounds.Count -gt 0) { $rounds[$rounds.Count - 1] } else { $null }
		$fold = Get-ReviewRoundKeyFold $rounds
		$state = [pscustomobject] @{
			Readable = $Chain.Readable
			Tip = $Chain.Tip
			Rounds = $rounds
			Last = $last
			Open = $null -ne $last -and $null -eq $last.Close
			Number = $(if ($null -ne $last) { $last.Number + 1 } else { 1 })
			HighCount = $fold.HighCount
			DiagnosisTriggers = $fold.DiagnosisTriggers
			DiagnosisKeys = $fold.DiagnosisKeys
			Plan = $null
			Failure = $null
		}
		if ($ChainOnly) { return $state }
		if ([string]::IsNullOrEmpty($Baseline)) {
			if ($null -eq $last) { throw '-Baseline is required when no review round exists.' }
			$Baseline = $last.Baseline
		}
		try {
			if ($state.Open) {
				$plan = Get-ReviewRoundPlan $root ([object[]] @($rounds | Select-Object -First ($rounds.Count - 1))) $last.Snapshot $Baseline $Tier $Landing.IsPresent
				$plan.Done = $false
				$plan.Phase = $last.Phase
				$plan.Kind = $last.Kind
				$plan.Carried = $last.Carried
				$plan.Keys = [string[]] @($last.Owes | Where-Object { $last.Carried -cnotcontains $_ })
				$state.Plan = $plan
			}
			else { $state.Plan = Get-ReviewRoundPlan $root $rounds $Head $Baseline $Tier $Landing.IsPresent $PSBoundParameters.ContainsKey('FrozenPrivateProjects') $(if ($PSBoundParameters.ContainsKey('FrozenPrivateProjects') -and $null -ne $FrozenPrivateProjects) { $FrozenPrivateProjects } else { [object[]]@() }) }
		}
		catch {
			if (-not $_.Exception.Data.Contains('ReviewRoundInventory')) { throw }
			$state.Failure = $_.Exception.Message
		}
		return $state
	}
	finally { Exit-InventoryBatchScope $ownsReaders }
}

# The landing gate: null when no review is owed for the landing candidate (the engine candidate, or HEAD with an empty
# engine diff when only private project candidates are supplied, with each clone's HEAD as its side), the question the
# step script asks of the working tree; else the refusal's code and message. A candidate the rounds cannot be evaluated
# at is refused as inventory.round-evaluation-failed, which no further round cures, and so is a candidate whose message
# carries a Private-Project line, because that line is reserved for review-round snapshots.
# Saves and restores the per-run state.
function Get-ReviewRoundCoverageFailure([string] $Root, [string] $EngineBase, [string] $EngineCandidate, [System.Collections.IDictionary] $PrivateCandidates, [Collections.Generic.HashSet[string]] $SavePlanAuthorizedPaths, [hashtable] $LandedPrivateBases = @{}, [string[]] $MappedDeferralPaths = $null, [string] $PrimaryWorktree = '', [Nullable[bool]] $EngineInLandingSet = $null, [Collections.Generic.HashSet[string]] $InSetPrivateProjects = $null) {
	$saved = Save-InventoryState
	try {
		$engineSide = -not [string]::IsNullOrEmpty($EngineCandidate)
		$hasPrivateCandidates = $null -ne $PrivateCandidates -and $PrivateCandidates.Count -gt 0
		$script:Root = $Root
		$script:HeadPaths = $null
		$script:EngineSide = $null
		$script:PrivateProjects = [ordered]@{}
		$script:ActivePrivateProject = $null
		$script:BaselineSha = ''
		$script:HeadSha = ''
		$engineHead = (Invoke-InventoryGit @('rev-parse', '--verify', "$(if ($engineSide) { $EngineCandidate } else { 'HEAD' })^{commit}")).Stdout.Trim()
		$fields = Get-InventoryRoundField $engineHead
		if ($fields.HasPrivateProjectLine) {
			return [pscustomobject] @{ Code = 'inventory.round-evaluation-failed'; Message = "The message of the landing candidate $engineHead carries a Private-Project line, a field reserved for review-round snapshots; remove it from the landing candidate's message." }
		}
		$engineMergeBase = if ($engineSide) { (Invoke-InventoryGit @('merge-base', $EngineBase, $engineHead)).Stdout.Trim() } else { '' }
		if ($hasPrivateCandidates) {
			$liveByName = @{}
			foreach ($repo in @(Get-AgentPrivateProjectRepositories $Root)) { $liveByName[$repo.Name] = $repo }
			foreach ($projName in @($PrivateCandidates.get_Keys() | Sort-Object -CaseSensitive)) {
				if (-not $liveByName.ContainsKey($projName)) { throw "'$Root' holds no private project clone '$projName' for the candidate." }
				$repo = $liveByName[$projName]
				$candSha = $PrivateCandidates[$projName]
				$projHead = (Invoke-ReviewChainGit $repo.Root @('rev-parse', '--verify', "$candSha^{commit}") $false).Stdout.Trim()
				if ((Invoke-ReviewChainGit $repo.Root @('rev-parse', '--verify', 'HEAD^{commit}') $false).Stdout.Trim() -cne $projHead) { throw "The private project candidate $projHead for '$projName' is not the clone's HEAD." }
				$projBase = if ($null -ne $LandedPrivateBases -and $LandedPrivateBases.ContainsKey($projName) -and -not [string]::IsNullOrEmpty($LandedPrivateBases[$projName])) { $LandedPrivateBases[$projName] } else { (Invoke-ReviewChainGit $repo.Root @('merge-base', $projHead, '@{upstream}') $false).Stdout.Trim() }
				$script:PrivateProjects[$projName] = @{ Name = $projName; Prefix = $repo.Prefix; Root = $repo.Root; BaselineSha = $projBase; HeadSha = $projHead; HeadPaths = $null }
			}
		}
		$effectiveEngineInSet = if ($null -ne $EngineInLandingSet) { [bool]$EngineInLandingSet } else { $engineSide }
		$effectiveInSetPrivate = if ($null -ne $InSetPrivateProjects) { $InSetPrivateProjects } else { [Collections.Generic.HashSet[string]]::new([string[]]@($script:PrivateProjects.get_Keys()), [StringComparer]::Ordinal) }
		if ($null -ne $SavePlanAuthorizedPaths) {
			$reviewed = [Collections.Generic.List[object]]::new()
			if ($engineSide) {
				$script:HeadSha = $engineHead
				$script:BaselineSha = $engineMergeBase
				foreach ($row in (Get-InventoryRawRow $script:BaselineSha $script:HeadSha)) { $reviewed.Add([pscustomobject] @{ status = $row.Status; path = $row.Path; currentMode = $row.DestinationMode }) }
			}
			foreach ($project in $script:PrivateProjects.get_Values()) {
				Enter-PrivateProjectSide $project
				try { foreach ($row in (Get-InventoryRawRow $script:BaselineSha $script:HeadSha)) { $reviewed.Add([pscustomobject] @{ status = $row.Status; path = $project.Prefix + $row.Path; currentMode = $row.DestinationMode }) } }
				finally { Exit-PrivateProjectSide }
			}
			# Only the supplied sides' authorized paths, so a save spanning multiple repositories passes each landing script.
			$sidePaths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
			foreach ($path in $SavePlanAuthorizedPaths) {
				if ($path -cmatch '^Projects/([^/]+)/') {
					if ($hasPrivateCandidates -and $PrivateCandidates.Contains($Matches[1])) { [void] $sidePaths.Add($path) }
				}
				elseif ($engineSide) { [void] $sidePaths.Add($path) }
			}
			if (Test-SavePlanOnlyReviewedRows $reviewed $sidePaths) {
				if ($null -ne $MappedDeferralPaths -and $MappedDeferralPaths.Count -gt 0) {
					return Test-MappedDeferralPlans $Root $PrimaryWorktree $effectiveEngineInSet $engineHead $effectiveInSetPrivate $MappedDeferralPaths
				}
				return $null
			}
		}
		$chain = Get-ReviewRoundState -RepositoryRoot $Root -ChainOnly
		if ($chain.Open) {
			return [pscustomobject] @{ Code = 'inventory.review-round-unfinished'; Message = "Review round $($chain.Last.Number) is open; close it with Get-ChangeWorkflowSteps.ps1 -CloseRound and finish the rounds it owes." }
		}
		$baseline = if ($engineSide) { $engineMergeBase } else { $engineHead }
		# The tier the last non-sweep round recorded, so /adversarial-review is owed as the step script owes it.
		$tier = 0
		foreach ($round in $chain.Rounds) { if ($round.Tier -gt 0) { $tier = $round.Tier } }
		$stateParams = @{
			RepositoryRoot = $Root
			Chain = $chain
			Baseline = $baseline
			Head = $engineHead
			Tier = $tier
			Landing = $true
			FrozenPrivateProjects = if ($hasPrivateCandidates) {
				[object[]]@($script:PrivateProjects.get_Values() | ForEach-Object {
					[pscustomobject]@{ Name = $_.Name; Snapshot = $_.HeadSha; Baseline = $_.BaselineSha }
				})
			} else {
				[object[]]@()
			}
		}
		$at = Get-ReviewRoundState @stateParams
		if ($null -ne $at.Failure) {
			return [pscustomobject] @{ Code = 'inventory.round-evaluation-failed'; Message = "The review rounds could not be evaluated at the landing candidate: $($at.Failure)" }
		}
		if ($at.Plan.Done) {
			if ($null -ne $MappedDeferralPaths -and $MappedDeferralPaths.Count -gt 0) {
				return Test-MappedDeferralPlans $Root $PrimaryWorktree $effectiveEngineInSet $engineHead $effectiveInSetPrivate $MappedDeferralPaths
			}
			return $null
		}
		$owed = "a $($at.Plan.Phase) round owing $((@($at.Plan.Keys) + @($at.Plan.Carried)) -join ', ')"
		if ($chain.Rounds.Count -eq 0) {
			return [pscustomobject] @{ Code = 'inventory.review-round-missing'; Message = "No readable review round covers this change and $owed is owed; run the review rounds Get-ChangeWorkflowSteps.ps1 prints before landing." }
		}
		return [pscustomobject] @{ Code = 'inventory.review-round-unfinished'; Message = "At the landing candidate $owed is owed after review round $($chain.Last.Number); rerun Get-ChangeWorkflowSteps.ps1." }
	}
	finally { Restore-InventoryState $saved }
}

# Test-ReviewRoundCoverage -RepositoryRoot <engine worktree> [-EngineBase <commit> -EngineCandidate <commit>]
# [-PrivateProjectCandidate @('<Name>=<commit>', ...)] [-SavePlanPaths @('<path>', ...)]: nothing when no
# review is owed for the landing candidate, else an object with the refusal's Code and its Message.
function Test-ReviewRoundCoverage {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory)][string] $RepositoryRoot,
		[string] $EngineBase,
		[string] $EngineCandidate,
		[string[]] $PrivateProjectCandidate,
		[string[]] $SavePlanPaths,
		[string[]] $LandedPrivateProjectBase,
		[string[]] $MappedDeferralPlanPaths,
		[string] $PrimaryWorktree
	)

	$ErrorActionPreference = 'Stop'
	$canonicalRoot = Get-AgentCanonicalPath $RepositoryRoot
	$authorized = $null
	if ($null -ne $SavePlanPaths -and @($SavePlanPaths).Count -gt 0 -and -not (@($SavePlanPaths).Count -eq 1 -and [string]::IsNullOrWhiteSpace($SavePlanPaths[0]))) {
		$privateNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		foreach ($repo in @(Get-AgentPrivateProjectRepositories $canonicalRoot)) { [void] $privateNames.Add($repo.Name) }
		$saveError = $null
		$authorized = Get-SavePlanAuthorizedPaths $SavePlanPaths $privateNames ([ref] $saveError)
		if ($null -eq $authorized) { return [pscustomobject] @{ Code = 'inventory.save-plan-paths-invalid'; Message = $saveError } }
	}
	$mappedDeferralPaths = $null
	if ($PSBoundParameters.ContainsKey('MappedDeferralPlanPaths') -and $null -ne $MappedDeferralPlanPaths -and @($MappedDeferralPlanPaths).Count -gt 0) {
		$mappedError = $null
		$mappedDeferralPaths = Get-MappedDeferralPlanPaths $MappedDeferralPlanPaths ([ref] $mappedError)
		if ($null -eq $mappedDeferralPaths) { return [pscustomobject] @{ Code = 'inventory.mapped-deferral-plan-paths-invalid'; Message = $mappedError } }
	}
	$privateMap = [ordered]@{}
	foreach ($entry in @($PrivateProjectCandidate)) {
		if ([string]::IsNullOrWhiteSpace($entry)) { continue }
		$match = [regex]::Match($entry, '^([A-Za-z0-9._-]+)=(.+)$')
		if (-not $match.Success) {
			return [pscustomobject] @{ Code = 'inventory.private-project-candidate-invalid'; Message = "Invalid -PrivateProjectCandidate entry '$entry'; expected '<Name>=<commit>'." }
		}
		$projName = $match.Groups[1].Value
		if ($privateMap.Contains($projName)) {
			return [pscustomobject] @{ Code = 'inventory.private-project-candidate-invalid'; Message = "Duplicate -PrivateProjectCandidate entry for project '$projName'." }
		}
		$privateMap[$projName] = $match.Groups[2].Value
	}
	$landedBaseMap = @{}
	foreach ($entry in @($LandedPrivateProjectBase)) {
		if ([string]::IsNullOrWhiteSpace($entry)) { continue }
		$match = [regex]::Match($entry, '^([A-Za-z0-9._-]+)=([0-9a-fA-F]{40})$')
		if (-not $match.Success) {
			return [pscustomobject] @{ Code = 'inventory.landed-private-project-commit-invalid'; Message = "Invalid -LandedPrivateProjectBase entry '$entry'; expected '<Name>=<40-hex-sha>'." }
		}
		$projName = $match.Groups[1].Value
		if ($landedBaseMap.ContainsKey($projName)) {
			return [pscustomobject] @{ Code = 'inventory.landed-private-project-commit-invalid'; Message = "Duplicate -LandedPrivateProjectBase entry for project '$projName'." }
		}
		$landedBaseMap[$projName] = $match.Groups[2].Value.ToLowerInvariant()
	}
	$ownsReaders = Enter-InventoryBatchScope
	try { return Get-ReviewRoundCoverageFailure $canonicalRoot $EngineBase $EngineCandidate $privateMap $authorized $landedBaseMap $mappedDeferralPaths $PrimaryWorktree }
	finally { Exit-InventoryBatchScope $ownsReaders }
}

# The Baseline and Private-Project lines of a review-round snapshot commit, plus whether any commit message carries a
# Private-Project line. Non-snapshot commits never supply trailer snapshots or baselines.
function Get-InventoryRoundField([string] $Sha) {
	$message = (Invoke-InventoryGit @('show', '-s', '--format=%B', $Sha)).Stdout
	$hasPrivateProjectLine = [regex]::IsMatch($message, '(?m)^Private-Project:')
	$parsed = ConvertFrom-ReviewRoundMessage $message
	$isReviewRoundSnapshot = ($null -ne $parsed -and -not $parsed.IsClose)
	return [pscustomobject] @{
		Baseline = $(if ($isReviewRoundSnapshot) { $parsed.Baseline } else { $null })
		PrivateProjects = $(if ($isReviewRoundSnapshot) { $parsed.PrivateProjects } else { [ordered]@{} })
		HasPrivateProjectLine = $hasPrivateProjectLine
		IsReviewRoundSnapshot = $isReviewRoundSnapshot
	}
}

# One side's entries from DiffBase to the head, untracked entries included. On a -Since run (Since holds the round
# snapshot's own Baseline, or null, and the side's session baseline), an untracked path the since commit's tree holds
# is compared with that entry by git hash-object (equal drops both rows, different leaves one M entry), and only rows
# whose path or old path is a session path are kept; RoundPaths receives the since commit's own session paths that
# no sync moved.
function Get-InventorySideEntry([string] $DiffBase, [string] $HeadSha, [object[]] $Untracked, [object] $Since, [Collections.Generic.HashSet[string]] $RoundPaths) {
	$binaryPaths = Get-InventoryBinaryPath $DiffBase $HeadSha
	$untrackedByPath = [Collections.Generic.Dictionary[string, object]]::new([StringComparer]::Ordinal)
	if ($null -ne $Since) { foreach ($entry in $Untracked) { $untrackedByPath[$entry.Path] = $entry } }
	$reconciled = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	$reconcileRows = [Collections.Generic.List[hashtable]]::new()
	$entries = [Collections.Generic.List[object]]::new()
	foreach ($row in (Get-InventoryRawRow $DiffBase $HeadSha)) {
		if ($row.Status -ceq 'D' -and $untrackedByPath.ContainsKey($row.Path)) {
			[void] $reconciled.Add($row.Path)
			$reconcileRows.Add($row)
			continue
		}
		$entries.Add((Get-InventoryEntry $row $binaryPaths))
	}
	if ($reconcileRows.Count -gt 0) {
		# One start hashes every reconciled path through its own clean filters, one path per line: a Windows file name
		# holds no line feed.
		$pathList = (@($reconcileRows | ForEach-Object { $_.Path }) -join "`n") + "`n"
		$hashes = @((Invoke-InventoryGit @('hash-object', '--stdin-paths') $false $pathList).Stdout -split "`n")
		for ($i = 0; $i -lt $reconcileRows.Count; $i++) {
			$row = $reconcileRows[$i]
			if ($hashes[$i].Trim() -ceq $row.SourceOid) { continue }
			$current = $untrackedByPath[$row.Path]
			$entries.Add([pscustomobject] @{
				Status = 'M'
				Path = $row.Path
				OldPath = $null
				Baseline = Get-InventoryIdentity $row.SourceMode
				Current = $current.Current
				Class = $current.Class
				OldClass = Get-PathClass $row.Path $row.SourceMode $false
				Untracked = $true
			})
		}
	}
	foreach ($entry in $Untracked) { if (-not $reconciled.Contains($entry.Path)) { $entries.Add($entry) } }
	if ($null -eq $Since) { return , $entries }
	if ($null -ne $Since.Baseline) {
		foreach ($row in (Get-InventoryRawRow $Since.Baseline $DiffBase)) { foreach ($side in @($row.Path, $row.OldPath)) { if ($null -ne $side) { [void] $RoundPaths.Add($side) } } }
	}
	$sessionPaths = [Collections.Generic.HashSet[string]]::new($RoundPaths, [StringComparer]::Ordinal)
	$sessionRows = Get-InventoryRawRow $Since.SessionBaseline $HeadSha
	foreach ($row in $sessionRows) { foreach ($side in @($row.Path, $row.OldPath)) { if ($null -ne $side) { [void] $sessionPaths.Add($side) } } }
	foreach ($entry in $Untracked) { [void] $sessionPaths.Add($entry.Path) }
	$kept = [Collections.Generic.List[object]]::new()
	$keptPaths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	foreach ($entry in $entries) {
		if ($sessionPaths.Contains($entry.Path) -or ($null -ne $entry.OldPath -and $sessionPaths.Contains($entry.OldPath))) {
			$kept.Add($entry)
			foreach ($side in @($entry.Path, $entry.OldPath)) { if ($null -ne $side) { [void] $keptPaths.Add($side) } }
		}
	}
	if ($null -eq $Since.Baseline) { return , $kept }
	# A path whose session-baseline bytes differ from those at the since commit's own baseline (a sync took in a primary
	# change to it) leaves RoundPaths, as its change since that commit is not the session's alone. A session path outside
	# RoundPaths is new to review even when its bytes equal the since commit's, so it keeps its session row, or, untracked,
	# its untracked entry.
	foreach ($row in (Get-InventoryRawRow $Since.Baseline $Since.SessionBaseline)) { foreach ($side in @($row.Path, $row.OldPath)) { if ($null -ne $side) { [void] $RoundPaths.Remove($side) } } }
	$sessionBinaryPaths = $null
	foreach ($row in $sessionRows) {
		$new = @(@($row.Path, $row.OldPath) | Where-Object { $null -ne $_ -and -not $RoundPaths.Contains($_) -and -not $keptPaths.Contains($_) })
		if ($new.Count -eq 0) { continue }
		if ($null -eq $sessionBinaryPaths) { $sessionBinaryPaths = Get-InventoryBinaryPath $Since.SessionBaseline $HeadSha }
		$kept.Add((Get-InventoryEntry $row $sessionBinaryPaths))
		foreach ($side in @($row.Path, $row.OldPath)) { if ($null -ne $side) { [void] $keptPaths.Add($side) } }
	}
	foreach ($entry in $Untracked) { if (-not $RoundPaths.Contains($entry.Path) -and -not $keptPaths.Contains($entry.Path)) { $kept.Add($entry) } }
	return , $kept
}

# True when a modified C++ or GLSL path's change is proven to touch comment text alone: neither side has a line
# splice or unterminated block comment, and both normalize to the same sequence of non-trivia tokens and trivia
# boundary markers (horizontal vs newline-containing, with comments treated as horizontal whitespace).
function Test-InventoryCommentOnlyChange([string] $Path) {
	$before = Get-InventorySideText $false $Path
	$after = Get-InventorySideText $true $Path
	if ($null -eq $before -or $null -eq $after) { return $false }
	# The compiler splices a backslash, trailing whitespace, and the line break after it before it finds tokens, so a
	# splice anywhere on either side can move a token boundary away from where this tokenizer puts it.
	$splice = '\\[ \t\v\f]*\r?\n'
	if ($before -cmatch $splice -or $after -cmatch $splice) { return $false }
	$pattern = Get-AgentCppTokenPattern
	function ConvertTo-NormalizedTokens([string] $Text) {
		$tokens = [Collections.Generic.List[string]]::new()
		$hasTrivia = $false
		$hasNewline = $false
		foreach ($match in [regex]::Matches($Text, $pattern)) {
			if ($match.Groups['comment'].Success) {
				$value = $match.Value
				if ($value.StartsWith('/*', [StringComparison]::Ordinal) -and ($value.Length -lt 4 -or -not $value.EndsWith('*/', [StringComparison]::Ordinal))) {
					return $null
				}
				if ($tokens.Count -gt 0) { $hasTrivia = $true }
				continue
			}
			if ($match.Groups['space'].Success) {
				if ($tokens.Count -gt 0) {
					$hasTrivia = $true
					if ($match.Value.IndexOf("`n") -ge 0) { $hasNewline = $true }
				}
				continue
			}
			if ($hasTrivia) {
				$boundary = if ($hasNewline) { "`n" } else { ' ' }
				$tokens.Add($boundary)
				$hasTrivia = $false
				$hasNewline = $false
			}
			$tokens.Add($match.Value)
		}
		return , $tokens
	}
	$beforeTokens = ConvertTo-NormalizedTokens $before
	if ($null -eq $beforeTokens) { return $false }
	$afterTokens = ConvertTo-NormalizedTokens $after
	if ($null -eq $afterTokens) { return $false }
	if ($beforeTokens.Count -ne $afterTokens.Count) { return $false }
	for ($i = 0; $i -lt $beforeTokens.Count; $i++) {
		if ($beforeTokens[$i] -cne $afterTokens[$i]) { return $false }
	}
	return $true
}

function Test-ManifestRootPath([string] $Path) {
	$slash = $Path.IndexOf('/')
	if ($slash -le 0) { return $false }
	return $script:ManifestRoots -ccontains $Path.Substring(0, $slash)
}

function Get-ManifestTreeEntries([string] $CommitSha) {
	# `-z` keeps the path unquoted and record-delimited; split only the fixed header/tab boundary
	# so tabs and other path characters are never treated as delimiters.
	$run = Invoke-InventoryGit @('ls-tree', '-r', '-z', '--full-tree', $CommitSha, '--')
	$entries = [Collections.Generic.List[object]]::new()
	foreach ($record in (($run.Stdout -split "`0") | Where-Object { -not [string]::IsNullOrEmpty($_) })) {
		$separator = $record.IndexOf("`t")
		if ($separator -le 0) { throw 'git ls-tree returned a malformed record without a header separator.' }
		$header = $record.Substring(0, $separator)
		$path = $record.Substring($separator + 1)
		$fields = $header -split ' ', 3
		if ($fields.Count -ne 3) { throw 'git ls-tree returned a malformed record header.' }
		$mode = $fields[0]
		if ($fields[1] -cne 'blob' -or $script:ManifestModes -cnotcontains $mode) { continue }
		if (-not (Test-ManifestRootPath $path)) { continue }
		$class = Get-PathClass $path $mode $false
		if ($script:CppClasses -cnotcontains $class) { continue }
		$entries.Add([pscustomobject][ordered]@{
			path = $path
			class = $class
			mode = $mode
			sha256 = Get-InventoryBlobSha256 $fields[2]
		})
	}
	$entries.Sort([Comparison[object]] {
		param($left, $right)
		return [string]::CompareOrdinal($left.path, $right.path)
	})
	return , $entries.ToArray()
}

function Get-SessionManifest([string] $CommitSha, [string] $TreeSha, [object[]] $Entries) {
	return [pscustomobject][ordered]@{
		schemaVersion = 'broken-engine-cpp-manifest/v1'
		commitSha = $CommitSha
		treeSha = $TreeSha
		classifierSha256 = Get-InventoryModuleSha256
		entries = [object[]] $Entries
	}
}

function Get-SessionChangeInventory {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory)][string] $RepositoryRoot,
		[Parameter(Mandatory)][string] $Baseline,
		[string] $Head,
		[switch] $IncludeUntracked,
		[string[]] $UntrackedPath,
		[string[]] $PathPrefix,
		[switch] $Regions,
		[switch] $CoherenceOnly,
		[switch] $SinceLastRound,
		[switch] $Landing,
		[switch] $EmitManifest,
		[string[]] $SavePlanPaths,
		[string[]] $MappedDeferralPlanPaths,
		[string[]] $LandedPrivateProjectCommit,
		# Module-only: entries, counts, and triggers describe the diff from this commit (a review-round snapshot) to
		# the head, kept to session paths, with the comment-text-only rule (Get-ChangeWorkflowSteps.ps1 header).
		[string] $Since,
		[object[]] $FrozenPrivateProjects,
		[ref] $Envelope
	)

	$ErrorActionPreference = 'Stop'
	$script:Root = $null
	$script:BaselineSha = ''
	$script:HeadSha = ''
	$script:HeadPaths = $null
	# Ordered map of Name -> { Name, Prefix, Root, BaselineSha, HeadSha, HeadPaths }; Enter-PrivateProjectSide swaps one in.
	$script:PrivateProjects = [ordered]@{}
	$script:ActivePrivateProject = $null
	$script:EngineSide = $null

	$result = [pscustomobject][ordered]@{
		schemaVersion = 'broken-engine-session-change-inventory/v7'
		status = 'error'
		code = 'internal.error'
		message = 'Session change inventory did not run.'
		baselineSha = $null
		headSha = $null
		privateProjects = [ordered]@{}
		entries = @()
		counts = $null
		triggers = $null
		regions = $null
		landing = $null
		truncated = $false
		truncation = $null
	}
	if ($null -ne $Envelope) { $Envelope.Value = $result }

	$ownsReaders = Enter-InventoryBatchScope
	try {
		$manifestConflict = $EmitManifest -and ($Regions -or $Landing -or $PSBoundParameters.ContainsKey('Head') -or $IncludeUntracked -or $PSBoundParameters.ContainsKey('UntrackedPath'))
		# Those two modes never read the filtered entries or regions, so they would silently ignore the filter.
		$prefixConflict = $PSBoundParameters.ContainsKey('PathPrefix') -and ($Landing -or $EmitManifest)
		$coherenceConflict = $CoherenceOnly -and ($Landing -or $EmitManifest)
		$savePlanConflict = $PSBoundParameters.ContainsKey('SavePlanPaths') -and -not $Landing
		$mappedDeferralConflict = $PSBoundParameters.ContainsKey('MappedDeferralPlanPaths') -and -not $Landing
		$landedPrivate = $PSBoundParameters.ContainsKey('LandedPrivateProjectCommit') -and @($LandedPrivateProjectCommit | Where-Object { -not [string]::IsNullOrWhiteSpace($_) }).Count -gt 0
		$landedPrivateConflict = $landedPrivate -and -not $Landing
		$sinceConflict = $PSBoundParameters.ContainsKey('Since') -and ($Regions -or $Landing -or $EmitManifest)
		$sinceLastRoundConflict = $SinceLastRound -and ($Landing -or $EmitManifest -or $PSBoundParameters.ContainsKey('Since'))
		if (($Regions -and $Landing) -or $manifestConflict -or $prefixConflict -or $coherenceConflict -or $savePlanConflict -or $mappedDeferralConflict -or $landedPrivateConflict -or $sinceConflict -or $sinceLastRoundConflict) {
			$message = if ($manifestConflict) { 'The -EmitManifest mode is exclusive with -Regions, -Landing, -Head, -IncludeUntracked, and -UntrackedPath.' } elseif ($prefixConflict) { 'The -PathPrefix filter is exclusive with -Landing and -EmitManifest.' } elseif ($coherenceConflict) { 'The -CoherenceOnly filter is exclusive with -Landing and -EmitManifest.' } elseif ($savePlanConflict) { 'The -SavePlanPaths option is valid only with -Landing.' } elseif ($mappedDeferralConflict) { 'The -MappedDeferralPlanPaths option is valid only with -Landing.' } elseif ($landedPrivateConflict) { 'The -LandedPrivateProjectCommit option is valid only with -Landing.' } elseif ($sinceConflict) { 'The -Since option is exclusive with -Regions, -Landing, and -EmitManifest.' } elseif ($sinceLastRoundConflict) { 'The -SinceLastRound filter is exclusive with -Landing, -EmitManifest, and -Since.' } else { 'Supply at most one of -Regions and -Landing.' }
			return Set-InventoryOutcome $result 'blocked' 'inventory.mode-conflict' $message
		}
		$script:Root = Get-AgentCanonicalPath $RepositoryRoot
		if (-not (Test-Path -LiteralPath $script:Root -PathType Container)) {
			return Set-InventoryOutcome $result 'blocked' 'inventory.repository-root-invalid' "-RepositoryRoot must be an existing directory: '$RepositoryRoot'."
		}
		$topLevel = Invoke-InventoryGit @('rev-parse', '--show-toplevel') $true
		if ($topLevel.ExitCode -ne 0) {
			return Set-InventoryOutcome $result 'blocked' 'inventory.repository-root-invalid' "-RepositoryRoot is not inside a Git repository: '$RepositoryRoot'."
		}
		# Every diff below is relative to the repository root, so a subdirectory root would silently
		# report an inventory that omits everything outside it.
		$topLevelPath = Get-AgentCanonicalPath ($topLevel.Stdout.Trim())
		if (-not [string]::Equals($topLevelPath, $script:Root, [StringComparison]::OrdinalIgnoreCase)) {
			return Set-InventoryOutcome $result 'blocked' 'inventory.root-not-toplevel' "-RepositoryRoot must be the repository toplevel '$topLevelPath', not '$RepositoryRoot'."
		}
		if ($Landing -and [string]::IsNullOrWhiteSpace($Head)) {
			return Set-InventoryOutcome $result 'blocked' 'inventory.landing-requires-head' '-Landing compares the reviewed diff and requires a commit-valued -Head.'
		}
		$savePlanAuthorizedPaths = $null
		if ($PSBoundParameters.ContainsKey('SavePlanPaths')) {
			$privateNames = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
			foreach ($repo in @(Get-AgentPrivateProjectRepositories $script:Root)) { [void] $privateNames.Add($repo.Name) }
			$savePlanError = $null
			$savePlanAuthorizedPaths = Get-SavePlanAuthorizedPaths $SavePlanPaths $privateNames ([ref] $savePlanError)
			if ($null -eq $savePlanAuthorizedPaths) {
				return Set-InventoryOutcome $result 'blocked' 'inventory.save-plan-paths-invalid' $savePlanError
			}
		}
		$mappedDeferralPaths = $null
		if ($PSBoundParameters.ContainsKey('MappedDeferralPlanPaths')) {
			$mappedDeferralError = $null
			$mappedDeferralPaths = Get-MappedDeferralPlanPaths $MappedDeferralPlanPaths ([ref] $mappedDeferralError)
			if ($null -eq $mappedDeferralPaths) {
				return Set-InventoryOutcome $result 'blocked' 'inventory.mapped-deferral-plan-paths-invalid' $mappedDeferralError
			}
		}
		if ($Baseline -cnotmatch '^[0-9a-fA-F]{40}$') {
			return Set-InventoryOutcome $result 'blocked' 'inventory.baseline-unresolved' "-Baseline must be a full 40-character Git SHA: '$Baseline'."
		}
		$baselineRun = Invoke-InventoryGit @('rev-parse', '--verify', '--quiet', "$Baseline^{commit}") $true
		if ($baselineRun.ExitCode -ne 0) {
			return Set-InventoryOutcome $result 'blocked' 'inventory.baseline-unresolved' "The baseline does not resolve to a commit in this repository: '$Baseline'."
		}
		$baselineSha = $baselineRun.Stdout.Trim()
		$script:BaselineSha = $baselineSha
		$result.baselineSha = $baselineSha
		$headSha = ''
		if (-not [string]::IsNullOrWhiteSpace($Head)) {
			$headRun = Invoke-InventoryGit @('rev-parse', '--verify', '--quiet', "$Head^{commit}") $true
			if ($headRun.ExitCode -ne 0) {
				return Set-InventoryOutcome $result 'blocked' 'inventory.head-unresolved' "The head revision does not resolve to a commit in this repository: '$Head'."
			}
			$headSha = $headRun.Stdout.Trim()
			$script:HeadSha = $headSha
			$result.headSha = $headSha
		}
		$sinceSha = ''
		$sinceFields = $null
		if ($PSBoundParameters.ContainsKey('Since')) {
			$sinceRun = Invoke-InventoryGit @('rev-parse', '--verify', '--quiet', "$Since^{commit}") $true
			if ($sinceRun.ExitCode -ne 0) {
				return Set-InventoryOutcome $result 'blocked' 'inventory.since-unresolved' "The -Since revision does not resolve to a commit in this repository: '$Since'."
			}
			$sinceSha = $sinceRun.Stdout.Trim()
			$sinceFields = Get-InventoryRoundField $sinceSha
		}
		if ($EmitManifest) {
			$treeRun = Invoke-InventoryGit @('rev-parse', '--verify', "$baselineSha^{tree}")
			$treeSha = $treeRun.Stdout.Trim()
			if ($treeSha -notmatch '^[0-9a-fA-F]{40}$') { throw "The baseline tree did not resolve to a full Git SHA: '$treeSha'." }
			$manifestEntries = Get-ManifestTreeEntries $baselineSha
			return Get-SessionManifest $baselineSha $treeSha ([object[]] $manifestEntries)
		}

		$sincePaths = $null
		if ($SinceLastRound) {
			$roundState = Get-ReviewRoundState -RepositoryRoot $script:Root -ChainOnly
			$lastClosed = $null
			foreach ($round in $roundState.Rounds) {
				if ($null -ne $round.Close) { $lastClosed = $round }
			}
			if ($null -ne $lastClosed) {
				$sinceParams = @{
					RepositoryRoot = $script:Root
					Baseline = $baselineSha
					Since = $lastClosed.Snapshot
				}
				if (-not [string]::IsNullOrEmpty($headSha)) { $sinceParams.Head = $headSha }
				if ($IncludeUntracked) { $sinceParams.IncludeUntracked = $true }
				if ($PSBoundParameters.ContainsKey('UntrackedPath')) { $sinceParams.UntrackedPath = $UntrackedPath }
				$saved = Save-InventoryState
				try { $sinceDoc = Get-SessionChangeInventory @sinceParams }
				finally { Restore-InventoryState $saved }
				if ($sinceDoc.status -cne 'pass') {
					return Set-InventoryOutcome $result $sinceDoc.status $sinceDoc.code $sinceDoc.message
				}
				$sincePaths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
				foreach ($entry in $sinceDoc.entries) {
					[void] $sincePaths.Add($entry.path)
					if (-not [string]::IsNullOrEmpty($entry.oldPath)) { [void] $sincePaths.Add($entry.oldPath) }
				}
			}
		}

		$prefixes = ConvertTo-NormalizedPathFilter $PathPrefix $true
		$hasUntrackedFilter = $PSBoundParameters.ContainsKey('UntrackedPath')
		$untrackedFilter = [Collections.Generic.List[string]]::new()
		if ($hasUntrackedFilter) { $untrackedFilter = ConvertTo-NormalizedPathFilter $UntrackedPath $false }

		$workingTreeHead = [string]::IsNullOrEmpty($headSha)
		# On a -Since run the since diff, and routing's baseline-side text for every path, a sync's moved paths included,
		# start at the since commit, so a whole-file guard that primary flipped under the session's kept guard raises no
		# guard trigger that round. Accepted for a .h or .cpp path: static checks' vcxproj-affinity runs over the full
		# session diff and must pass before landing.
		$diffBase = if ($sinceSha) { $sinceSha } else { $baselineSha }
		$script:BaselineSha = $diffBase
		$unlistedUntracked = 0
		$untrackedEntries = @()
		if ($workingTreeHead) {
			# Untracked paths exist only against the working tree; a commit-valued head has none.
			$unlistedReference = 0
			$untrackedEntries = @(Get-InventoryUntrackedEntry $IncludeUntracked.IsPresent $hasUntrackedFilter $untrackedFilter '' ([ref] $unlistedReference))
			$unlistedUntracked = $unlistedReference
		}
		$sinceSide = if ($sinceSha) { [pscustomobject] @{ Baseline = $sinceFields.Baseline; SessionBaseline = $baselineSha } } else { $null }
		# The since commit's own session paths, both repositories, where the comment-text-only rule may apply.
		$roundPaths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		$entries = Get-InventorySideEntry $diffBase $headSha ([object[]] $untrackedEntries) $sinceSide $roundPaths
		$headFields = if ($workingTreeHead) { $null } else { Get-InventoryRoundField $headSha }
		$landedPrivateMap = @{}
		if ($landedPrivate) {
			foreach ($spec in @($LandedPrivateProjectCommit)) {
				if ([string]::IsNullOrWhiteSpace($spec)) { continue }
				$m = [regex]::Match($spec, '^([A-Za-z0-9._-]+)=([0-9a-fA-F]{40})$')
				if (-not $m.Success) {
					return Set-InventoryOutcome $result 'blocked' 'inventory.landed-private-project-commit-invalid' "Invalid -LandedPrivateProjectCommit entry '$spec'; expected '<Name>=<40-hex-sha>'."
				}
				$pName = $m.Groups[1].Value
				if ($landedPrivateMap.ContainsKey($pName)) {
					return Set-InventoryOutcome $result 'blocked' 'inventory.landed-private-project-commit-invalid' "Duplicate -LandedPrivateProjectCommit entry for project '$pName'."
				}
				$landedPrivateMap[$pName] = $m.Groups[2].Value.ToLowerInvariant()
			}
		}
		$privateRegions = [Collections.Generic.List[object]]::new()
		$livePrivateRepos = @(Get-AgentPrivateProjectRepositories $script:Root)
		$livePrivateByName = @{}
		foreach ($repo in $livePrivateRepos) { $livePrivateByName[$repo.Name] = $repo }
		foreach ($pName in $landedPrivateMap.get_Keys()) {
			if (-not $livePrivateByName.ContainsKey($pName)) {
				return Set-InventoryOutcome $result 'blocked' 'inventory.landed-private-project-commit-invalid' "No private project clone '$pName' exists in '$($script:Root)' for -LandedPrivateProjectCommit."
			}
		}
		# Freeze private-project membership on review-round snapshot heads or when explicit captured membership is
		# supplied (provisional round planning): read ONLY the listed private projects (never falling back to live
		# HEAD for a clone added after the freeze). Ordinary heads and working-tree inventories read all live clones.
		$useFrozenPrivate = $PSBoundParameters.ContainsKey('FrozenPrivateProjects')
		$frozenPrivateMap = [ordered]@{}
		if ($useFrozenPrivate) {
			foreach ($fp in @($FrozenPrivateProjects)) {
				if ($null -eq $fp) { continue }
				$snapSha = if ($fp.PSObject.Properties.Name -ccontains 'Snapshot' -and $fp.Snapshot) { [string]$fp.Snapshot } else { [string]$fp.Commit }
				$frozenPrivateMap[[string]$fp.Name] = [pscustomobject] @{ Name = [string]$fp.Name; Snapshot = $snapSha; Baseline = [string]$fp.Baseline }
			}
		}
		$projectsToInventory = [Collections.Generic.List[object]]::new()
		if ($useFrozenPrivate) {
			$frozenNames = [string[]]@($frozenPrivateMap.get_Keys())
			[Array]::Sort($frozenNames, [StringComparer]::Ordinal)
			foreach ($pName in $frozenNames) {
				if (-not $livePrivateByName.ContainsKey($pName)) {
					return Set-InventoryOutcome $result 'blocked' 'inventory.head-unresolved' "The private project '$pName' listed in captured snapshot membership is not present in '$($script:Root)'."
				}
				$projectsToInventory.Add($livePrivateByName[$pName])
			}
		}
		elseif (-not $workingTreeHead -and $headFields.IsReviewRoundSnapshot) {
			$frozenNames = [string[]]@($headFields.PrivateProjects.get_Keys())
			[Array]::Sort($frozenNames, [StringComparer]::Ordinal)
			foreach ($pName in $frozenNames) {
				if (-not $livePrivateByName.ContainsKey($pName)) {
					return Set-InventoryOutcome $result 'blocked' 'inventory.head-unresolved' "The private project '$pName' listed in review-round snapshot $headSha is not present in '$($script:Root)'."
				}
				$projectsToInventory.Add($livePrivateByName[$pName])
			}
		}
		else {
			foreach ($repo in $livePrivateRepos) { $projectsToInventory.Add($repo) }
		}
		$landedPrivateBases = @{}
		foreach ($repo in $projectsToInventory) {
			$pName = $repo.Name
			$headTrailer = if ($useFrozenPrivate) { $frozenPrivateMap[$pName] } elseif ($null -ne $headFields -and $headFields.IsReviewRoundSnapshot -and $headFields.PrivateProjects.Contains($pName)) { $headFields.PrivateProjects[$pName] } else { $null }
			$sinceTrailer = if ($sinceSha -and $sinceFields.IsReviewRoundSnapshot -and $sinceFields.PrivateProjects.Contains($pName)) { $sinceFields.PrivateProjects[$pName] } else { $null }
			$isLandedProject = $landedPrivateMap.ContainsKey($pName)
			$projectState = @{ Name = $pName; Prefix = $repo.Prefix; Root = $repo.Root; BaselineSha = ''; HeadSha = ''; HeadPaths = $null }
			$script:PrivateProjects[$pName] = $projectState
			Enter-PrivateProjectSide $projectState
			try {
				if ($workingTreeHead -or $null -eq $headTrailer) {
					$unbornCheck = Invoke-InventoryGit @('rev-parse', '--verify', '--quiet', 'HEAD^{commit}') $true
					if ($unbornCheck.ExitCode -ne 0) {
						return Set-InventoryOutcome $result 'blocked' 'inventory.unborn-head' "The private project repository '$pName' has no initial commit (unborn HEAD): '$($repo.Root)'."
					}
				}
				if (-not $isLandedProject) {
					$projectSessionBaseline = if ($null -ne $headTrailer) { $headTrailer.Baseline } else { (Invoke-InventoryGit @('merge-base', 'HEAD', '@{upstream}')).Stdout.Trim() }
				}
				if (-not $workingTreeHead) {
					$projectHead = if ($null -ne $headTrailer) { "$($headTrailer.Snapshot)^{commit}" } else { 'HEAD^{commit}' }
					$projectHeadRun = Invoke-InventoryGit @('rev-parse', '--verify', '--quiet', $projectHead) $true
					if ($projectHeadRun.ExitCode -ne 0) {
						return Set-InventoryOutcome $result 'blocked' 'inventory.head-unresolved' "The private project '$pName' head does not resolve to a commit in its clone: '$projectHead'."
					}
					$script:HeadSha = $projectHeadRun.Stdout.Trim()
				}
				if ($isLandedProject) {
					$expectedLanded = $landedPrivateMap[$pName]
					if ($expectedLanded -cne $script:HeadSha) {
						return Set-InventoryOutcome $result 'blocked' 'inventory.landed-private-project-commit-invalid' "The landed private project commit '$expectedLanded' for '$pName' is not its clone head $($script:HeadSha)."
					}
					$projectSessionBaseline = (Invoke-InventoryGit @('rev-parse', '--verify', "$($script:HeadSha)^1")).Stdout.Trim()
				}
				$script:BaselineSha = if ($sinceSha -and $null -ne $sinceTrailer) { $sinceTrailer.Snapshot } else { $projectSessionBaseline }
				$projectState.BaselineSha = $script:BaselineSha
				$projectState.HeadSha = $script:HeadSha
				if ($isLandedProject) { $landedPrivateBases[$pName] = $script:BaselineSha }
				$projectUntracked = @()
				if ($workingTreeHead) {
					$unlistedReference = 0
					$projectUntracked = @(Get-InventoryUntrackedEntry $IncludeUntracked.IsPresent $hasUntrackedFilter $untrackedFilter $repo.Prefix ([ref] $unlistedReference))
					$unlistedUntracked += $unlistedReference
				}
				if ($Regions) {
					foreach ($region in (Get-RegionTable $script:BaselineSha $script:HeadSha ([object[]] $projectUntracked))) {
						$region.path = $repo.Prefix + $region.path
						$privateRegions.Add($region)
					}
				}
				$projectSince = if ($sinceSha) { [pscustomobject] @{ Baseline = $(if ($null -ne $sinceTrailer) { $sinceTrailer.Baseline } else { $null }); SessionBaseline = $projectSessionBaseline } } else { $null }
				$projectRoundPaths = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
				foreach ($entry in (Get-InventorySideEntry $script:BaselineSha $script:HeadSha ([object[]] $projectUntracked) $projectSince $projectRoundPaths)) {
					$entries.Add((Add-PrivateProjectPrefix $entry $repo.Prefix))
				}
				foreach ($path in $projectRoundPaths) { [void] $roundPaths.Add($repo.Prefix + $path) }
			}
			finally { Exit-PrivateProjectSide }
			$result.privateProjects[$pName] = [pscustomobject][ordered]@{
				baselineSha = $projectSessionBaseline
				headSha = if ($workingTreeHead) { $null } else { $projectState.HeadSha }
			}
		}
		$sorted = [Collections.Generic.List[object]]::new($entries)
		$sorted.Sort([Comparison[object]] {
			param($left, $right)
			return [string]::CompareOrdinal($left.Path, $right.Path)
		})

		# Counts and triggers always describe the complete inventory, never the scoped emission.
		$result.counts = Get-InventoryCount ([object[]] $sorted.ToArray()) $unlistedUntracked
		$triggers = Get-RoutingTrigger ([object[]] $sorted.ToArray())
		if ($sinceSha) {
			# A modification of one of the since commit's own session paths proven to touch comment text alone
			# fires none of the code-only triggers; every other entry keeps every trigger.
			$codeEntries = [Collections.Generic.List[object]]::new()
			foreach ($entry in $sorted) {
				if ($entry.Status -ceq 'M' -and $script:SourceMembershipClasses -ccontains $entry.Class -and $roundPaths.Contains($entry.Path) -and (Test-InventoryCommentOnlyChange $entry.Path)) { continue }
				$codeEntries.Add($entry)
			}
			if ($codeEntries.Count -ne $sorted.Count) {
				$codeTriggers = Get-RoutingTrigger ([object[]] $codeEntries.ToArray())
				foreach ($name in $script:CodeOnlyTriggers) { $triggers.$name = $codeTriggers.$name }
			}
		}
		$result.triggers = $triggers
		$scoped = $sorted
		if ($prefixes.Count -gt 0) {
			$scoped = [Collections.Generic.List[object]]::new()
			foreach ($entry in $sorted) { if (Test-InventoryPathInScope $entry.Path $prefixes) { $scoped.Add($entry) } }
		}
		if ($null -ne $sincePaths) {
			$sinceScoped = [Collections.Generic.List[object]]::new()
			foreach ($entry in $scoped) { if ($sincePaths.Contains($entry.Path)) { $sinceScoped.Add($entry) } }
			$scoped = $sinceScoped
		}
		if ($CoherenceOnly) {
			$coherenceScoped = [Collections.Generic.List[object]]::new()
			foreach ($entry in $scoped) { if (Test-CoherenceReviewEntry $entry) { $coherenceScoped.Add($entry) } }
			$scoped = $coherenceScoped
		}
		$emittedEntries = [Collections.Generic.List[object]]::new()
		foreach ($entry in $scoped) {
			# A Change Workflow round reviews every side of an entry but a Plan side: a Plan is reviewed when claimed.
			$roundReviewPaths = [Collections.Generic.List[string]]::new()
			if ($entry.Class -cne 'plan') { $roundReviewPaths.Add($entry.Path) }
			$baselinePath = if ($null -ne $entry.OldPath) { $entry.OldPath } else { $entry.Path }
			if ($null -ne $entry.OldClass -and $entry.OldClass -cne 'plan' -and -not $roundReviewPaths.Contains($baselinePath)) { $roundReviewPaths.Add($baselinePath) }
			$emittedEntries.Add([pscustomobject][ordered]@{
				status = $entry.Status
				path = $entry.Path
				oldPath = $entry.OldPath
				baseline = $entry.Baseline
				current = $entry.Current
				class = $entry.Class
				roundReviewPaths = [string[]] $roundReviewPaths.ToArray()
			})
		}
		$regionList = [Collections.Generic.List[object]]::new()
		if ($Regions) {
			$regionList = Get-RegionTable $baselineSha $headSha ([object[]] $untrackedEntries)
			$regionList.AddRange($privateRegions)
		}
		if ($prefixes.Count -gt 0) {
			$allRegions = $regionList
			$regionList = [Collections.Generic.List[object]]::new()
			foreach ($region in $allRegions) { if (Test-InventoryPathInScope $region.path $prefixes) { $regionList.Add($region) } }
		}
		if ($CoherenceOnly -or $null -ne $sincePaths) {
			$keptPaths = [Collections.Generic.HashSet[string]]::new([string[]] @(), [StringComparer]::Ordinal)
			foreach ($entry in $scoped) { [void] $keptPaths.Add($entry.Path) }
			$allRegions = $regionList
			$regionList = [Collections.Generic.List[object]]::new()
			foreach ($region in $allRegions) { if ($keptPaths.Contains($region.path)) { $regionList.Add($region) } }
		}
		$landingTruncation = $null
		$landingRefusal = $null
		if ($Landing) {
			$landingReference = $null
			$result.landing = Get-LandingState $baselineSha $headSha ([ref] $landingReference) ([ref] $landingRefusal) $savePlanAuthorizedPaths $landedPrivateBases $mappedDeferralPaths
			$landingTruncation = $landingReference
		}

		$result.entries = [object[]] $emittedEntries.ToArray()
		if ($Regions) { $result.regions = [object[]] $regionList.ToArray() }
		$result.truncated = $false
		$result.truncation = [pscustomobject][ordered]@{
			entries = [pscustomobject][ordered]@{ full = $scoped.Count; emitted = $emittedEntries.Count }
			regions = [pscustomobject][ordered]@{ full = $regionList.Count; emitted = $regionList.Count }
			landing = $landingTruncation
			outputBytes = 0
		}
		if ($null -ne $landingRefusal) { return Set-InventoryOutcome $result 'blocked' $landingRefusal.Code $landingRefusal.Message }
		return Set-InventoryOutcome $result 'pass' 'ok' "Inventoried $($sorted.Count) change(s) against baseline $baselineSha."
	}
	catch {
		return Set-InventoryOutcome $result 'error' 'internal.error' $_.Exception.Message
	}
	finally { Exit-InventoryBatchScope $ownsReaders }
}

function Test-SyncDataInputPath([string] $Path, [string[]] $GameProjects) {
	if ($null -eq $GameProjects -or $GameProjects.Count -eq 0) { return Test-AgentDataInputPath $Path '' }
	foreach ($project in $GameProjects) {
		if (Test-AgentDataInputPath $Path $project) { return $true }
	}
	return $false
}

function Get-SyncSideDomain([string] $Path, [string] $Class, [string] $Mode, [string[]] $GameProjects) {
	if ($Mode -ceq '160000') { return 'FailClosed' }
	if ($Class -ceq 'plan' -or $script:LandingHistoryPaths -ccontains $Path) { return 'Excluded' }
	if ($Class -cin @('cpp', 'dual-language-header', 'glsl', 'vcxproj') -or (Test-SyncDataInputPath $Path $GameProjects)) { return 'Code' }
	if ($Path.StartsWith('Documents/', [StringComparison]::Ordinal)) {
		$inPlanningRoot = $false
		foreach ($planningRoot in $script:SavePlanRoots) {
			if ($Path.StartsWith($planningRoot, [StringComparison]::Ordinal)) { $inPlanningRoot = $true; break }
		}
		if (-not $inPlanningRoot) { return 'FailClosed' }
	}
	if ($Class -cin @('skill', 'script', 'doc')) { return 'Workflow' }
	return 'FailClosed'
}

function Get-SyncEntryDomain([object] $Entry, [string[]] $GameProjects) {
	if (Test-ReviewExemptEntry $Entry) {
		return [pscustomobject]@{ Excluded = $true; HasCode = $false; HasWorkflow = $false; FailClosed = $false; HasEngineCode = $false }
	}
	$sides = [Collections.Generic.List[object]]::new()
	$currentMode = if ($null -ne $Entry.Current) { $Entry.Current.mode } elseif ($null -ne $Entry.Baseline) { $Entry.Baseline.mode } else { '100644' }
	$sides.Add([pscustomobject]@{ Path = $Entry.Path; Domain = (Get-SyncSideDomain $Entry.Path $Entry.Class $currentMode $GameProjects) })
	$hasOldPath = -not [string]::IsNullOrEmpty($Entry.OldPath)
	$baselineIsGitlink = $null -ne $Entry.Baseline -and $Entry.Baseline.mode -ceq '160000'
	if ($hasOldPath -or $baselineIsGitlink) {
		$baselinePath = if ($hasOldPath) { $Entry.OldPath } else { $Entry.Path }
		$baselineMode = if ($null -ne $Entry.Baseline) { $Entry.Baseline.mode } else { '100644' }
		$oldClass = ''
		if (-not $baselineIsGitlink) {
			if ($null -ne $Entry.PSObject.Properties['OldClass']) {
				$oldClass = if ($null -ne $Entry.OldClass) { [string] $Entry.OldClass } else { '' }
			}
			elseif ($Entry.roundReviewPaths -cnotcontains $Entry.OldPath) {
				$oldClass = 'plan'
			}
			else {
				$oldClass = Get-PathClass $Entry.OldPath $baselineMode $true $false
			}
		}
		$sides.Add([pscustomobject]@{ Path = $baselinePath; Domain = (Get-SyncSideDomain $baselinePath $oldClass $baselineMode $GameProjects) })
	}
	$hasCode = $false
	$hasWorkflow = $false
	$failClosed = $false
	$hasEngineCode = $false
	$nonExcluded = $false
	foreach ($side in $sides) {
		if ($side.Domain -ceq 'Excluded') { continue }
		$nonExcluded = $true
		if ($side.Domain -ceq 'Code') { $hasCode = $true }
		elseif ($side.Domain -ceq 'Workflow') { $hasWorkflow = $true }
		else { $failClosed = $true }
		if ($side.Domain -cin @('Code', 'FailClosed') -and (
				$side.Path.StartsWith('Common/', [StringComparison]::Ordinal) -or
				$side.Path.StartsWith('DataPacker/', [StringComparison]::Ordinal) -or
				$side.Path.StartsWith('Engine/', [StringComparison]::Ordinal))) {
			$hasEngineCode = $true
		}
	}
	return [pscustomobject]@{ Excluded = (-not $nonExcluded); HasCode = $hasCode; HasWorkflow = $hasWorkflow; FailClosed = $failClosed; HasEngineCode = $hasEngineCode }
}

# Read-only evaluator returning null off a session branch (including detached HEAD); otherwise
# { Baseline, Reasons, Failure } stating whether sync-relevant primary or private-project movement
# requires syncing the session branch before a review round.
function Get-SessionSyncRequirement {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory)][string] $RepositoryRoot,
		[object[]] $SessionEntries,
		[string] $SessionEntriesBaseline
	)

	$ErrorActionPreference = 'Stop'
	$root = Get-AgentCanonicalPath $RepositoryRoot
	$branchRun = Invoke-ReviewChainGit $root @('branch', '--show-current')
	$branch = if ($branchRun.ExitCode -eq 0) { $branchRun.Stdout.Trim() } else { '' }
	if ($null -eq (Get-AgentWorktreeSessionId -Branch $branch)) { return $null }
	$context = Get-AgentWorktreeSessionContext $root
	$saved = Save-InventoryState
	try {
		$gameProjects = [string[]]@(Get-AgentGameProjects $root)
		$sessionEntryList = @()
		if ($PSBoundParameters.ContainsKey('SessionEntries') -and $SessionEntriesBaseline -ceq $context.Baseline) {
			$sessionEntryList = if ($null -ne $SessionEntries) { @($SessionEntries) } else { @() }
		}
		else {
			$doc = Get-SessionChangeInventory -RepositoryRoot $root -Baseline $context.Baseline -IncludeUntracked
			if ($null -eq $doc -or $doc.status -cne 'pass') {
				$reason = if ($null -ne $doc) { "$($doc.code): $($doc.message)" } else { 'no result returned' }
				return [pscustomobject]@{ Baseline = $context.Baseline; Reasons = [string[]]@(); Failure = "the session change inventory did not pass: $reason" }
			}
			$sessionEntryList = @($doc.entries)
		}

		$script:Root = $root
		$script:BaselineSha = $context.Baseline
		$script:HeadSha = $context.PrimaryTip
		$script:HeadPaths = $null
		$script:PrivateProjects = [ordered]@{}
		$script:ActivePrivateProject = $null
		$script:EngineSide = $null

		$sessionPathSet = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		$sessionAncestorAgents = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		$sessionHasCode = $false
		$sessionHasWorkflow = $false
		$sessionFailClosed = $false
		$sessionHasEngineCode = $false
		foreach ($entry in $sessionEntryList) {
			foreach ($side in @($entry.Path, $entry.OldPath)) {
				if ([string]::IsNullOrEmpty($side)) { continue }
				[void] $sessionPathSet.Add($side)
				[void] $sessionAncestorAgents.Add('AGENTS.md')
				$slash = $side.IndexOf('/')
				while ($slash -gt 0) {
					[void] $sessionAncestorAgents.Add("$($side.Substring(0, $slash))/AGENTS.md")
					$slash = $side.IndexOf('/', $slash + 1)
				}
			}
			$domain = Get-SyncEntryDomain $entry $gameProjects
			if (-not $domain.Excluded) {
				if ($domain.HasCode) { $sessionHasCode = $true }
				if ($domain.HasWorkflow) { $sessionHasWorkflow = $true }
				if ($domain.FailClosed) { $sessionFailClosed = $true }
			}
			if ($domain.HasEngineCode) { $sessionHasEngineCode = $true }
		}

		$reasons = [Collections.Generic.List[string]]::new()
		if (-not [string]::IsNullOrEmpty($context.OrphanedBaseline)) {
			$reasons.Add("primary history was rewritten (orphaned baseline $($context.OrphanedBaseline)); the session branch still holds that commit, which is no longer on the history of primary tip $($context.PrimaryTip)")
		}
		else {
			$isAncestor = Invoke-ReviewChainGit $root @('merge-base', '--is-ancestor', $context.PrimaryTip, 'HEAD')
			if ($isAncestor.ExitCode -ne 0) {
				$baseInPrimary = Invoke-ReviewChainGit $root @('merge-base', '--is-ancestor', $context.Baseline, $context.PrimaryTip)
				$baseInHead = Invoke-ReviewChainGit $root @('merge-base', '--is-ancestor', $context.Baseline, 'HEAD')
				if ($baseInPrimary.ExitCode -ne 0 -or $baseInHead.ExitCode -ne 0) {
					$reasons.Add("session baseline $($context.Baseline) is not an ancestor of both primary tip $($context.PrimaryTip) and HEAD")
				}
				else {
					$foreignEntries = $null
					try {
						$foreignEntries = Get-InventorySideEntry $context.Baseline $context.PrimaryTip @() $null $null
					}
					catch {
						return [pscustomobject]@{ Baseline = $context.Baseline; Reasons = [string[]]@(); Failure = "could not inspect primary changes between $($context.Baseline) and $($context.PrimaryTip): $($_.Exception.Message)" }
					}
					foreach ($foreignEntry in @($foreignEntries)) {
						$overlapPath = $null
						foreach ($side in @($foreignEntry.Path, $foreignEntry.OldPath)) {
							if ([string]::IsNullOrEmpty($side)) { continue }
							if ($sessionPathSet.Contains($side) -or $sessionAncestorAgents.Contains($side)) {
								$overlapPath = $side
								break
							}
						}
						if ($null -ne $overlapPath) {
							$reasons.Add("the session branch lacks primary tip $($context.PrimaryTip) (primary changed overlapping path '$overlapPath')")
							break
						}
						$foreign = Get-SyncEntryDomain $foreignEntry $gameProjects
						if ($foreign.Excluded) { continue }
						if ($foreign.FailClosed -or $sessionFailClosed -or ($foreign.HasCode -and $sessionHasCode) -or ($foreign.HasWorkflow -and $sessionHasWorkflow)) {
							$detail = if ($foreign.FailClosed) { "fail-closed primary path '$($foreignEntry.Path)'" }
								elseif ($sessionFailClosed) { "fail-closed session change with non-excluded primary path '$($foreignEntry.Path)'" }
								elseif ($foreign.HasCode -and $sessionHasCode) { "shared Code/Shader/Build/Data domain ('$($foreignEntry.Path)')" }
								else { "shared Workflow/Doc domain ('$($foreignEntry.Path)')" }
							$reasons.Add("the session branch lacks primary tip $($context.PrimaryTip) ($detail)")
							break
						}
					}
				}
			}
		}

		foreach ($repo in @(Get-AgentPrivateProjectRepositories $root)) {
			$clone = $repo.Root
			if ((Invoke-ReviewChainGit $clone @('rev-parse', '--verify', '--quiet', 'HEAD^{commit}')).ExitCode -ne 0) {
				throw "The private project repository '$($repo.Name)' at '$clone' has no initial commit (unborn HEAD)."
			}
			$hasCloneEntry = $false
			foreach ($entry in $sessionEntryList) {
				foreach ($side in @($entry.Path, $entry.OldPath)) {
					if (-not [string]::IsNullOrEmpty($side) -and $side.StartsWith($repo.Prefix, [StringComparison]::Ordinal)) {
						$hasCloneEntry = $true
						break
					}
				}
				if ($hasCloneEntry) { break }
			}
			$aheadCount = [int](Invoke-ReviewChainGit $clone @('rev-list', '--count', '@{upstream}..HEAD') $false).Stdout.Trim()
			if (-not $hasCloneEntry -and $aheadCount -eq 0 -and -not $sessionHasEngineCode) { continue }
			$cloneBranch = (Invoke-ReviewChainGit $clone @('branch', '--show-current') $false).Stdout.Trim()
			$remote = (Invoke-ReviewChainGit $clone @('config', '--get', "branch.$cloneBranch.remote") $false).Stdout.Trim()
			$merge = (Invoke-ReviewChainGit $clone @('config', '--get', "branch.$cloneBranch.merge") $false).Stdout.Trim()
			$tracking = (Invoke-ReviewChainGit $clone @('rev-parse', '@{upstream}') $false).Stdout.Trim()
			$advertisedLine = @((Invoke-ReviewChainGit $clone @('ls-remote', $remote, $merge) $false).Stdout -split "`n" | Select-Object -First 1)[0]
			$advertised = "$advertisedLine".Split("`t")[0].Trim()
			if ($advertised -cne $tracking) {
				$reasons.Add("the $($repo.Name) clone's upstream is at $advertised, past its tracking ref $tracking")
			}
			else {
				if ((Invoke-ReviewChainGit $clone @('merge-base', '--is-ancestor', $tracking, 'HEAD')).ExitCode -ne 0) {
					$reasons.Add("the $($repo.Name) clone lacks its upstream tip $tracking")
				}
			}
		}

		return [pscustomobject]@{ Baseline = $context.Baseline; Reasons = [string[]] $reasons.ToArray(); Failure = $null }
	}
	finally { Restore-InventoryState $saved }
}

Export-ModuleMember -Function Get-SessionChangeInventory, Get-ReviewRoundState, Test-ReviewRoundCoverage, Get-SessionSyncRequirement
