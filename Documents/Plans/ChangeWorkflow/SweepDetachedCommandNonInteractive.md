<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-17T19:37:21.693Z","dependsOn":[],"tier":2} -->
# Add -NonInteractive to detached sweep Start-Process command

## Context

During a Change Workflow skill update auditing bundled-script invocations for
`-NonInteractive`, a pre-existing sibling site outside that change's scope was
identified in `.agents/skills/sweep/SKILL.md:85` (`## Steps` -> `### Per batch`
step 3, detached-host launch, fenced block lines 84-86):

```powershell
(Start-Process pwsh -WindowStyle Hidden -PassThru -RedirectStandardError 'Temp/sweep-stderr.txt' -WorkingDirectory '<worktree root>' -ArgumentList '-NoProfile','-File','.agents/skills/sweep/scripts/Invoke-Sweep.ps1','-Spec','"<spec>"','-Model','<slug>','-Batch','<batch>').Id
```

Root `AGENTS.md` `Bundled scripts` (lines 115-132) requires agents to run every
repository script as documented and to pass `-NonInteractive` so an omitted
mandatory parameter fails instead of blocking stdin. All five other documented
invocations of `.agents/skills/sweep/scripts/Invoke-Sweep.ps1` in
`.agents/skills/sweep/SKILL.md` (lines 65, 70, 91, 123, and 139, including the
async-task counterpart at line 91) already pass `-NonInteractive`.

Confirmed root cause: `.agents/skills/sweep/SKILL.md:85` passes
`-ArgumentList '-NoProfile','-File',...` without `'-NonInteractive'`. Although
`.agents/skills/sweep/scripts/Invoke-Sweep.ps1:20-31` does not currently
declare any mandatory parameters, omitting `'-NonInteractive'` violates root
`AGENTS.md` `Bundled scripts` (lines 115-132), diverges from the sibling
invocations in the same file, and launches PowerShell detached with
`-WindowStyle Hidden`, where any future mandatory parameter or interactive
prompt would hang invisibly without a console.

Pre-existing and out-of-scope proof: `.agents/skills/sweep/SKILL.md` is
unchanged from baseline commit `a7afa4ef14a96a4ce1ef9e762b8be02a2a8fc9c2` and
was excluded from the sibling `-Command` skill update's approved scope.

## Design

Recommended fix: insert `'-NonInteractive',` immediately after `'-NoProfile',`
in `.agents/skills/sweep/SKILL.md:85` while keeping the `Start-Process` flags,
list-item indentation, repo-relative script path, and remaining `-ArgumentList`
entries unchanged:

```powershell
(Start-Process pwsh -WindowStyle Hidden -PassThru -RedirectStandardError 'Temp/sweep-stderr.txt' -WorkingDirectory '<worktree root>' -ArgumentList '-NoProfile','-NonInteractive','-File','.agents/skills/sweep/scripts/Invoke-Sweep.ps1','-Spec','"<spec>"','-Model','<slug>','-Batch','<batch>').Id
```

Rationale: this brings the last documented `Invoke-Sweep.ps1` launch in
`.agents/skills/sweep/SKILL.md` into compliance with root `AGENTS.md`
`Bundled scripts` (lines 115-132) and aligns the detached-host launch with the
async-task launch at line 91 without changing `Invoke-Sweep.ps1` or any other
sweep guidance.

## Critical files

- `.agents/skills/sweep/SKILL.md`
- `.agents/skills/sweep/scripts/Invoke-Sweep.ps1` (read only)
- `AGENTS.md` (read only)

## In scope

- `.agents/skills/sweep/SKILL.md` (`## Steps` -> `### Per batch` step 3, fenced
  block lines 84-86): add `'-NonInteractive',` after `'-NoProfile',` in the
  detached-host `Start-Process pwsh` `-ArgumentList`.

## Out of scope

- Every other section and line of `.agents/skills/sweep/SKILL.md`.
- All other files under `.agents/skills/sweep/` (including
  `.agents/skills/sweep/scripts/Invoke-Sweep.ps1`).
- `AGENTS.md` and all other skill packages under `.agents/skills/`.

## Risk tier and invariants

Tier 2 (`.agents/references/risk-tiers.md`): edits an instruction file under
`.agents/` covered by root `AGENTS.md` `Instruction changes` in a way that
changes agent behavior (detached hosts running `/sweep` pass `-NonInteractive`
to `pwsh` instead of launching PowerShell interactively) and adds net text,
with no Tier-3 surface touched.

No determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire,
client/server affinity, threading, allocation, shader, build, or
live-verification exposure.

Invariants preserved:

- `.agents/skills/sweep/SKILL.md:85` preserves its detached `Start-Process`
  form, `-WindowStyle Hidden`, `-PassThru`, `-RedirectStandardError`,
  `-WorkingDirectory`, repo-relative script path, and existing script arguments
  while conforming to root `AGENTS.md` `Bundled scripts` (lines 115-132).
- No `Invoke-Sweep.ps1` parameter contract or unrelated sweep rule changes.

## Acceptance criteria

- `git diff` against session baseline shows only
  `.agents/skills/sweep/SKILL.md:85` changed among implementation files,
  matching the updated `Start-Process` command in `## Design`, and no
  documented `Invoke-Sweep.ps1` invocation in `.agents/skills/sweep/SKILL.md`
  omits `-NonInteractive`.
- Running skill validation exits 0 and reports `VALID`:

  ```powershell
  pwsh -NoProfile -NonInteractive -File .agents/skills/external-skill-creator/scripts/Validate-Skill.ps1 -Path .agents/skills/sweep
  ```

- The static-checks runner (`.agents/scripts/Invoke-StaticChecks.ps1`), invoked
  as `.agents/references/change-workflow.md` documents it, exits 0 with every
  triggered check passing.

## Notes

- A search across `.agents/skills/` at baseline
  `a7afa4ef14a96a4ce1ef9e762b8be02a2a8fc9c2` confirmed
  `.agents/skills/sweep/SKILL.md:85` is the only `Start-Process` `pwsh`
  invocation in `.agents/skills/`.
