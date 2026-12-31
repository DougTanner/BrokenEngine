# Prints the dispatches main owes in the Change Workflow (Implement and propagate through Verify the acceptance table)
# once the implementation slices return, and drives their review rounds. This script owns that
# dispatch table: which row the tier, the landing state, the runner assignment, and the changed files trigger, its
# role, scope, and order. The changed-file triggers themselves are owned by SessionChangeInventory.psm1
# Get-RoutingTrigger, which this script calls in-process via Get-SessionChangeInventory; that module's
# Get-ReviewRoundState reads the rounds, and ReviewRounds.psm1 writes them.
#
# Review rounds. A round is one snapshot commit, the review rows printed for it, and, once main closes it, one close
# commit on that snapshot's tree with the snapshot as parent, so a printed Head stays reachable. A snapshot is HEAD's
# tree plus every path git status reports (both sides of a rename) staged in a temporary index, so the session branch,
# the real index, and the working tree are never written and a sparse-checkout path keeps HEAD's blob; its parent is
# the tip of refs/worktree/review-rounds when the chain reads, else HEAD. No snapshot is built while a Git operation
# is in progress or git status reports an unmerged path in its repository. Every freeze snapshots each session private
# project clone first (in ordinal order by project name), chained under the clone's own refs/worktree/review-rounds
# (parent: that ref's tip when it resolves, else the clone's HEAD), then the engine, and advances each ref by
# compare-and-swap, never through a symbolic ref, from the value the round was planned from (the zero OID when absent),
# so a concurrent advance fails it. One chain per repository spans one task's rounds: a successful engine landing, a
# successful private-project-only landing, and Reset-AgentWorktree.ps1 delete every ref; a landing that cannot delete
# a ref still lands and names the repository that kept it in a residual. Messages, one form each,
# store no scope, path, or printed row (lines after the subject follow one blank line):
#   snapshot: "Review round <n>"; "Round: <n>", "Baseline: <session baseline>",
#     "Phase: code|words|combined|acceptance|sweep", "Kind: ordinary|check", "Tier: <1|2|3>" (absent on a sweep round),
#     one "Owes: <key>" per key the round covers (each printed review key and, in a combined round, each check its row
#     carries), and one "Private-Project: <Name> <snapshotSha> <baselineSha>" per included private project clone (in
#     ordinal order by project name). Each private project snapshot's message is "Review round <n>" alone.
#   close: "Review round <n> closed"; "Closes: <n>", one "Result: <key> <severity>" per result (a combined round's
#     carried keys take its /coherence-review result), "Next: repeat|check|done".
#   A sweep round (Invoke-Sweep.ps1 -ReviewRound) is a snapshot with "Phase: sweep", "Kind: ordinary", and no Tier or
#   Owes line, closed at once with "Next: done" and no Result line, so it is never open; its Baseline is the sweep
#   baseline on a first freeze and, on a recovered freeze (the chain's last round a sweep round), the session's merge
#   base with the primary tip.
# Reading rule: walking first parents from the engine ref tip, a snapshot with no close child is open. The chain does
# not read when the ref is absent or symbolic, a walked commit is missing or its message does not parse, a round other
# than the tip is open, a close's parent is not the snapshot of the round it names, a close's tree differs from that
# snapshot's, its results miss an Owes key or hold another key than /adversarial-review, or its Next is not the one
# -CloseRound gives, a sweep round is not in its one form above, round numbers do not descend by one to 1, or a
# Private-Project trailer's snapshot or baseline does not resolve in its clone.
# Every reader treats a chain that does not read as no reviewed
# round (a default run prints a first round; landing is refused until one closes), and it is never repaired.
#
# Review keys: code /repo-code-review, /glsl-review; words /comment-review, /progressive-disclosure-review; neutral
# /coherence-review, /external-skill-creator (validate mode), /adversarial-review (Tier 3 with any other key's
# trigger); acceptance /verify-acceptance. Each key k has a since point S_k: the snapshot of the last round whose close
# gave k a result below High, where a sweep round counts for every key; else the session baseline. D(S_k) runs from
# S_k to the new snapshot (to the working tree in a default run's preview) over the session paths. It still includes,
# even with S_k's bytes, any session path that was not a session path at S_k or whose bytes at the session baseline
# differ from those at S_k's Baseline (a sync took in a primary change to it). A proven comment-text-only C++ or GLSL
# edit owes no code key (SessionChangeInventory.psm1 -Since). k is owed when its Get-RoutingTrigger trigger fires on
# D(S_k) or its latest
# result is High or Critical (main's added /adversarial-review included), and, for every key but /verify-acceptance,
# its trigger (for /adversarial-review, any other key's, at any tier) also fires on the session diff, so a review with
# nothing of its file types left in the session change is never owed. With L the last round, in order:
#   1. L open: a default run reprints L's rows and its close row under the open-round dispatch line; -StartRound exits 2.
#   2. A code key owed: phase code, printing the owed code and neutral keys. No words key prints while a code key is
#      owed (words follow code); a withheld key keeps its S_k.
#   3. Else a words key owed: phase words, printing the owed words and neutral keys.
#   4. Else a neutral key owed: phase code.
#   5. Else acceptance, without -Landing, when /verify-acceptance is owed or its S_k is not L's snapshot.
#   6. Else the loop is done.
# Kind is check when L closed check, whichever keys the round prints, else ordinary.
# At Tier 1 a rule 2-4 round whose keys hold /coherence-review and
# none of /repo-code-review, /glsl-review, /comment-review is phase combined: one /coherence-review combined mode row,
# key /coherence-review, carrying the owed /external-skill-creator and /progressive-disclosure-review and, without
# -Landing, /verify-acceptance, all covered by its one result, beside an owed /adversarial-review. An owed
# inventory-backed review row whose S_k equals L's snapshot appends "; -SinceLastRound" to its printed scope so re-owed
# passes filter to files changed since L; first passes, non-inventory keys, and repeats after High/Critical or earlier
# rounds print first-pass scope. Test-ReviewRoundCoverage refuses a landing candidate for which these rules, at the tier
# the last non-sweep round recorded, owe a round, so a tier raised after the last round takes effect there at the next
# -StartRound.
#
# Parameters:
#   Default and -StartRound: -RepositoryRoot, -Baseline (passed to the inventory), -Tier (the change's risk tier),
#     -Landing (the stage lands in this session; never the inventory's own -Landing mode), -HarnessChecks (latest
#     card-emitting planner handoff reports Harness checks: yes: at least one active-stage /agent-harness check
#     that /agent-harness ## Inputs takes — excluding edit-interleaved checks — remains in card Acceptance checks;
#     or a -CloseRound rerun row added it for a non-edit-interleaved harness-check remedy), and
#     -EditInterleavedChecks (latest card-emitting planner handoff reports non-none Edit-interleaved checks:
#     active-stage acceptance checks with an edited-tree portion that interleave file edits with builds anywhere
#     in the criterion per /compile ## Purpose and /agent-harness ## Inputs, including after a /prepare-change
#     card update records an accepted edit-interleaved review remedy as an execution-card criterion per
#     /compile ## Purpose).
#     A default run writes no object or ref. With L open it prints L's rows; with a round owed on a session branch that
#     owes a sync for sync-relevant primary or private-project movement (per SessionChangeInventory.psm1
#     Get-SessionSyncRequirement), it prints only the sync row: main runs
#     Repair-SessionForkPoint.ps1 -Advance -Baseline <this -Baseline>, handing a non-zero exit to an implementer, and
#     passes the reported baseline as -Baseline to the next run. Else with a round owed it prints the prepare rows, each
#     When evaluated on D(B) (/update-affected-code only when L is absent or closed done, /update-claude-docs only before
#     a words round, /agent-harness and the edit-interleaved checks only before a round that runs /verify-acceptance),
#     then the -StartRound row after every printed row.
#     -StartRound freezes the round and prints its review rows and its close row, or, when the frozen diffs owe none,
#     the done output with no ref moved. On a session branch that owes a sync (per Get-SessionSyncRequirement) it freezes
#     nothing and prints the default run's output; on any other session branch it first refuses while -Baseline does
#     not resolve to the session baseline.
#   -CloseRound -RepositoryRoot -Head <the open round's snapshot> -Results '<key>=<severity>,...': one value per
#     printed key, filled as the close row prints. The round's highest decides for every accepted finding of the
#     round: Next is repeat on Critical or High, check on Medium or Low in an ordinary round, else done. It writes the
#     close commit and advances the ref from the snapshot to it by compare-and-swap. It then measures main's context
#     from main's host transcript: on Claude Code (CLAUDE_CODE_SESSION_ID set), the newest
#     <USERPROFILE>/.claude/projects/*/<id>.jsonl, whose last assistant record's message.usage input, cache-read, and
#     cache-creation tokens it sums; else on Antigravity CLI (ANTIGRAVITY_CONVERSATION_ID set), the transcript
#     Resolve-AgentAgyTranscriptPath finds, whose last DONE PLANNER_RESPONSE record's input and cache-read tokens it
#     sums; else on Codex (CODEX_THREAD_ID set), the newest *-<id>.jsonl under <USERPROFILE>/.codex/sessions, whose
#     latest event_msg token_count record's payload.info.last_token_usage.input_tokens alone it takes. Any other host,
#     or a missing, unreadable, or malformed transcript or counter, gives no measurement.
#
# Output: plain text on stdout; rows open with the dispatch line Format-Rows emits (the open-round reprint has its own
# and the prepare rows and done output share $prepareDispatch, always running a printed -StartRound and skipping other
# rows already running or answered by a passing worker handoff returned since the session baseline, a Step 4 sync-reusable
# game/ModelViewer/DataPacker /compile or /agent-harness handoff, or a current-baseline main-run Invoke-StaticChecks.ps1
# result), then a heading line before each run of one step's rows, each row one line:
#   - <role> <skill>[ <mode>]: <scope>[; after <active rows it waits for>][; Head <sha>[, <Project> head <sha>...] | the
#     close row's -Results fill rule]
# Review rows carry the Head clause, and /adversarial-review waits for the round's other review rows; the round's close
# row waits for every review row. A done loop prints the edit-interleaved checks, static-checks, /compile,
# /agent-harness, and visual-verification pause (or autonomous visual verification when the full session diff lies
# exclusively inside opted-in private project(s)) rows and "Review rounds: done at round <n>" ("Review rounds: none
# owed" with no round).
# -CloseRound prints "round <n> closed: <next>", then rows giving each accepted finding one remedy and filing
# round-proven follow-up Plans: the /external-diagnose-bug row naming every key not carried in the round whose result
# there is Critical or High and its third or later in a row (a round with no result for the key neither adds nor breaks
# the run, and a carried key's copy of a Critical or High /coherence-review result does not add) with the chain's
# diagnosis trigger count (preserved across clean closes and sweep rounds; trigger #1 signals assess deferrals, #2 favor
# wrap-up; from $escalationTrigger a main user escalation row — or autonomous escalation in pure opted-in
# private-project mode — prints in its place), main's context wrap-up row when the measured context is at or above
# $wrapUpContextTokens, whatever Next is (it states the count and carries "(favor wrap-up)", switching to autonomous
# clean-core wrap-up/deferral in pure opted-in private-project mode; no measurement prints none), /resolve-findings on
# repeat or check (when earlier rounds closed repeat or check in an unbroken run, which a done
# close or a change of the engine or a shared private project's Baseline ends, adding the git diff range from the run's
# earliest round snapshot to this one, each shared private clone's snapshot pair, and the instruction to undo or rework
# an earlier fix holding an item's site as conformance or return PLAN DELTA REQUIRED: yes), /create-follow-up-plans for
# what the round's review handoffs report under Verify the acceptance table Leftovers (adding diagnosis, user-chosen or
# autonomous wrap-up, or context wrap-up deferrals and waiting for the diagnosis, escalation, or wrap-up row that
# prints, plus accepted Medium findings that need a change when a check round's highest is Medium, as Review and resolve
# correctness separable deferrals; when a check round's highest is Medium or Low, accepted Low findings are neither
# fixed nor filed), and main's rerun of the default run. The wrap-up row waits for the diagnosis or escalation row, and
# /resolve-findings and the rerun wait for it. The /resolve-findings and /create-follow-up-plans rows both carry the
# rule to brief each finding or residual a saved review output holds by that path, its finding ID or a residual's
# selector, disposition, and added decision alone.
# Headings group rows by workflow stage, and absent predecessors are omitted.
#
# Exit codes:
#   0 - prints the rows
#   2 - an inventory did not pass, -StartRound found an open round or a -Baseline other than the session baseline, a freeze
#       refused for a Git operation in progress or an unmerged path in the worktree or a private project clone, a
#       -CloseRound refusal, or a failed compare-and-swap; one stderr line names it
#   1 - unexpected error; one stderr line

