# Shared helpers for the review-round scenario cases. Each case file takes -ScratchRoot, an existing directory that
# holds everything the case creates, dot-sources this file, and runs from the worktree root, which each script under
# test is resolved from unless the case runs a copy in its scratch repository. A FAIL line is the red signal;
# Invoke-StaticChecks.ps1's review-round-scenarios row runs every case file.
$ErrorActionPreference = 'Stop'
$script:Wt = (Get-Location).Path
$script:Steps = Join-Path $script:Wt '.agents/scripts/Get-ChangeWorkflowSteps.ps1'
$script:InventoryCli = Join-Path $script:Wt '.agents/scripts/Get-SessionChangeInventory.ps1'
# Wildcard-escaped: the child Import-Module, which has no -LiteralPath, would match a bracketed path as a pattern.
$script:InventoryModule = [WildcardPattern]::Escape((Join-Path $script:Wt '.agents/scripts/SessionChangeInventory.psm1'))
$script:RoundsModule = [WildcardPattern]::Escape((Join-Path $script:Wt '.agents/scripts/ReviewRounds.psm1'))
if (-not (Test-Path -LiteralPath $ScratchRoot -PathType Container)) { throw "-ScratchRoot is not an existing directory: $ScratchRoot" }
$script:ScratchRoot = [IO.Path]::GetFullPath($ScratchRoot)
# The scripts under test write their temporary files under [IO.Path]::GetTempPath(), which reads TMP first on Windows.
$env:TMP = $script:ScratchRoot
$env:TEMP = $script:ScratchRoot
# The Git for Windows launcher on the path costs a second process start per Git call; the real program comes first,
# from the bin folder beside its exec-path folder, whose own copy of the same program is slower per call.
# The real program puts its bundled sh, which shell hooks need, on the path only when MSYSTEM is unset.
$env:PATH = [IO.Path]::GetFullPath((Join-Path (git --exec-path).Trim() '../../bin')) + [IO.Path]::PathSeparator + $env:PATH
$env:MSYSTEM = $null

function New-ScratchRepo([string] $Path) {
	if (Test-Path -LiteralPath $Path) { throw "scratch path exists: $Path" }
	New-Item -ItemType Directory -Force $Path | Out-Null
	git init -q -b main $Path
	$top = (git -C $Path rev-parse --show-toplevel).Trim()
	if ([IO.Path]::GetFullPath($top) -ne [IO.Path]::GetFullPath($Path)) { throw "scratch repo $Path is not its own toplevel ($top)" }
	git -C $Path config user.name scratch
	git -C $Path config user.email scratch@example.invalid
	git -C $Path config core.autocrlf false
}

function Write-Text([string] $Path, [string] $Text) { [IO.File]::WriteAllText($Path, $Text, [Text.UTF8Encoding]::new($false)) }

# Text as a single-quoted literal for a child pwsh -Command string, so a path holding a quote stays one token.
function ConvertTo-Literal([string] $Text) { return "'$([Management.Automation.Language.CodeGeneration]::EscapeSingleQuotedStringContent($Text))'" }

function Invoke-Steps([string[]] $Arguments) {
	$out = & pwsh -NoProfile -NonInteractive -File $script:Steps @Arguments 2>&1
	$code = $LASTEXITCODE
	return [pscustomobject] @{ Code = $code; Text = (($out | ForEach-Object { "$_" }) -join "`n") }
}

function Show([string] $Title, [object] $Run) {
	"### $Title (exit $($Run.Code))"
	$Run.Text
	''
}

function Assert([bool] $Condition, [string] $Message) {
	if ($Condition) { "PASS: $Message" } else { "FAIL: $Message" }
}

function Get-RoundHead([string] $Text) {
	$m = [regex]::Match($Text, '; Head ([0-9a-f]{40})')
	if ($m.Success) { return $m.Groups[1].Value }
	return $null
}

function Get-RefTip([string] $Repo) {
	$v = git -C $Repo rev-parse --verify --quiet refs/worktree/review-rounds 2>$null
	if ($LASTEXITCODE -ne 0) { return $null }
	return "$v".Trim()
}

# A scratch repository named Name under -ScratchRoot holding Files (text) and Binary (bytes) in its baseline commit.
function New-Case([string] $Name, [hashtable] $Files, [hashtable] $Binary = @{}) {
	$repo = Join-Path $script:ScratchRoot $Name
	New-ScratchRepo $repo
	Write-Text "$repo/.gitignore" "Temp/`nProjects/Coretide/`nProjects/CoretideSurvivors/`n"
	foreach ($path in $Files.Keys) {
		$full = Join-Path $repo $path
		New-Item -ItemType Directory -Force (Split-Path $full) | Out-Null
		Write-Text $full $Files[$path]
	}
	foreach ($path in $Binary.Keys) {
		$full = Join-Path $repo $path
		New-Item -ItemType Directory -Force (Split-Path $full) | Out-Null
		[IO.File]::WriteAllBytes($full, [byte[]] $Binary[$path])
	}
	git -C $repo add -A
	git -C $repo commit -q -m baseline
	return $repo
}

# A primary repository Name holding Files at B0 and a session worktree on a session branch with its worktree config.
function New-SessionCase([string] $Name, [hashtable] $Files) {
	$primary = New-Case $Name $Files
	$b0 = (git -C $primary rev-parse HEAD).Trim()
	git -C $primary config --local extensions.worktreeConfig true
	$session = Join-Path $script:ScratchRoot "$Name-session"
	git -C $primary worktree add -q -b "claude/$([guid]::NewGuid())" $session $b0 2>$null
	git -C $session config --worktree brokenengine.session.targetBranch main
	git -C $session config --worktree brokenengine.session.baseline $b0
	return [pscustomobject] @{ Primary = $primary; Session = $session; B0 = $b0 }
}

