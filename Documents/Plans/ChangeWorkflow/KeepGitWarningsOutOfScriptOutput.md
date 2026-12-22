<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T18:36:47.685Z","dependsOn":[],"tier":2} -->
# Keep Git warnings out of the output agent scripts parse

## Context

`Invoke-AgentGit` (`.agents/scripts/AgentScriptCommon.psm1:22-26`) is the Git
helper shared by the session, bootstrap, plan, and reset scripts. It runs Git
with `2>&1` and returns everything, so when a command succeeds but Git also
prints a warning, the warning is returned as if it were part of the answer.

Reproduced from a session worktree with these environment variables, which make
Git print a warning and still exit 0: `GIT_CONFIG_COUNT=1`,
`GIT_CONFIG_KEY_0=core.fsync`, `GIT_CONFIG_VALUE_0=bogus`.

- `Invoke-AgentGit @('rev-parse', 'HEAD')` returned two items: an `ErrorRecord`
  holding `warning: ignoring unknown core.fsync component 'bogus'`, then the
  commit hash as a `String`. Without the variables it returned only the hash.
- `Invoke-AgentGit @('status', '--porcelain', '--', <clean path>)` returned one
  item instead of none, so a clean path looks changed.
- `Get-NextPlanContext`
  (`.agents/skills/next-plan/scripts/NextPlanWorkflowCommon.psm1:18`) failed
  with "Git returned no unique repository top-level", before WorktreeCli
  started. `Get-AgentWorktreeGitValue`
  (`.agents/scripts/AgentWorktreeSession.psm1:43-49`) accepts exactly one
  returned item, and the warning is a second one.

The callers misread the extra item in three ways:

- Exactly one item expected: every `Get-AgentWorktreeGitValue` call.
- First item taken: for example
  `.agents/scripts/Provision-WorktreeThirdParty.ps1:161` and
  `.agents/scripts/Repair-SessionForkPoint.ps1:158-160`. An `ErrorRecord` has no
  `Trim` method, so `[0].Trim()` fails.
- Any item means "changed" or "found": for example
  `.agents/scripts/AgentWorktreeSession.psm1:239`, `:263`, and `:291`.

One caller already works around it:
`.agents/scripts/Get-ChangeWorkflowSteps.ps1:353-354` keeps only the strings
from its `ls-remote` call, with a comment saying the helper merges standard
error in.

No caller needs the warning text when the command succeeds: each one parses
standard output or discards the result. The merged text matters only on failure,
where the helper's own `throw` puts it in the exception message that callers
report. No caller matches on that message's Git text.

The fault predates the change during which it was found, which touched only a C++
tool.

## Design

Recommended: keep the `2>&1` capture and the `throw` as they are, and return
only the string items after the exit-code check:

```powershell
return @($output | Where-Object { $_ -is [string] })
```

PowerShell 7 returns a native program's standard output lines as strings and its
standard error lines as `ErrorRecord` objects, so this keeps every standard
output line, including empty ones, and drops only standard error. It is one line
in the shared helper, fixes every caller at once, and keeps the failure message,
with both streams, unchanged. A trial of this line returned only the commit hash
for `rev-parse` and nothing for the clean `status`, under the same variables.

Dropping the warning on success, rather than printing it, is recommended because
several of these scripts write one JSON object to standard output, and
`Write-Warning` from `pwsh -File` would land in that same stream.

Then remove the workaround this makes unnecessary, together with its comment,
which would no longer be true: the `Where-Object { $_ -is [string] }` stage at
`.agents/scripts/Get-ChangeWorkflowSteps.ps1:353-354`. Keep the
`Select-Object -First 1` and the string conversion around it, which handle an
upstream that advertises no matching ref.

## Critical files

- `.agents/scripts/AgentScriptCommon.psm1` — `Invoke-AgentGit`.
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1` — `Get-SessionBehind`.

## In scope

- The `return` statement of `Invoke-AgentGit`.
- The comment and the string filter on the `ls-remote` line of
  `Get-SessionBehind`.

## Out of scope

- The failure path of `Invoke-AgentGit`: its exit-code check and message.
- Any other caller of `Invoke-AgentGit`, including `Get-AgentWorktreeGitValue`,
  whose one-item check is correct once the helper returns only the answer.
- Moving `Invoke-AgentGit` onto `Invoke-AgentProcess`.
- Direct `& git ... 2>&1` calls whose text is used only in a failure message.
- The separate private Git helpers in
  `.agents/skills/next-plan-review/scripts/Find-AgentSessionTranscript.ps1`,
  `.agents/skills/cleanup-worktrees/scripts/cleanup-worktrees.ps1`, and
  `.agents/skills/code-quality-metrics/scripts/Invoke-CodeQualityMetricsHistory.ps1`.
- New unit tests.

## Acceptance criteria

Set the three variables from `## Context` only in the shell that runs a check.

- With the variables set, `Invoke-AgentGit @('rev-parse', 'HEAD')` returns one
  item, the commit hash, and `status --porcelain` on a clean path returns none.
- `Get-NextPlanContext`, called from a session worktree, succeeds with the
  variables set and returns the same values as without them.
- A failing command, `Invoke-AgentGit @('rev-parse', '--verify', 'nosuchref')`,
  still throws a message containing Git's `fatal: Needed a single revision`.
- `worktree list --porcelain -z` through `Invoke-AgentGit` still returns one
  item without the variables.
- `Get-ChangeWorkflowSteps.ps1`, run as its workflow documents, still completes
  in a session worktree that holds a private project clone, so the edited
  `ls-remote` line runs.

## Notes

- Tier 2: tool behavior of one shared script helper. Session bootstrap calls the
  helper, but no lock, claim, stamp, or ordering rule changes; only a successful
  Git command that also prints a warning gives a different result.
- No engine, build output, determinism, serialization, or wire exposure.
