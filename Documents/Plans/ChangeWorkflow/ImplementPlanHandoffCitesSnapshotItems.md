<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T19:21:31.414Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/implement-plan — Implementer handoff restates planned wording per changed region instead of citing snapshot items

## Context
- 2026-12-11, claude/78733314-cf84-43b7-9c8b-675e16a43331 — selector:
  `/implement-plan` slice S-1 handoff; observed: the handoff repeated the
  snapshot's M-1 edit and AC-1 check text (characters unmeasured); bounding:
  cite the snapshot `## Mechanism` M-1 and `## Acceptance criteria` AC-1, and
  keep only the changed region and the audit verdict inline.
- 2026-12-11, claude/e906c07a-55e1-4312-8be9-736ee93549ea — selector:
  `/implement-plan` Slice 1 handoff for three guides; observed: long per-edit
  narration of planned wording in `Changed files`, and `Reviewer focus areas`
  and `Runtime acceptance requests` restating checks the snapshot already held
  (characters unmeasured); bounding: report each guide's changed sections and
  assigned item IDs, cite the snapshot `## Design` and `## Snapshot
  corrections`, and cite design item and AC IDs for checks already in the
  snapshot, keeping `Reviewer focus areas` for new implementation observations.
- 2026-12-21, claude/20016e29-7643-4f5d-8abd-317047f1aaf6 — selector:
  `/implement-plan` slice handoff `Changed files` and `Decisive checks` rows;
  observed: the rows repeated the always-true proofs and acceptance-check
  detail held by the snapshot `## Mechanism` and `## Execution card`, after
  the current `.agents/skills/implement-plan/SKILL.md` `## Handoff` wording
  ("the assigned item ... each one realizes, and only those"; "its citation
  plus only the new focus") was already in place; bounding: keep changed
  regions and assigned bullet IDs, cite the snapshot sections, and retain only
  new focus and decisive verdicts.

In each case the repeated content was already in the plan snapshot the main
session held, so restating it cost main-session context without adding
information.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 6df702d5-2cd0-4174-98fd-bfe8c469d2b8
- Worktree/branch UUID: 20016e29-7643-4f5d-8abd-317047f1aaf6
- Session branch: claude/20016e29-7643-4f5d-8abd-317047f1aaf6
- Worktree: .claude\worktrees\BrokenEngine\20016e29-7643-4f5d-8abd-317047f1aaf6
- Landing ref: claude/20016e29-7643-4f5d-8abd-317047f1aaf6, which survives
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

## Critical files
- `.agents/skills/implement-plan/SKILL.md`
- `.agents/skills/implement-plan/references/worker.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/skills/implement-plan/SKILL.md` `## Handoff` (the `Changed files`, `Decisive checks`, `Reviewer focus areas`,
  and `Runtime acceptance requests` row rules) and
  `.agents/skills/implement-plan/references/worker.md` step 7

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts, including the shared handoff form in
  `.agents/references/subagent-handoff.md`; any transcript path or transcript
  text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior); escalate if the fix reaches
build/bootstrap coordination. Never embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
