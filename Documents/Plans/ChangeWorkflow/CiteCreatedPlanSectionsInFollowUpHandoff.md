<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-06T18:32:07.660Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/skills/create-follow-up-plans` — handoff restates retained fixed decisions instead of confirming retention and citing the Plan's `## Design`

## Context
Three session branches recorded a `/create-follow-up-plans` `implementer`
handoff repeating content the created Plan already holds:

- 2026-12-01, `claude/92eb189e-4947-46c0-890a-0ae05178d60d`, selector:
  scenario-lock Plan handoff `Decisive checks`; unmeasured chars entered main;
  bounding: confirm both decisions were retained and cite the Plan's
  `## Design`.
- 2026-12-05, `claude/982b9910-43cc-4cef-9cdd-e398e4f3c43a`, selector:
  settle-decision handoff for the duplicate-check follow-up Plan; unmeasured
  chars repeated editing details from the brief; bounding: return the settled
  choice, section removal, and validation verdicts, citing `## Design`,
  `## In scope`, and `## Out of scope`.
- 2026-12-06, `claude/16858ab0-db14-4272-8192-03e779e90333`, selector:
  comment-wording follow-up Plan handoff; unmeasured chars repeated the source
  trace of the two adversarial-review findings it filed; bounding: return the
  mapping and content-check verdict and cite the created Plan's `## Context`
  and `## Design`.

`.agents/skills/create-follow-up-plans/SKILL.md` `## Handoff` asks
`Decisive checks` for content-check confirmations "e.g., retained fixed
decisions, plus newly found supporting facts" without saying to cite the
created Plan's sections for content they already hold;
`.agents/references/subagent-handoff.md` `## Handoffs` forbids restating a
Plan's body prose.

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
- `.agents/skills/create-follow-up-plans/SKILL.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the file named above: its
  `## Handoff` section's `Decisive checks` sentence

## Out of scope
- The landed change the session produced
- The `/create-follow-up-plans` `## Inputs` brief rules, which
  `Documents/Plans/ChangeWorkflow/BoundResolveFindingsBriefInputs.md` owns
- `.agents/references/subagent-handoff.md` and the worker reference
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior: one skill's handoff form); escalate if
the fix reaches build/bootstrap coordination. Never embed transcript paths or
home paths. The handoff still carries every proposal-to-Plan mapping, tier,
trigger, dependency, and validation verdict its `## Handoff` requires.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  a `/create-follow-up-plans` handoff confirms retained decisions and content
  checks and cites the created Plan's sections instead of restating them
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
