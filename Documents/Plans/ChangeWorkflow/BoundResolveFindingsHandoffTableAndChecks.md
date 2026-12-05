<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-05T14:45:44.586Z","dependsOn":[]} -->
# Fix: `.agents/skills/resolve-findings` — handoff exceeds shared 4,000-char cap by repeating prior causes and checks inline instead of citing review files

## Context

Three sessions recorded the same friction — `/resolve-findings` handoffs
exceeding the shared 4,000-character cap in
`.agents/references/subagent-handoff.md` `## Handoffs` by repeating prior
review causes and per-item checks inline instead of citing saved review files:

- 2026-12-04, `agy/ae61c632-8e8a-4c46-a109-e3c7e2415f0b`: `/resolve-findings`
  Round 2 handoff returned 4,874 characters inline; bounding: keep item IDs,
  dispositions, and fixed regions in the table, cite Round 2 review files for
  causes, and state each fix check once.
- 2026-12-05, `agy/8dbf6d4f-684d-478a-9344-4fab3e30b220`: Round 2
  `/resolve-findings` handoff returned 4,312 characters inline; bounding: keep
  each item's disposition and focused check verdict inline and cite review
  output and finding ID in the item table.
- 2026-12-05, `agy/dd84479f-9b6c-43ee-a796-78b80dea15e4`: `/resolve-findings`
  Round 1 (4,790 characters) and Round 4 (4,452 characters) handoffs exceeded
  the cap; bounding: keep item verdicts and fixed regions in the table, state
  each focused check once, and cite saved review finding IDs and execution card.

Current-tree observations (root cause unconfirmed):

- `.agents/skills/resolve-findings/SKILL.md:53-62` (`## Handoff`) defines the
  item table with column `Confirmed root cause and evidence` holding
  `<path:line or log evidence>` and states "Each shared `Decisive checks` row
  names the item, focused check, and result." Neither rule states that for
  findings already recorded in a saved review output, the table cites the saved
  review output path and finding ID (keeping only newly found or narrowed cause
  inline) instead of repeating prior review causes, nor that a shared focused
  check covering multiple items is stated once in `Decisive checks` rather than
  repeated per item.
- `.agents/skills/resolve-findings/references/worker.md:30-32` (`## Steps`
  step 5) says "each recheck is a shared `Decisive checks` row" without noting
  citation of saved review files or deduplication of shared checks across
  assigned items.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: b700327f-8c4e-4375-be4e-cc7aed3eae0e
- Worktree/branch UUID: dd84479f-9b6c-43ee-a796-78b80dea15e4
- Session branch: agy/dd84479f-9b6c-43ee-a796-78b80dea15e4
- Worktree: .agy\worktrees\BrokenEngine\dd84479f-9b6c-43ee-a796-78b80dea15e4
- Landing ref: agy/dd84479f-9b6c-43ee-a796-78b80dea15e4, which survives exactly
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

Recommended direction: tighten `.agents/skills/resolve-findings/SKILL.md`
`## Handoff` (and `.agents/skills/resolve-findings/references/worker.md` step 5
if needed) so that the item table cites saved review outputs by path and
finding ID for already-recorded causes (keeping only newly discovered or
narrowed root cause inline alongside disposition and fixed region), each
focused verification command is stated once in `Decisive checks` listing the
items it settles rather than repeated per item, and excess detail overflows
under `Evidence` per `.agents/references/subagent-handoff.md` `## Handoffs`.

## Critical files

- `.agents/skills/resolve-findings/SKILL.md`
- `.agents/skills/resolve-findings/references/worker.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/skills/resolve-findings/SKILL.md` (`## Handoff`) and
  `.agents/skills/resolve-findings/references/worker.md` (`## Steps` step 5)

## Out of scope

- The landed change the session produced
- `.agents/skills/resolve-findings/SKILL.md` `## Inputs` (covered by
  `Documents/Plans/ChangeWorkflow/BoundResolveFindingsBriefInputs.md`)
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants

Expected Tier 2 (scoped tool behavior — `/resolve-findings` worker handoff
contract); escalate if the fix reaches build/bootstrap coordination. Never
embed transcript paths or home paths. No C++, shader, determinism/CRC,
serialization, replay, wire, affinity, threading, allocation, build, or live
`/agent-harness` exposure.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented invocation: a
  multi-finding `/resolve-findings` handoff authored from the updated
  `.agents/skills/resolve-findings/SKILL.md` `## Handoff` keeps item verdicts
  and fixed regions inline, cites saved review outputs by path and finding ID
  instead of repeating prior causes, states each shared focused check once in
  `Decisive checks`, and stays under the shared 4,000-character handoff cap
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing

## Notes

- Independent minor file overlap with
  `Documents/Plans/ChangeWorkflow/BoundResolveFindingsBriefInputs.md` (which
  covers main-authored `## Inputs` briefs and excludes `## Handoff`) and
  `Documents/Plans/ChangeWorkflow/AlignReviewLoopSkillsWithRounds.md` (which
  edits only the `Propagation required` bullet in `## Handoff`); no directional
  dependency exists.
