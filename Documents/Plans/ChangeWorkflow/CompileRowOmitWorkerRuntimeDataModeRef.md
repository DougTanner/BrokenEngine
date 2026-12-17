<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-17T18:57:41.386Z","dependsOn":[],"tier":2} -->
# Stop Citing Worker-Only runtime-data-mode.md in Step Script Compile Row

## Context

In `.agents/scripts/Get-ChangeWorkflowSteps.ps1:549-555`, when `-HarnessChecks`
is set, `$compileScope` (emitted on the `builder /compile` prepare row at
`:652`) instructs main to reuse a prior build handoff only when it still applies
to the current edited inputs and "resolved Local vs Shared runtime-data mode
(`.agents/skills/compile/references/runtime-data-mode.md ## Mode selection`,
never a stale pre-edit build)".

That reference is worker-owned, not main-readable:

- `.agents/skills/compile/references/worker.md` exists, so
  `Test-SkillHasWorkerRef 'compile'` returns `$true` and
  `Get-MainWorkflowRefKey` returns `$null` for
  `.agents/skills/compile/references/runtime-data-mode.md` in
  `Get-TranscriptProjection.ps1:310-346` (under
  `.agents/skills/next-plan-checkpoint-review/scripts/`).
- `.agents/references/subagent-reporting.md:140-145`
  (`## Pre-dispatch inventory and bounded reading`) assigns whole-read
  allowlist ownership to `Get-TranscriptProjection.ps1` and instructs main to
  pass `references/worker.md` and worker-only references by path in
  `Governing paths:` instead of opening them in main.
- `.agents/skills/compile/SKILL.md:78-80` already states that the build resolves
  its runtime-data mode itself, and `:107-110` (`## Handoff`) already requires
  every game and ModelViewer `/compile` handoff's `Decisive checks` to report
  `/p:DataBuildMode`, `/p:RunDataPacker`, and `/p:GameDataDirectory`.

Because `$compileScope` cites
`.agents/skills/compile/references/runtime-data-mode.md ## Mode selection` inside
a manager-read row while asking main to judge reuse, main is prompted to open
the ~19 KB worker-only reference (observed in prior session checkpoint reviews
when main opened `runtime-data-mode.md` before build/harness routing).

Pre-existing and out-of-scope proof: verified at baseline
`aaaead4056dbb133e97a91658e832ec533068c28` that
`.agents/scripts/Get-ChangeWorkflowSteps.ps1:549-555` is unchanged from
baseline and was explicitly excluded as an out-of-scope sibling site during
adjacent step-script sync-row work.

## Design

Author's recommendation: rewrite the `-HarnessChecks` clause appended to
`$compileScope` in `.agents/scripts/Get-ChangeWorkflowSteps.ps1:549-555` to
remove the `.agents/skills/compile/references/runtime-data-mode.md ## Mode
selection` citation while keeping the manager-side reuse boundary. Phrase the
reuse check strictly in terms of manager-visible facts: reuse only a latest
successful post-edit `/compile` handoff that already covers the scenario's
project, executables, and configuration per `/agent-harness ## Inputs`, has no
subsequent edits to code or data inputs (nor a data-mode or `shared-data.*`
residual invalidating its reported `/p:DataBuildMode`), and otherwise dispatch
`builder /compile` so `builder` resolves Local vs Shared runtime-data mode
itself.

Rationale: removes the direct prompt for main to open a ~19 KB worker-only
reference without duplicating `runtime-data-mode.md` rules into the step script
or weakening protection against reusing a stale pre-edit or mode-mismatched
build before `/agent-harness`.

Exposure: Change Workflow step-script row text only. No C++, GLSL,
determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire, affinity,
threading, allocation, shader, build/bootstrap coordination, or
live-verification exposure.

## Critical files

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1` — `$compileScope` under
  `if ($HarnessChecks)` (`:549-555`) and `builder /compile` row (`:652`)

## In scope

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`: update only the
  `if ($HarnessChecks)` `$compileScope` clause (`:549-555`) so the emitted
  `builder /compile` row omits
  `.agents/skills/compile/references/runtime-data-mode.md` while keeping the
  `/agent-harness` trigger requirement, build-handoff reuse guard against stale
  pre-edit or mode-invalidated builds, and fallback dispatch to `builder`.

## Out of scope

- All other rows, arguments, and logic in
  `.agents/scripts/Get-ChangeWorkflowSteps.ps1`.
- `.agents/skills/compile/references/runtime-data-mode.md`,
  `.agents/skills/compile/SKILL.md`, `.agents/skills/agent-harness/SKILL.md`,
  `.agents/references/change-workflow.md`,
  `.agents/references/execution-card.md`, and
  `.agents/references/subagent-reporting.md`.
- `$script:MainOwnedReferenceDocs` and `Get-MainWorkflowRefKey` in
  `Get-TranscriptProjection.ps1` (under
  `.agents/skills/next-plan-checkpoint-review/scripts/`).

## Risk triggers and invariants

- Tier 2 (`.agents/references/risk-tiers.md`): scoped Change Workflow tool
  behavior change in `.agents/scripts/Get-ChangeWorkflowSteps.ps1` altering
  manager-facing dispatch instructions, with no Tier-3 surface touched (no
  build/bootstrap lock or cross-session coordination change).
- Invariants:
  - `Get-ChangeWorkflowSteps.ps1` with `-HarnessChecks` still exits `0`,
    preserves `Format-Rows` layout and all other rows, requires the `/compile`
    brief to state the `/agent-harness` trigger of `/compile ## Inputs`,
    forbids reusing stale pre-edit builds or builds invalidated by subsequent
    code/data-input edits or data-mode residuals, and dispatches `builder
    /compile` when no valid covering build handoff exists.
  - `builder` continues to own runtime-data mode resolution per
    `.agents/skills/compile/SKILL.md` and `references/runtime-data-mode.md`.

## Acceptance criteria

1. Running `Get-ChangeWorkflowSteps.ps1` with `-HarnessChecks` against a case
   that emits the `builder /compile` prepare row (for example, a disposable
   fixture or edited worktree):

```powershell
pwsh -NoProfile -NonInteractive -File .agents/scripts/Get-ChangeWorkflowSteps.ps1 -RepositoryRoot '<fixture or worktree root>' -Baseline <baseline> -Tier 2 -HarnessChecks
```

   exits `0`, omits `runtime-data-mode.md` from the emitted `builder /compile`
   row, and retains the `/agent-harness` trigger, post-edit covering-handoff
   reuse guard, and dispatch-when-absent rule.
2. `Invoke-StaticChecks.ps1`, run as `.agents/references/change-workflow.md`
   documents it, exits `0` with every triggered check passing.

## Notes

- `Find-DuplicatePlanCandidates.ps1` at baseline
  `aaaead4056dbb133e97a91658e832ec533068c28` found 22 live Plans (3 sharing
  `.agents/skills/compile/SKILL.md` or
  `.agents/skills/compile/references/runtime-data-mode.md`) and zero
  duplicates covering `$compileScope` in `Get-ChangeWorkflowSteps.ps1`.
