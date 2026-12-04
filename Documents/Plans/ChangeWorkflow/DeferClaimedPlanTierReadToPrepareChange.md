<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-03T15:31:32.997Z","dependsOn":[]} -->
# Fix: `.agents/skills/next-plan` — main runs `Select-String` on claimed Plan for tier before `/prepare-change` instead of letting planner classify

## Context
Three sessions recorded the same friction under the
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` key
"`.agents/skills/next-plan` — main runs `Select-String` on claimed Plan for tier
before `/prepare-change` instead of letting planner classify":

- 2026-11-30, `agy/30497a8b-8111-40a8-b80e-3c8c2e2e04f6`: main ran
  `Select-String` for the claimed Plan tier before `/prepare-change`; the
  recorded bounding was to pass the claim receipt's `Risk and Invariants` range
  to the planner and use its verified `Classification`.
- 2026-12-02, `agy/8581bfca-cc54-4a7e-854e-1d274985656b`: main ran
  `Select-String` for `Tier` in the claimed Plan, bringing unmeasured Plan text
  into main; the recorded bounding was to pass claim section ranges to the
  planner and use its verified `Classification`.
- 2026-12-03, `agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7`: main ran
  `Select-String` for `Tier` in the claimed Plan, bringing unmeasured Plan text
  into main; the recorded bounding was to leave the Plan read and tier
  assessment to the preparation planner and use its `Classification` row.

In the current tree, `.agents/skills/prepare-change/SKILL.md:58-64`
(`## Inputs`, `mode: claimed-plan`, `ordinary claim`) instructs main to read the
claimed Plan's risk-tier statement before dispatching `/prepare-change` via
`Select-String -LiteralPath '<claim.plan>' -Pattern '^## |Tier' | Where-Object Line -match 'Tier [123]'`
(noting `Test-IsHeadingLookupPattern` exemption) for role assignments, and
`.agents/skills/next-plan/SKILL.md:68-75` (step 4) routes main to those inputs.
Meanwhile `.agents/skills/prepare-change/references/claimed-plan.md:16-21`
already allows the preparation `planner` to derive roles for its verified
classified tier when it differs from the brief, and `/prepare-change` returns
the verified `Classification` row in `## Handoff`.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: 377748f2-c5a8-4ed9-abfa-6f21c2a32e8d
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
review ref the provenance block above defines, the incident key
"`.agents/skills/next-plan` — main runs `Select-String` on claimed Plan for tier
before `/prepare-change` instead of letting planner classify" from `## Context`
as the one recorded friction, the recorded client (`agy`), and the recorded
conversation session ID. Then make the smallest fix inside the `## In scope`
boundary below. If root-causing shows the fix lies outside that boundary,
surface it for re-planning instead of expanding scope.

## Critical files
- `.agents/skills/prepare-change/SKILL.md`
- `.agents/skills/prepare-change/references/claimed-plan.md`
- `.agents/skills/next-plan/SKILL.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/skills/prepare-change/SKILL.md` (`## Inputs`, `mode: claimed-plan`),
  `.agents/skills/prepare-change/references/claimed-plan.md` (`## Snapshot`),
  and `.agents/skills/next-plan/SKILL.md` (`## Steps` step 4)

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior — `/next-plan` step 4 and
`/prepare-change` `mode: claimed-plan` brief input contract); escalate if the
fix reaches build/bootstrap coordination. Never embed transcript paths or home
paths. No C++, shader, determinism/CRC, serialization, wire, build, or live
`/agent-harness` exposure.

## Acceptance criteria
- Under the updated `/next-plan` step 4 and `/prepare-change`
  (`mode: claimed-plan`) instructions, main dispatches `/prepare-change`
  passing `claim.plan` and `claim.sections` line ranges without running
  `Select-String` on the claimed Plan for tier text, and uses the preparation
  `planner`'s returned `Classification` row
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
