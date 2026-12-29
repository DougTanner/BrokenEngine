# Projects - Engine Applications

## Overview

Each directory under `Projects/` is an engine application. Game projects use
`game::`; `ModelViewer` is a standalone application whose build explicitly uses
TestGame data. Its application contracts belong to
[ModelViewer/AGENTS.md](ModelViewer/AGENTS.md).

## Standard Project Layout

A game project is a `Projects/<Name>` directory holding both
`Platforms/VisualStudio2026/<Name>.vcxproj` (client) and `<Name>Server.vcxproj`
(server). `Get-AgentGameProjects` in `.agents/scripts/AgentScriptCommon.psm1`
and DataPacker's zero-argument discovery (`DataPacker/Source/Main.cpp`) apply
the same vcxproj test and ordinal ordering; a change to the discovery rule
changes both. ModelViewer has no server project, so it is not a game project:
`/compile` builds it as its own target and `/update-vcxproj` keeps its
selective membership.

A game project provides:

- `Projects/<Name>/Platforms/VisualStudio2026/`: `<Name>.sln` and
  `<Name>.vcxproj` (client), `<Name>Server.sln` and `<Name>Server.vcxproj`
  (server), each `.vcxproj` with its adjacent `.vcxproj.filters`, and the
  generated `Output/Data`
- `Projects/<Name>/Data/` — required: DataPacker reads it as the game project's
  data input; `Data/Shaders/` holds the game project's shader sources, and the
  required `Data/TuningConstants.json` its tuning values
  (`../DataPacker/Source/AGENTS.md` `## Output Structure`)
- `Projects/<Name>/Source/Pch.h`
- `Projects/<Name>/Source/Frame/Collections/`, once the game has a collection
- `Projects/<Name>/Documents/AgentHarness.md`

The shared checkers `.agents/scripts/Invoke-CollectionLayoutCheck.ps1` and
`.agents/scripts/Invoke-IncludeOrderCheck.ps1`, `/update-vcxproj`'s
`Update-EngineVcxprojItem.ps1` and `Invoke-VcxprojPairCheck.ps1`, `/compile`,
the bootstrap Shared-data refresh (`.agents/scripts/Bootstrap-AgentTools.ps1`),
the `/agent-harness` claim, DataPacker's zero-argument run, diagsession
symbolization, and code-quality metrics history derive each game project's paths
from its name. A new game project that follows this layout needs no change to
that tooling.

## Autonomous Project Mode

A private project opts in with standalone
`<!-- broken-engine-autonomous-mode/v1 -->` (outside fences/inline code)
committed in primary `HEAD:AGENTS.md` (regular blob); unlanded edits never
self-grant. `Test-AgentProjectAutonomousMode` and
`Test-AgentSessionAutonomousMode` (`.agents/scripts/AgentScriptCommon.psm1`)
fail closed and drive `Invoke-NextPlanClaim.ps1`,
`Get-ChangeWorkflowSteps.ps1`, and `Invoke-FinalizePrivateProject.ps1`.

- **Strict scope:** Applies only while every planned/changed path stays inside
  opted-in private project(s) (`/next-plan` enforces planned `Slices` paths);
  any outside path (public `Documents/Plans/` or `WorkflowIncidents/` included)
  reverts to interactive Change Workflow.
- **Engine Plan requests:** Sessions may file generic engine Plans under public
  `Documents/Plans/<Area>/` with zero private names, paths, or details; landing
  and execution run interactively.
- **Checkpoint & incidents:** `/next-plan-checkpoint-review` stays active.
  Under `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`'s
  owner-based routing, private-project owners keep autonomy while
  engine/workflow owners revert to interactive landing.
- **Refactor log:** Step 9 skips private-project `size observation`,
  `refactor observation`, and design-suggestion rows in public
  `Documents/Investigations/Engine/RefactorCandidates.md`.
- **Overridden pauses (pure autonomous only):** Resolve ambiguity/plan choices
  from project `AGENTS.md` and `Documents/Design/` (never attributed to user),
  read by a worker (the preparation `planner`, or a `researcher` for a later
  question) that returns the answer and its reason to main; self-select after
  `/plan-alternatives` researchers; self-resolve Tier-3 `/external-grill-plan`
  and `/next-plan` `### Implementation approval`; verify visuals via
  `/agent-harness` or ModelViewer screenshots + `/resolve-findings` instead of
  Visual Studio F5; file `/over-engineering-review` suggestions, outside-repo
  reviewer questions, and (on Step 6 escalation/wrap-up with a clean core)
  separable deferrals or churning sub-part back-outs via
  `/create-follow-up-plans`.
- **Preserved gates & stops:** Automated reviews (`/plan-audit`,
  `/plan-simplicity-review`, `/verify-external-claims`,
  `Get-ChangeWorkflowSteps.ps1` rounds + Tier-3 `/adversarial-review`),
  `Invoke-StaticChecks.ps1`, `/compile`, `/agent-harness`,
  `Test-ReviewRoundCoverage`, `Test-FinalizePlanDependencies`, and landing lock
  stay enforced. Stop for the user on any outside path, `/finalize-changes`
  `### Post-confirmation stops` `(a)`–`(f)`, a broken core at Step 6
  escalation/wrap-up, explicit-authority overrides (`-Reject`,
  `-UserAuthorizedTakeover`, `-AllowAgentCliMismatch`, live-PID/foreign-lock),
  or spend/billing caps (`/deploy-server`, cloud provisioning, project API
  credit caps).

## Post-Landing Script

A private project may track `Scripts/Invoke-PostLanding.ps1`. The landing that
puts the project's commit on primary runs it from the session worktree root once
the landing lock is released:

```powershell
pwsh -NoProfile -NonInteractive -File Projects/<Name>/Scripts/Invoke-PostLanding.ps1 -EngineCommit <commit>
```

- `<commit>` is the engine commit landed with the project, on a rerun too, or,
  when none was, the engine primary tip when the landing script or its rerun
  ran. The project clone's `HEAD` is the landed commit; the session's engine may
  still be older, so a script that needs that engine fast-forwards to it.
- A script that reads packed data takes the directory from its builds' Shared
  data records (`Get-AgentSharedDataRecord`), because `Output\Data` may not be
  the data the build used, and copies it under `Invoke-AgentBootstrapLock` on
  the primary checkout, so the copy cannot overlap a refresh.
- The last stdout line is the summary. A non-zero exit is a failure whose last
  stderr line is the reason; the landing stands.
- That command is also the retry, run from the same worktree before its next
  task. A rerun of an already-landed landing reports it and never runs it.

## See Also

- Agent command field rules: `TestGame/Source/Agent/AGENTS.md`
- Agent game contract: a game project provides the names
  `../Engine/Source/Agent/AGENTS.md` `## Game contract` lists, and may take over
  an engine agent command (`## Architecture` there)
- Plans: before editing a Plan under `Projects/<Name>/Documents/Plans/`, read
  and follow `../Documents/Plans/AGENTS.md`
