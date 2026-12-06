<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-04T01:08:22.699Z","dependsOn":["Documents/Plans/ChangeWorkflow/BoundExternalGrillPlanDeltaHandoff.md"],"tier":2} -->
# Fix: `.agents/references/change-workflow.md` — main copies content inline into worker briefs instead of citing the output path, finding ID, handoff, or snapshot selector

## Context

Six `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` keys record
one friction: main copies content into a brief it authors when a readable
output, handoff, or plan snapshot already holds it. The rows were removed from
`WorkflowIncidents.md` when the Plans recording them were created or extended.

Key "`.agents/references/change-workflow.md` — main repeats fix instructions in
`/resolve-findings` brief instead of citing review output path and finding ID"
(three sessions):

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

Key "`.agents/skills/create-follow-up-plans` — main copies finding evidence
inline in `/create-follow-up-plans` brief instead of citing review output path
and line" (three sessions):

- 2026-12-01, `agy/cee98aea-5e3d-4bf8-ad22-bea2c9591cda`: the `ADV004` brief
  copied truncation evidence inline; the recorded bounding was to cite the
  adversarial review output path and finding line.
- 2026-12-02, `agy/4fc235ce-62a7-44a6-bca4-0459ef459bf5`: the brief for a
  Pass-0 downsampling follow-up repeated raw AC-3 measurements inline; the
  recorded bounding was to pass the root-cause disposition and retained
  pre/post summary selectors.
- 2026-12-03, `agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7`: the brief for a
  lighting root-cause follow-up repeated the full score series inline; the
  recorded bounding was to pass the proven root cause and cite the pre-edit and
  post-edit score sections.

Key "`.agents/skills/repo-code-review` — main recaps prior build and review
outcomes inline in brief instead of citing implementation handoff and finder
outcome" (three sessions):

- 2026-11-24, `agy/96c7deb1-48d6-4fc8-9992-8748c0ba9465`: the brief's
  `Implementation handoff` section recapped prior builds, style, and
  propagation inline; the recorded bounding was to cite the implementation
  handoff and the finder's outcome fields.
- 2026-11-26, `agy/8acc5298-fb63-452c-9a04-e82067273433`: the brief's
  implementation summary repeated predicate details inline; the recorded
  bounding was to cite the session diff at `CellElevationSampler::Sample` for
  the copied predicate.
- 2026-12-02, `agy/8581bfca-cc54-4a7e-854e-1d274985656b`: the round-1 brief's
  `Implementation handoff` section recapped build, style, and propagation
  outcomes inline; the recorded bounding was to supply the scoped diff and
  review focus areas.

Key "`.agents/skills/repo-code-review` — main repeats validator proof inline in
review brief instead of citing committed Head and candidates selector" (three
sessions):

- 2026-12-04, `agy/a84cc1ce-bc90-40ea-a6ea-8d38b774639f`: the round-1
  `/repo-code-review` brief's implementation handoff restated caller/writer
  proof inline; the recorded bounding was to cite the committed `Head` and the
  `/over-engineering-review` candidates file's `## Removal candidates` section.
- 2026-12-04, `agy/ae61c632-8e8a-4c46-a109-e3c7e2415f0b`: the round-2
  `/repo-code-review` prompt summarized two validator removals inline; the
  recorded bounding was to cite the committed `Head` and the
  `/over-engineering-review` candidates file's `## Removal candidates` section.
- 2026-12-05, `agy/c9df3e6c-d08d-4a43-8d12-e71925c6b9f9`: the round-1
  `/repo-code-review` brief restated finder and propagation summaries inline;
  the recorded bounding was to cite the `/over-engineering-review` inventory
  output file and finder counts and let the reviewer trace callers at the
  committed `Head`.

Key "`.agents/skills/next-plan` — main copies write-in summaries into
difference `/plan-simplicity-review` brief instead of citing snapshot
selectors and finding IDs" (three sessions):

- 2026-11-25, `agy/8546d4d8-447a-43bf-bb88-7607c7955b01`: the difference brief
  copied six write-in summaries inline; bounding: cite snapshot
  `## Corrections` and `## Mechanism` plus the accepted finding IDs.
- 2026-11-30, `claude/92eb189e-4947-46c0-890a-0ae05178d60d`: the difference
  brief described each changed snapshot section inline; bounding: cite the
  snapshot's `## Mechanism` items and the accepted finding IDs.
- 2026-11-30, `claude/edb713b1-c7bb-4407-b00b-17bcecea053d`: five write-in
  summaries copied inline into the difference brief; bounding: cite the
  snapshot `## Mechanism` item and acceptance-check labels, naming the two
  added checks as the trigger.

Key "`.agents/skills/prepare-change` — Plan-review write-in brief restates
accepted findings' fixes beside their dispositions instead of only IDs and
dispositions" (four sessions):

- 2026-11-27, `claude/8c404f57-85e6-4c53-ad73-128dc4a7374c`: the
  `/prepare-change` write-in brief restated accepted fixes; bounding: pass the
  saved review paths, finding IDs, and manager dispositions, leaving review
  rationale and proposed wording to the planner.
