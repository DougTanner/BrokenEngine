<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-31T22:59:44.853Z","dependsOn":[],"tier":2} -->
# Keep harness recovery from stopping a live session's Git Bash scripts

## Context

Release-only recovery cleans up after a harness run that was stopped. Its step
43 stops the claim and launch scripts that run left in the worktree, and it must
not stop a script of another live agent CLI. It cannot keep that rule for a
script started from Claude Code's Bash tool, which runs Git Bash: no agent CLI
is found above such a script, so recovery treats it as left over.

Confirmed in the code of `.agents/scripts/AgentScriptCommon.psm1`:

- `Get-AgentCliAncestor` (`:1057-1065`) walks up through PowerShell's `Parent`
  and returns `$null` when the walk ends before an agent CLI.
- `Stop-AgentHarnessOrphanScriptProcesses` (`:1190-1224`) skips a candidate
  only when an agent CLI was found and it is not the caller's own (`:1203`). A
  candidate with none found is stopped.
- `.agents/skills/agent-harness/references/worker.md` step 43 calls that
  function for `Invoke-HarnessClaim.ps1` and `Invoke-HarnessLaunch.ps1`. The
  rule was first written for claim scripts and now covers launch scripts too.

Observed on 2026-12-31, in one live Claude Code session:

- A `pwsh` started from the PowerShell tool found the session's `claude` process
  above it. A `pwsh` started from the Bash tool got `$null`: its chain was
  `pwsh`, then `sh`, and the parent PID Windows recorded for that `sh` no longer
  ran.
- A sleeping stand-in named `Invoke-HarnessLaunch.ps1` was started with
  `Start-Process` by a script that ran from the Bash tool. A call with an empty
  `-OwnAgentCli`, which stands for a recovery that is not the script's own
  session, stopped it while its `claude` process was live. The same check from
  the PowerShell tool left it running.

Not observed: a real recovery stopping a live run this way. It needs a second
agent CLI working in the same worktree, because scripts of other worktrees are
never matched.

Not confirmed: why the parent of that `sh` is gone, whether it always is, and
which other fact still ties the script to its live agent CLI.

Originating gap: a leftover found while landing the change that made step 43
stop launch scripts. How an agent CLI is found above a script was outside that
change.

## Design

First confirm the root cause with `/external-diagnose-bug`, using only scripts
that sleep. Establish where the parent chain breaks below the Bash tool, for a
foreground call and for one moved to the background, and find a fact that names
the live agent CLI of such a script.

Then make the smallest fix inside `## In scope`. The author recommends teaching
`Get-AgentCliAncestor` to use that fact, because every caller then agrees on the
owner.

A missing agent CLI alone cannot decide it. A script whose starting shell exited
gives the same `$null`, and step 43 exists to stop scripts like that. Skipping
every candidate without an agent CLI would therefore leave real leftovers
running, so it is not a fix.

If no reliable fact exists, or the fix lies outside `## In scope`, such as in the
harness scripts themselves, bring the finding back for re-planning.

## Critical files

- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/skills/agent-harness/references/worker.md`

## In scope

- The root-cause investigation `## Design` states.
- `AgentScriptCommon.psm1`: `Get-AgentCliAncestor`, and the agent CLI test in
  `Stop-AgentHarnessOrphanScriptProcesses`, with the comments above both.
- `worker.md` `#### Release-only recovery`, step 43, only words or arguments the
  fix makes untrue.

## Out of scope

- Which scripts step 43 lists, and `Get-AgentHarnessScriptProcesses`.
- Steps 44-46, `Resolve-AgentHarnessRecoveryHolder`, and which locks recovery
  may free.
- `Invoke-HarnessClaim.ps1`, `Invoke-HarnessLaunch.ps1`, and
  `Invoke-NormalLaunch.ps1`.
- Other effects of running repository scripts from Git Bash.

## Risk triggers and invariants

Tier 2: one subsystem's tool behavior (`.agents/references/risk-tiers.md`).
`Invoke-HarnessClaim.ps1` (`:303-305`) also records the result of
`Get-AgentCliAncestor` as the lock's holder. A fix there makes a claim run from
Git Bash record its live agent CLI, where it records none today. Step 44 then
also leaves that lock alone: `Resolve-AgentHarnessRecoveryHolder` (`:1265-1279`)
answers `'recover'` for a holder of the same worktree that records no process.
The rules that judge a holder stay as they are; derive the tier again if they
would change.

- Recovery stops no script of another worktree or of another live agent CLI.
- Recovery still stops a leftover script of its own agent CLI, and one whose
  agent CLI ended.
- Recovery stops no launch the user asked for.
- A process is never named as an agent CLI from a reused PID.

## Acceptance criteria

Use sleeping stand-ins named `Invoke-HarnessLaunch.ps1` and
`Invoke-HarnessClaim.ps1`, started with a made-up absolute `-RepositoryRoot`
unique to the run (and `-Session` for the claim), and pass that path to the stop
call so no real script can match. No game launch and no harness lock is needed.

1. The investigation states where the chain breaks and which fact names the live
   agent CLI, with the commands that showed both.
2. Started from the Bash tool of a live Claude Code session, both stand-ins get
   that session's agent CLI from `Get-AgentCliAncestor`, and keep running after a
   stop call made as another agent CLI. On the unfixed code the launch stand-in
   is stopped.
3. A stop call made as the stand-ins' own agent CLI stops both and reports their
   PIDs. It also stops a stand-in whose agent CLI has ended.
4. From the PowerShell tool, criteria 2 and 3 hold too, as they do today.
5. The static-checks runner, invoked as the Run targeted pre-review checks step
   in `.agents/references/change-workflow.md` documents it, reports every row
   the change triggers passing.

## Notes

- Line numbers are from the time of writing. The named function or step decides.
