<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-30T21:08:39.381Z","dependsOn":[]} -->
# Fix session-housekeeping and side-workflow skill defects

## Context

An audit of the Change Workflow at baseline
`e1c6ef90f35ea2669c26678816ea900874fca237` found ten pre-existing defects:
nine in the session-housekeeping skills (`/eod`, `/cleanup-worktrees`) and the
side workflows (`/refactor-candidates`, `/external-deep-analysis`,
`/external-architecture-review`, `/sweep`, `/reduce-file`), and one pair of
near-copies in `/compile` and `/agent-harness`. Each was confirmed against
source at that baseline (line numbers below are at that commit). They share
this Plan because the user directed that the audit's issues be combined into
shared Plan files; this grouping is the author's.

1. Side workflows join the Change Workflow with no tier and skip the step
   script. `.agents/skills/refactor-candidates/SKILL.md:60-62` carries its
   change "from its `Run targeted pre-review checks` step";
   `.agents/skills/external-deep-analysis/SKILL.md:171-173` enters at the
   Verify the acceptance table and Verify and land steps. The tier is locked
   at the Approve and classify step (`.agents/references/change-workflow.md:201-209`),
   `Get-ChangeWorkflowSteps.ps1:112` makes `-Tier` mandatory, the step script
   first runs at the end of the Implement and propagate step
   (`change-workflow.md:309-324`), and "landing refuses a candidate the rounds
   do not cover" (`change-workflow.md:389-392`). Followed literally, both
   skills reach `/finalize-changes` with no review rounds and are refused.
2. Architecture lens reviewers get a finding shape that breaks the shared
   handoff form. `.agents/skills/external-architecture-review/SKILL.md:78-91`
   requires a multi-line `[severity/category]` block with `Evidence`,
   `Lens D evidence`, `Impact`, `Correction`, and `Confidence` lines, and
   line 98 dispatches each lens as a `reviewer`.
   `.agents/references/subagent-handoff.md:15,27-28` requires one-line
   `Findings` rows graded by its `## Severity` scale, and
   `.agents/scripts/Invoke-SubagentStopHook.ps1:23` enforces the form for
   `reviewer`. A lens reviewer cannot satisfy both, and main must regrade
   every finding.
3. `/external-deep-analysis` steps 4-6
   (`.agents/skills/external-deep-analysis/SKILL.md:51-65`) have main run
   `Invoke-CodeQualityMetrics.ps1 ... -Phase0Hints -OutputPath` itself and read
   the full report's `current.targetMetrics` and `current.corpusMetrics`.
   `change-workflow.md:41` assigns `/code-quality-metrics` to `researcher`, and
   `.agents/skills/code-quality-metrics/SKILL.md:34-52` dispatches one
   `researcher` and forbids restating a command line in the brief, but its
   `## Inputs` has no field requesting the Phase-0 hints digest
   (`references/worker.md:21-25` owns `-Digest`, `-Phase0Hints`,
   `-DigestPath`).
4. `/refactor-candidates` step 3 (`SKILL.md:38-40`) and its Rules
   (`:79-80`) have main read the code each `rejected` verdict cites, against
   `change-workflow.md:144-148`, which delegates main-session source checks to
   `locator`.
5. `/eod` resume text (`.agents/skills/eod/SKILL.md:38-53`) tells the resumed
   session to resolve conflicts, recover files from a `fork-point-recovery-*`
   stash, and compare `git diff <recorded Baseline> <stash>`. Commit 109141d3d
   removed the reattach-time fork-point repair:
   `.agents/scripts/Start-AgentWorktreeSession.ps1:103` now reads "Reattach
   restores worktree identity only", and the stash is created only by
   `Repair-AgentWorktreeForkPoint` (`AgentWorktreeSession.psm1:276,292`),
   which reattach no longer calls.
6. `/eod` step 4 (`eod/SKILL.md:33-37`, recorded at `:59`) takes `Baseline`
   from `Get-AgentWorktreeSessionContext`, while
   `.agents/references/subagent-reporting.md:61-67` says inside a `/next-plan`
   run to use the recorded `Baseline` governed by
   `.agents/skills/next-plan/references/claim-results.md`
   `## Session baseline and the sync object` and not to run
   `Get-AgentWorktreeSessionContext` separately.
