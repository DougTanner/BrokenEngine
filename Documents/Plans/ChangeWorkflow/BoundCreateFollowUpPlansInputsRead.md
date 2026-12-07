<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-07T00:06:00.038Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/skills/next-plan` — main reads `create-follow-up-plans` `## When to use` alongside `## Inputs` after step script routes follow-up

## Context
Three session branches recorded main reading more of
`.agents/skills/create-follow-up-plans/SKILL.md` than its `## Inputs` section
before dispatching the `/create-follow-up-plans` `implementer`, after the step
script or the run checkpoint had already routed the follow-up (rows deleted
from `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` when this
Plan was filed):

- 2026-12-04, `agy/c75d719a-4eac-4323-9733-40a22df645a5`, selector: read of
  `SKILL.md:25-67` (`## When to use` through the `## Handoff` heading); extra
  section entered main, characters unmeasured; bounding: read only `## Inputs`
  once the step script routes the follow-up.
- 2026-12-06, `claude/ff96043d-3b73-4029-8fef-e581c519b7ee`, selector: the same
  `SKILL.md:25-67` read; bounding: read only `## Inputs` and leave
  `## When to use` to the implementer.
- 2026-12-06, `claude/8085c48e-cf1a-43a2-9de2-bfaaa4ec6150`, selector: `Read`
  at offset 48, limit 20, which crossed into `## Handoff`; extra lines entered
  main; bounding: read only `## Inputs`.

Source facts at this revision:

- `.agents/skills/create-follow-up-plans/SKILL.md` holds `## When to use`
  (heading line 24), `## Inputs` (heading line 47), and `## Handoff` (heading
  line 67); the eligibility tests main does not need once routing is decided
  sit in `## When to use`.
- `.agents/references/subagent-reporting.md`
  `## Pre-dispatch inventory and bounded reading` already directs main to
  locate `## ` headings, read one section ending a line before the next
  heading, default to `## Inputs` at dispatch, and cite `## Handoff` in
  `Return:`. Every occurrence read past that bound, so prose at that point does
  not hold the read.
- `.agents/skills/next-plan/references/run-checkpoint.md`
  `## Follow-up routing` and the `WorkflowIncidents.md` header route a
  `rowCount` 3 key to one `/create-follow-up-plans` `implementer`, and
  `.agents/scripts/Get-ChangeWorkflowSteps.ps1` emits the
  `/create-follow-up-plans` row at Review and resolve correctness; neither
  names the section main reads before the dispatch.
- `Test-SkillSectionRead` in
  `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
  detects a section-crossing `SKILL.md` read only after the run, at the
  checkpoint. `.claude/settings.json` registers
  `.agents/scripts/Invoke-PreToolUseHook.ps1` for `Bash|PowerShell` only, so no
  tool result refuses the read when it happens.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 338e4d66-8322-4bab-92cd-ed772958eaf4
- Worktree/branch UUID: 8085c48e-cf1a-43a2-9de2-bfaaa4ec6150
- Session branch: claude/8085c48e-cf1a-43a2-9de2-bfaaa4ec6150
- Worktree: .claude\worktrees\BrokenEngine\8085c48e-cf1a-43a2-9de2-bfaaa4ec6150
- Landing ref: claude/8085c48e-cf1a-43a2-9de2-bfaaa4ec6150, the session branch
  above, which survives exactly as long as the worktree recorded above.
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
the provenance block above defines, supplying the recorded client and, on
Claude or agy, the recorded conversation session ID; a Codex review supplies
the client and that review ref only. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

The author recommends preferring a tool result over more prose, because the
existing bounded-reading prose already failed three times: for example, a
dispatch-row or routing output that hands main the exact `## Inputs` line range,
or a `Read` guard that refuses a section-crossing read of a public subagent
`SKILL.md` in main. Pre-staged for the fix session, not decided here: whether a
guard can tell main from a subagent (workers legitimately read a whole
`SKILL.md`), and how Codex and agy, which do not run the Claude hook, get the
same bound.

## Critical files
- `.agents/skills/next-plan/references/run-checkpoint.md`
- `.agents/references/subagent-reporting.md`
- `.agents/skills/create-follow-up-plans/SKILL.md`
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`
- `.agents/scripts/Invoke-PreToolUseHook.ps1`
- `.claude/settings.json`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: the
  `run-checkpoint.md` `## Follow-up routing` dispatch text, the
  `subagent-reporting.md` `## Pre-dispatch inventory and bounded reading`
  dispatch-read sentence, the `/create-follow-up-plans` `## When to use` and
  `## Inputs` sections, the `/create-follow-up-plans` row the step script
  emits, and a `Read` guard in `Invoke-PreToolUseHook.ps1` with its
  `.claude/settings.json` matcher

## Out of scope
- The landed change the session produced
- Section reads of other skills before dispatch, which
  `Documents/Plans/ChangeWorkflow/BoundVerifyExternalClaimsInputsRead.md` and
  `Documents/Plans/ChangeWorkflow/BoundPlanSimplicityReviewSectionReads.md`
  own, except where one guard mechanism necessarily applies to every public
  subagent `SKILL.md`
- The `/create-follow-up-plans` worker steps and `## Handoff` fields
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior: main's pre-dispatch read of one skill);
escalate if the fix reaches build/bootstrap coordination. Never embed
transcript paths or home paths. The `/create-follow-up-plans` brief still
carries every field its `## Inputs` requires, and a worker's own whole read of
the skill stays allowed.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  main's read before a `/create-follow-up-plans` dispatch covers only
  `## Inputs`
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
