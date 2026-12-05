<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-03T02:51:08.621Z","dependsOn":[],"tier":2} -->
# Fix: `.agents/skills/agent-harness` — harness handoffs repeat setup payloads and telemetry inline instead of citing receipt

## Context
Three sessions recorded the same friction under the
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` key
"`.agents/skills/agent-harness` — harness handoffs repeat setup payloads and
telemetry inline instead of citing receipt":

- 2026-11-26, `agy/0af11ee1-d402-4c18-a665-00b5ce3d1efe`: `/agent-harness`
  criterion 4 handoffs repeated setup payloads, owner IDs, heartbeat
  timestamps, and telemetry inline; the recorded bounding was to keep exact
  transfer observations and lifecycle verdicts inline with receipt selectors
  for setup payloads, owner IDs, heartbeat timestamps, and telemetry.
- 2026-12-01, `agy/c3f12a11-fe2f-4a2c-981e-7391065a89d7`: `/agent-harness`
  post-edit acceptance handoff repeated fixture values inline; the recorded
  bounding was to keep criterion verdicts, rejection/rollback outcomes, and
  clean tick inline while referencing fixture values via the acceptance run
  script and per-step JSON receipts.
- 2026-12-02, `agy/8581bfca-cc54-4a7e-854e-1d274985656b`: the updated AC-1
  `/agent-harness` handoff reached 5,436 chars by repeating fixture details and
  verbatim claim JSON inline; the recorded bounding was to return the verdict,
  fixture count, and claim status inline with a baseline evidence selector.

In the current tree, `.agents/skills/agent-harness/SKILL.md:90-194`
(`## Handoff`) and `.agents/skills/agent-harness/references/worker.md` govern
what `runner` returns inline versus on disk; `## Handoff` specifies screenshot
and process-check retention but does not explicitly direct `runner` to keep
setup payloads, verbatim claim JSON, fixture parameters, and per-step telemetry
in saved receipts cited by selector. A likely contributing cause is
`.agents/skills/agent-harness/references/worker.md:686` (step 41, the release
result's exit `0` case), which tells `runner` to "Report the payload's per-step
outcomes verbatim".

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
"`.agents/skills/agent-harness` — harness handoffs repeat setup payloads and
telemetry inline instead of citing receipt" from `## Context` as the one
recorded friction, the recorded client (`agy`), and the recorded conversation
session ID. Then make the smallest fix inside the `## In scope` boundary
below. If root-causing shows the fix lies outside that boundary, surface it for
re-planning instead of expanding scope.

## Critical files
- `.agents/skills/agent-harness/SKILL.md`
- `.agents/skills/agent-harness/references/worker.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/skills/agent-harness/SKILL.md` (`## Handoff`) and
  `.agents/skills/agent-harness/references/worker.md` (handoff and receipt
  reporting steps and rules)

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior — `/agent-harness` handoff contract);
escalate if the fix reaches build/bootstrap coordination. Never embed
transcript paths or home paths. No C++, shader, determinism/CRC, serialization,
wire, build, or live `/agent-harness` exposure.

## Acceptance criteria
- A representative `/agent-harness` `runner` handoff authored from the updated
  `.agents/skills/agent-harness/SKILL.md` `## Handoff` and
  `.agents/skills/agent-harness/references/worker.md` (covering a
  multi-criterion run with setup fixtures, claim output, and per-step
  telemetry) keeps criterion verdicts, lifecycle or rejection/rollback
  outcomes, and claim status inline while citing retained receipt paths and
  selectors for setup payloads, verbatim claim JSON, fixture parameters, and
  per-step telemetry rather than repeating them inline
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
