<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T01:08:22.699Z","dependsOn":[]} -->
# Fix: `.agents/references/change-workflow.md` — main repeats fix instructions in `/resolve-findings` brief instead of citing review output path and finding ID

## Context

Three distinct sessions recorded the same friction under the
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` key
"`.agents/references/change-workflow.md` — main repeats fix instructions in
`/resolve-findings` brief instead of citing review output path and finding ID":

- 2026-11-26, `agy/ee4bda3c-7dc0-4c7b-9432-c5b7642b657f`: `/resolve-findings`
  briefs for `C2`, `VS003`, and `C3` repeated fix instructions already present
  in the review outputs; the recorded bounding was to pass the review output
  path, finding ID, and disposition only.
- 2026-11-30, `claude/edb713b1-c7bb-4407-b00b-17bcecea053d`: round 2 and round 3
  header `/resolve-findings` briefs restated the repair beside the cited
  `VS002` and `VS003` review outputs; the recorded bounding was to pass the
  output path, finding ID, disposition, and check only.
- 2026-12-03, `agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7`: `/resolve-findings`
  briefs for `HARNESS-F-001` and `COH021-COH028` restated root-cause and fix
  details inline; the recorded bounding was to pass accepted IDs and selectors
  for the retained post-edit phase metrics and round-6 coherence-review output
  files so the implementer derives edits from cited sources.

Current-tree observations (root cause unconfirmed):

- `.agents/references/change-workflow.md:26-30` (`### Subagents`) already
  directs main to cite readable review outputs in write-in and
  `/resolve-findings` briefs once by path/selector, finding IDs/locators, and
  dispositions only, never pasting or paraphrasing finding claims, evidence, or
  proposed fixes.
- `.agents/references/subagent-reporting.md:55-62` (`## Task brief`) cites that
  rule and immediately adds that in an implementation or fix brief, `Objective`,
  `Scope`, and `Fixed decisions` state the behavior the change must produce and
  its evidence, which may conflict with or dilute the selector-only rule for
  `/resolve-findings` briefs.
- `.agents/skills/resolve-findings/SKILL.md:25-30` (`## Inputs`) asks for
  "accepted review findings (per `## Task brief` above) or failure evidence,
  and the prescribed check" without restating the selector-only boundary at the
  dispatch point or covering retained harness/diagnostic outputs alongside
  review outputs.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: agy
- Conversation session ID: e2e56ded-3e67-42fb-8d3b-e9bbc2677aa7
- Worktree/branch UUID: ce54549d-0cc9-4ec0-92f6-b6883393dad7
- Session branch: agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7
- Worktree: .agy\worktrees\BrokenEngine\ce54549d-0cc9-4ec0-92f6-b6883393dad7
- Landing ref: agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7, which survives exactly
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
review ref the provenance block above defines, the exact incident key
"`.agents/references/change-workflow.md` — main repeats fix instructions in
`/resolve-findings` brief instead of citing review output path and finding ID"
from `## Context` as the one recorded friction, the recorded client (`agy`),
and the recorded conversation session ID
(`e2e56ded-3e67-42fb-8d3b-e9bbc2677aa7`). Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

## Critical files

- `.agents/references/change-workflow.md`
- `.agents/references/subagent-reporting.md`
- `.agents/skills/resolve-findings/SKILL.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/references/change-workflow.md` (`### Subagents` and Step 6
    `/resolve-findings` dispatch guidance)
  - `.agents/references/subagent-reporting.md` (`## Task brief`)
  - `.agents/skills/resolve-findings/SKILL.md` (`## Inputs`)

## Out of scope

- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — Change Workflow brief-citation guidance
for `/resolve-findings`); escalate if the fix reaches build/bootstrap
coordination. Never embed transcript paths or home paths. No C++, shader,
determinism/CRC, serialization, replay, wire, affinity, threading, allocation,
or live-verification surfaces are affected.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation:
  the governing brief-construction rules unambiguously direct main to cite
  readable review outputs by path/selector, finding ID, and disposition, and
  readable failure-evidence outputs by path and diagnostic selector, retaining
  the prescribed check, in `/resolve-findings` briefs without repeating fix
  instructions or root-cause prose.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.

## Notes

- All three recorded incident rows were removed from
  `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` when this
  Plan was created.
