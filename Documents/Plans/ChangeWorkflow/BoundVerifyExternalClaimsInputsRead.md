<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T18:31:45.791Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/skills/next-plan` — main reads whole `/verify-external-claims` SKILL.md instead of only `## Inputs`

## Context
Three session branches recorded main reading more of
`.agents/skills/verify-external-claims/SKILL.md` than its `## Inputs` section
before dispatching the `/verify-external-claims` `locator`:

- 2026-12-03, `claude/2594f0e3-1fa4-4b56-8ed6-7f9d34c049d4`, selector:
  whole-file read of the skill; bounding: read `## Inputs` and cite
  `## Handoff` in the locator brief.
- 2026-12-03, `claude/06a76bf0-790e-4b51-8e6d-f6336ca75020`, selector: read of
  lines 14-63 (`## Purpose` through `## Handoff`); unmeasured chars entered
  main; bounding: read only `## Inputs` and cite `## Handoff` in the locator
  brief.
- 2026-12-06, `claude/16858ab0-db14-4272-8192-03e779e90333`, selector: read of
  lines 14-29 (`## Purpose` plus `## Inputs`); unmeasured chars entered main;
  bounding: read only `## Inputs`.

`.agents/references/subagent-reporting.md`
`## Pre-dispatch inventory and bounded reading` already directs main to locate
`## ` headings and read only `## Inputs` at dispatch, citing `## Handoff`;
each occurrence read past that bound, so the instruction main follows at the
dispatch point does not hold the read to `## Inputs`.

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

## Critical files
- `.agents/skills/next-plan/SKILL.md`
- `.agents/references/subagent-reporting.md`
- `.agents/skills/verify-external-claims/SKILL.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: the
  `/next-plan` step text that routes main to `/verify-external-claims`, the
  `.agents/references/subagent-reporting.md`
  `## Pre-dispatch inventory and bounded reading` dispatch-read sentence, and
  the `/verify-external-claims` `## Purpose` and `## Inputs` sections

## Out of scope
- The landed change the session produced
- The `/verify-external-claims` `## Handoff` row forms, which
  `Documents/Plans/ChangeWorkflow/FixVerifyExternalClaimsHandoffRepeatsProof.md`
  owns
- Section reads of other skills, including the `/plan-simplicity-review` reads
  `Documents/Plans/ChangeWorkflow/BoundPlanSimplicityReviewSectionReads.md`
  owns
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior: main's pre-dispatch read of one skill);
escalate if the fix reaches build/bootstrap coordination. Never embed
transcript paths or home paths. The `locator` brief still carries every
request field `/verify-external-claims` `## Inputs` requires.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  main's read before a `/verify-external-claims` dispatch covers only
  `## Inputs`
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