- 2026-12-04, `claude/cc811853-0469-4bd2-8f38-acf67c8ae2d2`: the write-in brief
  for `PA-F-002` and `PA-F-004` repeated the fixes inline; bounding: pass
  dispositions and manager overrides inline and cite the saved `/plan-audit`
  output by finding ID.
- 2026-12-05, `agy/c9df3e6c-d08d-4a43-8d12-e71925c6b9f9`: the audit write-in
  restated disposition rationale; bounding: cite the saved `/plan-audit`
  output by `PA-F-001`..`PA-F-005` with dispositions and give the `API-001`
  external-claim verdict inline.
- 2026-12-06, `claude/b7b04f2a-1867-4010-b1b6-6e22790dec7f`: the write-in
  briefs for the `PA-F-004` reshape and `PSR-F-003` repeated saved resolutions
  inline; bounding: cite the saved verdicts file's `## Rows` and the review
  output by finding ID with dispositions.

Current-tree observations (root cause unconfirmed):

- `.agents/references/change-workflow.md:26-30` (`### Subagents`) directs main
  to cite readable review outputs in write-in and `/resolve-findings` briefs
  once by path/selector, finding IDs/locators, and dispositions only, never
  pasting or paraphrasing finding claims, evidence, or proposed fixes. The rule
  existed from `7561b503b` (2026-11-24), before every `/resolve-findings`
  incident, yet those incidents recurred. It names none of the
  `/create-follow-up-plans`, `/repo-code-review`, or difference
  `/plan-simplicity-review` briefs, and covers no retained harness,
  diagnostic, or measurement output.
- `.agents/references/subagent-reporting.md:55-62` (`## Task brief`) cites that
  rule and immediately adds that in an implementation or fix brief, `Objective`,
  `Scope`, and `Fixed decisions` state the behavior the change must produce and
  its evidence, which may conflict with or dilute the selector-only rule.
- `.agents/skills/resolve-findings/SKILL.md:29-30` (`## Inputs`) asks for
  "accepted review findings (per `## Task brief` above) or failure evidence,
  and the prescribed check" without restating the selector-only boundary at the
  dispatch point or covering retained harness/diagnostic outputs alongside
  review outputs.
- `.agents/skills/prepare-change/SKILL.md:40-41` (`## Inputs`) has a
  Plan-review write-in "cite readable review outputs in `Continuation capsule:`
  per `## Task brief` above", which reaches the selector-only `### Subagents`
  rule only through `subagent-reporting.md` `## Task brief`, and does not say
  that dispositions travel without the accepted findings' fixes.
- `.agents/skills/create-follow-up-plans/SKILL.md:57-60` (`## Inputs`, the
  `Evidence` field) asks for "direct finding evidence, originating step/unmet
  criterion, and residuals" without directing main to cite review outputs and
  retained measurement or summary files by path and selector.
- `.agents/skills/repo-code-review/SKILL.md:39-40` (`## Inputs`) asks for the
  "implementation handoff" without directing main to cite it, the committed
  `Head`, and readable `/over-engineering-review` outputs rather than recap
  prior build, style, and propagation outcomes or restate validator proofs and
  removal summaries inline. The finder-outcome half of the first
  `/repo-code-review` bounding is already settled:
  `.agents/scripts/Get-ChangeWorkflowSteps.ps1:261` (since `045180aba`,
  2026-11-20, before these incidents) prints that the `/repo-code-review`
  implementation handoff is the `/over-engineering-review` validator's, or the
  finder's when the validator is skipped
  (`.agents/skills/over-engineering-review/SKILL.md` `### Validator` and
  `### Finder` define those handoffs, including the inventory and candidate
  files cited under `Evidence`).
- `.agents/skills/plan-simplicity-review/SKILL.md:59-61` (`## Inputs`
  difference rerun bullet) has the manager supply "the plan snapshot after the
  accepted findings were written in and the difference those findings added"
  without saying the difference is cited by snapshot selector and finding ID
  rather than restated, and `.agents/references/change-workflow.md:309-313`
  (`#### Step 3 — Plan review` difference rerun bullet) does not say how the
  difference is passed. No text under `.agents/skills/next-plan` names the
  difference brief; that key's owner reflects the run that observed it.
- `Documents/Plans/ChangeWorkflow/BoundExternalGrillPlanDeltaHandoff.md` edits
  the same `plan-simplicity-review/SKILL.md` difference rerun bullet for the
  Tier-3 grill case (citing the `Decision detail file` delta section); this
  Plan covers the remaining case of accepted `/plan-audit` write-ins, with or
  without a grill, and depends on that Plan so it builds on its wording.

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
`## Context`, including why the existing `### Subagents` rule did not stop the
`/resolve-findings` incidents it already covers. Only when the transcript is
genuinely needed, in a new session run `/next-plan-review <review ref>` in
bounded friction mode, passing the review ref the provenance block above
defines, the exact incident key "`.agents/references/change-workflow.md` —
main repeats fix instructions in `/resolve-findings` brief instead of citing
review output path and finding ID" from `## Context` as the one recorded
friction, the recorded client (`agy`), and the recorded conversation session
ID (`e2e56ded-3e67-42fb-8d3b-e9bbc2677aa7`). Then make the smallest fix inside
the `## In scope` boundary below. If root-causing shows the fix lies outside
that boundary, surface it for re-planning instead of expanding scope.

