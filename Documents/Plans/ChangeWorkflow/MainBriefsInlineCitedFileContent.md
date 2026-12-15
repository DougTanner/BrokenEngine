<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-15T21:34:02.137Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — main briefs inline cited file content

## Context

Workflow-incident key `.agents/skills/next-plan` / `main briefs inline content
a cited file already holds` reached three entries under
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents/`:

- `2026-12-11` (`claude/5349d1f1-947a-4c77-9800-7ea741dc7c42`, commit
  `bc13613db`): grill round 1 decision brief, Common fallback pivot redraft,
  and pivot-review write-in briefs paraphrased audit remedies already held in
  cited review outputs (bounding: pass findings by saved output path and ID
  with disposition, retaining separately approved decisions); grill-refinement
  write-in brief (`tier3-workflow.md`) repeated the AC-3 baseline diagnostic
  already held in its cited log (bounding: pass the AC-3 reuse disposition and
  log line citation); redraft-after-primary-overlap brief repeated the locator
  commit and worktree inspection (bounding: pass approved scope, primary commit
  with affected paths, and current scoped diff for the planner to inspect).
- `2026-12-11` (`claude/e906c07a-55e1-4312-8be9-736ee93549ea`, commit
  `7efd9aa31`): plan-audit write-in planner brief and post-edit harness runner
  brief restated audit dispositions with remedy text and copied pre-edit spans
  and reset result instead of citing finding IDs and the receipt section
  (bounding: cite audit by finding ID and the harness receipt by section).
- `2026-12-15` (`agy/06561d0e-1540-4a0f-a16a-e2684f24a959`, baseline
  `828bc42d7`): AC-4 baseline verification and post-edit acceptance dispatches
  repeated `Shader.pack` and `Shader.manifest` SHA-256 digests inline in main
  briefs across multiple dispatches although a baseline evidence file
  (`## Baseline Hashes`) already held them (bounding: have the baseline worker
  retain both SHA-256 digests in the evidence file and report the comparison
  verdict, and pass only the evidence file path plus `## Baseline Hashes`
  selector to subsequent workers).

Commits `e2ccd34c7` (2026-12-13) and `b6e16c78c` (2026-12-14) already narrowed
`.agents/references/subagent-reporting.md` `## Task brief` (lines 74-87) to
require path-plus-selector citations, keep concise framing beside citations,
ban verbatim bulk pastes, and pass compact inline evidence only when no
readable file holds it, and unified Plan-review write-ins under
`.agents/references/subagent-handoff.md` `## Continuation capsule`
(lines 141-156) and `.agents/skills/next-plan/references/tier3-workflow.md`
(`## Plan review`, lines 21-43). The 2026-12-15 recurrence at `828bc42d7` shows
the symptom still reproduces in `/next-plan` runs when main passes baseline or
verification evidence files alongside short measurement values (such as SHA-256
digests) already stored in those files. Root cause is unconfirmed.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: da2e75cf-a6d7-4c7d-b5c6-5fd6e8fb5576
- Worktree/branch UUID: 06561d0e-1540-4a0f-a16a-e2684f24a959
- Session branch: agy/06561d0e-1540-4a0f-a16a-e2684f24a959
- Worktree: .agy/worktrees/BrokenEngine/06561d0e-1540-4a0f-a16a-e2684f24a959
- Landing ref: agy/06561d0e-1540-4a0f-a16a-e2684f24a959
  The review ref the invoker passes to `/next-plan-review` has two cases. When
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
- Run the review before `/cleanup-worktrees` removes the worktree recorded
  above: Codex discovery requires a registered worktree, and Claude or agy
  review requires the conversation session ID above.

## Design

