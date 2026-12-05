<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-05T01:12:23.316Z","dependsOn":["Documents/Plans/ChangeWorkflow/BoundResolveFindingsBriefInputs.md"],"tier":2} -->
# Fix: `.agents/skills/next-plan` — main restates approved Plan review changes in `/implement-plan` slice brief `Fixed decisions` instead of citing the snapshot `## Mechanism`

## Context

Three `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` rows for
key "`.agents/skills/next-plan` — main restates approved Plan review changes in
`/implement-plan` slice brief `Fixed decisions` instead of citing the snapshot
`## Mechanism`" reached the three-session threshold and were deleted from
`WorkflowIncidents.md` when this Plan was created:

- 2026-12-03, `claude/589865cc-1056-48c5-a72d-681b7fd8bba2`: slice 1
  `/implement-plan` brief `Fixed decisions`; accepted Plan-review changes
  already in the snapshot were repeated inline; bounding: record the approval
  and cite snapshot `## Mechanism`.
- 2026-12-04, `claude/cc811853-0469-4bd2-8f38-acf67c8ae2d2`: `/implement-plan`
  slice A brief; approved mechanism and mutex decision were repeated inline
  (chars unmeasured); bounding: give approval and slice assignment and cite
  snapshot `## Mechanism` and `## Corrections` item 10.
- 2026-12-04, `agy/c75d719a-4eac-4323-9733-40a22df645a5`: `/implement-plan`
  Slice 1 brief reviewer focus and acceptance fields; edit and check details
  already in the snapshot were repeated inline (chars unmeasured); bounding:
  keep tier and slice assignment inline and cite snapshot `## Mechanism` and
  `## Execution card` item numbers.

Current-tree observations (root cause unconfirmed):

- `.agents/skills/next-plan/SKILL.md:150-164` (`## Steps` step 8) directs main
  to cite the step-4 preparation snapshot as the approved plan, copy the
  `Slices` row as assigned items and allowed file scope, and assign post-plan
  user changes, without directing main to cite snapshot `## Mechanism`,
  `## Corrections`, and `## Execution card` item numbers instead of restating
  approved Plan-review changes, edit details, or card check details inline in
  `Fixed decisions`, `Reviewer focus`, or `Acceptance`.
- `.agents/skills/implement-plan/SKILL.md:35-49` (`## Inputs`) asks for
  `Acceptance` holding the assigned items' focused self-checks, plus the final
  approved plan and execution card cited per `subagent-reporting.md`
  `## Task brief`, `post-plan user changes`, and `risk triggers and reviewer
  focus`, without stating that approved Plan-review changes and card checks
  already in the snapshot are passed by section/item selector rather than
  restated inline.
- `.agents/references/subagent-reporting.md:76-80` (`## Task brief`) already
  forbids repeating planned mechanism or check/fixture text when citing a plan
  snapshot or execution card, while lines 57-62 state that in an implementation
  or fix brief `Objective`, `Scope`, and `Fixed decisions` state the behavior
  the change must produce and its evidence (already scheduled for tightening in
  `Documents/Plans/ChangeWorkflow/BoundResolveFindingsBriefInputs.md`).

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: agy
- Conversation session ID: f153652f-c741-4d7b-9feb-0c26ffb4c907
- Worktree/branch UUID: c75d719a-4eac-4323-9733-40a22df645a5
- Session branch: agy/c75d719a-4eac-4323-9733-40a22df645a5
- Worktree: .agy\worktrees\BrokenEngine\c75d719a-4eac-4323-9733-40a22df645a5
- Landing ref: agy/c75d719a-4eac-4323-9733-40a22df645a5, which survives exactly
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
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client (`agy`) and
the recorded conversation session ID (`f153652f-c741-4d7b-9feb-0c26ffb4c907`).
Then make the smallest fix inside the `## In scope` boundary below. If
root-causing shows the fix lies outside that boundary, surface it for
re-planning instead of expanding scope.

Recommended direction: update `.agents/skills/next-plan/SKILL.md` (`## Steps`
step 8) and `.agents/skills/implement-plan/SKILL.md` (`## Inputs`) so main keeps
only tier, approval, slice assignment, and post-plan user changes not yet in the
snapshot inline, and cites snapshot `## Mechanism`, `## Corrections`, and
`## Execution card` item numbers in `Fixed decisions`, `Reviewer focus`, and
`Acceptance` per `.agents/references/subagent-reporting.md` `## Task brief`,
referencing that single rule rather than restating it.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/implement-plan/SKILL.md`
- Context only: `.agents/references/subagent-reporting.md` (`## Task brief`,
  owned by `Documents/Plans/ChangeWorkflow/BoundResolveFindingsBriefInputs.md`)

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/skills/next-plan/SKILL.md` (`## Steps` step 8 `/implement-plan`
    slice-brief dispatch)
  - `.agents/skills/implement-plan/SKILL.md` (`## Inputs`)

## Out of scope

- The landed changes the observing sessions produced
- `.agents/references/subagent-reporting.md` and
  `.agents/references/change-workflow.md` (owned by
  `Documents/Plans/ChangeWorkflow/BoundResolveFindingsBriefInputs.md`)
- Worker-authored handoff forms (`/implement-plan` `## Handoff`)
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — Change Workflow `/implement-plan`
slice-brief dispatch guidance); escalate if the fix reaches build/bootstrap
coordination. Never embed transcript paths or home paths. Keep the single
citation rule in `.agents/references/subagent-reporting.md` `## Task brief` and
reference it from the dispatch sites rather than restating it. No C++, shader,
determinism/CRC, serialization, replay, wire, affinity, threading, allocation,
or live-verification surfaces are affected.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  `.agents/skills/next-plan/SKILL.md` step 8 and
  `.agents/skills/implement-plan/SKILL.md` `## Inputs` unambiguously direct main
  to cite snapshot `## Mechanism`, `## Corrections`, and `## Execution card`
  item numbers instead of restating approved Plan-review changes, edit details,
  or card check text inline in `Fixed decisions`, `Reviewer focus`, or
  `Acceptance`, keeping only tier, approval, slice assignment, and post-plan
  user changes inline.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.

## Notes

Depends on `Documents/Plans/ChangeWorkflow/BoundResolveFindingsBriefInputs.md`
so the dispatch-site references align with its tightened
`subagent-reporting.md` `## Task brief` and widened `change-workflow.md`
`### Subagents` citation rule.
