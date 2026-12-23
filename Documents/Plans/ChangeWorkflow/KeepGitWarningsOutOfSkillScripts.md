<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T02:47:46.509Z","dependsOn":[],"tier":2} -->
# Keep Git warnings out of the output three skill scripts parse

## Context

Three skill scripts each have a private `Invoke-Git` helper that runs Git with
`2>&1` and returns both streams. When a command succeeds but Git also prints a
warning, the warning is returned as if it were part of Git's answer, and the
script stops with a misleading error:

- `.agents/skills/next-plan-review/scripts/Find-AgentSessionTranscript.ps1:43-47`
- `.agents/skills/cleanup-worktrees/scripts/cleanup-worktrees.ps1:14-22`
- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetricsHistory.ps1:58-66`

Reproduced from a session worktree with these environment variables, which make
Git print `warning: ignoring unknown core.fsync component 'bogus'` and still
exit 0: `GIT_CONFIG_COUNT=1`, `GIT_CONFIG_KEY_0=core.fsync`,
`GIT_CONFIG_VALUE_0=bogus`.

| Script and arguments | Without the variables | With them |
|---|---|---|
| `Find-AgentSessionTranscript.ps1 -RepositoryRoot <root> -Commit <hash>` | finds the commit and lists candidate transcripts | `finder.setup-error`, "Transcript finder setup or input validation failed." |
| `cleanup-worktrees.ps1 -Preview` | from a session worktree, stops at the intended "must run from the primary checkout" | "cleanup-worktrees must run inside a Git repository" |
| `Invoke-CodeQualityMetricsHistory.ps1 -Mode Contract -RepositoryRoot <root> -BaseCommit <hash>` | exit 0 with the receipt | exit 2, "Git returned an invalid commit identity" |

The callers misread the extra item in these ways:

- `Find-AgentSessionTranscript.ps1:405` takes the first item and calls `Trim`,
  which an `ErrorRecord` does not have.
- `cleanup-worktrees.ps1:197` and `Get-PrimaryState` (`:54-63`) require exactly
  one item.
- `Get-GitSha` (`Invoke-CodeQualityMetricsHistory.ps1:96-100`) takes the first
  item as the commit hash. `Get-NameStatusRecords` (`:184-201`) and
  `Get-CaptureManifest` (`:222-283`) parse every item as a record.

`Invoke-FinalizeLanding.ps1` runs the metrics history script in `Generate` mode
during a landing (`Invoke-HistoryGenerate`, `:208-226`), and `Generate` makes the
same `Get-GitSha` call first, so one Git warning also stops a landing with
`history.generate-failed`.

No caller needs the warning text when the command succeeds. On failure, the
cleanup and metrics scripts report the merged text, and the finder throws a fixed
message.

No ordinary occurrence is recorded; the fault was found by reading code during
work on the shared helper `Invoke-AgentGit`
(`.agents/scripts/AgentScriptCommon.psm1`), which these three scripts do not
call. It predates that work.

## Design

Recommended: in each helper keep the `2>&1` capture and the failure path, and
drop standard error only after the command is known to have succeeded.
PowerShell 7 returns a native program's standard output lines as `String` and
its standard error lines as `ErrorRecord`, so filtering on `[string]` keeps every
standard output line, empty ones included. The helper's exit-code check runs
first, so failure messages stay the same.

- Finder, the `return` statement:
  `return @($output | Where-Object { $_ -is [string] })`.
- Metrics history, the `return` statement:
  `return @($lines | Where-Object { $_ -is [string] })`.
- Cleanup returns the exit code instead of throwing, and its callers put `Output`
  into the failure text. Its `ForEach-Object { $_.ToString() }` also erases the
  type the filter needs. Replace the capture line with:

  ```powershell
  $output = @(& git @Arguments 2>&1)
  if ($LASTEXITCODE -eq 0) { $output = @($output | Where-Object { $_ -is [string] }) }
  ```

  Callers join a failed command's items with `-join`, which renders an
  `ErrorRecord` as the same text as `ToString()`.

A trial of these edits on scratch copies, with the variables set, gave the same
output as without them for the cleanup and metrics commands in the table, and
the finder found the commit again. The cleanup helper still returned exit code
128 and both the warning and `fatal: Needed a single revision` for
`rev-parse --verify nosuchref`.

Dropping the warning, rather than printing it, is recommended because the finder
and metrics scripts write one JSON object to standard output, where
`Write-Warning` from `pwsh -File` would also land.

Replacing the private helpers with `Invoke-AgentGit` is not recommended: the
cleanup helper returns failures instead of throwing, and the finder's fixed
failure message would change.

## Critical files

- `.agents/skills/next-plan-review/scripts/Find-AgentSessionTranscript.ps1`
- `.agents/skills/cleanup-worktrees/scripts/cleanup-worktrees.ps1`
- `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetricsHistory.ps1`

## In scope

- The `return` statement of `Invoke-Git` in `Find-AgentSessionTranscript.ps1`.
- The capture line of `Invoke-Git` in `cleanup-worktrees.ps1`.
- The `return` statement of `Invoke-Git` in
  `Invoke-CodeQualityMetricsHistory.ps1`.

## Out of scope

- The failure behavior of the three helpers: exit codes, exceptions, and message
  text.
- Every caller of the three helpers.
- `Invoke-GitRaw`, `Test-CommitContainedBy`, `Invoke-GitBytes`, and
  `Invoke-ChildJson` in the same scripts.
- `Invoke-AgentGit`, and moving the private helpers onto it.
- What `cleanup-worktrees.ps1` removes or keeps.
- New unit tests.

## Acceptance criteria

Run from a session worktree root. Set the three variables from `## Context` only
in the shell that runs a check.

- `Invoke-CodeQualityMetricsHistory.ps1 -Mode Contract` prints the same receipt
  and exits 0 with and without the variables.
- `Find-AgentSessionTranscript.ps1` reports the same `status`, `code`, and
  `commit` with and without the variables. Its candidate details can differ
  between runs, because live sessions keep writing their transcripts.
- `cleanup-worktrees.ps1 -Preview` stops with the "must run from the primary
  checkout" message with and without the variables. Always pass `-Preview`: the
  script without it deletes worktrees.
- With the variables set, `Get-PrimaryState` and `Get-WorktreeRecords`, loaded
  from the edited `cleanup-worktrees.ps1` without running the script, return the
  same values as without them. The preview above stops before calling either.
- With the variables set, the cleanup helper run with
  `rev-parse --verify nosuchref` still returns a nonzero `ExitCode` and an
  `Output` containing `fatal: Needed a single revision`.

## Notes

- Tier 2: tool behavior of three agent-workflow scripts. The result changes only
  when a successful Git command also writes to standard error. No landing lock,
  claim, receipt format, or cleanup rule changes.
- No engine, build output, determinism, serialization, or wire exposure.