7. `/cleanup-worktrees` step 2 (`SKILL.md:38-40`) says to start in the primary
   checkout resolved with `git rev-parse --show-toplevel`. From a session
   worktree that returns the worktree, `cleanup-worktrees.ps1:187-196` then
   refuses, `Invoke-PreToolUseHook.ps1:5,34,39` blocks every directory change,
   and the skill Rules (`:87-89`) forbid workarounds, so a wrapper session has
   no correct action.
8. `/sweep` steps 9-10 (`.agents/skills/sweep/SKILL.md:121-131`) end "Done
   when they pass" and "Done when every build passes" with no failure route,
   while step 6 (`:108-110`) routes build failures to `implementer`
   `/resolve-findings`; a sweep does not follow the Change Workflow
   (`change-workflow.md:157`), so its Step 5 rewrap rule
   (`change-workflow.md:335-337`) does not reach it.
9. The `/reduce-file` thresholds are owned by
   `.agents/scripts/Get-AnalysisManifest.ps1:19-20`
   (`$script:HeaderTokenThreshold`, `$script:ImplementationTokenThreshold`,
   applied at `:140-141` to set `reduceFileCandidate`) but copied as numbers
   into `.agents/skills/external-refactor-clean/references/worker.md:33-34` and
   `.agents/skills/reduce-file/references/worker.md:25-28`, against the root
   `AGENTS.md` rule that a doc never copies a value code owns.
10. The paragraph on running a skill inside another dispatch's own task is
    near-identical in `.agents/skills/compile/SKILL.md:125-141` and
    `.agents/skills/agent-harness/SKILL.md:189-202` (one `Decisive checks` row
    per run, a working-tree summary row without `git status --porcelain`
    output, every complete run handoff in one `Temp/` file with one
    `## Run <n>` heading per run, and the running skill's own `## Handoff`
    placement taking precedence) — a progressive-disclosure violation.

## Design

Each item is an instruction-text edit; no script changes. Where an item allows
two fixes, the choice below is the author's recommendation with its rationale,
not a user decision.

1. Recommended: both skills enter at the Approve and classify step (classifying
   the Plans-and-log change by `.agents/references/risk-tiers.md`), then run
   the step script as the Implement and propagate step states and continue
   from there, citing steps by heading name. Rationale: it reuses the existing
   classification and step-script route instead of fixing a tier in skill text
   that `risk-tiers.md` owns.
2. Recommended: lens reviewers return the shared handoff form, one `Findings`
   row per finding graded by `subagent-handoff.md` `## Severity`, with the
   category in the claim; the `Lens D evidence`, `Impact`, `Correction`, and
   `Confidence` detail goes in one `Temp/` file section per finding cited under
   `Evidence`. Steps 9, 16, and 17 read that detail from the cited sections.
   Rationale: the stop hook already enforces the shared form for `reviewer`.
3. Add an `## Inputs` field to `/code-quality-metrics` requesting the Phase-0
   hints digest for `Snapshot`, leaving flag spellings to the worker. Steps 4-6
   of `/external-deep-analysis` dispatch one `researcher` with that field,
   which returns the digest's `profile`, `targetSelection`, `coverage`, and the
   four `verbosity`/`excessDecisions` values inline and the digest file
   (holding `hints`) under `Evidence`; step 10 forwards that file unchanged.
   The single-capture rule in its `## Rules` is preserved.
4. Step 3 dispatches one `locator` that quotes each cited line of every
   `rejected` verdict; main judges each reason from the quotes. Update the
   `## Rules` sentence to match.
5. Cut the resume text's conflict, recovery-stash, and stash-diff sentences.
   Recommended: keep one sentence — if the current `Baseline` differs from the
   recorded one, record the new one and rerun every build and check recorded
   at the old one. Rationale: `Repair-SessionForkPoint.ps1` (which
   `Reset-AgentWorktree.ps1:27` directs the user to) can still move it.
6. Step 4 uses the recorded session baseline when one is in context (a
   `/next-plan` run, per `subagent-reporting.md` `## Task brief`) and
   runs `Get-AgentWorktreeSessionContext` otherwise.
7. Step 2: when `git rev-parse --show-toplevel` differs from the parent of
   `--git-common-dir`, stop and tell the user to run `/cleanup-worktrees` in a
   session opened on the primary checkout.
