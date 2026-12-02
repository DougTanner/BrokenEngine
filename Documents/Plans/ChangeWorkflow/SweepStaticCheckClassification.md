<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-01T01:18:38.914Z","dependsOn":[]} -->
# Classify the sweep's static-check failures in Invoke-Sweep.ps1

## Context

`/sweep` step 9 (`.agents/skills/sweep/SKILL.md:121-133`) has main run
`.agents/scripts/Invoke-StaticChecks.ps1 -Baseline <baseline>
-IncludeUntracked` and, on an overall `fail`, decide for each `fail` row
whether the sweep produced its failing paths: such a row is repaired and the
step reruns; any other `fail` row, or any other overall `status`, is surfaced
to the user as a blocker that stops the sweep.

The gap: that ownership test is left to main's judgment in prose, although a
program can decide it, and nothing records what predated the sweep for main
to compare against. `.agents/skills/sweep/scripts/Invoke-Sweep.ps1` owns the
sweep's start: it refuses a dirty tracked tree (`:326-328`, `git status
--porcelain --untracked-files=no`) and writes the sweep baseline and spec path
to `Temp/Sweep/Baseline.txt` (`:333`), and it already runs
`Invoke-StaticChecks.ps1` itself in the `-ReviewRound` recovered freeze
(`:175`). A progressive-disclosure review of the session that edited step 9
reported the prose test as misplacement (root `AGENTS.md` `## Directives`,
instruction changes: make a rule a script result wherever a program can decide
it).

## Design

The claiming session designs the mechanism against current code through its
own preparation and Plan review. The design must meet these constraints:

- Coretide changes sit outside the engine-root Git lists: the engine
  `.gitignore` excludes the session Coretide clone at `Projects/Coretide/`,
  which the static-check runner reads separately
  (`Invoke-StaticChecks.ps1:50-51`, its untracked paths at `:170-173`) through
  the session change inventory, which inventories the clone from the merge
  base of its HEAD and upstream (`SessionChangeInventory.psm1:5-7`). A sweep
  can also change Coretide files: its Propagate run updates references across
  the whole repository
  (`.agents/skills/sweep/references/prompts/Propagate.md:13-15`), and `/sweep`
  accepts a specification under `Projects/Coretide/Documents/Investigations/`
  (`Invoke-Sweep.ps1:65-78`).
- A sweep can be rebased, so the sweep baseline can stop being HEAD: when
  `/finalize-changes` returns an `inventory.review-round-*` code, step 11
  reruns step 10 on the rebased branch (`SKILL.md:143-147`), and a build repair
  there returns to step 9 (`SKILL.md:137-138`). `Read-SweepBaseline` and
  `Assert-SweepHead` refuse by default unless HEAD equals the sweep baseline;
  `-SkipHead` skips that check and `-Descendant` also accepts a descendant
  HEAD (`Invoke-Sweep.ps1:113-144`); the recovered freeze instead accepts a
  descendant HEAD and runs the static checks against the session's merge base
  with the primary tip, so edits inherited from primary stay out (`:163-176`).
- Absence from a start-time inventory does not by itself prove the sweep
  changed a file: a row can report a path nobody changed since the baseline,
  as `vcxproj-affinity` does by checking every game project
  (`Invoke-StaticChecks.ps1:855-858`), and a row's failure list can be
  incomplete, as `vcxproj-affinity`'s is when `violationOmittedCount` is
  nonzero (`:890-897`).
- `.agents/scripts/ReviewRoundScenarios/SweepRound.ps1` exercises
  `Invoke-Sweep.ps1` in a scratch repository (`Invoke-SweepRound`, `:28-32`):
  the first and the recovered `-ReviewRound` freeze after a rebase over primary
  edits (`:78-104`), and the `-Batch`, `-Close`, and `-ReviewRound` HEAD
  refusals (`:127-137`). The static-check runner's `review-round-scenarios` row
  runs it whenever `Invoke-Sweep.ps1` changes (`Invoke-StaticChecks.ps1:938`).
  The scratch repository has no Coretide clone.

## Critical files

- `.agents/skills/sweep/scripts/Invoke-Sweep.ps1`
- `.agents/skills/sweep/SKILL.md`
- `.agents/scripts/ReviewRoundScenarios/SweepRound.ps1`

## In scope

- `Invoke-Sweep.ps1`: the header comment and `param` block, the
  baseline-writing branch at `:319-334`, the recovered-freeze merge-base lines
  at `:167-174` where the design shares them, and the code path that
  classifies step 9's static-check result.
- `/sweep` `## Steps` step 9.
- New `SweepRound.ps1` cases for that classification.

## Out of scope

- `Invoke-StaticChecks.ps1`, `SessionChangeInventory.psm1`, and their result
  shapes.
- The recovered freeze's own static-check run at `Invoke-Sweep.ps1:175-176`.
- `Read-SweepBaseline` and `Assert-SweepHead` behavior for `-Batch` and
  `-Close`.
- Every other `/sweep` step, the `Status.txt` lines, and the Codex prompts.
- The `change-workflow.md` `line-length` route.

## Acceptance criteria

- `/sweep` step 9 no longer asks main to compare failing paths with the
  sweep's changed paths; main routes each `fail` row by a script result that
  marks it repairable or blocking.
- A `fail` row whose failing paths the sweep changed is marked repairable; a
  `fail` row naming a path that changed before the sweep started, whether an
  engine untracked file or a `Projects/Coretide/` file, is marked blocking and
  names that path.
- A `fail` row the sweep cannot be shown to own, including one whose failure
  list is incomplete or names no path, is marked blocking; blocking takes
  precedence over repairable, so a row naming a path that changed before the
  sweep started blocks even when the sweep also changed it. Any overall
  `status` other than `pass` or `fail` blocks.
- After a rebase over primary edits, step 9's classification runs instead of
  refusing and attributes none of the inherited primary edits to the sweep.
- A clean tree passes step 9 as today.

## Notes

- Change Workflow tier: Tier 2. Trigger: one tool's behavior (the sweep
  coordinator script) plus its skill prose; no determinism, wire,
  serialization, save/replay, threading, or trust surface.
- Verification: new `SweepRound.ps1` cases through the static-check runner's
  `review-round-scenarios` row. The Coretide criterion needs a session
  worktree with its Coretide clone: change one Coretide file before the sweep
  starts and let the sweep change another, both failing a check, then compare
  step 9's classification against the static-check result.
- Origin: progressive-disclosure finding on `/sweep` step 9; the session that
  found it was limited to instruction Markdown, so the script change is
  deferred here.
