<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-01T01:18:38.914Z","dependsOn":[],"tier":2} -->
# Classify the sweep's static-check failures in Invoke-Sweep.ps1

## Context

`/sweep` step 9 (`.agents/skills/sweep/SKILL.md:122-134`) has main run
`.agents/scripts/Invoke-StaticChecks.ps1 -Baseline <baseline>
-IncludeUntracked` and, on an overall `fail`, decide for each `fail` row
whether the sweep produced its failing paths: such a row is repaired and the
step reruns; any other `fail` row, or any other overall `status`, is surfaced
to the user as a blocker that stops the sweep.

The gap: that ownership test is left to main's judgment in prose, although a
program can decide it. `.agents/skills/sweep/scripts/Invoke-Sweep.ps1` owns the
sweep's start (`:779-821`) and already records what the test needs. It refuses
to start while the engine tree has uncommitted or untracked changes
(`Get-SweepDirtyPaths`, `:281-305`, `git status --untracked-files=all`; refusal
at `:789-790`), while any private project clone has them (`:801-802`), or while
any private clone has commits ahead of `@{upstream}` (`:807-812`). It then
writes `Temp/Sweep/Baseline.txt` (`:819`): the engine sweep baseline (HEAD),
the spec path, and one `Private: <Name> <SHA>` line per private clone (format
comment at `:217`). It also already runs `Invoke-StaticChecks.ps1` itself in the
`-ReviewRound` recovered freeze (`:356-357`). So a clean start leaves two ways
for a step-9 `fail` row to name a path the sweep did not change: primary edits
a rebase brings in after the sweep baseline, and rows that report paths outside
the changed set, such as files from engine session commits made before the
sweep baseline. A progressive-disclosure review of the session that edited
step 9 reported the prose test as misplacement (root `AGENTS.md`
`## Directives`, instruction changes: make a rule a script result wherever a
program can decide it).

## Design

The claiming session designs the mechanism against current code through its
own preparation and Plan review. The design must meet these constraints:

- Private project clones sit outside the engine-root Git lists: the engine
  `.gitignore` excludes each session private clone under `Projects/<Name>/`,
  which the static-check runner reads separately for every clone
  `Get-AgentPrivateProjectRepositories` returns (`Invoke-StaticChecks.ps1`,
  their untracked paths at `:191-199`, their rows at `:1499-1502`) through the
  session change inventory, which inventories each clone from the merge base
  of its HEAD and upstream (`SessionChangeInventory.psm1:5-7`). Each clone's
  sweep baseline is its `Private:` line in `Baseline.txt`. A sweep can change
  private files: its Propagate run updates references across the whole
  repository (`.agents/skills/sweep/references/prompts/Propagate.md:13-15`),
  and `/sweep` accepts a specification under any private clone's
  `Documents/Investigations/` (`Invoke-Sweep.ps1:65-83`).
- A sweep can be rebased, so the sweep baseline can stop being HEAD: when
  `/finalize-changes` returns an `inventory.review-round-*` code, step 11
  reruns step 10 on the rebased branch (`SKILL.md:144-149`), and a build repair
  there returns to step 9 (`SKILL.md:138-139`). `Read-SweepBaseline`
  (`Invoke-Sweep.ps1:217-269`) refuses by default unless the engine HEAD and
  each recorded private clone HEAD equal their sweep baselines, and `-SkipHead`
  skips that check; `Assert-SweepHead` (`:307-323`) with `-Descendant` also
  accepts a descendant engine HEAD. The recovered freeze instead accepts a
  descendant HEAD and runs the static checks against the session's merge base
  with the primary tip, so edits inherited from primary stay out (`:344-358`).
- A clean sweep start does not by itself prove the sweep changed every path a
  row reports: a row can report a path nobody changed since the baseline, as
  `vcxproj-affinity` does by checking every game project
  (`Invoke-VcxprojAffinityCheck`, `Invoke-StaticChecks.ps1:864-885`,
  `-AllGameProjects` at `:884`), and a row's failure list can be incomplete,
  as `vcxproj-affinity`'s is when `violationOmittedCount` is nonzero
  (`:899-922`).

## Critical files

- `.agents/skills/sweep/scripts/Invoke-Sweep.ps1`
- `.agents/skills/sweep/SKILL.md`

## In scope

- `Invoke-Sweep.ps1`: the header comment and `param` block, the
  baseline-writing branch at `:779-821`, the recovered-freeze merge-base lines
  at `:351-355` where the design shares them, and the code path that
  classifies step 9's static-check result.
- `/sweep` `## Steps` step 9.

## Out of scope

- `Invoke-StaticChecks.ps1`, `SessionChangeInventory.psm1`, and their result
  shapes.
- The recovered freeze's own static-check run at `Invoke-Sweep.ps1:356-357`.
- `Read-SweepBaseline` and `Assert-SweepHead` behavior for `-Batch` and
  `-Close`.
- Every other `/sweep` step, the `Status.txt` lines, and the Codex prompts.
- The `change-workflow.md` `line-length` route.

## Acceptance criteria

- `/sweep` step 9 no longer asks main to compare failing paths with the
  sweep's changed paths; main routes each `fail` row by a script result that
  marks it repairable or blocking.
- A `fail` row whose failing paths the sweep changed, in the engine or in any
  private clone, is marked repairable; a `fail` row naming a path the sweep did
  not change since its engine or `Private:` sweep baseline, such as a file
  from an engine session commit made before the sweep baseline, is marked
  blocking and names that path.
- A `fail` row the sweep cannot be shown to own, including one whose failure
  list is incomplete or names no path, is marked blocking; blocking takes
  precedence over repairable, so a row naming a path that changed before the
  sweep baseline blocks even when the sweep also changed it. Any overall
  `status` other than `pass` or `fail` blocks.
- After a rebase over primary edits, step 9's classification runs instead of
  refusing and attributes none of the inherited primary edits to the sweep.
- A clean tree passes step 9 as today.

## Notes

- Change Workflow tier: Tier 2. Trigger: one tool's behavior (the sweep
  coordinator script) plus its skill prose; no determinism, wire,
  serialization, save/replay, threading, or trust surface.
- Verification: sweep start refuses uncommitted, untracked, or unlanded
  private pre-sweep changes, so build the blocking cases from committed state:
  commit an engine change before the sweep starts that a whole-repository row
  such as `vcxproj-affinity` reports as failing, let the sweep change an engine
  file and a private-clone file that each fail a check, then compare step 9's
  classification against the static-check result; repeat after rebasing over
  a primary edit for the rebase criterion.
- Origin: progressive-disclosure finding on `/sweep` step 9; the session that
  found it was limited to instruction Markdown, so the script change is
  deferred here.