Investigation portion (`Documents/Plans/AGENTS.md` `## Plan files`). First
root-cause the friction from the current tree and this Plan's `## Context`,
separating what commits `e2ccd34c7` and `b6e16c78c` already addressed for
Plan-review write-ins from why main still repeated file-backed measurement
values (such as SHA-256 digests) inline across `/next-plan` baseline and
post-edit verification briefs. Only when the transcript is genuinely needed, in
a new session run `/next-plan-review <review ref>` in bounded friction mode,
with the review ref the provenance block above defines, supplying client `agy`
and conversation session ID `da2e75cf-a6d7-4c7d-b5c6-5fd6e8fb5576`. The two
earlier 2026-12-11 `claude` entries (`bc13613db` and `7efd9aa31`) predate
`e2ccd34c7` and `b6e16c78c` and recorded no conversation session ID, so inspect
them only if still relevant and reachable.

Then make the smallest fix inside the `## In scope` boundary below. The author
recommends tightening existing prose before adding any (per root `AGENTS.md`
`## Directives` instruction changes), keeping
`.agents/references/subagent-reporting.md` `## Task brief` as the single owner
of what stays out of briefs when a cited evidence, receipt, or review file
already holds it (including short measurement values such as hashes, spans, and
diagnostics), and pointing the `/next-plan` and Change Workflow dispatch sites
at that rule without copying it. Rationale: avoiding duplicated rule prose
prevents drift across skills while clarifying the boundary between concise
framing and redundant file-backed values. If root-causing shows the fix lies
outside `## In scope` (for example in
`.agents/skills/next-plan-checkpoint-review/` or a new enforcement script),
surface it for re-planning instead of expanding scope.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/references/tier3-workflow.md`
- `.agents/references/subagent-reporting.md`
- `.agents/references/change-workflow.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/skills/next-plan/SKILL.md` (`## Steps` steps 4, 6, and 8 and
    `### Implementation approval` brief-passing rules)
  - `.agents/skills/next-plan/references/tier3-workflow.md` (`## Plan review`)
  - `.agents/references/subagent-reporting.md` (`## Task brief` lines 74-87
    and `## Handoffs` `Evidence` row)
  - `.agents/references/change-workflow.md` (`### Subagents` citation bullet
    and pre-edit/post-edit check dispatch phrasing in
    `#### Step 3 — Plan review`, `#### Step 4 — Implement and propagate`, and
    `#### Step 5 — Run targeted pre-review checks`)

## Out of scope

- The landed change the observing session produced
- `.agents/skills/next-plan-checkpoint-review/` and its scripts (surface for
  re-planning if root-causing shows the checkpoint classifier rather than main
  brief rules is at fault)
- New hooks or scripts enforcing brief contents outside the listed files
- Unrelated skills or scripts; any transcript path, transcript text, or home
  path in the repository

## Risk tier and invariants

Expected Tier 2 (`.agents/references/risk-tiers.md`: instruction-file edits
that change agent behavior rather than only rewording or formatting unchanged
behavior); escalate to Tier 3 if the fix reaches build/bootstrap coordination
that can block other sessions. No determinism/CRC, serialization/`.pack`/
`kiVersion`, replay, wire, affinity, threading, allocation, shader, or live
client/server `/agent-harness` exposure.

Invariants:
- `.agents/references/subagent-reporting.md` `## Task brief` remains the sole
  owner of the brief citation rule; edited dispatch sites reference it without
  duplicating its text.
- Any `.agents/references/change-workflow.md` edit keeps every injected
  session-context part within `$script:MaximumPartCharacters` in
  `.agents/scripts/Write-SessionWorkflowContext.ps1` and leaves all four
  `session-context-part` marker lines unchanged.
- Never embed transcript paths, transcript text, or home paths.

## Acceptance criteria

- The recorded symptom no longer reproduces under the documented `/next-plan`
  dispatch workflow: main's baseline, post-edit verification, and Plan-review
  write-in briefs cite each readable evidence file, receipt, or review output
  by path plus selector without repeating file-backed values (such as SHA-256
  digests, pre-edit spans, diagnostics, or remedies) inline. Settled by
  inspecting the edited instruction contract against the confirmed root cause;
  recurrence is observed only by a later `/next-plan` checkpoint review.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing.

## Notes

The three originating incident entry files (`8e0143d93dac6e7f.json`,
`0ec73c137fc516e1.json`, and `12dde950f9c464d5.json` under
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents/`) were removed upon
creating this Plan per
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`; their durable
evidence is preserved in `## Context`.