Recommended direction: widen the one existing `### Subagents` "Cite readable
review outputs" rule so it covers every main-authored brief named in
`## Context` — write-in, `/resolve-findings`, `/create-follow-up-plans`,
`/repo-code-review`, and the difference `/plan-simplicity-review` brief — and
the readable sources those briefs draw on (review outputs, retained
harness/diagnostic/measurement files, worker handoffs, and plan snapshot
sections), rather than adding a second rule; tighten the
`subagent-reporting.md` `## Task brief` sentence so it cannot be read as
permission to restate cited evidence; and have each skill's `## Inputs` cite
that rule at its dispatch point rather than restate it. The difference
`/plan-simplicity-review` brief cites the updated snapshot's changed sections
by selector and the accepted finding IDs, keeping only the review trigger (the
added mechanism) and new focus inline.

## Critical files

- `.agents/references/change-workflow.md`
- `.agents/references/subagent-reporting.md`
- `.agents/skills/resolve-findings/SKILL.md`
- `.agents/skills/prepare-change/SKILL.md`
- `.agents/skills/create-follow-up-plans/SKILL.md`
- `.agents/skills/repo-code-review/SKILL.md`
- `.agents/skills/plan-simplicity-review/SKILL.md`
- Context only: `.agents/scripts/Get-ChangeWorkflowSteps.ps1:261` (which
  handoff is the `/repo-code-review` implementation handoff)

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/references/change-workflow.md` (`### Subagents` "Cite readable
    review outputs" bullet, Step 6 `/resolve-findings` dispatch guidance, and
    the `#### Step 3 — Plan review` difference rerun bullet)
  - `.agents/references/subagent-reporting.md` (`## Task brief`, the
    implementation-or-fix-brief sentence after the citation rule)
  - `.agents/skills/resolve-findings/SKILL.md` (`## Inputs`)
  - `.agents/skills/prepare-change/SKILL.md` (`## Inputs` Plan-review write-in
    bullet)
  - `.agents/skills/create-follow-up-plans/SKILL.md` (`## Inputs`)
  - `.agents/skills/repo-code-review/SKILL.md` (`## Inputs`)
  - `.agents/skills/plan-simplicity-review/SKILL.md` (`## Inputs` difference
    rerun bullet)

## Out of scope

- The landed changes the observing sessions produced
- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`, whose `/repo-code-review` row
  already names the implementation handoff
- The Tier-3 grill `Decision detail file` delta contract owned by
  `Documents/Plans/ChangeWorkflow/BoundExternalGrillPlanDeltaHandoff.md`
- Worker-authored handoff forms (each skill's `## Handoff`)
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — Change Workflow brief-citation guidance
for main-authored briefs); escalate if the fix reaches build/bootstrap
coordination. Never embed transcript paths or home paths. One citation rule
stays in `### Subagents`; the other sites reference it. No C++, shader,
determinism/CRC, serialization, replay, wire, affinity, threading, allocation,
or live-verification surfaces are affected.

## Acceptance criteria

- The recorded symptoms no longer reproduce under the documented invocation;
  the governing brief-construction rules unambiguously direct main to:
  - in `/resolve-findings` briefs, cite readable review outputs by
    path/selector, finding ID, and disposition, and readable failure-evidence
    outputs by path and diagnostic selector, retaining the prescribed check,
    without repeating fix instructions or root-cause prose;
  - in Plan-review write-in `/prepare-change` briefs, cite the saved review
    outputs by path/selector, finding ID, and disposition, keeping only manager
    overrides and external-claim verdicts inline, without restating the
    accepted findings' fixes or rationale;
  - in `/create-follow-up-plans` briefs for a review finding or
    diagnostic/harness residual backed by a readable output or retained
    measurement file, cite the output path plus finding ID, line, or `##`
    section selector alongside the disposition or proven root cause, without
    copying finding evidence or raw measurement series;
  - in `/repo-code-review` briefs for a C++ change with prior build, style,
    propagation, and `/over-engineering-review` runs, cite the committed `Head`,
    the implementation handoff (the validator's, or the finder's when the
    validator is skipped, per `Get-ChangeWorkflowSteps.ps1`), the readable
    `/over-engineering-review` inventory and candidates (`## Removal
    candidates`) outputs, or the scoped diff and review focus areas, without
    recapping prior build, style, propagation, copied predicate details,
    validator caller/writer proofs, or inline removal summaries;
  - in the difference `/plan-simplicity-review` brief, pass the difference by
    snapshot section selectors and accepted finding IDs, with only the review
    trigger and new focus inline, never copying or paraphrasing write-in
    summaries.
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing.
