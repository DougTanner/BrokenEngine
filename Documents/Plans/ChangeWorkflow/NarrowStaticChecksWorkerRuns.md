<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-08T22:38:17.181Z","dependsOn":[],"tier":2} -->
# Narrow `Invoke-StaticChecks.ps1` Worker Runs and Default `-RepositoryRoot`

## Context

Audited workflow incidents across `Invoke-StaticChecks.ps1`,
`/create-follow-up-plans`, `/resolve-findings`, and `/prepare-change` show two
related defects in current source:

1. **Mandatory `-RepositoryRoot` and missing `-Checks` filter**:
   `.agents/scripts/Invoke-StaticChecks.ps1:75-80` declares `-RepositoryRoot`
   as `[Parameter(Mandatory)]` with no default and provides no `-Checks`
   parameter to run a single named check. Execution-card and `/resolve-findings`
   prescribed checks repeatedly omit `-RepositoryRoot` and fail immediately,
   and workers that only need `line-length` must run the entire static-check
   suite.
2. **Duplicate full static-check passes inside workers**:
   - `.agents/skills/create-follow-up-plans/references/worker.md:105-112`
     instructs the worker to run the full `Invoke-StaticChecks.ps1` suite
     solely to verify `line-length` on Plans it wrote or edited, triggering
     unrelated heavy session checks (such as `worktreecli-self-test`,
     `vcxproj-affinity`, and `validate-skill`) that main's step script already
     runs after the dispatch.
   - `.agents/skills/resolve-findings/SKILL.md:29-30` asks for "the prescribed
     check" without stating that it must stay focused and leave the full
     `Invoke-StaticChecks.ps1` pass to main's post-fix step (unlike
     `.agents/skills/implement-plan/references/worker.md:34-36`).

## Design

Recommended approach:

- In `.agents/scripts/Invoke-StaticChecks.ps1` (`:74-105`) and
  `.agents/scripts/StaticChecks.psm1`:
  - Default `-RepositoryRoot` to
    `[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))` when omitted,
    while keeping explicit `-RepositoryRoot` working for scratch-repo and
    canonical invocations.
  - Add an optional `[string[]] $Checks` parameter (passed through to
    `Invoke-StaticChecks` in `StaticChecks.psm1`) that filters execution to the
    named check IDs and fails cleanly on an unknown check name. Document both
    changes in `Invoke-StaticChecks.ps1`'s header comment.
- In `.agents/skills/create-follow-up-plans/references/worker.md` (`:105-112`):
  - Update the step 3 static-checks invocation to pass `-Checks line-length`
    so the worker validates Plan wrapping without running unrelated heavy
    session checks.
- In `.agents/skills/resolve-findings/SKILL.md` (`:29-30`):
  - Clarify that the prescribed check stays focused on the fixed defect and
    leaves the full `Invoke-StaticChecks.ps1` pass to main's next Change
    Workflow step.

## Critical files

- `.agents/scripts/Invoke-StaticChecks.ps1`
- `.agents/scripts/StaticChecks.psm1`
- `.agents/skills/create-follow-up-plans/references/worker.md`
- `.agents/skills/resolve-findings/SKILL.md`

## In scope

- `.agents/scripts/Invoke-StaticChecks.ps1`: header comment, optional default
  for `-RepositoryRoot`, and `-Checks` parameter forwarding (`:65-105`).
- `.agents/scripts/StaticChecks.psm1`: optional `-Checks` parameter filtering
  and unknown-check validation in `Invoke-StaticChecks`.
- `.agents/skills/create-follow-up-plans/references/worker.md`: step 3
  static-checks command (`:105-112`).
- `.agents/skills/resolve-findings/SKILL.md`: `## Inputs` prescribed-check
  bullet (`:29-30`).

## Out of scope

- Removing or altering any static check's validation rules or exit codes when
  `-Checks` is omitted.
- Changing `Get-ChangeWorkflowSteps.ps1` or `change-workflow.md` canonical
  full-pass invocations.

## Risk tier and invariants

Tier 2 — scoped tool behavior and instruction-prose behavior change
(`.agents/references/risk-tiers.md`). No C++ determinism/CRC, wire,
serialization, save/replay, threading, trust-boundary, or build/bootstrap
surfaces are touched.

Invariants to preserve:

- Omitting `-Checks` runs the exact same full triggered check set as before.
- Passing an unknown check name to `-Checks` exits non-zero with a clear error
  rather than silently passing with zero checks run.
- Explicit `-RepositoryRoot` continues to override the default for scratch-repo
  callers.

## Acceptance criteria

- Running `Invoke-StaticChecks.ps1 -Baseline <sha> -IncludeUntracked` without
  `-RepositoryRoot` resolves the worktree root from `$PSScriptRoot` and runs
  normally.
- Running `Invoke-StaticChecks.ps1 -Baseline <sha> -IncludeUntracked -Checks
  line-length` executes only the `line-length` check and skips unrelated
  triggered checks; passing an unknown check name exits non-zero.
- `.agents/skills/create-follow-up-plans/references/worker.md` step 3 invokes
  `Invoke-StaticChecks.ps1` with `-Checks line-length`.
- `.agents/skills/resolve-findings/SKILL.md` `## Inputs` states that the
  prescribed check stays focused and leaves the full static-check pass to
  main's next step.
- `Invoke-StaticChecks.ps1` (full pass) passes all triggered rows on the edited
  tree.

## Notes

- Consolidated from four audited workflow-incident keys (6 rows total) across
  `create-follow-up-plans`, `resolve-findings`, and `prepare-change`.