[CmdletBinding(DefaultParameterSetName = 'Rows')]
param(
	[Parameter(Mandatory)][string] $RepositoryRoot,
	[Parameter(Mandatory, ParameterSetName = 'Rows')][Parameter(Mandatory, ParameterSetName = 'Start')][string] $Baseline,
	[Parameter(Mandatory, ParameterSetName = 'Rows')][Parameter(Mandatory, ParameterSetName = 'Start')][ValidateSet(1, 2, 3)][int] $Tier,
	[Parameter(ParameterSetName = 'Rows')][Parameter(ParameterSetName = 'Start')][switch] $Landing,
	[Parameter(ParameterSetName = 'Rows')][Parameter(ParameterSetName = 'Start')][switch] $HarnessChecks,
	[Parameter(ParameterSetName = 'Rows')][Parameter(ParameterSetName = 'Start')][switch] $EditInterleavedChecks,
	[Parameter(Mandatory, ParameterSetName = 'Start')][switch] $StartRound,
	[Parameter(Mandatory, ParameterSetName = 'Close')][switch] $CloseRound,
	[Parameter(Mandatory, ParameterSetName = 'Close')][string] $Head,
	[Parameter(Mandatory, ParameterSetName = 'Close')][string] $Results
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Import-Module (Join-Path $PSScriptRoot 'SessionChangeInventory.psm1') -Force
Import-Module (Join-Path $PSScriptRoot 'ReviewRounds.psm1') -Force
Import-Module (Join-Path $PSScriptRoot 'AgentScriptCommon.psm1') -Force -DisableNameChecking

$script:Utf8 = [Text.UTF8Encoding]::new($false)

function Write-Stderr([string] $Message) {
	$stderr = [Console]::OpenStandardError()
	$bytes = $script:Utf8.GetBytes("Get-ChangeWorkflowSteps: $($Message.Trim() -replace '\s*\r?\n\s*', ' ')`n")
	$stderr.Write($bytes, 0, $bytes.Length)
	$stderr.Flush()
}

function Exit-Refused([string] $Message) {
	Write-Stderr $Message
	exit 2
}

# Raw bytes, the way Write-SessionWorkflowContext.ps1 writes its part, so the text reaches main unchanged.
function Exit-Printed([string[]] $Lines) {
	$stdout = [Console]::OpenStandardOutput()
	$bytes = $script:Utf8.GetBytes(($Lines -join "`n") + "`n")
	$stdout.Write($bytes, 0, $bytes.Length)
	$stdout.Flush()
	exit 0
}

$implement = 'Implement and propagate'
$preReview = 'Run targeted pre-review checks'
$review = 'Review and resolve correctness'
$cleanup = 'Apply the triggered cleanup'
$acceptance = 'Verify the acceptance table'
$afterLabels = @{
	'/over-engineering-review validator' = '/over-engineering-review validator, or the finder when the validator is skipped'
	'/external-skill-creator' = '/external-skill-creator validate mode'
}
# The review rows in print order: step, role, mode, and the scope a first pass from the session baseline prints.
$reviewRows = [ordered]@{
	'/repo-code-review' = @{ Step = $review; Role = 'fresh reviewer'; Mode = ''; First = 'changed C++' }
	'/comment-review' = @{ Step = $review; Role = 'mechanic'; Mode = ''; First = 'changed C++ and GLSL' }
	'/glsl-review' = @{ Step = $review; Role = 'fresh reviewer'; Mode = ''; First = 'changed shaders' }
	'/coherence-review' = @{ Step = $review; Role = 'fresh reviewer'; Mode = 'coherence mode'; First = "every -CoherenceOnly inventory entry's roundReviewPaths" }
	'/adversarial-review' = @{ Step = $review; Role = 'reviewer'; Mode = ''; First = "every inventory entry's roundReviewPaths" }
	'/external-skill-creator' = @{ Step = $cleanup; Role = 'fresh reviewer'; Mode = 'validate mode'; First = 'the changed package at Path' }
	'/progressive-disclosure-review' = @{ Step = $cleanup; Role = 'fresh reviewer'; Mode = ''; First = 'changed instruction docs' }
	'/verify-acceptance' = @{ Step = $acceptance; Role = 'fresh read-only reviewer'; Mode = ''; First = "this stage's acceptance table" }
}
$inventoryReviewKeys = @(
	'/repo-code-review'
	'/glsl-review'
	'/coherence-review'
	'/progressive-disclosure-review'
	'/adversarial-review'
)
$carriedLabels = @{
	'/external-skill-creator' = '/external-skill-creator validate mode'
	'/progressive-disclosure-review' = '/progressive-disclosure-review'
	'/verify-acceptance' = '/verify-acceptance'
}
# The dispatch lines, each the one statement of when main starts a row of its output.
$startDispatch = 'Start each row once its after clause, if any, is satisfied. Headings add no wait.'
$openDispatch = 'Start only a printed row that has no running worker and no handoff at the printed Head, once its after clause, if any, ' +
	"is satisfied; the close row's fill rule governs a returned handoff. Headings add no wait."
$prepareDispatch = 'Start a printed row that has no running worker once its after clause, if any, is satisfied, unless a passing ' +
	'worker handoff returned since the session baseline — or an earlier passing game, ModelViewer, or DataPacker /compile or ' +
	'/agent-harness handoff reusable across syncs under .agents/references/change-workflow.md Step 4 — or a passing main-run ' +
	'Invoke-StaticChecks.ps1 result at the current baseline still applies to the current edited inputs, covers every target its ' +
	'scope now names, and satisfies the row''s scope conditions; a row whose worker is still running waits for its handoff, which that test then decides. Always run a ' +
	'printed -StartRound once its after clause, if any, is satisfied. Headings add no wait.'

# Renders the active rows of a table in its order. Each row's dependency key is Name. After holds predecessor
# keys or selectors: 'review' expands to active Review and resolve correctness rows (falling back to
# Invoke-StaticChecks.ps1 and /compile when none matches); absent predecessors are omitted. A Final row (main's
# -StartRound or -CloseRound call) is never a 'review' predecessor. Tail is appended after the after clause. The
# lines open with Dispatch.
function Format-Rows([object[]] $Table, [string] $Dispatch = $startDispatch) {
	$rows = @($Table | Where-Object { $_.When })
	$activeKeySet = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
	$activeReviewKeys = [Collections.Generic.List[string]]::new()
	foreach ($row in $rows) {
		$key = $row.Name
		[void] $activeKeySet.Add($key)
		if ($row.Step -ceq $review -and -not $row.ContainsKey('Final')) { $activeReviewKeys.Add($key) }
	}
	$resolve = {
		param([string] $RowKey, [string[]] $Candidates)
		$seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
		return @($Candidates | Where-Object { $_ -cne $RowKey -and $activeKeySet.Contains($_) -and $seen.Add($_) })
	}
	$lines = [Collections.Generic.List[string]]::new()
	$lines.Add($Dispatch)
	$step = ''
	foreach ($row in $rows) {
		if ($row.Step -cne $step) {
			$step = $row.Step
			$lines.Add($step)
		}
		$rowKey = $row.Name
		$candidates = @(foreach ($dep in $row.After) {
			if ($dep -ceq 'review') { $activeReviewKeys }
			else { $dep }
		})
		$resolvedKeys = @(& $resolve $rowKey $candidates)
		if ($resolvedKeys.Count -eq 0 -and ($row.After -ccontains 'review')) {
			$resolvedKeys = @(& $resolve $rowKey @('Invoke-StaticChecks.ps1', '/compile'))
		}
		$waits = @($resolvedKeys | ForEach-Object {
			if ($afterLabels.ContainsKey($_)) { $afterLabels[$_] } else { $_ }
		})
		$label = (@($row.Role, $row.Name, $row.Mode) | Where-Object { $_ }) -join ' '
		$line = "- ${label}: $($row.Scope)"
		if ($waits.Count -gt 0) { $line += "; after $($waits -join ', ')" }
		if ($row.ContainsKey('Tail')) { $line += $row.Tail }
		$lines.Add($line)
	}
	return , $lines
}

# The review rows of a round and its close row, each review row naming the snapshot it reads; /external-skill-creator
# prints one row per changed package.
function Get-RoundLines([object] $Plan, [string] $Snapshot, [object[]] $PrivateProjects = @(), [string] $Dispatch = $startDispatch) {
	$tail = "; Head $Snapshot"
	foreach ($project in @($PrivateProjects)) {
		$pSha = if ($project.PSObject.Properties['Commit']) { $project.Commit } else { $project.Snapshot }
		$tail += ", $($project.Name) head $pSha"
	}
	$printed = @($reviewRows.Keys | Where-Object { $Plan.Keys -ccontains $_ })
	$packages = @($Plan.SkillPackages | ForEach-Object { "Path $_" }) -join ', '
	$table = [Collections.Generic.List[object]]::new()
	foreach ($key in $printed) {
		$row = $reviewRows[$key]
		$scope = $row.First
		if ($Plan.IncrementalKeys -ccontains $key -and $inventoryReviewKeys -ccontains $key) { $scope += '; -SinceLastRound' }
		$mode = $row.Mode
		if ($key -ceq '/repo-code-review' -and $Plan.OverEngineering) { $scope += "; its implementation handoff is the validator's, or the finder's when the validator is skipped" }
		if ($key -ceq '/coherence-review' -and $Plan.Phase -ceq 'combined') {
			$mode = 'combined mode'
			$carried = @($Plan.Carried) | ForEach-Object { if ($_ -ceq '/external-skill-creator') { "$($carriedLabels[$_]) ($packages)" } else { $carriedLabels[$_] } }
			if ($Plan.Carried.Count -gt 0) { $scope += "; also carries: $($carried -join ', ')" }
		}
		$after = if ($key -ceq '/adversarial-review') { [string[]] @($printed | Where-Object { $_ -cne $key }) } else { [string[]] @() }
		$scopes = if ($key -ceq '/external-skill-creator') { @($Plan.SkillPackages | ForEach-Object { "$scope $_" }) } else { @($scope) }
		foreach ($rowScope in $scopes) { $table.Add(@{ Step = $row.Step; When = $true; Role = $row.Role; Name = $key; Mode = $mode; Scope = $rowScope; After = $after; Tail = $tail }) }
	}
	$template = (@($printed) | ForEach-Object { "$_=<severity>" }) -join ','
	$table.Add(@{ Step = $review; When = $true; Role = 'main'; Name = '-CloseRound'; Mode = ''; After = [string[]] $printed; Final = $true
		Scope = "pwsh -NoProfile -NonInteractive -File .agents/scripts/Get-ChangeWorkflowSteps.ps1 -RepositoryRoot . -CloseRound -Head $Snapshot -Results '$template'"
		Tail = "; First wait for every printed review row's handoff (a running worker has none yet), replacing a worker only by " +
			'.agents/references/subagent-reporting.md ## Whether a worker is still running, and interruption. ' +
			'Decide every finding of this -Head, user questions and /verify-external-claims verdicts included. ' +
			'A BLOCKED review, or one whose Residuals name an incomplete trace, has no result yet: ' +
			"get a BLOCKED review's missing evidence by the subagent-reporting.md ## Handoffs Status route and dispatch it again at this -Head, " +
			'dispatch an incomplete-trace review again at this -Head, and fill -Results only once every printed review has a finished handoff. ' +
			'Set each <severity> to the highest of none|Low|Medium|High|Critical among the findings main accepted, after regrading, ' +
			'from the PASS or NEEDS_ACTION handoffs at this -Head for its key, or none when main accepted none. ' +
			'The handoff of a /adversarial-review main added at this -Head is one of them: ' +
			'wait for it, and append ,/adversarial-review=<severity> to the quoted value when it lacks that key. ' +
			'Decide each finding from its returned row without reading cited source, check-output, or diff files directly, ' +
			'delegating any source, check-output, or diff verification still needed to a locator per .agents/references/change-workflow.md ### Resolving Ambiguity.' })
	return Format-Rows ([object[]] $table.ToArray()) $Dispatch
}

$staticChecksSkipSuffix = '; skipped when a passing Invoke-StaticChecks.ps1 -IncludeUntracked run at the current -Baseline and each private project baseline already covers the current working tree (no tracked or untracked file changed since, including in any private project clone)'

function Get-InventoryEntryPaths([object[]] $Entries) {
	$paths = [Collections.Generic.List[string]]::new()
	foreach ($entry in @($Entries)) {
		if ($null -eq $entry) { continue }
		foreach ($path in @($entry.path, $entry.oldPath)) {
			if (-not [string]::IsNullOrEmpty($path)) { $paths.Add([string]$path) }
		}
	}
	return [string[]] $paths.ToArray()
}

function Test-InventoryAutonomousMode([string] $Root, [object] $InventoryDoc) {
	if ($null -eq $InventoryDoc -or $InventoryDoc.status -cne 'pass') { return $false }
	return Test-AgentSessionAutonomousMode $Root (Get-InventoryEntryPaths $InventoryDoc.entries)
}

# The rows of a finished loop: the final edit-interleaved checks, static checks, builds, harness checks, and visual-verification row, and the done line.
function Get-DoneLines([object] $State, [bool] $Autonomous = $false) {
	$visualRow = if ($Autonomous) {
		@{ Step = $acceptance; When = $true; Role = 'main'; Name = 'autonomous visual verification'; Mode = ''; Scope = 'verify visual/rendering acceptance criteria per Projects/AGENTS.md ## Autonomous Project Mode via /agent-harness (or ModelViewer for 3D assets), inspecting screenshots and iterating via /resolve-findings instead of pausing for Visual Studio F5; skipped otherwise or once verified on the current edited tree'; After = @('Invoke-StaticChecks.ps1', '/compile', '/agent-harness') }
	}
	else {
		@{ Step = $acceptance; When = $true; Role = 'main'; Name = 'visual-verification pause'; Mode = ''; Scope = 'pause before /finalize-changes preparation and follow .agents/references/visual-verification.md ## Verification loop steps 3-6 when the change has visual/rendering acceptance criteria per ## When to use; skipped otherwise or once signed off on the current edited tree'; After = @('Invoke-StaticChecks.ps1', '/compile', '/agent-harness') }
	}
	$lines = Format-Rows @(
		$editInterleavedRow
		@{ Step = $preReview; When = $true; Role = 'main'; Name = 'Invoke-StaticChecks.ps1'; Mode = ''; Scope = "-IncludeUntracked$staticChecksSkipSuffix"; After = @('edit-interleaved checks', '/compile') }
		@{ Step = $preReview; When = $true; Role = 'builder'; Name = '/compile'; Mode = ''; Scope = $compileScope; After = @('edit-interleaved checks') }
		@{ Step = $acceptance; When = [bool] $HarnessChecks; Role = 'runner'; Name = '/agent-harness'; Mode = ''; Scope = $runnerScope; After = @('edit-interleaved checks', '/compile') }
		$visualRow
	) $prepareDispatch
	$lines.Add($(if ($null -ne $State.Last) { "Review rounds: done at round $($State.Last.Number)" } else { 'Review rounds: none owed' }))
	return , $lines
}

# The first diagnosis trigger after a favor wrap-up signal failed to stop the churn; from it main asks the user instead
# (or handles clean-core wrap-up autonomously in pure opted-in private-project mode).
$escalationTrigger = 3

function Get-DiagnosisRow([string[]] $Keys, [int] $TriggerCount, [bool] $Autonomous = $false) {
	if ($TriggerCount -ge $escalationTrigger) {
		if ($Autonomous) {
			return @{ Step = $review; When = $Keys.Count -gt 0; Role = 'main'; Name = 'autonomous escalation'; Mode = ''; After = @()
				Scope = "each key named here keeps getting an accepted Critical or High result after the fixes of its earlier rounds in the run: $($Keys -join ', '); " +
					"diagnosis trigger #${TriggerCount}: if the working core is clean, wrap up and defer separable findings or cleanly back out the churning sub-part via " +
					'/create-follow-up-plans without asking; if the working core cannot land cleanly, stop and report to the user per Projects/AGENTS.md ## Autonomous Project Mode ' +
					'before any further /resolve-findings' }
		}
		return @{ Step = $review; When = $Keys.Count -gt 0; Role = 'main'; Name = 'user escalation'; Mode = ''; After = @()
			Scope = "each key named here keeps getting an accepted Critical or High result after the fixes of its earlier rounds in the run: $($Keys -join ', '); " +
				"diagnosis trigger #${TriggerCount}: ask the user, even under standing confirmation, how to proceed per .agents/references/change-workflow.md " +
				"Review and resolve correctness before any further /resolve-findings" }
	}
	$signal = if ($TriggerCount -ge 2) { "; diagnosis trigger #$TriggerCount (favor wrap-up)" } else { "; diagnosis trigger #$TriggerCount (assess deferrals)" }
	return @{ Step = $review; When = $Keys.Count -gt 0; Role = 'implementer'; Name = '/external-diagnose-bug'; Mode = ''; After = @()
		Scope = 'why each key named here keeps getting an accepted Critical or High result after the fixes of its earlier rounds in the run: ' +
			"the symptom is the key's accepted Critical or High findings in those rounds, the failed retest its latest round's result, and " +
			"each earlier /resolve-findings handoff's stated root cause an unproven hypothesis: $($Keys -join ', ')$signal" }
}

# True when the change both triggers worktreecli-self-test and modifies a non-Markdown WorktreeCli build input, so
# Invoke-StaticChecks.ps1 will consume the WorktreeCli candidate build.
function Test-WorktreeCliStaticCheckWait([object[]] $Entries) {
	$triggersSelfTest = $false
	$buildsWorktreeCli = $false
	foreach ($entry in $Entries) {
		foreach ($path in @($entry.path, $entry.oldPath)) {
			if ([string]::IsNullOrEmpty($path)) { continue }
			if (Test-AgentWorktreeCliSelfTestTriggerPath $path) {
				$triggersSelfTest = $true
			}
			if ((($path.StartsWith('Tools/WorktreeCli/', [StringComparison]::OrdinalIgnoreCase) -or
					$path.StartsWith('Tools/ToolCommon/', [StringComparison]::OrdinalIgnoreCase)) -and
					-not $path.EndsWith('.md', [StringComparison]::OrdinalIgnoreCase)) -or
				$path.Equals('Common/ProcessPriority.h', [StringComparison]::OrdinalIgnoreCase) -or
				$path.Equals('Common/Sha256Hasher.h', [StringComparison]::OrdinalIgnoreCase) -or
				$path.Equals('Common/DebugDefines.h', [StringComparison]::OrdinalIgnoreCase)) {
				$buildsWorktreeCli = $true
			}
			if ($triggersSelfTest -and $buildsWorktreeCli) { return $true }
		}
	}
	return $false
}

try {
	$root = [IO.Path]::GetFullPath($RepositoryRoot).TrimEnd('\', '/')

	if ($CloseRound) {
		$state = Get-ReviewRoundState -RepositoryRoot $root -ChainOnly
		if (-not $state.Readable -or -not $state.Open) { Exit-Refused 'no review round is open: the chain does not read or its tip round is closed.' }
		$round = $state.Last
		$headSha = (& git -C $root rev-parse --verify --quiet "$Head^{commit}" 2>$null)
		if ($LASTEXITCODE -ne 0 -or "$headSha".Trim() -cne $round.Snapshot) { Exit-Refused "-Head '$Head' is not round $($round.Number)'s snapshot $($round.Snapshot)." }
		$canonicalSeverities = [Collections.Generic.Dictionary[string, string]]::new([StringComparer]::OrdinalIgnoreCase)
		foreach ($severity in @('none', 'Low', 'Medium', 'High', 'Critical')) { $canonicalSeverities[$severity] = $severity }
		$parsed = [ordered]@{}
		$printedKeys = @($round.Owes | Where-Object { $round.Carried -cnotcontains $_ })
		foreach ($item in ($Results -split ',')) {
			$pair = [regex]::Match($item.Trim(), '^([^=\s]+)=([^=\s]+)$')
			if (-not $pair.Success) { Exit-Refused "malformed -Results entry '$($item.Trim())'; use <key>=<severity>." }
			$key = $pair.Groups[1].Value
			$value = $pair.Groups[2].Value
			$canonical = $null
			if (-not $canonicalSeverities.TryGetValue($value, [ref] $canonical)) { Exit-Refused "result '$value' for $key is outside none|Low|Medium|High|Critical." }
			if ($parsed.Contains($key)) { Exit-Refused "$key has more than one result." }
			if ($printedKeys -cnotcontains $key -and $key -cne '/adversarial-review') { Exit-Refused "round $($round.Number) printed no $key row." }
			$parsed[$key] = $canonical
		}
		$missing = @($printedKeys | Where-Object { -not $parsed.Contains($_) })
		if ($missing.Count -gt 0) { Exit-Refused "round $($round.Number) has no result for $($missing -join ', ')." }
		foreach ($key in $round.Carried) { $parsed[$key] = $parsed['/coherence-review'] }
		$rank = @{ none = 0; Low = 1; Medium = 2; High = 3; Critical = 4 }
		$ordered = @(@($round.Owes) + @($parsed.Keys | Where-Object { $round.Owes -cnotcontains $_ }) | ForEach-Object { [pscustomobject] @{ Key = $_; Severity = $parsed[$_] } })
		$highest = 'none'
		foreach ($result in $ordered) { if ($rank[$result.Severity] -gt $rank[$highest]) { $highest = $result.Severity } }
		$next = if ($highest -cin @('High', 'Critical')) { 'repeat' } elseif ($round.Kind -ceq 'ordinary' -and $highest -cin @('Medium', 'Low')) { 'check' } else { 'done' }
		$tree = (& git -C $root rev-parse --verify "$($round.Snapshot)^{tree}").Trim()
		if ($LASTEXITCODE -ne 0) { throw "could not read the tree of $($round.Snapshot)." }
		$close = New-ReviewRoundCommit $root $tree $round.Snapshot (Format-ReviewRoundCloseMessage $round.Number ([object[]] $ordered) $next)
		if (-not (Update-ReviewRoundRef $root $close $round.Snapshot)) { Exit-Refused 'refs/worktree/review-rounds moved during the close; rerun the step script.' }
		$n = $round.Number
		$except = 'except those the /create-follow-up-plans row files; no dispatch when none is left'
		$citationRule = '; brief each finding or residual a saved review output holds only as <review output path> — <finding ID, or selector of a residual> — ' +
			'<disposition> — <added decision, or none>, with none of its claim, evidence, or remedy text'
		$fixScope = switch ($next) {
			'repeat' { "one dispatch per disjoint file set covering every accepted finding of round $n, all four levels, that needs a change, $except" }
			'check' { "one dispatch per disjoint file set covering every accepted finding of round $n that needs a change, once, for the check pass, $except" }
			default { $null }
		}
		if ($null -ne $fixScope) {
			# The earliest round of the unbroken run of fix-owing closes before this one; a done close or a sync, which
			# changes the engine or a shared private project's Baseline, ends the run.
			$first = $null
			for ($i = $state.Rounds.Count - 2; $i -ge 0; $i--) {
				$earlier = $state.Rounds[$i]
				if ($earlier.Close.Next -ceq 'done' -or $earlier.Baseline -cne $round.Baseline) { break }
				$synced = @($earlier.PrivateProjects.get_Values() | Where-Object { $round.PrivateProjects.Contains($_.Name) -and $round.PrivateProjects[$_.Name].Baseline -cne $_.Baseline })
				if ($synced.Count -gt 0) { break }
				$first = $earlier
			}
			if ($null -ne $first) {
				$pairs = @($first.PrivateProjects.get_Values() | Where-Object { $round.PrivateProjects.Contains($_.Name) } | ForEach-Object { ", and in the $($_.Name) clone git diff $($_.Snapshot) $($round.PrivateProjects[$_.Name].Snapshot)" })
				$fixScope += "; earlier fixes of this run: git diff $($first.Snapshot) $($round.Snapshot)$($pairs -join ''); these ranges may also hold edits " +
					'other than earlier fixes, so only when an item''s site is in an earlier fix in these ranges, undo or rework that fix as conformance, ' +
					'or return PLAN DELTA REQUIRED: yes (defer)'
			}
			$fixScope += $citationRule
		}
		$postCloseState = Get-ReviewRoundState -RepositoryRoot $root -ChainOnly
		# Main's context at which a close favors wrap-up: sessions past it kept fixing until the user stopped them.
		$wrapUpContextTokens = 300000
		# The close is already written, so any measurement failure means no measurement, never a throw.
		$contextTokens = $null
		try {
			Import-Module (Join-Path $PSScriptRoot 'AgentTranscriptCommon.psm1') -Force
			$transcript = $null
			$agy = $false
			$codex = $false
			if (-not [string]::IsNullOrEmpty($env:CLAUDE_CODE_SESSION_ID)) {
				$transcript = Get-ChildItem -Path (Join-Path $env:USERPROFILE ".claude/projects/*/$($env:CLAUDE_CODE_SESSION_ID).jsonl") -File |
					Sort-Object LastWriteTimeUtc | Select-Object -Last 1 -ExpandProperty FullName
			}
			elseif (-not [string]::IsNullOrEmpty($env:ANTIGRAVITY_CONVERSATION_ID)) {
				$resolved = Resolve-AgentAgyTranscriptPath -SessionId $env:ANTIGRAVITY_CONVERSATION_ID
				if ($resolved.Status -ceq 'safe') { $transcript = $resolved.Path; $agy = $true }
			}
			elseif (-not [string]::IsNullOrEmpty($env:CODEX_THREAD_ID)) {
				$transcript = Get-ChildItem -LiteralPath (Join-Path $env:USERPROFILE '.codex/sessions') -Filter "*-$($env:CODEX_THREAD_ID).jsonl" -File -Recurse |
					Sort-Object LastWriteTimeUtc | Select-Object -Last 1 -ExpandProperty FullName
				$codex = $true
			}
			if ($null -ne $transcript) {
				$recordType, $counters = if ($agy) { 'PLANNER_RESPONSE', @('input_tokens', 'cache_read_tokens') }
					elseif ($codex) { 'event_msg', @('input_tokens') }
					else { 'assistant', @('input_tokens', 'cache_read_input_tokens', 'cache_creation_input_tokens') }
				$stream = [IO.FileStream]::new($transcript, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
				try { $transcriptLines = [IO.StreamReader]::new($stream).ReadToEnd() -split "`n" } finally { $stream.Dispose() }
				for ($i = $transcriptLines.Count - 1; $i -ge 0; $i--) {
					if ([string]::IsNullOrWhiteSpace($transcriptLines[$i])) { continue }
					$record = try { ConvertFrom-Json -InputObject $transcriptLines[$i] -NoEnumerate } catch { $null }
					if ((Get-AgentTranscriptField $record 'type') -cne $recordType) { continue }
					$payload = Get-AgentTranscriptField $record 'payload'
					if ($codex -and (Get-AgentTranscriptField $payload 'type') -cne 'token_count') { continue }
					$usage = if ($agy) { if ((Get-AgentTranscriptField $record 'status') -ceq 'DONE') { $record } }
						elseif ($codex) { Get-AgentTranscriptField (Get-AgentTranscriptField $payload 'info') 'last_token_usage' }
						else { Get-AgentTranscriptField (Get-AgentTranscriptField $record 'message') 'usage' }
					# Only Codex's latest token_count record counts, so an invalid one ends the search with no measurement.
					if ($usage -isnot [Management.Automation.PSCustomObject]) { if ($codex) { break } else { continue } }
					$sum = [long] 0
					foreach ($counter in $counters) {
						$value = Get-AgentTranscriptField $usage $counter
						if ($value -isnot [long] -or $value -lt 0) { $sum = $null; break }
						$sum += $value
					}
					$contextTokens = $sum
					break
				}
			}
		}
		catch { $contextTokens = $null }
		$closeInventory = Get-SessionChangeInventory -RepositoryRoot $root -Baseline $round.Baseline -Head $round.Snapshot
		$isAutonomous = Test-InventoryAutonomousMode $root $closeInventory
		$wrapUp = $null -ne $contextTokens -and $contextTokens -ge $wrapUpContextTokens
		$fileScope = "whatever round $n's review handoffs report that .agents/references/change-workflow.md Verify the acceptance table Leftovers sends to /create-follow-up-plans"
		if ($round.Kind -ceq 'check' -and $highest -ceq 'Medium') { $fileScope = "round $n's accepted Medium findings that need a change (filed as Review and resolve correctness separable deferrals), plus $fileScope" }
		$diagnosisRow = Get-DiagnosisRow $postCloseState.DiagnosisKeys $postCloseState.DiagnosisTriggers $isAutonomous
		if ($diagnosisRow.When) { $fileScope += $(if ($diagnosisRow.Role -ceq 'main') { if ($isAutonomous) { ', plus autonomous wrap-up deferrals' } else { ', plus the deferrals the user chooses' } } else { ', plus diagnosis deferrals' }) }
		if ($wrapUp) { $fileScope += ', plus the findings main defers on the context wrap-up' }
		$fileScope += '; skipped when none'
		$wrapUpScope = if ($isAutonomous) {
			"main's context is $contextTokens tokens, at or above the $wrapUpContextTokens-token budget (favor wrap-up): if the working core is clean, wrap up and defer separable leftovers via /create-follow-up-plans without asking; stop and report to the user only if the core cannot land cleanly per Projects/AGENTS.md ## Autonomous Project Mode"
		}
		else {
			"main's context is $contextTokens tokens, at or above the $wrapUpContextTokens-token budget (favor wrap-up): decide per " +
				'.agents/references/change-workflow.md Review and resolve correctness before any further /resolve-findings'
		}
		$wrapUpRow = @{ Step = $review; When = $wrapUp; Role = 'main'; Name = 'context wrap-up'; Mode = ''; After = @($diagnosisRow.Name); Scope = $wrapUpScope }
		if ($round.Kind -ceq 'check' -and $highest -cin @('Medium', 'Low')) { $fileScope += '; accepted Low findings are neither fixed nor filed' }
		$fileScope += '; read only /create-follow-up-plans ## Inputs for the brief; the worker applies ## When to use' + $citationRule
		$lines = [Collections.Generic.List[string]]::new()
		$lines.Add("round $n closed: $next")
		$lines.AddRange((Format-Rows @(
			$diagnosisRow
			$wrapUpRow
			@{ Step = $review; When = $null -ne $fixScope; Role = 'implementer'; Name = '/resolve-findings'; Mode = ''; Scope = $fixScope; After = @($diagnosisRow.Name, $wrapUpRow.Name) }
			@{ Step = $review; When = $true; Role = 'implementer'; Name = '/create-follow-up-plans'; Mode = ''; Scope = $fileScope; After = @($diagnosisRow.Name, $wrapUpRow.Name) }
			@{ Step = $review; When = $true; Role = 'main'; Name = 'Get-ChangeWorkflowSteps.ps1'; Mode = ''; After = @($diagnosisRow.Name, $wrapUpRow.Name, '/resolve-findings', '/create-follow-up-plans')
				Scope = "rerun this script's default run with the current -Baseline, -Tier, and switches, adding -HarnessChecks when an accepted finding's " +
					"remedy is a non-edit-interleaved harness check, and, when an accepted finding's remedy is an edit-interleaved check, first recording " +
					'it as an execution-card criterion via a /prepare-change card update (per /compile ## Purpose) and passing -EditInterleavedChecks; ' +
					"a finding whose remedy is a build or the static checks goes to that run's /compile or Invoke-StaticChecks.ps1 row, and one " +
					'whose remedy is an edit-interleaved check or a harness check to the next row of its kind a run prints' }
		)))
		Exit-Printed ([string[]] $lines.ToArray())
	}

	$compileScope = 'one dispatch per Build required handoff that names a target, plus one per target an accepted finding names as its build ' +
		'remedy that no later build has covered, even when no handoff names it; none when neither names one'
	if ($HarnessChecks) {
		$compileScope += '; plus a post-edit build covering the scenario''s project, executables, and configuration per ' +
			'/agent-harness ## Inputs (brief states the /agent-harness trigger of /compile ## Inputs), even when no handoff names a target'
	}
	$editInterleavedScope = "each active-stage check named in the latest card-emitting planner handoff's Edit-interleaved checks on the " +
		'edited tree (execution-card criteria only per /compile ## Purpose), cited by <snapshot path> ## Execution card and criterion ID with ' +
		'main reading no card check (a check marked before the first edit runs only its edited-tree part, taking its unedited-tree result from ' +
		'the brief keyed by its Pre-edit checks criterion ID); brief supplies /compile ## Inputs for inline builds, and implementer runs those ' +
		'builds (/compile ## Purpose and ## Handoff run-as-evidence) and any /agent-harness steps inline per /agent-harness ## Handoff ' +
		'run-as-evidence, restores temporary edits before returning, and reports Build required for any target whose build or pack output a ' +
		'temporary edit left stale'
	$editInterleavedRow = @{ Step = $preReview; When = [bool] $EditInterleavedChecks; Role = 'implementer'; Name = 'edit-interleaved checks'; Mode = ''; Scope = $editInterleavedScope; After = @('/update-affected-code', '/update-vcxproj', '/code-style-review') }
	$runnerScope = 'every non-deferred /agent-harness check on the execution card that /agent-harness ## Inputs takes ' +
		'(excluding edit-interleaved checks, which route to implementer via -EditInterleavedChecks per /compile ## Purpose) on the ' +
		"edited tree, cited in the card form /agent-harness ## Inputs defines with no step sequence of the brief's own, main reading " +
		'no card check: a check marked before the first edit runs only its edited-tree part, taking its unedited-tree result from ' +
		'the brief, where main supplies the pre-edit observed value or a readable evidence path and selector, keyed by its ' +
		'Pre-edit checks criterion ID, and one observing only the unedited tree (a pre-change red run or baseline run) does not run ' +
		'again; plus each non-edit-interleaved harness check an accepted review finding names as its remedy that the card lacks and ' +
		'the harness rules of .agents/references/execution-card.md ## Template allow, on the edited tree, briefed as the numbered ' +
		'step sequence /agent-harness ## Inputs defines, written from that finding; once a run of these checks has returned, only ' +
		'these run again, with no dispatch when none is left: the checks it left failed or blocked, a process check that failed ' +
		'outside any criterion, and the checks whose observed result a later edit can change (for a sync, as the ' +
		'.agents/references/change-workflow.md Step 4 reuse bullet decides), the brief naming card checks by criterion ID and giving ' +
		"the process check as a step sequence like a finding's check"
	if ($Landing) { $runnerScope += '; before /finalize-changes' }

	if ($StartRound) {
		# One read of the ref: the round planned from it and the compare-and-swap from its Tip.
		$chain = Get-ReviewRoundState -RepositoryRoot $root -ChainOnly
		if ($chain.Open) { Exit-Refused "round $($chain.Last.Number) is open; close it with the -CloseRound row a default run prints." }
		$behind = Get-SessionSyncRequirement -RepositoryRoot $root
		if ($null -ne $behind -and $null -ne $behind.Failure) { Exit-Refused $behind.Failure }
		if ($null -eq $behind -or $behind.Reasons.Count -eq 0) {
			if ($null -ne $behind) {
				$resolvedBaseline = "$(& git -C $root rev-parse --verify --quiet "$Baseline^{commit}" 2>$null)".Trim()
				if ($resolvedBaseline -cne $behind.Baseline) { Exit-Refused "-Baseline '$Baseline' is not the session baseline $($behind.Baseline); rerun the default run with -Baseline $($behind.Baseline)." }
			}
			$engineOld = $chain.Tip
			$parent = $null
			if ($chain.Readable) { $parent = $chain.Last.Close.Commit }
			else {
				$parent = "$(& git -C $root rev-parse --verify 'HEAD^{commit}')".Trim()
				if ($LASTEXITCODE -ne 0) { throw 'could not resolve HEAD.' }
			}
			$privateSnapshots = @(New-ReviewRoundPrivateProjectSnapshots $root $chain.Number)
			$tree = New-ReviewRoundTree $root
			# The diffs are taken against the frozen tree before its message, which names the owed keys, is final.
			$provisional = New-ReviewRoundCommit $root $tree $parent (Format-ReviewRoundSnapshotMessage $chain.Number $Baseline 'code' 'ordinary' $Tier @() $privateSnapshots)
			$state = Get-ReviewRoundState -RepositoryRoot $root -Chain $chain -Baseline $Baseline -Head $provisional -Tier $Tier -Landing:$Landing -FrozenPrivateProjects $privateSnapshots
			if ($null -ne $state.Failure) { Exit-Refused $state.Failure }
			if ($state.Plan.Done) {
				$doneInventory = if ($null -eq $state.Last) { $state.Plan.DB } else { Get-SessionChangeInventory -RepositoryRoot $root -Baseline $Baseline -Head $provisional -FrozenPrivateProjects $privateSnapshots }
				Exit-Printed ([string[]] (Get-DoneLines $state (Test-InventoryAutonomousMode $root $doneInventory)).ToArray())
			}
			$plan = $state.Plan
			# The inventory's resolved baseline, the lowercase form the chain reader accepts.
			$snapshot = New-ReviewRoundCommit $root $tree $parent (Format-ReviewRoundSnapshotMessage $chain.Number $plan.DB.baselineSha $plan.Phase $plan.Kind $Tier ([string[]] (@($plan.Keys) + @($plan.Carried))) $privateSnapshots)
			foreach ($p in $privateSnapshots) {
				if (-not (Update-ReviewRoundRef $p.Root $p.Commit $p.Old)) { Exit-Refused "the $($p.Name) clone's refs/worktree/review-rounds moved during the freeze; rerun -StartRound." }
			}
			if (-not (Update-ReviewRoundRef $root $snapshot $engineOld)) { Exit-Refused 'refs/worktree/review-rounds moved during the freeze; rerun -StartRound.' }
			Exit-Printed ([string[]] (Get-RoundLines $plan $snapshot $privateSnapshots).ToArray())
		}
	}

	$state = Get-ReviewRoundState -RepositoryRoot $root -Baseline $Baseline -Tier $Tier -Landing:$Landing
	if ($null -ne $state.Failure) { Exit-Refused $state.Failure }
	if ($state.Open) { Exit-Printed ([string[]] (Get-RoundLines $state.Plan $state.Last.Snapshot @($state.Last.PrivateProjects.get_Values()) $openDispatch).ToArray()) }
	if ($state.Plan.Done) {
		$doneInventory = if ($null -eq $state.Last) { $state.Plan.DB } else { Get-SessionChangeInventory -RepositoryRoot $root -Baseline $Baseline -IncludeUntracked }
		Exit-Printed ([string[]] (Get-DoneLines $state (Test-InventoryAutonomousMode $root $doneInventory)).ToArray())
	}
	$plan = $state.Plan
	if (-not $StartRound) {
		# Invoke-StaticChecks.ps1 and Get-SessionSyncRequirement inspect the full session baseline diff,
		# so evaluate full-session entries even during a review retest where $plan.DB holds only changes
		# since the last snapshot.
		$sessionEntries = if ($null -eq $state.Last) {
			@($plan.DB.entries)
		}
		else {
			$fullSessionDoc = Get-SessionChangeInventory -RepositoryRoot $root -Baseline $Baseline -IncludeUntracked
			if ($null -eq $fullSessionDoc -or $fullSessionDoc.status -cne 'pass') {
				$reason = if ($null -ne $fullSessionDoc) { "$($fullSessionDoc.code): $($fullSessionDoc.message)" } else { 'no result returned' }
				Exit-Refused "the session change inventory did not pass: $reason"
			}
			@($fullSessionDoc.entries)
		}
		$behind = Get-SessionSyncRequirement -RepositoryRoot $root -SessionEntries $sessionEntries -SessionEntriesBaseline $plan.DB.baselineSha
		if ($null -ne $behind -and $null -ne $behind.Failure) { Exit-Refused $behind.Failure }
	}
	if ($null -ne $behind -and $behind.Reasons.Count -gt 0) {
		Exit-Printed ([string[]] (Format-Rows @(
			@{ Step = $review; When = $true; Role = 'main'; Name = 'Repair-SessionForkPoint.ps1'; Mode = ''; After = @()
				Scope = "pwsh -NoProfile -NonInteractive -File .agents/scripts/Repair-SessionForkPoint.ps1 -Advance -Baseline $Baseline from the session worktree root, because $($behind.Reasons -join '; '); " +
					'on a non-zero exit, instead of running it again, dispatch an implementer with the full message it returned, ' +
					'to follow the recovery guidance named there and report baseline; then rerun this script with the reported baseline as -Baseline' }
		)).ToArray())
	}

	$t = $plan.DB.triggers
	$afterDone = $null -eq $state.Last -or $state.Last.Close.Next -ceq 'done'
	$vcxprojScope = (@($t.vcxprojCandidates) | ForEach-Object { "$($_.path) ($($_.reason))" }) -join ', '

	$waitsForWorktreeCliBuild = Test-WorktreeCliStaticCheckWait $sessionEntries
	$staticChecksScope = if ($waitsForWorktreeCliBuild) { "-IncludeUntracked; wait only for the WorktreeCli candidate /compile (other target builds run in parallel)$staticChecksSkipSuffix" } else { "-IncludeUntracked$staticChecksSkipSuffix" }
	$staticChecksAfter = if ($waitsForWorktreeCliBuild) { @('/update-affected-code', '/code-style-review', '/update-vcxproj', 'edit-interleaved checks', '/compile') } else { @('/update-affected-code', '/code-style-review', '/update-vcxproj', 'edit-interleaved checks') }

	$runsAcceptance = $plan.Phase -ceq 'acceptance' -or $plan.Carried -ccontains '/verify-acceptance'
	$editInterleavedRow.When = $EditInterleavedChecks -and $runsAcceptance

	# The prepare rows in strict topological order (every declared edge points from an earlier row to a later row).
	$table = @(
		@{ Step = $implement; When = $t.updateAffectedCode -and $afterDone; Role = 'implementer'; Name = '/update-affected-code'; Mode = ''; Scope = "the slices' changed C++ and GLSL"; After = @() }
		@{ Step = $preReview; When = $t.updateVcxproj; Role = 'mechanic'; Name = '/update-vcxproj'; Mode = ''; Scope = $vcxprojScope; After = @('/update-affected-code') }
		@{ Step = $preReview; When = $t.codeStyleReview; Role = 'mechanic'; Name = '/code-style-review'; Mode = ''; Scope = 'changed C++'; After = @('/update-affected-code', '/update-vcxproj') }
		$editInterleavedRow
		@{ Step = $preReview; When = $true; Role = 'builder'; Name = '/compile'; Mode = ''; Scope = $compileScope; After = @('/update-affected-code', '/code-style-review', '/update-vcxproj', 'edit-interleaved checks') }
		@{ Step = $preReview; When = $true; Role = 'main'; Name = 'Invoke-StaticChecks.ps1'; Mode = ''; Scope = $staticChecksScope; After = $staticChecksAfter }
		@{ Step = $review; When = $t.overEngineeringReview; Role = 'fresh reviewer'; Name = '/over-engineering-review finder'; Mode = ''; Scope = 'changed cpp-class files'; After = @('/compile') }
		@{ Step = $review; When = $t.overEngineeringReview; Role = 'fresh implementer'; Name = '/over-engineering-review validator'; Mode = ''
			Scope = "the finder's removal candidates; skipped when it returns none"; After = @('Invoke-StaticChecks.ps1', '/over-engineering-review finder') }
		@{ Step = $cleanup; When = $plan.Phase -ceq 'words' -and $plan.DW.triggers.updateClaudeDocs; Role = 'implementer'; Name = '/update-claude-docs'; Mode = ''; Scope = 'changed C++ and GLSL'; After = @('review') }
		@{ Step = $acceptance; When = $HarnessChecks -and $runsAcceptance; Role = 'runner'; Name = '/agent-harness'; Mode = ''; Scope = $runnerScope; After = @('edit-interleaved checks', '/compile') }
	)
	$command = "pwsh -NoProfile -NonInteractive -File .agents/scripts/Get-ChangeWorkflowSteps.ps1 -RepositoryRoot . -Baseline $Baseline -Tier $Tier"
	if ($Landing) { $command += ' -Landing' }
	if ($HarnessChecks) { $command += ' -HarnessChecks' }
	if ($EditInterleavedChecks) { $command += ' -EditInterleavedChecks' }
	$table += @{ Step = $review; When = $true; Role = 'main'; Name = '-StartRound'; Mode = ''; Scope = "$command -StartRound"; After = [string[]] @($table | ForEach-Object { $_.Name }); Final = $true }
	Exit-Printed ([string[]] (Format-Rows $table $prepareDispatch).ToArray())
}
catch {
	if ($_.Exception.Data['Refused'] -eq $true) { Exit-Refused "$($_.Exception.Message) Have an implementer finish or abort the Git operation, or resolve each unmerged path and mark it resolved, then rerun -StartRound." }
	Write-Stderr "$($_.Exception.Message)"
	exit 1
}
