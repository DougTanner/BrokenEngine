# Runs one case of the shared-branch Plan claims against a local bare remote and two clones that stand for two computers.
# Prints one line per command, then MET or NOT MET per expected result; -Case names the case, or `main` for the
# main-session output to compare between two programs. Nothing outside -FixtureRoot is written and no real remote is used.
#
#   pwsh -NoProfile -NonInteractive -File <this file> -WorktreeCli <program> -FixtureRoot Temp/<new name> -Case <case>
#
# -FixtureRoot must not exist yet and must be ignored by Git. With the program that brought shared targets in, the cases
# `maintenance`, `bare`, `flip`, and `stale` print NOT MET; every other case prints only MET.
[CmdletBinding()]
param(
	[Parameter(Mandatory)][string] $WorktreeCli,
	[Parameter(Mandatory)][string] $FixtureRoot,
	[Parameter(Mandatory)][ValidateSet('control', 'sametrack', 'maintenance', 'bare', 'flip', 'stale', 'release', 'selection', 'healing', 'computers', 'main')][string] $Case
)
$ErrorActionPreference = 'Stop'
$cli = (Resolve-Path -LiteralPath $WorktreeCli).ProviderPath
$F = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($FixtureRoot).Replace('\', '/')
if (Test-Path -LiteralPath $F) { throw "Fixture root '$F' exists; name a new one." }
$P = 'Documents/Plans/Tools'

function Git([Parameter(ValueFromRemainingArguments)][string[]] $Arguments) {
	$output = & git.exe @Arguments 2>&1
	if ($LASTEXITCODE -ne 0) { throw "git $($Arguments -join ' ') => $LASTEXITCODE $output" }
	$output
}
function Check([string] $Name, [bool] $Met) { "$(if ($Met) { 'MET    ' } else { 'NOT MET' }) $Name" | Out-Host }
function Add-Plan([string] $Checkout, [string] $Name, [string] $Created, [string[]] $DependsOn = @()) {
	New-Item -ItemType Directory -Force "$Checkout/$P" | Out-Null
	$metadata = [ordered]@{ createdUtc = "${Created}T00:00:00.000Z"; dependsOn = $DependsOn; tier = 1 } | ConvertTo-Json -Compress
	[IO.File]::WriteAllText("$Checkout/$P/$Name.md", "<!-- broken-engine-plan/v3 $metadata -->`n`n# $Name`n")
	Git -C $Checkout add "$P/$Name.md" | Out-Null
	Git -C $Checkout commit --quiet -m "Add $Name" | Out-Null
}
function New-Clone([string] $Name) {
	Git clone --quiet -c core.longpaths=true -c user.name=Fixture -c user.email=fixture@example.invalid "$F/remote.git" "$F/$Name" | Out-Null
	Git -C "$F/$Name" config extensions.worktreeConfig true | Out-Null
}
function New-Session([string] $Primary, [string] $Start, [string] $Target = 'main') {
	$id = [guid]::NewGuid().ToString()
	Git -C "$F/$Primary" worktree add --quiet --no-track -b "claude/$id" "$F/sessions/$id" $Start | Out-Null
	Git -C "$F/sessions/$id" config --worktree brokenengine.session.targetBranch $Target | Out-Null
	Git -C "$F/sessions/$id" config --worktree brokenengine.session.baseline (Git -C "$F/sessions/$id" rev-parse HEAD) | Out-Null
	$id
}
function Plan([string] $Operation, [string] $Primary, [string] $Session, [string[]] $Extra = @()) {
	$arguments = @('plan', $Operation, '--repo', "$F/$Primary/.git", '--worktree', "$F/sessions/$Session")
	if ($Operation -eq 'claim-next') { $arguments += @('--primary-worktree', "$F/$Primary", '--branch', "claude/$Session") }
	if ($Operation -in 'claim-next', 'unclaim', 'complete') { $arguments += @('--owner', 'fixture-owner', '--session', $Session) }
	$text = (& $cli @arguments @Extra 2>"$F/last.err") -join "`n"
	$exit = $LASTEXITCODE
	$json = $text | ConvertFrom-Json -DateKind String
	"$Operation $Primary/$($Session.Substring(0, 8)) $($Extra -join ' ') => $exit $($json.code) $($json.plan) hold=$([bool] $json.remoteHold) remoteFailure=$($json.remoteFailure) $($json.message)" | Out-Host
	[pscustomobject]@{ Exit = $exit; Json = $json; Text = $text }
}
function Get-Row($Listing, [string] $Name) { @($Listing.Json.plans | Where-Object { $_.path.EndsWith("/$Name.md") })[0] }
function Get-Refs { @(Git -C "$F/remote.git" for-each-ref '--format=%(refname:lstrip=2) %(objectname)' refs/plan-claims) | Where-Object { $_ } }
function Get-Claims { @(Get-ChildItem -Force -Recurse -File "$F/LocalAppData" | Where-Object { $_.Directory.Name -eq 'claims' }) }
function Get-ClaimOf([string] $Name) { Get-Claims | Where-Object { (Get-Content -Raw -LiteralPath $_.FullName | ConvertFrom-Json).plan -eq "$P/$Name.md" } }
function Get-RemoteUpdates { @(if (Test-Path -LiteralPath "$F/remote-updates.log") { Get-Content -LiteralPath "$F/remote-updates.log" }) }
function Open-Branch([string] $Upstream) { Git -C "$F/primaryA" switch --quiet -c inspect --track $Upstream | Out-Null }
# Finishes a main Plan on local main of A and releases it without pushing main; returns the ref line that must stay.
function Complete-MainPlan([string] $Name) {
	$session = New-Session primaryA main
	$before = @(Get-Refs)
	$null = Plan claim-next primaryA $session @('--plan', "$P/$Name.md")
	$ref = @(Get-Refs | Where-Object { $_ -notin $before })[0]
	$null = Plan complete primaryA $session @('--plan', "$P/$Name.md")
	Git -C "$F/sessions/$session" commit --quiet -am "Finish $Name" | Out-Null
	Git -C "$F/primaryA" merge --quiet --ff-only "claude/$session" | Out-Null
	$null = Plan unclaim primaryA $session
	if ($ref -notin (Get-Refs)) { throw "Setup failed: the ref of finished $Name is gone." }
	$ref
}

New-Item -ItemType Directory "$F/sessions", "$F/gone", "$F/LocalAppData" | Out-Null
$env:LOCALAPPDATA = "$F/LocalAppData".Replace('/', '\')
$env:GIT_CEILING_DIRECTORIES = Split-Path -Parent $F
Git init --quiet --bare -b main "$F/remote.git" | Out-Null
[IO.File]::WriteAllText("$F/remote.git/hooks/post-receive", "#!/bin/sh`nwhile read o n r; do echo `"`$r `$o `$n`" >> '$F/remote-updates.log'; done`n")

# main holds MainOld and MainNew; `maintenance` is main at that point, so it is older than pushed main later.
Git init --quiet -b main "$F/seed" | Out-Null
Git -C "$F/seed" config user.name Fixture | Out-Null
Git -C "$F/seed" config user.email fixture@example.invalid | Out-Null
Add-Plan "$F/seed" MainOld 2026-01-01
Add-Plan "$F/seed" MainNew 2026-03-01
Git -C "$F/seed" push --quiet "$F/remote.git" main main:refs/heads/maintenance | Out-Null
# shared/check is cut there; shared/late is cut after main gained MainLate.
Git -C "$F/seed" switch --quiet -c check | Out-Null
Add-Plan "$F/seed" SharedOne 2026-02-01
Add-Plan "$F/seed" SharedTwo 2026-02-02 @("$P/MainOld.md")
Git -C "$F/seed" push --quiet "$F/remote.git" check:refs/heads/shared/check | Out-Null
$usesLate = $Case -in 'control', 'sametrack', 'maintenance', 'bare', 'flip', 'stale'
if ($usesLate) {
	Git -C "$F/seed" switch --quiet main | Out-Null
	Add-Plan "$F/seed" MainLate 2026-04-01
	Git -C "$F/seed" push --quiet "$F/remote.git" main | Out-Null
	Git -C "$F/seed" switch --quiet -c late | Out-Null
	Add-Plan "$F/seed" SharedLate 2026-03-15
	Git -C "$F/seed" push --quiet "$F/remote.git" late:refs/heads/shared/late | Out-Null
}
New-Clone primaryA
New-Clone primaryB
$late = "$P/MainLate.md"

switch ($Case) {
	{ $_ -in 'control', 'sametrack', 'maintenance' } {
		$ref = Complete-MainPlan MainLate
		$shared = New-Session primaryA origin/shared/late shared/late
		if ($Case -eq 'sametrack') { Open-Branch origin/main }
		if ($Case -eq 'maintenance') { Open-Branch origin/maintenance }
		$row = Get-Row (Plan list primaryA $shared) MainLate
		$claim = Plan claim-next primaryA $shared @('--plan', $late)
		$null = Plan unclaim primaryA $shared
		$peer = New-Session primaryB main
		$other = Plan claim-next primaryB $peer @('--plan', $late)
		Check 'the shared session lists MainLate as excluded' ($row.state -eq 'excluded')
		Check 'the shared session does not claim MainLate' ($claim.Json.code -eq 'none')
		Check 'the ref of finished MainLate keeps its object' ($ref -in (Get-Refs))
		Check 'the second computer gets none with remoteHold' ($other.Json.code -eq 'none' -and $other.Json.remoteHold)
	}
	'bare' {
		$shared = New-Session primaryA origin/shared/late shared/late
		Open-Branch origin/maintenance
		$claim = Plan claim-next primaryA $shared
		Check 'a bare claim takes SharedLate, not the newer MainLate' ($claim.Json.plan -eq "$P/SharedLate.md")
	}
	'flip' {
		# One checkout and one commit; only the upstream setting of the open branch changes.
		$shared = New-Session primaryA origin/shared/late shared/late
		Open-Branch origin/maintenance
		foreach ($upstream in 'origin/maintenance', 'origin/main', '') {
			if ($upstream) { Git -C "$F/primaryA" branch --quiet "--set-upstream-to=$upstream" | Out-Null } else { Git -C "$F/primaryA" branch --quiet --unset-upstream | Out-Null }
			$claim = Plan claim-next primaryA $shared @('--plan', $late)
			Check "upstream '$upstream': MainLate is not claimed" ($claim.Json.code -ne 'claimed')
			if ($claim.Json.code -eq 'claimed') { $null = Plan unclaim primaryA $shared }
		}
	}
	'stale' {
		# The remote's main gains MainNewer and is merged into the shared branch; A fetches only the shared branch.
		Git clone --quiet -c user.name=Fixture -c user.email=fixture@example.invalid "$F/remote.git" "$F/third" | Out-Null
		Add-Plan "$F/third" MainNewer 2026-06-01
		Git -C "$F/third" push --quiet origin main | Out-Null
		Git -C "$F/third" switch --quiet shared/late | Out-Null
		Git -C "$F/third" merge --quiet --no-ff -m 'Merge main' main | Out-Null
		Git -C "$F/third" push --quiet origin shared/late | Out-Null
		Git -C "$F/primaryA" -c remote.origin.fetch= fetch --quiet origin '+refs/heads/shared/late:refs/remotes/origin/shared/late' | Out-Null
		$shared = New-Session primaryA origin/shared/late shared/late
		Open-Branch origin/maintenance
		$first = Plan claim-next primaryA $shared @('--plan', "$P/MainNewer.md")
		$second = Plan claim-next primaryA $shared @('--plan', "$P/MainNewer.md")
		Check 'the first claim is refused as landing-in-progress' ($first.Json.code -eq 'landing-in-progress')
		Check 'the second claim returns none' ($second.Json.code -eq 'none')
		Check 'the remote never held a claim ref' (-not @(Get-RemoteUpdates | Where-Object { $_ -like 'refs/plan-claims/*' }))
	}
	'release' {
		# MainOld's claim loses its worktree, so its ref is left over; the shared release must not touch it.
		$abandoned = New-Session primaryA main
		$null = Plan claim-next primaryA $abandoned @('--plan', "$P/MainOld.md")
		$leftover = @(Get-Refs)[0]
		Move-Item -LiteralPath "$F/sessions/$abandoned" "$F/gone/$abandoned"
		$shared = New-Session primaryA origin/shared/check shared/check
		$claim = Plan claim-next primaryA $shared
		Open-Branch origin/maintenance
		$release = Plan unclaim primaryA $shared
		Check 'SharedOne is claimed, then released without remoteFailure' ($claim.Json.plan -eq "$P/SharedOne.md" -and $release.Json.code -eq 'released' -and -not $release.Json.remoteFailure)
		Check "only MainOld's ref is left, on its old object" ("$(Get-Refs)" -eq "$leftover")
	}
	'selection' {
		$shared = New-Session primaryA origin/shared/check shared/check
		$list = Plan list primaryA $shared
		Check 'MainOld and MainNew are excluded with a reason' (@('MainOld', 'MainNew' | Where-Object { (Get-Row $list $_).state -eq 'excluded' -and (Get-Row $list $_).diagnostic }).Count -eq 2)
		Check 'SharedOne is eligible and SharedTwo blocked by MainOld' ((Get-Row $list SharedOne).state -eq 'eligible' -and (Get-Row $list SharedTwo).state -eq 'blocked')
		$claim = Plan claim-next primaryA $shared
		Check 'a bare claim takes SharedOne although MainNew is newer' ($claim.Json.plan -eq "$P/SharedOne.md")
		$null = Plan unclaim primaryA $shared
		$named = Plan claim-next primaryA $shared @('--plan', "$P/MainNew.md")
		Check 'a named MainNew returns none and leaves no claim and no ref' ($named.Json.code -eq 'none' -and -not (Get-Claims) -and -not (Get-Refs))
	}
	'healing' {
		$shared = New-Session primaryA origin/shared/check shared/check
		$main = New-Session primaryA main
		$null = Plan claim-next primaryA $shared
		$null = Plan claim-next primaryA $main
		$before = @(Get-Claims | ForEach-Object { (Get-FileHash -LiteralPath $_.FullName).Hash }) -join ','
		$codes = foreach ($session in $shared, $main) { $null = Plan validate primaryA $session; (Plan claim-next primaryA $session).Json.code }
		Check 'both claims survive both sides unchanged' ("$codes" -eq 'existing existing' -and @(Get-Claims).Count -eq 2 -and $before -eq (@(Get-Claims | ForEach-Object { (Get-FileHash -LiteralPath $_.FullName).Hash }) -join ','))
		Move-Item -LiteralPath "$F/sessions/$shared" "$F/gone/$shared"
		$null = Plan validate primaryA $main
		Check 'only the claim without a worktree is healed' (-not (Get-ClaimOf SharedOne) -and (Get-ClaimOf MainNew))
	}
	'computers' {
		$a = New-Session primaryA origin/shared/check shared/check
		$b = New-Session primaryB origin/shared/check shared/check
		$null = Plan claim-next primaryA $a
		$held = Plan claim-next primaryB $b @('--plan', "$P/SharedOne.md")
		Check 'B gets none with remoteHold while A holds SharedOne' ($held.Json.code -eq 'none' -and $held.Json.remoteHold)
		$null = Plan unclaim primaryA $a
		$free = Plan claim-next primaryB $b
		Check 'B claims SharedOne after A released it' ($free.Json.code -eq 'claimed' -and $free.Json.plan -eq "$P/SharedOne.md")
		$null = Plan unclaim primaryB $b
		$ref = Complete-MainPlan MainNew
		$null = Plan claim-next primaryA $a
		$null = Plan unclaim primaryA $a
		$null = Plan unclaim primaryA $a
		Check 'the ref of a main Plan finished and not pushed stays through a shared claim and both releases' ($ref -in (Get-Refs))
	}
	'main' {
		$main = New-Session primaryA main
		foreach ($operation in 'list', 'validate', 'claim-next', 'unclaim') {
			$text = (Plan $operation primaryA $main).Text
			$text = $text -replace '\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d+Z', '<time>' -replace [regex]::Escape($main), '<session>'
			"JSON $operation $($text -replace [regex]::Escape($F.Replace('/', '\\')), '<fixture>')" | Out-Host
		}
	}
}
