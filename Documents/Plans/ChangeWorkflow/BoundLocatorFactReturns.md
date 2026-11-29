<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T17:13:18.392Z","dependsOn":[]} -->
# Fix: .agents/skills/next-plan — bound fact-settling `locator` returns

## Context

Three distinct session branches observed main, during a `/next-plan` run,
briefing a `locator` for repository facts in a way that returned multi-file
verbatim source blocks, caller lists, or a repeated brief into main, where one
shortest settling quote per fact would have decided the question:

- 2026-11-22 (`agy/690eea56-ca81-49c6-9d35-f7503f68e7e9`): selector audit-finding
  `locator` dispatch for five findings; observed: 17,334 characters entered
  main; bounding: request one cited source check per finding ID.
- 2026-11-23 (`agy/59a7e75f-7f37-4419-8429-d804bc090af1`): selector Check 4
  render-cadence `locator` delivery; observed: the handoff repeated the brief
  and included source blocks; bounding: request `file:line` references plus only
  the cadence facts the decision needs.
- 2026-11-29 (`claude/381b336f-dbaa-4d7e-bf92-dcd8f41b18e1`): selector two
  fact-settling `locator` dispatches (lock naming, schema version precedent);
  observed: 7,039 and 5,596 characters with caller lists and repeated excerpts;
  bounding: request one settling line per fact and no caller lists.

Observed in the current tree: main's rule to send repository source checks to a
`locator` is `.agents/references/change-workflow.md` `### Resolving Ambiguity`
(last bullet) and the `Findings` row of
`.agents/references/subagent-reporting.md` `## Handoffs`; neither, nor
`.agents/skills/next-plan/SKILL.md`, states how much a fact-settling `locator`
returns. `.agents/agents/locator.md` describes the role as returning
`file:line` references, verbatim quotes, and links. The external-claim route
already bounds its return to the "shortest decisive quotation"
(`.agents/skills/verify-external-claims/SKILL.md` `## Handoff`); the
repository-fact route has no matching bound. Root cause is not yet confirmed.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: e958a46a-81d5-4dc5-81e3-e5befbd708fb
- Worktree/branch UUID: 381b336f-dbaa-4d7e-bf92-dcd8f41b18e1
- Session branch: claude/381b336f-dbaa-4d7e-bf92-dcd8f41b18e1
- Worktree: .claude\worktrees\BrokenEngine\381b336f-dbaa-4d7e-bf92-dcd8f41b18e1
- Landing ref: claude/381b336f-dbaa-4d7e-bf92-dcd8f41b18e1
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
boundary below. If root-causing shows the fix lies outside that boundary,
surface it for re-planning instead of expanding scope.

Author's recommendation: state once, at the rule that sends main's repository
source checks to a `locator`, that the brief asks for one shortest settling
quote with its `file:line` per fact and no caller lists or surrounding blocks.
Rationale: every observed row is a repository-fact dispatch, and the
external-claim route already carries the matching bound.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/references/change-workflow.md`
- `.agents/references/subagent-reporting.md`

## In scope

- Root-cause investigation as `## Design` states.
- The smallest resulting fix, confined to `.agents/skills/next-plan/SKILL.md`,
  `.agents/references/change-workflow.md` `### Resolving Ambiguity`, and the
  `Findings` row of `.agents/references/subagent-reporting.md` `## Handoffs`.

## Out of scope

- The landed change the session produced.
- `.agents/agents/locator.md` and the other client role definitions, and
  `/verify-external-claims`.
- Unrelated skills/scripts; any transcript path or transcript text in the repo.

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior: main's `locator` brief contract);
escalate if the fix reaches build/bootstrap coordination. Never embed transcript
paths or home paths. No C++, shader, build, `.pack`, replay, wire, or
live-verification exposure.

## Acceptance criteria

- The instruction main follows for a fact-settling `locator` brief asks for one
  shortest settling quote per fact, without caller lists.
- The recorded symptom no longer reproduces: in the executing session's own
  `/next-plan` run, the run checkpoint's `/next-plan-checkpoint-review` reports
  every fact-settling `locator` return that entered main as one settling quote
  with its `file:line` per fact, with no caller lists, surrounding source
  blocks, or repeated brief; a run that dispatches no such `locator` reports
  that instead.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every row
  the change triggers passing.

## Notes

Consolidates the three-row
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` key
`(.agents/skills/next-plan, main requests multi-file verbatim blocks from locator instead of one shortest settling quote per fact)`.
