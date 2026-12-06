<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T19:20:13.792Z","dependsOn":[],"tier":2} -->
# Fix: Change Workflow visual verification — main lands without the user's visual sign-off pause

## Context
- 2026-12-06, session branch `claude/16858ab0-db14-4272-8192-03e779e90333`,
  `/next-plan` run of a water lighting change (shader edits under
  `Engine/Data/Shaders/Water/` plus new Tweaks sliders in
  `Engine/Source/Ui/Screens/TweaksScreen/TweaksScreenLighting.cpp`) whose
  acceptance criteria AC1-AC4 were user visual sign-off. After review round 8
  closed `done`, main ran `Complete-NextPlan.ps1` and dispatched
  `/finalize-changes` preparation with no pause; the finalizer reported AC1-AC4
  UNVERIFIED, and the user then asked why the workflow had not paused for
  testing with the absolute client and server `.sln` paths. The user directed
  this follow-up: make the instructions clearer or have a subagent remind the
  main session.
- What main had in hand: the `/prepare-change` handoff reported
  `Harness checks: no`; the `/implement-plan` handoff listed
  `Runtime acceptance requests: ... AC1-AC4 user visual sign-off`; main had the
  `change-workflow.md` Step 5 pointer in context but never opened
  `visual-verification.md`.
