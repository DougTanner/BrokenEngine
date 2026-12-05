<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-03T19:55:39.298Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/references/change-workflow.md` — main runs `git diff` of instruction files to triage review findings

## Context
Three sessions on three branches recorded the same workflow-incident key
(owner `.agents/references/change-workflow.md`; symptom: main runs `git diff`
of instruction files to triage progressive-disclosure findings instead of using
card and static-check output):

- 2026-11-24, `agy/ba36634f-b7cf-4fd2-ab31-229b3859e1d0`: main ran `git diff`
  on three session-changed instruction files to triage progressive-disclosure
  findings; 6,627 chars entered main. Bounding: triage from the execution
  card's scope and the static-checks `instruction-size` output.
- 2026-11-28, `claude/7df2571a-c5d7-47f3-b164-7198cbe13509`: main read the
  whole round-1 baseline-to-Head diff file to decide progressive-disclosure
  finding PD001; chars unmeasured. Bounding: decide from the stated and
  measured sizes and use a `locator` for any disputed hunk.
- 2026-12-03, `claude/2594f0e3-1fa4-4b56-8ed6-7f9d34c049d4`: during a
  `/next-plan` run, main ran `git diff` against the session baseline for both
  session-changed workflow documents to decide coherence finding F-003 and
  progressive-disclosure finding PD004; chars unmeasured. Bounding: decide
  from the finding rows and the unchanged `### Subagents` sentence they cite,
  and pass the round head and finding IDs to the implementer for the full
  diff.

The last bullet of `### Resolving Ambiguity` in
`.agents/references/change-workflow.md` already has main delegate each read,
search, diff, or comparison of repository source or check output files that
settles a finding to a `locator` asked for only the settling values. Still,
while deciding review findings at the Review and resolve correctness step, two
sessions ran the diff in main and one read a saved diff file whole in main.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: ade15a42-2bc7-4735-86b7-fe270004cedb
- Worktree/branch UUID: 2594f0e3-1fa4-4b56-8ed6-7f9d34c049d4
- Session branch: claude/2594f0e3-1fa4-4b56-8ed6-7f9d34c049d4
- Worktree: .claude\worktrees\BrokenEngine\2594f0e3-1fa4-4b56-8ed6-7f9d34c049d4
- Landing ref: claude/2594f0e3-1fa4-4b56-8ed6-7f9d34c049d4, which survives
  exactly as long as the worktree recorded above.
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

Because the delegation rule already exists and three sessions still brought a
full diff into main, the confirmed root cause may need a change outside the
regions `## In scope` names (for example a review skill's `## Handoff` that
omits the settling values); that fix returns for re-planning, never as widened
scope.

## Critical files
- `.agents/references/change-workflow.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to these regions of
  `.agents/references/change-workflow.md`: the last bullet of
  `### Resolving Ambiguity` and the finding-triage prose of
  `#### Step 6 — Review and resolve correctness`

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo
- Review skills' handoff forms and `.agents/references/subagent-reporting.md`

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior: main-session conduct in the Change
Workflow); escalate if the fix reaches build/bootstrap coordination. Never
embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  the fixed text directs main to decide a review finding from its finding row
  and the text it cites, delegating any diff it still needs to a `locator`,
  so to triage findings main neither runs a `git diff` of session-changed
  instruction files nor reads a saved diff output whole
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes
- No harness, determinism, serialization, or build exposure; documentation
  of agent conduct only.
