<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T15:17:23.806Z","dependsOn":[]} -->
# Find and fix the episodic slowdown of the review-round scenario cases

## Context

The static-checks runner's `review-round-scenarios` row
(`Invoke-ReviewRoundScenarioCheck`, `.agents/scripts/Invoke-StaticChecks.ps1`)
starts the nine case files under `.agents/scripts/ReviewRoundScenarios/`
(every `.ps1` there but `ScenarioCommon.ps1`) at once, under a suite lock
shared by the repository's runner runs under one Windows account, and stops
any case still running `ReviewRoundScenarioDeadlineSeconds` after the runner
started (540 s when measured); a stopped case reports `exitCode: timeout` and
blocks the row. The deadline is set against the host's foreground command
limit (the comment on `$script:ReviewRoundScenarioDeadlineSeconds`), so it
cannot be raised.

The change that brought the nine-file layout (fewer Git process starts in
`Read-ReviewRoundChain`, `Test-AgentWorktreeNoGitOperation`, and
`Get-SessionChangeInventory`; `ReviewRows.ps1` and `RoundSequence.ps1` split
into six files; the waiting suite lock) usually brings the row well inside the
deadline, but an episodic host-wide slowdown of unidentified source still
pushes it past. This Plan's author records that the user chose to land that
change and file the slowdown as this follow-up rather than hold the change.

Observed symptom, measured on one Windows host (32 logical processors) on the
tree of that change, at baseline 4f2235f89:

- One runner run exited 2 with the row `blocked`: `caseCount` 9, `passCount`
  208, `LandingCheck.ps1` and `SessionSync.ps1` `exitCode: timeout`, no `FAIL`
  line. It overlapped another worktree's scenario suite run, which did not take
  the lock (only worktrees carrying the change take it).
- Four later runs of the nine files at once, outside the runner, had their
  slowest file at 255-309 s. Three runner runs passed with 217 `PASS:` lines,
  two of them with another worktree's suite running at the same time.
- The same shape, two suites of the nine files at once, run twice: the first
  took 677.8 s wall and 333.8 CPU-s for `LandingCheck.ps1` (7 of 9 files per
  suite over the deadline); the repeat about 20 minutes later took 281.5 s and
  213.5 CPU-s, all files inside the deadline. The same work cost 2.4 times the
  wall time and 1.7 times the CPU time; in the slow window each suite's CPU
  rate fell to about 3.2 cores, and the host had about 8 more `pwsh`
  processes on average than in a passing runner run (66 against 58). The slow
  run could not be reproduced on demand.
- Run one file at a time on that host, `LandingCheck.ps1` took 173.3 s wall
  and 173.7 CPU-s across 5,947 processes (Git and `conhost` included), and
  `SessionSync.ps1` 215.8 s and 167.4 CPU-s.

Ruled out by those measurements: time spent before the cases start, including
the lock wait (7.7 s from runner start to the case scratch directory); the
changed files being slow on their own; nine files at once being the limit; and
one overlapping foreign suite by itself. Not ruled out: host-wide CPU
saturation. Job accounting put the suites' own processes at about 5 of 32
logical processors per suite, at most about 10 with two suites, but nothing
measured the whole host's CPU use reliably: the whole-host figure the sampling
recorded misses short-lived processes (its limits are in `## Notes`). Other
load seen on the host during the runs: a game (about 1.2-2.6 cores), several
agent CLI sessions at a few percent each, and other sessions' review runs.
Only Claude transcripts were searched for foreign static-checks calls in the
slow window, and none appeared; Codex and Antigravity transcripts were not
read.

Observation, not a confirmed cause: on an idle host a Git start costs about
24.8 ms wall and 9.7 ms CPU (`git rev-parse`), a `pwsh -NoProfile` start
193 ms wall and 231 ms CPU, and a `pwsh` start that imports
`SessionChangeInventory.psm1` 266 ms wall and 316 ms CPU, so the case files'
step-script runs (`.agents/scripts/Get-ChangeWorkflowSteps.ps1` among the
scripts they start) cost far more per start than their Git calls.

What would prove the cause, and was not captured: a red runner run recorded
with host sampling (below) or an elevated ETW trace (Windows Performance
Recorder), together with what the other sessions on the host did in the same
minutes.

## Design

The rest of this section is the author's recommendation, with rationale.

1. Confirm the root cause first through `/external-diagnose-bug`, before any
   edit to the fix region `## In scope` names. Capture a slow run: run the
   static-checks runner with the row triggered while the host sampler records,
   and repeat until a run's slowest case comes near or past the deadline.
   Record, for the same minutes, the other worktrees' scenario and
   static-checks processes and the other agent sessions' activity (Claude,
   Codex, and Antigravity). Where the sampler cannot separate the cause (for
   example disk, antivirus scanning, memory pressure, or a scheduler effect),
   ask the user for an elevated Windows Performance Recorder trace of CPU,
   disk, and process activity over a slow run; elevation is the user's to
   grant.
2. Use the host sampler in this Plan's support folder as `## Notes` describes
   it, correcting it there, before the capture, for any known limit a slow
   run's evidence depends on. That correction is part of the investigation,
   not a fix, so it may come before the root cause is confirmed.
3. Check first whether the slowdown still reproduces once every worktree on
   the host carries the suite lock; the measured slow run was two suites at
   once. The lock covers only runner runs of the same repository under the
   same Windows account (its name carries the account SID and a hash of the
   Git common directory); case files started directly and runs under another
   account do not take it, so record any of those the sampler sees. If a
   confirmed cause is a foreign workload the repository does not control, or
   no slow run can be captured, report that for re-planning or rejection
   instead of editing.
