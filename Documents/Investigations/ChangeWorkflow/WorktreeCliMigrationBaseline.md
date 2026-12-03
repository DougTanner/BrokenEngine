# WorktreeCli Migration Baseline

This document records the pre-migration speed, disk, and memory baseline of the
unmodified PowerShell `ReviewRoundScenarios` suite before migrating Change
Workflow tooling into `Tools/WorktreeCli/`. Stage 5 appends `## After Migration`
to compare against this baseline.

## Before Migration

Captured on `2026-12-02T14:29:13Z` on an unedited worktree at commit
`27db1e0811b6fbefe53fbb42caaa607e92065f20`. The `.agents/` tree is identical
between `27db1e0811b6fbefe53fbb42caaa607e92065f20` and the session baseline
`cdd311da186acb56b10ae38e004089e741c9fa57` (`git diff -- .agents` is empty),
so this measurement is authoritative for `cdd311da1`.

### Machine and Environment

- OS: Microsoft Windows 11 Home (10.0.26300, build 26300)
- CPU: AMD Ryzen 9 9950X3D 16-Core Processor (16 physical cores, 32 logical
  processors)
- Memory: 33,913,413,632 bytes RAM (31.58 GiB)
- PowerShell: 7.6.10
- Git: `git version 2.54.0.windows.1`

### Runner and Sampling Configuration

- Suite: 13 `.ps1` case files under `.agents/scripts/ReviewRoundScenarios/`
  (excluding `ScenarioCommon.ps1`), using the `Temp/` scratch-root layout of
  `.agents/scripts/Invoke-StaticChecks.ps1`.
- Concurrency and deadline: ran with `maxConcurrency=4` (matching
  `$script:ReviewRoundScenarioMaxConcurrency`), `deadlineSeconds=540` (matching
  `$script:ReviewRoundScenarioDeadlineSeconds`), and `GIT_OPTIONAL_LOCKS=0`.
- Sampling: 100 ms loop poll and 2,000 ms metric sampling cadence (243 samples
  collected via `CreateToolhelp32Snapshot` process-tree walk with root
  start-time PID-reuse guard plus recursive `Temp/` scratch walk).

### Aggregate Metrics

- Wall-clock duration: `498.680 s` (sum of case durations: `1,572.046 s`)
- PowerShell case count: `13`
- Assertions: `367` PASS (`0` fail, `0` timeout, `0` non-zero exit)
- Peak `Temp/` scratch disk usage: `23,777,455` bytes (`22.68 MiB`, `6,775`
  files)
- Peak aggregate working set: `1,223,888,896` bytes (`1,167.19 MiB`)
- Peak aggregate private commit: `651,292,672` bytes (`621.12 MiB`)
- Peak aggregate concurrent processes: `15` (`git=2`, `pwsh=8`, `sh=5`)

### Per-Case Results

All 13 cases completed with `exitCode=0`, `failCount=0`, and `timedOut=false`.

| Case | Wall-Clock (s) | PASS Assertions |
| --- | ---: | ---: |
| `AgentToolsPromotion.ps1` | 11.901 | 11 |
| `ApprovalPreparationBaseline.ps1` | 35.621 | 11 |
| `ClaimRefreshCarry.ps1` | 97.757 | 24 |
| `LandingCheck.ps1` | 179.802 | 23 |
| `MultiPrivateProjects.ps1` | 125.628 | 48 |
| `ReviewRows.ps1` | 158.833 | 30 |
| `ReviewRowsRemovals.ps1` | 129.742 | 12 |
| `ReviewRowsRetests.ps1` | 142.470 | 26 |
| `RoundSequence.ps1` | 125.139 | 36 |
| `RoundSequenceChecks.ps1` | 85.924 | 9 |
| `RoundSequenceLanding.ps1` | 203.271 | 39 |
| `SessionSync.ps1` | 218.668 | 78 |
| `SweepRound.ps1` | 57.290 | 20 |
