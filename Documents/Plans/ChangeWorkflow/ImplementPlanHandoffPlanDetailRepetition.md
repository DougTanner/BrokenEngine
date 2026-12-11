<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T15:36:13.660Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/implement-plan — implementer handoff Decisive checks enumerate per-symbol and per-hunk detail the cited plan already holds

## Context
Three `/implement-plan` slice handoffs, in three sessions, filled `Changed
files` and `Decisive checks` with per-edit detail the cited Plan or snapshot
already holds, which main then had to read:
- 2026-12-10, `claude/20a82d88-d3bf-436f-8252-8bb2c87d3dac`, doc-only slice
  handoff: `Decisive checks` listed per-symbol lines and per-hunk ranges
  (cost unmeasured); a bounded form would return acceptance verdicts with counts
  and cite the Plan's entry-rewrites section.
- 2026-12-11, `claude/78733314-cf84-43b7-9c8b-675e16a43331`, slice handoff
  `Changed files`: rows repeated the snapshot's replacement wording already in
  the Plan's Mechanism section; a bounded form would give changed regions plus
  item IDs and cite the snapshot Mechanism for the wording.
- 2026-12-11, `claude/95cff309-b325-436b-8bce-e0ac49c106e8`, two slice
  handoffs: `Changed files` and `Decisive checks` rows narrated each edit beyond
  region plus assigned item; a bounded form would return each changed region
  and its assigned snapshot item, keeping observed check results inline.

Current text: `.agents/skills/implement-plan/SKILL.md` `## Handoff` limits each
`Changed files` row to region and assigned item ("and only those") but places no
bound on `Decisive checks` content; `.agents/skills/implement-plan/references/worker.md`
step 13 only requires each re-run check to be a shared `Decisive checks` row.
The shared form in `.agents/references/subagent-handoff.md` `## Handoffs`
already forbids restating a snapshot's mechanism or a Plan's body prose. The
friction recurred despite both, so the root cause (missing bound, wording
placement, or worker conduct) is not yet confirmed.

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

The author recommends, if root-causing confirms the missing bound, stating once
in `.agents/skills/implement-plan/SKILL.md` `## Handoff` that a `Decisive checks`
row carries the check, its verdict, and counts, citing the Plan or snapshot
section for per-symbol or per-hunk detail, rather than repeating the shared
form's prohibition elsewhere.

## Critical files
- `.agents/skills/implement-plan/SKILL.md`
- `.agents/skills/implement-plan/references/worker.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/skills/implement-plan/SKILL.md` `## Handoff` and
  `.agents/skills/implement-plan/references/worker.md` steps 7 and 13

## Out of scope
- The landed change the session produced
- `.agents/references/subagent-handoff.md` and other skills' handoff sections
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation:
  an `/implement-plan` slice handoff's `Changed files` rows give region and
  assigned item only, and its `Decisive checks` rows give check verdicts and
  counts, citing the Plan or snapshot section instead of enumerating per-symbol
  or per-hunk detail it already holds
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
