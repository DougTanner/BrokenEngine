<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-17T22:52:26.948Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — card-update brief restates saved plan-audit recommendations

## Context

Workflow-incident key `.agents/skills/next-plan` / `card-update brief restates
saved plan-audit recommendations` reached three entries under
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents/`:

- `2026-12-16` (`agy/9522e382-1b3c-4a49-b2f8-9e5198eebf64`, commit
  `4555a302d`): `step-58-0 /prepare-change card update` restated `PA-F-001`
  through `PA-F-004` recommendations inline in `Fixed decisions` (bounding:
  cite the saved `/plan-audit` output by finding ID with acceptance
  dispositions and only additional manager decisions).
- `2026-12-17` (`agy/49908692-a8a8-4d31-9e82-17e5e51f7dac`, commit
  `a7afa4ef1`): `invoke_subagent /prepare-change claimed-plan card update`
  (chars: unmeasured) repeated remedies already held in the saved
  `/plan-simplicity-review` (`PSR-F-001`) and `/plan-audit` (`PA-F-002`,
  `PA-F-003`) outputs (bounding: cite those outputs once by finding ID with
  acceptance dispositions, omitting repeated remedies).
- `2026-12-17` (`agy/7d510055-568c-4ced-affd-1a6e3fb7986a`, baseline
  `e5756d134`): `invoke_subagent /prepare-change card update` (record 51,
  chars: unmeasured) repeated remedies from the saved `/plan-simplicity-review`
  (`PSR-F-001`) and `/plan-audit` (`PA-F-001` through `PA-F-004`) outputs
  inline (bounding: pass cited file paths, finding IDs, and accepted
  dispositions only).

All three incidents occurred after commits `b6e16c78c` (2026-12-14) and
`2154a12ed` (2026-12-16 11:24). Commit `b6e16c78c` removed the Plan-review
write-in brief bullet from `.agents/skills/prepare-change/SKILL.md` and unified
Plan-review write-in briefs under `.agents/references/subagent-handoff.md`
`## Continuation capsule` (lines 141-156), `.agents/references/change-workflow.md`
Step 3 `Plan review` (lines 322-327), and
`.agents/skills/next-plan/references/tier3-workflow.md` `## Plan review`
(lines 21-43). Commit `2154a12ed` tightened
`.agents/references/subagent-reporting.md` `## Task brief` (lines 74-88) and
`.agents/references/change-workflow.md` `### Subagents` (lines 25-27) to omit
stored values (including remedies) held in cited review outputs. Despite those
edits, three consecutive `agy` `/next-plan` runs still repeated saved
`/plan-audit` and `/plan-simplicity-review` remedies inline in the Step 3
`/prepare-change` card-update brief. Root cause is unconfirmed.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: a50c0f8e-d0b8-4809-a813-692b0dbd3caa
- Worktree/branch UUID: 7d510055-568c-4ced-affd-1a6e3fb7986a
- Session branch: agy/7d510055-568c-4ced-affd-1a6e3fb7986a
- Worktree: .agy/worktrees/BrokenEngine/7d510055-568c-4ced-affd-1a6e3fb7986a
- Landing ref: agy/7d510055-568c-4ced-affd-1a6e3fb7986a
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
determining why main repeatedly paraphrases or repeats `/plan-audit` and
`/plan-simplicity-review` remedies in the Step 3 `/prepare-change` card-update
brief even after commits `b6e16c78c` and `2154a12ed` — for example, whether the
three-hop indirection from `.agents/references/change-workflow.md` Step 3
(lines 322-327) and `.agents/skills/next-plan/SKILL.md` (Step 5, lines 101-108)
through `.agents/references/subagent-handoff.md` `## Continuation capsule`
(lines 141-156) to `.agents/references/subagent-reporting.md` `## Task brief`
(lines 74-88), or the absence of a card-update citation cue in
`.agents/skills/prepare-change/SKILL.md` `## Inputs` (lines 40-48), causes main
to summarize findings inline in `Fixed decisions` or the continuation capsule.
Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying client `agy` and conversation
session ID `a50c0f8e-d0b8-4809-a813-692b0dbd3caa`.

Then make the smallest fix inside the `## In scope` boundary below. The author
recommends rewriting existing prose before adding any (per root `AGENTS.md`
`## Directives` instruction changes), keeping
`.agents/references/subagent-reporting.md` `## Task brief` as the sole owner of
the no-stored-values citation rule and making the card-update dispatch wording
in the Step 3 / `/prepare-change` / continuation-capsule path name the exact
finding-ID-plus-disposition form (without duplicating the full citation rule).
Rationale: three consecutive failures immediately after `2154a12ed` show that
the general rule in `subagent-reporting.md` is not salient at the card-update
dispatch point, while keeping one rule owner prevents prose drift across
skills. If root-causing shows the fix lies outside `## In scope` (for example
in `.agents/skills/next-plan-checkpoint-review/` or a new hook or script),
surface it for re-planning instead of expanding scope.

## Critical files

- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/references/tier3-workflow.md`
- `.agents/skills/prepare-change/SKILL.md`
- `.agents/references/change-workflow.md`
- `.agents/references/subagent-handoff.md`
- `.agents/references/subagent-reporting.md`

## In scope

- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to:
  - `.agents/skills/next-plan/SKILL.md` (`## Steps` step 5 and
    `### Implementation approval` card-update dispatch text)
  - `.agents/skills/next-plan/references/tier3-workflow.md` (`## Plan review`)
  - `.agents/skills/prepare-change/SKILL.md` (`## Inputs` card-update inputs)
  - `.agents/references/change-workflow.md` (`### Subagents` citation bullet
    and `#### Step 3 — Plan review` card-update bullet)
  - `.agents/references/subagent-handoff.md` (`## Continuation capsule`)
  - `.agents/references/subagent-reporting.md` (`## Task brief` lines 74-88)

## Out of scope

- The landed change the observing session produced
- `.agents/skills/next-plan-checkpoint-review/` and its scripts (surface for
  re-planning if root-causing shows the checkpoint classifier rather than main
  card-update brief instructions is at fault)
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
  Step 3 card-update dispatch workflow: the `/prepare-change` card-update
  brief cites each saved `/plan-audit` and `/plan-simplicity-review` output by
  path and finding ID with dispositions only, omitting remedies already held in
  those outputs. Settled by inspecting the edited instruction contract against
  the confirmed root cause; recurrence is observed only by a later `/next-plan`
  checkpoint review.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing.

## Notes

The three originating incident entry files (`14163022fd55fbe6.json`,
`38ea9807d4a33e0b.json`, and `2fc8bca9e4626cf4.json` under
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents/`) were removed upon
creating this Plan per
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`; their durable
evidence is preserved in `## Context`.
