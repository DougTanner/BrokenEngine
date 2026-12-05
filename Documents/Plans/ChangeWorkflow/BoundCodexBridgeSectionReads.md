<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-05T16:38:05.689Z","dependsOn":[]} -->
# Fix: `.agents/skills/next-plan` — main reads whole `codex-bridge.md` instead of only `## Steps` and `## Rules`

## Context

Three distinct session branches read `.agents/references/codex-bridge.md` whole
in main before Codex bridge launches instead of reading only `## Steps` for
dispatch and `## Rules` when fallback applies:

- 2026-11-30, `claude/12455dd6-c0a9-4796-bbf4-1c937f9c7704`, selector:
  whole-file read of `.agents/references/codex-bridge.md`; observed: 7,990
  chars entered main; bounding: read `## Steps` for launch and `## Rules` only
  when fallback applies.
- 2026-12-01, `claude/92eb189e-4947-46c0-890a-0ae05178d60d`, selector: whole
  `codex-bridge.md` read at bridge startup; observed: 8,293 chars entered main;
  bounding: read `## Steps` for launch and `## Rules` only when fallback
  applies.
- 2026-12-05, `agy/b4104aa2-fc3f-41d9-9931-f781b2e50706`, selector: `read_file`
  on `.agents/references/codex-bridge.md`; observed: 8,704 chars entered main;
  bounding: read `## Steps` for dispatch and `## Rules` only on fallback.

In the current tree, `.agents/references/change-workflow.md:62` cites
`.agents/references/codex-bridge.md` without a `## Steps` section selector
("following `.agents/references/codex-bridge.md`, until its `## Rules` fallback
applies"), so root `AGENTS.md` Bounded reading does not restrict main to
`## Steps`. In addition,
`.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1:132`
lists `'codex-bridge.md'` in `$script:MainOwnedReferenceDocs` (paired with
`.agents/references/subagent-reporting.md:136-141`), which permits whole-file
reads of small main-readable references even though `codex-bridge.md` is now
8,704 chars.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: agy
- Conversation session ID: 931c66cc-e118-48e8-9079-30a9646c0972
- Worktree/branch UUID: b4104aa2-fc3f-41d9-9931-f781b2e50706
- Session branch: agy/b4104aa2-fc3f-41d9-9931-f781b2e50706
- Worktree: `.agy\worktrees\BrokenEngine\b4104aa2-fc3f-41d9-9931-f781b2e50706`
- Landing ref: `agy/b4104aa2-fc3f-41d9-9931-f781b2e50706`
  The review ref the invoker passes to `/next-plan-review` resolves the ref to
  the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- Documents/Plans/ChangeWorkflow/BoundCodexBridgeSectionReads.md`
  and passes that commit. When the recorded ref is gone or that command prints
  nothing (a later session moved this Plan), it runs the same command with
  `<ref>` omitted. A periodic Plan-history squash can make either command
  return an unrelated aggregate commit, and a landing that also deletes a
  similar file can make it return another session's commit, so review the
  result only when the commit is attributable to the observing session recorded
  above alone (its diff limited to that session's files); never review an
  aggregate or multi-session squash commit.
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above: `agy` review requires the conversation session ID above.

## Design

First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session
run `/next-plan-review <review ref>` in bounded friction mode, with the review
ref the provenance block above defines, supplying the recorded client and
conversation session ID. Then make the smallest fix inside the `## In scope`
boundary below so main reads `.agents/references/codex-bridge.md` `## Steps`
for dispatch and `## Rules` only when fallback applies (and check whether
`codex-bridge.md` should stay in `$script:MainOwnedReferenceDocs` or be
section-bounded). If root-causing shows the fix lies outside that boundary,
surface it for re-planning instead of expanding scope.

## Critical files

- `.agents/references/change-workflow.md`
- `.agents/references/codex-bridge.md`
- `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/references/change-workflow.md` (`### Delegation roles` Codex-bridge
    citation)
  - `.agents/references/codex-bridge.md` (section boundaries if `## Inputs`
    details needed by `## Steps` require moving or referencing)
  - `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`
    (`$script:MainOwnedReferenceDocs` if removing `codex-bridge.md` is part of
    the fix)

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior in `.agents/references/` and
`.agents/skills/next-plan-checkpoint-review/scripts/`); escalate if the fix
reaches build/bootstrap coordination. Never embed transcript paths or home
paths. Preserve the Codex-bridge dispatch, retry, and native-fallback rules.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  the Codex-bridge citation directs main to read `codex-bridge.md` `## Steps`
  for dispatch and `## Rules` only when fallback applies, rather than reading
  the whole file
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes

- No harness, determinism, serialization, or build exposure; workflow
  instructions and checkpoint projection allowlist only.
