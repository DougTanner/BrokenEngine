<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-03T02:50:50.852Z","dependsOn":[]} -->
# Fix: `.agents/skills/repo-code-review` — main recaps prior build and review outcomes inline in brief instead of citing implementation handoff and finder outcome

## Context
Three sessions recorded the same friction under the
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` key
"`.agents/skills/repo-code-review` — main recaps prior build and review
outcomes inline in brief instead of citing implementation handoff and finder
outcome":

- 2026-11-24, `agy/96c7deb1-48d6-4fc8-9992-8748c0ba9465`: the
  `/repo-code-review` brief's `Implementation handoff` section recapped prior
  builds, style, and propagation inline; the recorded bounding was to cite the
  implementation handoff and use the finder's `Removal candidates` and
  `Design suggestions` fields for the finder outcome.
- 2026-11-26, `agy/8acc5298-fb63-452c-9a04-e82067273433`: the
  `/repo-code-review` brief's implementation summary repeated predicate details
  inline; the recorded bounding was to cite the session diff at
  `CellElevationSampler::Sample` for the copied predicate.
- 2026-12-02, `agy/8581bfca-cc54-4a7e-854e-1d274985656b`: the round-1
  `/repo-code-review` brief's `Implementation handoff` section recapped build,
  style, and propagation outcomes inline; the recorded bounding was to supply
  the scoped diff and review focus areas instead of recapping prior outcomes.

In the current tree, `.agents/skills/repo-code-review/SKILL.md:29-41`
(`## Inputs`) asks for "implementation handoff, acceptance criteria, and notes
on which other code sites the change may affect" without directing main to cite
the implementation handoff and finder outcome rather than recapping prior
build, style, and propagation outcomes inline.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: c92630fb-7eff-44ea-ae79-827608af84ab
- Worktree/branch UUID: 8581bfca-cc54-4a7e-854e-1d274985656b
- Session branch: agy/8581bfca-cc54-4a7e-854e-1d274985656b
- Worktree: .agy\worktrees\BrokenEngine\8581bfca-cc54-4a7e-854e-1d274985656b
- Landing ref: agy/8581bfca-cc54-4a7e-854e-1d274985656b, which survives exactly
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
run `/next-plan-review <review ref>` in bounded friction mode, passing the
review ref the provenance block above defines, the incident key
"`.agents/skills/repo-code-review` — main recaps prior build and review
outcomes inline in brief instead of citing implementation handoff and finder
outcome" from `## Context` as the one recorded friction, the recorded client
(`agy`), and the recorded conversation session ID. Then make the smallest fix
inside the `## In scope` boundary below. If root-causing shows the fix lies
outside that boundary, surface it for re-planning instead of expanding scope.

## Critical files
- `.agents/skills/repo-code-review/SKILL.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/skills/repo-code-review/SKILL.md` (`## Inputs`)

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior — `/repo-code-review` brief input
contract); escalate if the fix reaches build/bootstrap coordination. Never
embed transcript paths or home paths. No C++, shader, determinism/CRC,
serialization, wire, build, or live `/agent-harness` exposure.

## Acceptance criteria
- A representative new `/repo-code-review` reviewer brief authored from the
  updated `.agents/skills/repo-code-review/SKILL.md` `## Inputs` (for a C++
  change with prior build, style, propagation, and `/over-engineering-review`
  finder runs) cites the implementation handoff selector (or scoped diff and
  review focus areas) and both of the finder's `Removal candidates` and
  `Design suggestions` outcome fields (or saved evidence/finder output
  containing both), and does not recap prior build, style, propagation, or
  copied predicate details inline
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
