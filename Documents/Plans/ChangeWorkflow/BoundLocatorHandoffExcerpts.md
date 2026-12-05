<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-05T16:04:10.366Z","dependsOn":[]} -->
# Fix: `.agents/skills/next-plan` — locator handoff returns lengthy excerpts instead of shortest settling quotes and citations

## Context

Three distinct session branches recorded the same workflow-incident key (owner
`.agents/skills/next-plan`; symptom: `locator` handoff returns lengthy excerpts
instead of shortest settling quotes and citations):

- 2026-12-04, `agy/f505ada9-d076-4ad9-a826-c771716c5809`, selector `locator`
  for `ADV001`: 7,323 characters entered main; bounding noted returning only
  the shortest excerpts establishing the continuity contract and acceptance
  criterion, with `file:line` citations for the two origin calculations.
- 2026-12-05, `agy/c9df3e6c-d08d-4a43-8d12-e71925c6b9f9`, selector `PA-F-001`
  `locator` lookup: 3,270 characters entered main; bounding noted returning the
  decisive stdout condition at `Common/Log/Log.cpp:126-132` and `file:line`
  citations for flush and callers.
- 2026-12-05, `agy/66a43311-9541-479f-9429-6eb112c958c3`, selector
  `PatchLatticeLayout` `locator`: 5,292 characters entered main; bounding noted
  requesting only the disputed comment, shader constructor citation, and one
  terrain call site.

Observed shape in the current tree (to confirm during root-cause analysis):
`.agents/agents/locator.md:9-13`, `.claude/agents/locator.md:9-13`, and
`.codex/agents/locator.toml:3` already tell `locator` to return one shortest
settling quote per fact with `file:line` and no caller lists or source blocks
unless requested, and `.agents/references/change-workflow.md`
`### Resolving Ambiguity` directs main to ask a `locator` for only the settling
values. However, `.agents/references/subagent-handoff.md:10-12` exempts
`locator` from the shared handoff form and its character cap and overflow rule,
and `.agents/skills/next-plan/SKILL.md` contains no `locator`-brief bounding
guidance.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: agy
- Conversation session ID: 3a2af647-06e4-460b-be99-22627bd3c0f5
- Worktree/branch UUID: 66a43311-9541-479f-9429-6eb112c958c3
- Session branch: agy/66a43311-9541-479f-9429-6eb112c958c3
- Worktree: `.agy\worktrees\BrokenEngine\66a43311-9541-479f-9429-6eb112c958c3`
- Landing ref: `agy/66a43311-9541-479f-9429-6eb112c958c3`
  The review ref the invoker passes to `/next-plan-review` resolves the ref to
  the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- Documents/Plans/ChangeWorkflow/BoundLocatorHandoffExcerpts.md`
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
boundary below so ad-hoc `locator` briefs and returns stay bounded to the
shortest settling quotes and `file:line` citations. If root-causing shows the
fix lies outside that boundary, surface it for re-planning instead of expanding
scope.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/references/change-workflow.md`
- `.agents/references/subagent-handoff.md`
- `.agents/agents/locator.md`
- `.claude/agents/locator.md`
- `.codex/agents/locator.toml`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: `locator`
  brief-bounding guidance in `.agents/skills/next-plan/SKILL.md` or
  `.agents/references/change-workflow.md` (`### Resolving Ambiguity`), the
  `locator` return-form and cap/overflow contract in
  `.agents/references/subagent-handoff.md` (`## Handoffs`), and matching
  role-definition wording across `.agents/agents/locator.md`,
  `.claude/agents/locator.md`, and `.codex/agents/locator.toml`

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior: Change Workflow `locator` dispatch and
handoff bounds); escalate if the fix reaches build/bootstrap coordination.
Never embed transcript paths or home paths. Keep all three `locator` role
definitions (`.agents/agents/locator.md`, `.claude/agents/locator.md`,
`.codex/agents/locator.toml`) aligned.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  the updated workflow/role contract bounds ad-hoc `locator` briefs and
  handoffs to the shortest settling quotes and `file:line` citations (with
  overflow to a `Temp/` file if needed) instead of lengthy multi-kilobyte
  excerpts
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes

- No harness, determinism, serialization, shader, or build exposure;
  instruction and role-definition prose only.
