<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T14:38:52.832Z","dependsOn":[]} -->
# Fix: .agents/skills/next-plan — stop main from reading claimed Plan ## Critical files

## Context

Three distinct session branches observed main reading the claimed Plan's
`## Critical files` (and risk-tier statement) before dispatching the step-4
`/prepare-change` `planner`, pulling Plan text into main and triggering
`.agents/scripts/Invoke-SubdirectoryAgentsHook.ps1` to inject
`Documents/AGENTS.md` and `Documents/Plans/AGENTS.md` into main:

- 2026-11-27 (`claude/42c4f9e8-d86f-43ad-89e1-aa362d097a11`): selector claimed
  Plan `## Critical files` at offset 160; observed: unmeasured chars entered
  main; bounding: pass the claim receipt's section range to the planner and let
  it read the file list.
- 2026-11-28 (`agy/3a0f6f92-51be-4626-9fb3-6c3e5eae23d3`): selector
  PostInvocation delivery after claimed Plan `## Critical files` read; observed:
  `Documents/AGENTS.md` and `Documents/Plans/AGENTS.md` injected into main;
  bounding: dispatch planner with claimed Plan path and section selectors so
  ancestor `AGENTS.md` bodies load in planner.
- 2026-11-29 (`agy/8e664639-c702-40c8-a855-05a2f9b18207`): selector `read_file`
  on claimed Plan `## Critical files` (lines 45-48) and risk-tier search;
  observed: PostInvocation hook injected `Documents/AGENTS.md` and
  `Documents/Plans/AGENTS.md` into main; bounding: return risk tier and critical
  files in claim receipt or let planner read them.

Verified in the current tree: `.agents/skills/prepare-change/SKILL.md`
`## Inputs` (`mode: claimed-plan`, lines 50-55) tells main to read the claimed
Plan's risk-tier statement (by line search) for role assignments and its
critical-files list for the `Governing paths` chain. Meanwhile,
`.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`
(`Get-PlanSectionMetadata`, lines 12-27, called at lines 118 and 263-264) emits
only `claim.lineCount` and `claim.sections` (`heading`, `startLine`, `endLine`)
and omits critical-file paths and risk-tier metadata. Following
`prepare-change/SKILL.md` therefore forces main to read the claimed Plan file
directly, which injects `Documents/AGENTS.md` and `Documents/Plans/AGENTS.md`
into main via the PostInvocation hook.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: 9231c4c7-f192-4570-ae98-f60adb923834
- Worktree/branch UUID: 8e664639-c702-40c8-a855-05a2f9b18207
- Session branch: agy/8e664639-c702-40c8-a855-05a2f9b18207
- Worktree: .agy/worktrees/BrokenEngine/8e664639-c702-40c8-a855-05a2f9b18207
- Landing ref: agy/8e664639-c702-40c8-a855-05a2f9b18207
  The review ref the invoker passes to /next-plan-review has two cases. When
  the `Observed in an earlier session` line is present, it is that line's
  landed commit hash, with no lookup. When that line is absent, the recording
  session is the observing session, and worktree reuse moves its branch past
  its landing, so the invoker never reviews the ref itself: it resolves the ref
  to the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), it runs the same command with
  `<ref>` omitted. A periodic Plan-history squash can make either command
  return an unrelated aggregate commit, and a landing that also deletes a
  similar file can make it return another session's commit, so review the
  result only when the commit is attributable to the observing session recorded
  above alone (its diff limited to that session's files); never review an
  aggregate or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above:
  Codex discovery requires a registered worktree, and Claude or agy review
  requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and, on Claude
or agy, the recorded conversation session ID; a Codex review supplies the client
and that review ref only. Then make the smallest fix inside the `## In scope`
boundary below.

Author's recommendation: update `.agents/skills/prepare-change/SKILL.md`
`## Inputs` (`mode: claimed-plan`) and `.agents/skills/next-plan/SKILL.md`
step 4 so main passes `claim.plan` and `claim.sections` line ranges to the
preparation `planner` without reading the claimed Plan file itself, letting the
`planner` read `## Critical files`, resolve ancestor `AGENTS.md` chains, and
determine the risk tier and role assignments. Rationale: main does not dispatch
downstream roles until after the `planner` returns `Classification` and the
execution card, so keeping Plan reads inside the `planner` avoids extending the
`Invoke-NextPlanClaim.ps1` receipt schema while preventing `Documents/AGENTS.md`
and `Documents/Plans/AGENTS.md` injection into main. If root-causing shows main
must still know critical files or risk tier before step 4 dispatch, emit them
from `Get-PlanSectionMetadata` in
`.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`, document the new
fields in `.agents/skills/next-plan/references/claim-results.md`, and update
`prepare-change/SKILL.md` `## Inputs` to consume the receipt instead of reading
the Plan file. If root-causing shows the fix lies outside that boundary, surface
it for re-planning instead of expanding scope.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`
- `.agents/skills/next-plan/references/claim-results.md`
- `.agents/skills/prepare-change/SKILL.md`
- `.agents/skills/prepare-change/references/worker.md`

## In scope

- Root-cause investigation as `## Design` states.
- The smallest resulting fix, confined to:
  - `.agents/skills/prepare-change/SKILL.md` (`## Inputs`, `mode: claimed-plan`
    ordinary-claim bullet) and `.agents/skills/prepare-change/references/worker.md`
    (step 1, if planner-side `Governing paths` discovery needs explicit wording);
  - `.agents/skills/next-plan/SKILL.md` (`## Steps` step 4) and, only if the
    chosen fix extends the claim receipt, `Get-PlanSectionMetadata` and its call
    sites in `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1` plus
    its documentation in `.agents/skills/next-plan/references/claim-results.md`.

## Out of scope

- The landed change the session produced.
- `.agents/scripts/Invoke-SubdirectoryAgentsHook.ps1`.
- Unrelated skills/scripts; any transcript path or transcript text in the repo.

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — changes the `/next-plan` /
`/prepare-change` dispatch contract and optionally `Invoke-NextPlanClaim.ps1`
receipt fields); escalate if the fix reaches build/bootstrap coordination. Never
embed transcript paths or home paths. No C++, shader, build, `.pack`, replay,
wire, or live-verification exposure.

## Acceptance criteria

- Under `/next-plan` step 4 (`mode: claimed-plan`), main dispatches the
  preparation `planner` without reading the claimed Plan's `## Critical files`
  or triggering `Documents/AGENTS.md` and `Documents/Plans/AGENTS.md` injection
  into main.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every row
  the change triggers passing.

## Notes

Consolidates the three-row
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` key
`(.agents/skills/next-plan, main reads the claimed Plan's ## Critical files instead of passing the claim receipt's section range to the planner)`.