4. Make the smallest fix for the confirmed cause inside the region
   `## In scope` names. A fix that would fall outside it, raise the deadline,
   or change an assertion is surfaced for re-planning instead of widening
   scope. Moving the case files' step-script runs into one process is not
   recommended unless the diagnosis proves process-start cost is the cause.

Rationale: the slowdown came and went for the same work while the suites' own
processes used a small share of the host's processors, and the host's total
CPU use was not measured reliably, so no fix can be chosen from the evidence
so far.

Change Workflow tier: Tier 2. Trigger: one tool's scoped behavior
(`.agents/references/risk-tiers.md` `### Risk tiers`): the fix region is the
static-checks runner's one row and the scripts its cases run, with no change
to what they compute, carry, or trust. No C++, shader, build, `.pack`,
determinism or CRC, replay, wire, or live-verification exposure. A confirmed
cause that needs build or bootstrap coordination, or a change in another
subsystem, takes re-planning.

## Critical files

- `.agents/scripts/Invoke-StaticChecks.ps1`
- `.agents/scripts/ReviewRoundScenarios/*.ps1`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1` and the other scripts and
  modules the case files start or import

## In scope

- The root-cause investigation of the slowdown, under `## Design` items 1-3.
- The fix region: `Invoke-ReviewRoundScenarioCheck` in
  `Invoke-StaticChecks.ps1` (how it starts, waits for, and stops the cases,
  and its suite lock), the case files under
  `.agents/scripts/ReviewRoundScenarios/`, and the scripts and modules they
  start, `Get-ChangeWorkflowSteps.ps1` among them; only the smallest change
  the confirmed cause requires.

## Out of scope

- `ReviewRoundScenarioDeadlineSeconds` and every other row of the runner.
- Adding, removing, or rewording an assertion or its message.
- Moving the step-script runs into one process, unless the diagnosis proves
  process-start cost is the cause.
- Any fix outside the region `## In scope` names; any change to other
  sessions, other programs on the host, or host settings.

## Acceptance criteria

- The diagnosis names the confirmed root cause with the captured slow run's
  evidence (sampler output or trace), before the first edit to the fix region
  `## In scope` names.
- The recorded symptom no longer reproduces: under the load shape the captured
  slow run identified as the cause, recreated on purpose where it can be,
  the static-checks runner with the row triggered passes the
  `review-round-scenarios` row with no case stopped at
  `ReviewRoundScenarioDeadlineSeconds`, in each of three consecutive runs.
  Record each run's wall time, measured around the runner command, and the
  sampler's output for it.
- Every case file still prints every `PASS:` line it printed before the fix
  and no `FAIL:` line.

## Notes

- Running the case files as the row does: from the worktree root, start each
  case file as
  `pwsh -NoProfile -NonInteractive -File <case file> -ScratchRoot <its own new empty directory under Temp/>`
  with `GIT_OPTIONAL_LOCKS=0`, all at once.
- The per-file wall and CPU figures in `## Context` came from a measuring
  launcher this Plan does not keep: it started the case files that way itself
  (all at once, or one at a time), assigned each started process to its own
  Windows job object (`CreateJobObject`, `AssignProcessToJobObject`), polled
  every 250 ms for each file's true exit time, and at each exit read job basic
  accounting (`QueryInformationJobObject`, class 1) for the file's user and
  kernel CPU time and total process count, children included. Those CPU
  figures cover only the suites' own processes. Because it started the cases
  and took the suite lock itself, it cannot run beside a runner run.
- The host sampler for runner runs is `Sample-Host.ps1` in this Plan's support
  folder, `InvestigateEpisodicReviewRoundScenarioSlowdown/`. From the worktree
  root, start it in the background before the runner as
  `pwsh -NoProfile -NonInteractive -File Documents/Plans/ChangeWorkflow/InvestigateEpisodicReviewRoundScenarioSlowdown/Sample-Host.ps1 -OutputPath <new file> -StopFile <path not yet created>`,
  and create the stop file once the runner exits (it also stops after
  `-MaxSeconds`). Every `-IntervalSeconds` it appends one line: `sysCpuPct`,
  `pwshAll` and `gitAll` (host process counts), `ownSuite`, `foreign` (runner
  and case `pwsh` processes whose `Win32_Process` command line does not name
  this worktree, tagged by the first worktree name in it), and `topOther` (the
  four busiest processes in the interval, excluding `git`, `pwsh`, `conhost`,
  and `sh`).
- The sampler's known limits: `sysCpuPct` is the change in summed
  `Get-Process` CPU time over the interval divided by the logical processor
  count, so it misses processes that start and exit between samples,
  subtracts the whole CPU total of a process that exits, and leaves out
  processes whose CPU time an unelevated shell cannot read; with the suites
  starting thousands of short processes it undercounts and cannot show
  whether the host is saturated, and `topOther` has the same gaps. The
  per-process attribution in `topOther` is also approximate: Windows can reuse
  a process ID between samples, or between the separate start-time and CPU
  reads inside one sample, so an entry can pair an exited process's name with
  its replacement's CPU time. One sample's ranking is a hint; only figures that
  persist across samples carry weight, and the executing session may correct
  this under `## Design` item 2. A process is classified by its full command
  line: one that contains this worktree's directory name anywhere, for example
  in an absolute `-RepositoryRoot`, counts in `ownSuite`; one that names no
  worktree, such as a runner started by a repository-relative script path with
  no absolute argument, shows in `foreign` as `other`, this worktree's own
  runner included. A whole-host CPU figure needs a source that counts exited
  processes, such as the `\Processor(_Total)\% Processor Time` performance
  counter, or the trace in `## Design` item 1.
- The figures in `## Context` come from the session that wrote this Plan, on
  one host; no acceptance criterion compares against its timings.