8. Step 9 routes each `line-length` failure to an `implementer` rewrap and any
   other failure to `implementer` `/resolve-findings`; step 10 routes build
   failures to `implementer` `/resolve-findings`, as step 6 does.
9. Replace the numbers with citations: `external-refactor-clean` cites the
   manifest's `reduceFileCandidate` flag; `reduce-file` cites the two
   `Get-AnalysisManifest.ps1` variables.
10. State the shared rule once in `subagent-handoff.md` `## Handoffs` (a skill
    run inside another dispatch's own task) and have both skills cite it,
    keeping only their own decisive field (`/compile`: the build's success or
    failing-build row; `/agent-harness`: `Criterion results`) and `/compile`'s
    `Changed files`/`Build required` sentence.

## Critical files

- `.agents/skills/refactor-candidates/SKILL.md`
- `.agents/skills/external-deep-analysis/SKILL.md`
- `.agents/skills/external-architecture-review/SKILL.md`
- `.agents/skills/code-quality-metrics/SKILL.md`
- `.agents/skills/external-refactor-clean/references/worker.md`
- `.agents/skills/reduce-file/references/worker.md`
- `.agents/skills/eod/SKILL.md`
- `.agents/skills/cleanup-worktrees/SKILL.md`
- `.agents/skills/sweep/SKILL.md`
- `.agents/skills/compile/SKILL.md`
- `.agents/skills/agent-harness/SKILL.md`
- `.agents/references/subagent-handoff.md`

## In scope

- `refactor-candidates/SKILL.md` steps 3 and 7 and `## Rules`.
- `external-deep-analysis/SKILL.md` steps 4-6 and 10 and step 28.
- `external-architecture-review/SKILL.md` steps 9, 16, and 17 (finding shape
  and consolidation reads).
- `code-quality-metrics/SKILL.md` `## Inputs` (one new field).
- The threshold sentences at `external-refactor-clean/references/worker.md`
  step 6 and `reduce-file/references/worker.md` step 2.
- `eod/SKILL.md` steps 4 and 5 (Baseline source and resume text).
- `cleanup-worktrees/SKILL.md` step 2.
- `sweep/SKILL.md` steps 9 and 10.
- The in-task-run paragraphs in `compile/SKILL.md` and
  `agent-harness/SKILL.md`, and one new statement in `subagent-handoff.md`
  `## Handoffs`.

## Out of scope

- Every script, including `Invoke-CodeQualityMetrics.ps1`,
  `Get-AnalysisManifest.ps1`, `cleanup-worktrees.ps1`, and the hooks.
- `/eod` versus the 48-hour `/cleanup-worktrees` removal, and a session opened
  directly on main having no landing owner (excluded by the user).
- The session-start budget, SubagentStop and PreToolUse hooks, the
  subdirectory-AGENTS hook header, injection size, the canonical `pwsh` form,
  and dense-paragraph splitting, which other Plans own.
- Any other wording in the listed files.

## Risk tier

Tier 2 — trigger: scoped tool behavior of the Change Workflow instructions
(which role runs the metrics capture, the lens reviewer return shape,
side-workflow entry and failure routing); instruction Markdown only, with no
script, determinism/CRC, wire, serialization, threading, or trust-boundary
exposure. No build or live verification applies.

## Acceptance criteria

- Neither `/refactor-candidates` nor `/external-deep-analysis` enters the
  Change Workflow after the Approve and classify step, and both reach the step
  script before landing.
- The architecture lens finding shape is the shared handoff form graded by
  `## Severity`.
- `/external-deep-analysis` no longer has main run
  `Invoke-CodeQualityMetrics.ps1` or read its report, and its brief needs no
  command line.
- `/refactor-candidates` main reads no source.
- `/eod` text names no recovery stash or reattach conflict, and its Baseline
  source follows `subagent-reporting.md` inside a `/next-plan` run.
- `/cleanup-worktrees` step 2 gives a followable action from a session
  worktree.
- `/sweep` steps 9 and 10 each name a failure route.
- No skill document states the two `/reduce-file` threshold numbers.
- The in-task-run rule appears once, in `subagent-handoff.md`, cited by both
  skills.

## Notes

Cite Change Workflow steps by heading name, as `change-workflow.md` requires.
Changed skill packages take `/external-skill-creator` validation through the
normal workflow.