function Start-Round([string] $Repo, [string] $Baseline, [int] $Tier, [string[]] $Extra = @()) {
	$r = Invoke-Steps (@('-RepositoryRoot', $Repo, '-Baseline', $Baseline, '-Tier', "$Tier", '-StartRound') + $Extra)
	return [pscustomobject] @{ Code = $r.Code; Text = $r.Text; Sha = Get-RoundHead $r.Text; Template = [regex]::Match($r.Text, "-Results '([^']*)'").Groups[1].Value }
}

function Close-Round([string] $Repo, [string] $Sha, [string] $Results) {
	return Invoke-Steps @('-RepositoryRoot', $Repo, '-CloseRound', '-Head', $Sha, '-Results', $Results)
}

function Get-ReviewRows([string] $Text) { return @($Text -split "`n" | Where-Object { $_ -match '; Head ' }) }

function Get-Owed([string] $Text) { return @(Get-ReviewRows $Text | ForEach-Object { [regex]::Match($_, ' (/[a-z-]+)').Groups[1].Value }) -join ',' }

function Set-Result([string] $Template, [hashtable] $Values) {
	$out = $Template
	foreach ($key in $Values.Keys) { $out = $out -replace ([regex]::Escape("$key=<severity>")), "$key=$($Values[$key])" }
	return $out -replace '<severity>', 'none'
}
function Get-Phase([string] $Repo, [string] $Sha) { if ($null -eq $Sha) { return '' } return "$((git -C $Repo log -1 --format=%B $Sha | Select-String '^Phase:') -join '')" }

# The -Landing inventory of the session branch against Base.
function Invoke-Landing([string] $Repo, [string] $Base, [string[]] $Extra = @()) {
	$json = Join-Path $script:ScratchRoot 'landing.json'
	# A run that writes no result must not be read as the previous call's result.
	if (Test-Path -LiteralPath $json) { Remove-Item -LiteralPath $json }
	& pwsh -NoProfile -NonInteractive -File $script:InventoryCli -RepositoryRoot $Repo -Baseline $Base -Head session -Landing -OutputPath $json @Extra 2>&1 | Out-Null
	$result = Get-Content -Raw -LiteralPath $json | ConvertFrom-Json
	"landing: status=$($result.status) code=$($result.code) message=$($result.message)" | Out-Host
	return $result
}

# The round sequence's first repository: its baseline commit, a sparse checkout without sparse/, and the round snapshot
# part's edits to a.cpp, doc.md, and new.md. Returns the repository and its baseline commit.
function New-FirstRepo() {
	$repo = New-Case 'repo' @{
		'a.cpp' = "// Adds two values.`n#define FIRST 1`n#define SECOND 2`nint Add(int a, int b)`n{`n`treturn a + b;`n}`n"
		'b.cpp' = "// Subtracts.`nint Sub(int a, int b)`n{`n`treturn a - b;`n}`n"
		'doc.md' = "# Doc`n`nFirst paragraph.`n`nSecond paragraph.`n`nThird paragraph.`n"
		'sparse/keep.txt' = "keep`n"
	}
	$baseline = (git -C $repo rev-parse HEAD).Trim()
	git -C $repo sparse-checkout set --no-cone '/*' '!/sparse/'
	Write-Text "$repo/a.cpp" "// Adds two values.`n#define FIRST 1`n#define SECOND 2`nint Add(int a, int b)`n{`n`treturn a + b + 0;`n}`n"
	Write-Text "$repo/doc.md" "# Doc`n`nFirst paragraph, edited.`n`nSecond paragraph.`n`nThird paragraph.`n"
	Write-Text "$repo/new.md" "# New`n"
	return [pscustomobject] @{ Repo = $repo; Baseline = $baseline }
}

# The loop helpers read the calling file's $repo and $common.
function Start-LoopRound([string] $Title) {
	$r = Invoke-Steps ($common + '-StartRound')
	Show $Title $r | Out-Host
	return [pscustomobject] @{ Text = $r.Text; Code = $r.Code; Sha = (Get-RoundHead $r.Text) }
}
function Close-LoopRound([string] $Sha, [string] $Results) {
	$r = Invoke-Steps @('-RepositoryRoot', $repo, '-CloseRound', '-Head', $Sha, '-Results', $Results)
	Show "close $Results" $r | Out-Host
	return $r
}
function Get-Owes([string] $Text) { return @([regex]::Matches($Text, "-Results '([^']*)'") | ForEach-Object { $_.Groups[1].Value })[0] -replace '<severity>', 'none' }
# Starts and closes rounds with none until the loop is done.
function Complete-Loop() {
	for ($i = 0; $i -lt 6; $i++) {
		$s = Start-LoopRound 'drain'
		if ($null -eq $s.Sha) { return }
		[void] (Close-LoopRound $s.Sha (Get-Owes $s.Text))
	}
}
function Get-Message([string] $Sha) { return (git -C $repo log -1 --format=%B $Sha | Out-String) }
function Edit-File([string] $Name, [string] $From, [string] $To) {
	$path = Join-Path $repo $Name
	$text = [IO.File]::ReadAllText($path)
	if (-not $text.Contains($From)) { throw "$Name lacks '$From'" }
	Write-Text $path $text.Replace($From, $To)
}