- Where the rule lives today (observed at baseline 797a6603e):
  - `.agents/references/visual-verification.md` `## Verification loop` steps
    3-6 own the pause: once the review rounds and their final static checks and
    builds are done, pause before `/finalize-changes` preparation, give the
    absolute worktree client and server `.sln` paths, explain what to examine
    and which Tweaks sliders, and wait for sign-off.
  - Its only workflow pointer is the parenthetical closing
    `.agents/references/change-workflow.md` `#### Step 5 — Run targeted
    pre-review checks` ("the step script schedules post-edit `/agent-harness`;
    visual and rendering features use
    `.agents/references/visual-verification.md` instead").
  - `.agents/references/execution-card.md` (the `Acceptance checks` template
    bullet) routes visual/rendering criteria to `visual-verification.md`, but
    nothing downstream reads that routing.
  - `.agents/scripts/Get-ChangeWorkflowSteps.ps1` takes `-HarnessChecks` (set
    from the planner handoff's `Harness checks: yes`, `change-workflow.md`
    Step 4) and prints a `runner /agent-harness` row in its prepare rows and in
    `Get-DoneLines`, the done output main reads just before landing; it has no
    visual analogue, so the done output for a visual change prints only the
    static-checks and `/compile` rows and `Review rounds: done at round <n>`.
  - `.agents/skills/prepare-change/SKILL.md` `## Handoff` returns
    `Harness checks: no | yes` but no visual-check field.
  - `.agents/skills/next-plan/SKILL.md` `## Steps` steps 8-10 go from
    implementation to `Complete-NextPlan.ps1` and `/finalize-changes` ("Only
    after implementation is accepted and verified") without naming the visual
    pause.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 0a07e7cb-af9d-4d18-b65d-d3bf20d4ae9c
- Worktree/branch UUID: 16858ab0-db14-4272-8192-03e779e90333
- Session branch: claude/16858ab0-db14-4272-8192-03e779e90333
- Worktree: .claude\worktrees\BrokenEngine\16858ab0-db14-4272-8192-03e779e90333
- Landing ref: claude/16858ab0-db14-4272-8192-03e779e90333, the session branch
  above, which survives exactly as long as the worktree recorded above.
  The review ref the invoker passes to /next-plan-review: worktree reuse moves
  that branch past its landing, so the invoker never reviews the ref itself; it
  resolves the ref to the commit that added this Plan with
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
  Claude review requires the conversation session ID above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and the
recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

Options the author weighed (root `AGENTS.md` `## Directives` prefers a script,
hook, or tool result wherever a program can decide a rule):

- A. Clearer prose only: promote the Step 5 parenthetical to its own sentence
  and name the pause in `/next-plan` step 10. Cheapest, but the observed
  failure was a pointer main already had in context and did not follow; more
  prose at the same layer does not change what main is shown at the moment it
  decides to land.
- B. A subagent reminder: have `/finalize-changes` preparation, or the
  `/next-plan` run checkpoint, flag unverified visual criteria. This fires
  after the decision: in the observed run the finalizer did report AC1-AC4
  UNVERIFIED, but only after `Complete-NextPlan.ps1` had exited the claim, and
  it adds a dispatch to every landing.
- C. A deterministic emitted row, mirroring `-HarnessChecks`: the planner
  handoff gains `Visual checks: no | yes`, `yes` when the card's active-stage
  `Acceptance checks` route any criterion to `visual-verification.md`; main
  passes a new `-VisualChecks` switch to `Get-ChangeWorkflowSteps.ps1` exactly
  as it passes `-HarnessChecks`; with it, `Get-DoneLines` prints one `main`
  row after the static-checks, `/compile`, and `/agent-harness` rows naming
  `.agents/references/visual-verification.md` `## Verification loop` steps
  3-6 as the pause before `/finalize-changes` preparation. Main reads the done
  output immediately before landing, so the reminder appears at the decision
  point, and the switch persists into every rerun the close row prints
  ("current ... switches").
- D. An inventory-derived trigger (C without the planner field, set from
  changed paths such as `Engine/Data/Shaders/**`). Needs no planner input, but
  misfires both ways: a visual change can be C++-only (Tweaks sliders,
  uniforms) and a shader change can be non-visual.

Recommended: C. It is the one option that puts the rule in a tool result at the
moment main decides to land, reuses the existing `-HarnessChecks` mechanism so
the two patterns stay parallel, and keeps `visual-verification.md` the single
owner of the pause's content (the row cites it rather than restating it). The
Step 5 parenthetical then becomes the sentence telling main to pass
`-VisualChecks`, rather than a second pointer. The executing session confirms
this choice after root-causing.

## Critical files
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1` — header `# Parameters:`
  comment, `param` block, `Get-DoneLines`, and the `-StartRound` `$command`
  string built beside the `-HarnessChecks` append
- `.agents/skills/prepare-change/SKILL.md` — `## Handoff` field block and the
  paragraph defining `Harness checks`, plus the `## Inputs` card-update field
  list that names `Harness checks`
- `.agents/references/change-workflow.md` — Step 4's sentence that adds
  `-HarnessChecks`, and the Step 5 parenthetical pointing to
  `visual-verification.md`
- `.agents/references/visual-verification.md` — `## Verification loop` step 3,
  only if the row's wording needs a matching anchor

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: the
  `-VisualChecks` switch and its done-output row in
  `Get-ChangeWorkflowSteps.ps1`, the `Visual checks` handoff field in
  `prepare-change/SKILL.md`, the Step 4 switch sentence and Step 5
  parenthetical in `change-workflow.md`, and at most a wording touch to
  `visual-verification.md` step 3

## Out of scope
- The landed change the session produced
- `.agents/skills/next-plan/SKILL.md` steps 8-10 and
  `.agents/skills/finalize-changes/`: the done-output row reaches main before
  step 10's claim exit, so neither needs a second reminder
- Option B's subagent check and option D's path trigger, unless root-causing
  disproves option C
- The visual-verification role naming and its placement against open rounds,
  planned in `Documents/Plans/ChangeWorkflow/AlignReviewLoopSkillsWithRounds.md`
  Design item 13; the card `Roles` and `Harness checks` keying, planned in
  `Documents/Plans/ChangeWorkflow/FixPlanningStepContradictions.md`
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Tier 2, trigger: one subsystem's tool behavior (the Change Workflow step
script's printed rows and the planner handoff). Escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths. The
row cites `visual-verification.md` and copies none of its steps.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation: a
  default `Get-ChangeWorkflowSteps.ps1` run with `-VisualChecks` on a tree
  whose review rounds are done prints a `main` visual-verification pause row
  naming `.agents/references/visual-verification.md` before the
  `Review rounds:` line, and the same run without the switch prints no such row
- A planner handoff for a card that routes a criterion to
  `visual-verification.md` reports `Visual checks: yes` under
  `prepare-change/SKILL.md` `## Handoff`, and `change-workflow.md` Step 4 tells
  main to pass `-VisualChecks` from it
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes
Minor file overlap with the two Plans named under `## Out of scope` is accepted
(`Documents/Plans/AGENTS.md` `## Plan files`); none is a directional
prerequisite, so `dependsOn` stays empty. If `FixPlanningStepContradictions.md`
lands first and rekeys `Harness checks`, key `Visual checks` the same way so the
two fields stay parallel.
