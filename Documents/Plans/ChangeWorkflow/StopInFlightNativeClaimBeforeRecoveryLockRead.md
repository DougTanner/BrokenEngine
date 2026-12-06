<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T18:15:40.208Z","dependsOn":[],"tier":2} -->
# Fix: harness release-only recovery picks the stopped worker's claims and lock by command line, bare PID, and worktree alone

## Context

The agent-harness release-only recovery
(`.agents/skills/agent-harness/references/worker.md`
`#### Release-only recovery`, steps 43 through 46) frees the harness lock left
by this session's own stopped worker. It is instruction text the `runner`
carries out by hand; no script implements it:

- Step 43 stops "every orphaned claim script": each `Win32_Process` whose
  `CommandLine` names `Invoke-HarnessClaim.ps1` and a `-RepositoryRoot` equal
  to the adopted worktree, each by exact PID with `Stop-Process -Id`.
- Step 44 reads `AgentHarness.exe lock status --key default` and frees any
  holder whose record `worktree` is the adopted worktree and whose `session`
  label is not `normal-launch`, at any heartbeat age.
- Steps 45 and 46 shut down the holder's game processes and release the lock
  with its `owner`.

The set of processes step 43 stops, and the holder step 44 frees, are chosen
by command-line text, bare PID, and worktree, not by the stopped worker's own
identity. Four gaps follow, each found by code inspection with no runtime
reproduction:

1. In-flight native claim (root cause not yet confirmed).
   `Invoke-HarnessClaim.ps1` runs each claim attempt as a separate native
   process: its wait loop calls `Invoke-NativeCapture` with
   `lock claim --key <key> --owner <owner> --session <session> --worktree <root>`,
   and `Invoke-NativeCapture` runs `& $FilePath @Arguments`. Microsoft's
   TerminateProcess documentation
   (https://learn.microsoft.com/en-us/windows/win32/procthread/terminating-a-process)
   states that terminating a process does not terminate its child processes.
   Step 43 matches only `Invoke-HarnessClaim.ps1` command lines, so stopping
   the claim script can leave an `AgentHarness.exe lock claim` child running.
   If that child finishes after step 44 reads the record, it takes the lock
   under the stopped invocation's owner token while recovery has already
   ended early, or after step 46 released the lock; no live process then
   holds that token and the next claim from this worktree waits on it. Whether
   PowerShell 7's native invocation leaves the child alive after its parent is
   stopped, and whether it can complete a claim after the read, is unproven.
2. PID reuse. Step 43 stops by a PID taken from the `Win32_Process` query.
   After the last handle to an exited process closes, Windows can reuse its PID
   for an unrelated process
   (https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/ns-processthreadsapi-process_information),
   so an orphan that exits between the query and `Stop-Process -Id` can leave
   that PID to an unrelated process, which is then stopped.
3. Wrapper and foreign matches. A command-line substring match also matches a
   shell whose own command line carries the claim call, such as a
   `pwsh -Command` wrapper around the documented `pwsh -NoProfile -File ...`
   invocation; a `normal-launch` claim the user's Normal launch
   (`.agents/skills/agent-harness/references/launch.md` `## Normal launch`) is
   waiting in; and a claim of another agent CLI attached to the same worktree.
   Step 44 treats a `normal-launch` holder as foreign, yet step 43 stops that
   label's claims.
4. Token-free holder check. Step 44's ownership test is worktree and label
   only, so a lock a second agent CLI attached to the same worktree holds,
   fresh or not, is freed and its game processes are shut down. The lock
   record's `session` now carries `|<pid>|<start>` of the claimant's agent CLI
   process (`Invoke-HarnessClaim.ps1` builds it from `Get-AgentCliAncestor`,
   and `Split-AgentHarnessSession` in `.agents/scripts/AgentScriptCommon.psm1`
   parses it), which recovery does not use.

`Get-AgentHarnessClaimProcesses` (`.agents/scripts/AgentScriptCommon.psm1`)
already lists, for one worktree, both `Invoke-HarnessClaim.ps1` and
`AgentHarness.exe lock claim` processes by command line, returning
`ProcessId`, `Name`, and `Label` and leaving out the caller and its ancestors;
the claim script's `-LostClaim` path uses it. It matches a command line that
merely contains the claim script name, so it carries gap 3's wrapper match,
and it returns no process start time. Three more facts about it bear on this
Plan:

- Lost-receipt discovery depends on its full list. `Invoke-HarnessClaim.ps1`
  `-LostClaim` keeps the listed claims whose `Label` equals its own
  `-Session` and ends with `claim.lost-uncertain` while one runs, and
  `.agents/skills/agent-harness/references/launch.md` `## Normal launch`
  runs that recovery with label `normal-launch`. A helper that stops listing
  `normal-launch` claims would let a Normal-launch lost-receipt retry wait
  beside its own still-running claim.
- It decodes doubled apostrophes in every captured argument. Its value pattern
  captures a double-quoted, single-quoted, or bare argument, and it applies
  `-replace "''", "'"` to whichever matched, for both the worktree path and
  the `-Session` value. Only a PowerShell single-quoted literal doubles an
  apostrophe, so a label or path holding a literal `''` inside a double-quoted
  or bare argument (such as the quoting PowerShell gives a native
  `AgentHarness.exe lock claim` argument) decodes to a different value. A
  read-only probe decoded the label `renderer''s-check` as `renderer's-check`,
  so `-LostClaim` skipped that running claim and could wait instead of ending
  with `claim.lost-uncertain`. A claim left held then goes stale under this
  CLI and ends at `claim.own-session-stranded`, a user stop; no foreign lock
  is released, since `-LostClaim` releases only `--owner` `-LostOwner`.
- Its `Name` field has no current reader: the `-LostClaim` path reads only
  `Label` and `ProcessId`.

Originating gap: Change Workflow Review and resolve correctness of the
harness-claim live-owner change, rounds 2 and 3 (adversarial review findings
on recovery process identity and its residual on token-free recovery). That
change's scripted recovery was backed out, so these gaps sit in the baseline
recovery prose, which had the same steps 43 and 44 at baseline
`ac45fe3bb10745228af685ef65db878fbae0e962`: they are pre-existing and were
outside that change's approved scope. The helper facts above, the step 44
findings below, and the two acceptance corrections came from that change's
round 4 reviews (adversarial, coherence, and progressive-disclosure), deferred
at its wrap-up; the helper's lost-receipt use was new in that change and
baseline `d2d7902ff23735ca1cbc7a22a6ad7bc5f5322f2f` had no lost-receipt
handling, so none of them is a regression against that baseline.

Two step 44 findings also sit in this Plan's region:

- The opening paragraph defines a `session` label as the text before any
  `|<pid>|<start>` suffix, as `Split-AgentHarnessSession` parses it, but step
  44's bullets compare "the `session` label" without naming that helper, so a
  runner ignoring the definition could read `normal-launch|<pid>|<start>` as
  not `normal-launch` and free a Normal-launch holder.
- The step 44 holder lookup has the reader parse `lock status`, compare
  canonical worktrees, and apply the label test by hand, repeating the opening
  paragraph, where a program can decide it.

## Design

This Plan carries an investigation portion for gap 1
(`Documents/Plans/AGENTS.md` `## Plan files`); gaps 2 through 4 are confirmed
by inspection of the recovery steps above.

1. Confirm gap 1's root cause first with `/external-diagnose-bug`: show
   whether a `lock claim` child of a stopped `Invoke-HarnessClaim.ps1`
   survives its parent and can write the lock record after step 44 reads it.
   Record a disproof and drop only gap 1's part of the fix.
2. The author recommends making step 43 list candidates with
   `Get-AgentHarnessClaimProcesses` (imported with
   `Import-Module ./.agents/scripts/AgentScriptCommon.psm1`) instead of its own
   query, after these changes to that function:
   - Match a process only by its own invocation: a `pwsh` or `powershell`
     process whose `-File` argument names `Invoke-HarnessClaim.ps1`, or an
     `AgentHarness.exe` process running `lock claim`, never a shell whose
     command line merely contains that text (gap 3). Keep listing claims of
     every label, `normal-launch` included, for lost-receipt discovery.
   - Decode doubled apostrophes only in a single-quoted capture, leaving a
     double-quoted or bare argument as written, for both the worktree path
     and the `-Session` value.
   - Return each process's start time, read in the same query
     (`Win32_Process.CreationDate`), so a caller can verify identity before a
     stop (gap 2). `-LostClaim` keeps its current use and ignores the field.
   - Keep `Name` only if step 43 reads it to tell a claim script from a
     native `lock claim` process; otherwise remove it.
3. Step 43 then stops, by exact PID, each listed process whose label is not
   `normal-launch` (the label exclusion applies to step 43's stop candidates,
   not to the helper's list) and whose `Get-AgentCliAncestor` is either this
   run's own
   agent CLI or `$null` (an orphan whose parent chain ended), including
   `AgentHarness.exe lock claim` processes once step 1 confirms gap 1. Before
   each stop it opens the PID with `Get-Process -Id`, compares that object's
   `StartTime` with the listed start time, and calls `Kill()` and
   `WaitForExit()` on that same object; a mismatch means the orphan already
   exited, so nothing is stopped. All stops finish before step 44 reads the
   record.
4. Step 44 frees a holder only when, beyond today's worktree and label tests,
   its `session` (parsed by `Split-AgentHarnessSession`) records no agent CLI
   process, or records this run's own agent CLI, or records one that
   `Test-AgentClaimProcessLive` reports ended. A holder recorded under another
   live agent CLI is an early exit (gap 4). Step 43 can already have stopped
   the stopped worker's own verified orphans, which may have been waiting
   behind that holder; the early exit leaves the holder, its game processes,
   and its claim processes untouched. The author recommends one
   `AgentScriptCommon.psm1` helper that reads the `lock status` output and
   returns the retained `owner` or the early-exit reason, comparing the label
   it takes from `Split-AgentHarnessSession`, so step 44 calls it instead of
   restating the worktree, label, and liveness tests in prose.
5. A fix that needs a change to `AgentHarness.exe` lock semantics or record
   format, to `Tools/ToolCommon`, or to `Invoke-HarnessClaim.ps1` is outside
   this boundary: surface it for re-planning instead of widening scope.

## Critical files

- `.agents/skills/agent-harness/references/worker.md`
- `.agents/scripts/AgentScriptCommon.psm1`

## In scope

- Root-cause investigation of gap 1 in `## Context`.
- `Get-AgentHarnessClaimProcesses` in `.agents/scripts/AgentScriptCommon.psm1`:
  its process match, its argument decoding, and its returned fields.
- One new `AgentScriptCommon.psm1` helper for the step 44 holder lookup, if
  the implementer takes Design step 4's recommendation.
- `.agents/skills/agent-harness/references/worker.md`
  `#### Release-only recovery`: the section's opening ownership paragraph and
  steps 43 and 44 (which processes are stopped, how each stop verifies
  identity, their order against the `lock status` read, and which holder is
  freed).

## Out of scope

- `AgentHarness.exe` and `Tools/ToolCommon` lock commands, record format, and
  metadata.
- `Invoke-HarnessClaim.ps1`, its result codes, and its `-LostClaim` routing.
- Steps 45 and 46, takeover steps 11 through 15, and `launch.md`.
- Automatic recovery of a lock stranded under the session's own agent CLI
  (`claim.own-session-stranded`), which stays a user stop.

## Risk tier and invariants

Tier 2, trigger: one subsystem's tool behavior (agent-harness release-only
recovery prose and its shared `AgentScriptCommon.psm1` helpers, including
the process listing `-LostClaim` also reads); no determinism, wire,
serialization, threading, or trust-boundary surface. A change to
`AgentHarness.exe` lock behavior would be Tier 3 and is excluded above.

Invariants: recovery frees only a holder whose record `worktree` is the
adopted worktree and whose `session` label is not `normal-launch`; every
process stop is by exact PID verified against its start time, never by
process-name search; a holder or claim of another live agent CLI, and a
`normal-launch` claim, is never touched; `claim.lost-uncertain` keeps its
current meaning.

## Acceptance criteria

- Gap 1: after step 43, no `lock claim` process the stopped worker started
  for the adopted worktree runs when step 44 reads `lock status`; or the
  diagnosis disproof is recorded.
- Gap 2: step 43 stops a process only after its start time matches the one
  listed with it.
- Gap 3: a shell whose command line merely contains the claim call is neither
  listed as a claim process nor stopped; a claim labeled `normal-launch` is
  still listed, so a Normal-launch `-LostClaim` retry still ends with
  `claim.lost-uncertain` while it runs, and step 43 does not stop it.
- Gap 4: a lock held under another live agent CLI from the adopted worktree
  ends recovery early with that holder, its game processes, and its claim
  processes untouched and nothing quit or released; step 43's stops of the
  stopped worker's own start-time-verified orphans may already have run.
- A running claim whose `-Session` label or worktree path holds a literal
  `''` inside a double-quoted or bare argument is listed with that label and
  path as written, so a `-LostClaim` retry of that label ends with
  `claim.lost-uncertain`.
- Step 44 compares the label `Split-AgentHarnessSession` returns, so a
  `normal-launch|<pid>|<start>` holder is an early exit.
- Live verification setup: the supplied evidence records none (the gaps were
  found by code review, with no runtime run).

## Notes

- The originating change's scripted recovery (a release-script recovery mode)
  drew a new identity mismatch from every review round and was backed out.
  The author recommends keeping these checks in the existing prose steps and
  `AgentScriptCommon.psm1` helpers rather than adding a script mode,
  parameter, or result code.
