<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T15:36:05.302Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/create-follow-up-plans — Handoff Decisive checks repeat code citations already in the brief and the cited handoff-detail file

## Context
Three workflow incidents share this key (owner
`.agents/skills/create-follow-up-plans`). In each, the worker's shared handoff
`Decisive checks` carried proof the main session already held elsewhere:

- 2026-12-10, `claude/20a82d88-d3bf-436f-8252-8bb2c87d3dac`: a widened
  follow-up Plan handoff ran 3957 characters with a per-site mapping and
  rejected-site detail; disposition, added and rejected site counts, and the
  validation verdict, citing the Plan's `## Context` and `## Out of scope`,
  would have sufficed.
- 2026-12-10, `claude/c127c108-dad2-49f1-a720-594c77854adc`: a 3215-character
  handoff repeated `file:line` root-cause citations also written to the
  worker's handoff-detail file `## Root cause verification`; separately,
  per-proposal code proofs were repeated into main context where disposition,
  tier, and validation verdict inline plus a citation of each new Plan's
  `## Context` would have sufficed.
- 2026-12-11, `claude/78733314-cf84-43b7-9c8b-675e16a43331`: `Decisive checks`
  rows repeated the root-cause proof and option list the created Plan already
  held; source site, created Plan path, and validation verdict, citing the
  Plan's `## Context` and `## Unresolved decisions`, would have sufficed.

Observed symptom: `.agents/skills/create-follow-up-plans/SKILL.md` `## Handoff`
lists what `Decisive checks` carries but does not tell the worker to leave the
root-cause proof, per-site evidence, and options in the Plan body and cite
those sections instead of restating them. Root cause is not yet confirmed.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 9669cbd8-3c34-469f-baa6-0f910af2fe9a
- Worktree/branch UUID: 78733314-cf84-43b7-9c8b-675e16a43331
- Session branch: claude/78733314-cf84-43b7-9c8b-675e16a43331
- Worktree: .claude\worktrees\BrokenEngine\78733314-cf84-43b7-9c8b-675e16a43331
- Landing ref: claude/78733314-cf84-43b7-9c8b-675e16a43331, which survives
  exactly as long as the worktree recorded above.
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
  Claude review requires the conversation session ID above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and the
recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

The author recommends bounding `Decisive checks` in `SKILL.md` `## Handoff` to
Plan path, disposition, tier, and validation verdict per proposal, with proof
cited by Plan section rather than restated.

## Critical files
- `.agents/skills/create-follow-up-plans/SKILL.md`
- `.agents/skills/create-follow-up-plans/references/worker.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to `SKILL.md` `## Handoff` (its
  `Decisive checks` sentence) and, only if root-causing shows the worker steps
  drive the repetition, `references/worker.md` `## Steps`

## Out of scope
- The landed change the session produced
- `.agents/references/subagent-handoff.md` and other skills' handoff sections
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  a `/create-follow-up-plans` handoff's `Decisive checks` carries no root-cause
  `path:line` proof, per-site evidence, or option list already held by the
  created or extended Plan, citing its sections instead
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
