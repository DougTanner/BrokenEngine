<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T21:09:15.846Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/skills/next-plan` — main pastes `/verify-external-claims` verdicts into worker briefs instead of saving them once and citing path, selector, and claim IDs

## Context

- 2026-12-05, `claude/ff3384b3-d498-41ac-8a79-7d1ff7d3be1b`: `Agent` briefs to
  write accepted review findings and to file a follow-up Plan each carried the
  EC-01 source and verdict rows inline, chars unmeasured; bounding: save the
  rows once and pass the report path, section selector, and claim IDs.
- 2026-12-05, `claude/0170032a-600d-4f0f-8bc2-0037b21fc106`: the
  `/create-follow-up-plans` VS001 brief restated locator verdicts VEC-1a to
  VEC-1c, chars unmeasured; bounding: cite the saved review output and verdict
  rows by claim ID, keeping only the filing decision inline.
- 2026-12-06, `claude/ff96043d-3b73-4029-8fef-e581c519b7ee`: two Tier-3 grill
  round `planner` briefs and the round-2 `/resolve-findings` brief restated the
  `/verify-external-claims` locator evidence for claims C11 and API-ADV007,
  chars unmeasured; bounding: save the locator verdicts once and pass the file
  selector and claim IDs.

`.agents/skills/verify-external-claims/SKILL.md` `## Handoff` returns the
`Sources`, `Decisive checks`, and `Per-proposition verdicts` rows inline in the
locator handoff, and `.agents/skills/next-plan/references/tier3-workflow.md`
(the paragraph routing external-claim requests to a `locator` through
`/verify-external-claims`) and `.agents/skills/next-plan/SKILL.md` name no saved
location for those rows, so every later worker that needs them receives them
pasted into its brief.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: df61b2d4-fa37-4381-8d7e-8931a6703e32
- Worktree/branch UUID: ff96043d-3b73-4029-8fef-e581c519b7ee
- Session branch: claude/ff96043d-3b73-4029-8fef-e581c519b7ee
- Worktree: .claude\worktrees\BrokenEngine\ff96043d-3b73-4029-8fef-e581c519b7ee
- Landing ref: claude/ff96043d-3b73-4029-8fef-e581c519b7ee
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
- `.agents/skills/next-plan/references/tier3-workflow.md`
- `.agents/skills/verify-external-claims/SKILL.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: the
  `/next-plan` step text that dispatches `/verify-external-claims` and passes
  its result to later workers, the `tier3-workflow.md` paragraph routing
  external-claim requests to a `locator`, and the
  `/verify-external-claims` `## Handoff` section

## Out of scope

- The landed change the session produced
- `.agents/references/subagent-reporting.md` and
  `.agents/references/subagent-handoff.md`
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation: a
  `/next-plan` run that passes `/verify-external-claims` verdicts to later
  workers cites a saved file, selector, and claim IDs instead of pasting the
  verdict or source rows into each brief
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes

Created by `/create-follow-up-plans` from the third
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` row of this key.
