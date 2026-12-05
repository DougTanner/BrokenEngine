<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T20:24:07.598Z","dependsOn":[]} -->
# Fix: `.agents/skills/external-diagnose-bug` — handoff exceeds shared character cap by repeating review evidence and approved criteria

## Context

Three sessions recorded the same friction —
`.agents/skills/external-diagnose-bug` handoffs exceeding the shared
4,000-character cap by repeating prior review evidence and approved criteria on
Review and resolve correctness diagnosis-row dispatches:

- 2026-11-27, `agy/f387f984-c1de-4d13-aeff-d5444f820816`:
  `/external-diagnose-bug` for rounds 12–14 returned 5,554 characters by
  repeating review evidence and approved criteria inline; bounding: return the
  proven cause and focused recheck with selectors for existing evidence.
- 2026-12-01, `agy/143d1c03-8e30-4d90-824d-214a883f10d2`:
  `/external-diagnose-bug` after correctness round 3 returned 6,011 characters
  inline; bounding: cite prior review outputs by path and finding ID and return
  only new root cause, decisive proof, and retest.
- 2026-12-04, `agy/97f78898-ca97-45a2-85d2-9287863fffa5`:
  `/external-diagnose-bug` Round 3 returned 7,796 characters inline; bounding:
  return keyed diagnoses and wrap-up options inline and have the implementer
  read `ADV007` and `ADV008` reproduction details from the saved Round 3
  adversarial-review output.

In the current tree, `.agents/skills/external-diagnose-bug/SKILL.md:39-80`
(`## Handoff`) defines `Root cause`, `Diagnosis evidence`, `Reproducing signal`,
`Hypotheses ruled out`, `Proposed acceptance check`, `Wrap-up options`, and
multi-key rows (`:63-66`), and
`.agents/skills/external-diagnose-bug/references/worker.md:108-146`
(`### Confirm and hand off`) directs step 22 to return that form. Neither file
states that on Review and resolve correctness diagnosis-row dispatches the
handoff cites existing review outputs by path and finding ID (and approved
criteria by plan or execution-card selector) instead of repeating prior review
evidence, reproduction details, or approved criteria inline, and overflows
excess detail under `Evidence` to stay under the shared 4,000-character cap in
`.agents/references/subagent-handoff.md` `## Handoffs`.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: 6399def9-0600-4aa2-85d2-9287863fffa5
- Worktree/branch UUID: 97f78898-ca97-45a2-85d2-9287863fffa5
- Session branch: agy/97f78898-ca97-45a2-85d2-9287863fffa5
- Worktree: .agy\worktrees\BrokenEngine\97f78898-ca97-45a2-85d2-9287863fffa5
- Landing ref: agy/97f78898-ca97-45a2-85d2-9287863fffa5, which survives exactly
  as long as the worktree recorded above.
  The review ref the invoker passes to /next-plan-review: the recording session
  is the observing session, and worktree reuse moves its branch past its
  landing, so the invoker never reviews the ref itself: it resolves the ref to
  the commit that added this Plan with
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
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode, with the review
ref the provenance block above defines, supplying the recorded client (`agy`)
and the recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

## Critical files

- `.agents/skills/external-diagnose-bug/SKILL.md`
- `.agents/skills/external-diagnose-bug/references/worker.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/skills/external-diagnose-bug/SKILL.md` (`## Handoff`) and
  `.agents/skills/external-diagnose-bug/references/worker.md`
  (`### Confirm and hand off` and `## Rules`)

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — `/external-diagnose-bug` handoff
contract); escalate if the fix reaches build/bootstrap coordination. Never
embed transcript paths or home paths. No C++, shader, determinism/CRC,
serialization, wire, build, or live `/agent-harness` exposure.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation: a
  multi-key Review and resolve correctness `/external-diagnose-bug` handoff
  authored from the updated `.agents/skills/external-diagnose-bug/SKILL.md`
  `## Handoff` and `.agents/skills/external-diagnose-bug/references/worker.md`
  retains keyed root causes, decisive proof, focused retest, and wrap-up
  options inline while citing prior review outputs by path and finding ID and
  approved criteria by selector instead of repeating them, staying under the
  shared 4,000-character handoff cap
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes

- Independent minor file overlap with
  `Documents/Plans/ChangeWorkflow/BoundDiagnoseBugHandoffProbes.md` (which
  addresses repeating probe results across diagnosis fields) and
  `Documents/Plans/ChangeWorkflow/AlignReviewLoopSkillsWithRounds.md` (which
  addresses rebuild-requiring instrumentation and user-facing prompts in
  `external-diagnose-bug`); no directional dependency exists.
