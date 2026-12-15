<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-15T20:43:56.431Z","dependsOn":[],"tier":2} -->
# Add -NonInteractive to /glsl-review Measure-Tokens invocation

## Context

During Change Workflow Review and resolve correctness round 1
(`/external-skill-creator` validate pass on `.agents/skills/glsl-review`), a
pre-existing out-of-scope residual was observed in
`.agents/skills/glsl-review/references/worker.md` `## Steps` step 17 (lines
70-75; the residual cited lines 68-71): the documented batched
`Measure-Tokens.ps1` command at line 72 reads
`pwsh -NoProfile -Command "& '.agents/scripts/Measure-Tokens.ps1' -Path 'a','b','c' -Json"`
without `-NonInteractive`.

Root `AGENTS.md` `Bundled scripts` (lines 115-132) requires agents to run every
repository script as documented, to pass `-NonInteractive` so an omitted
mandatory parameter fails instead of blocking stdin, and to invoke array
parameters with
`pwsh -NoProfile -NonInteractive -Command "& '<repo-relative path>' -Param 'a','b'"`.

Confirmed root cause: `.agents/skills/glsl-review/references/worker.md:72`
omits `-NonInteractive` from the documented `-Command` invocation of
`.agents/scripts/Measure-Tokens.ps1`, whose `-Path` parameter is declared
`[Parameter(Mandatory = $true, Position = 0)]` at
`.agents/scripts/Measure-Tokens.ps1:3-5`. Following step 17 verbatim runs
PowerShell interactively and would block waiting on stdin if `-Path` were
omitted.

Pre-existing and out-of-scope proof:
`.agents/skills/glsl-review/references/worker.md` is unchanged from baseline
commit `28250fbecf83e3a99256a04c81af82ff7d2aa0e6` and sits outside the active
change's `.agents/skills/glsl-review/SKILL.md` scope.

## Design

Recommended fix: insert `-NonInteractive` into the `pwsh` invocation in
`.agents/skills/glsl-review/references/worker.md:70-75` (`## Steps` step 17) so
the documented batched command reads:

```powershell
pwsh -NoProfile -NonInteractive -Command "& '.agents/scripts/Measure-Tokens.ps1' -Path 'a','b','c' -Json"
```

Keep the existing `-Command` rationale and the single-path
`-File ... -Path <path>` note intact, and rewrap only the edited step 17
paragraph if needed per root `AGENTS.md` `Prose wrapping`.

Rationale: this aligns `/glsl-review`'s documented `Measure-Tokens.ps1` command
with root `AGENTS.md` `Bundled scripts` so `/glsl-review` workers always invoke
PowerShell non-interactively, without altering any other step, rule, or script.

## Critical files

- `.agents/skills/glsl-review/references/worker.md`
- `.agents/scripts/Measure-Tokens.ps1` (read only)
- `AGENTS.md` (read only)

## In scope

- `.agents/skills/glsl-review/references/worker.md` `## Steps` step 17 (lines
  70-75): add `-NonInteractive` to the documented batched `Measure-Tokens.ps1`
  `pwsh` invocation and rewrap only that edited paragraph if needed.

## Out of scope

- Every other step and section of
  `.agents/skills/glsl-review/references/worker.md`.
- `.agents/skills/glsl-review/SKILL.md` and
  `.agents/skills/glsl-review/references/shader-footguns.md`.
- `.agents/scripts/Measure-Tokens.ps1` and `AGENTS.md`.
- Other skill files or references outside `.agents/skills/glsl-review/` that
  omit `-NonInteractive`.

## Risk tier and invariants

Tier 2 (`.agents/references/risk-tiers.md`): edits an instruction file under
`.agents/` covered by root `AGENTS.md` `Instruction changes` in a way that
changes agent behavior (adds `-NonInteractive` to the command executed by
`/glsl-review` workers, adding net text).

No determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire,
client/server affinity, threading, allocation, shader, build, or
live-verification exposure.

Invariants preserved:

- `.agents/skills/glsl-review/references/worker.md` step 17 retains the batched
  `-Command` form for array `-Path 'a','b','c' -Json` and the single-path
  `-File` note.
- The documented invocation matches root `AGENTS.md` `Bundled scripts`
  (canonical `-NoProfile -NonInteractive -Command` form, repo-relative script
  path, no `-ExecutionPolicy Bypass`).

## Acceptance criteria

- `.agents/skills/glsl-review/references/worker.md` `## Steps` step 17
  documents
  `pwsh -NoProfile -NonInteractive -Command "& '.agents/scripts/Measure-Tokens.ps1' -Path 'a','b','c' -Json"`
  with no other sections of the file modified.
- `pwsh -NoProfile -NonInteractive -File .agents/skills/external-skill-creator/scripts/Validate-Skill.ps1 -Path .agents/skills/glsl-review`
  exits 0 and reports `VALID`.
- The static-checks runner (`.agents/scripts/Invoke-StaticChecks.ps1`), invoked
  as `.agents/references/change-workflow.md` documents it, reports every
  triggered check passing.

## Notes

- The originating residual cited
  `.agents/skills/glsl-review/references/worker.md:68-71`; at baseline
  `28250fbecf83e3a99256a04c81af82ff7d2aa0e6`, step 17 occupies lines 70-82 and
  the `Measure-Tokens.ps1` command sits at line 72.
- No other `Measure-Tokens.ps1` invocation appears inside
  `.agents/skills/glsl-review/`.
