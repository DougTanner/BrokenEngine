<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-03T15:21:33.174Z","dependsOn":[]} -->
# Fix: `.agents/skills/create-follow-up-plans` — main copies finding evidence inline in `/create-follow-up-plans` brief instead of citing review output path and line

## Context
Three sessions recorded the same friction under the
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` key
"`.agents/skills/create-follow-up-plans` — main copies finding evidence inline
in `/create-follow-up-plans` brief instead of citing review output path and
line":

- 2026-12-01, `agy/cee98aea-5e3d-4bf8-ad22-bea2c9591cda`: the `ADV004`
  `/create-follow-up-plans` brief copied truncation evidence inline; the recorded
  bounding was to cite the adversarial review output path and finding line
  directly instead of copying truncation evidence.
- 2026-12-02, `agy/4fc235ce-62a7-44a6-bca4-0459ef459bf5`: the
  `/create-follow-up-plans` brief for a Pass-0 downsampling follow-up repeated
  raw AC-3 measurements inline; the recorded bounding was to pass the
  root-cause disposition and retained pre/post summary selectors instead of
  repeating raw measurements.
- 2026-12-03, `agy/ce54549d-0cc9-4ec0-92f6-b6883393dad7`: the
  `/create-follow-up-plans` brief for a lighting root-cause follow-up repeated
  the full score series inline; the recorded bounding was to pass the proven
  root cause and cite the pre-edit and post-edit score sections for the
  implementer to read.

In the current tree, `.agents/skills/create-follow-up-plans/SKILL.md:57-60`
(`## Inputs`) asks for "direct finding evidence, originating step/unmet
criterion, and residuals" without directing main to cite readable review
outputs and retained measurement or summary files by path and selector (line,
finding ID, or `##` heading) rather than copying finding claims, evidence, or
measurement series inline. By contrast, `.agents/references/change-workflow.md`
`### Subagents` already states a selector-only citation rule for write-in and
`/resolve-findings` briefs, leaving `/create-follow-up-plans` briefs uncovered.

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
"`.agents/skills/create-follow-up-plans` — main copies finding evidence inline
in `/create-follow-up-plans` brief instead of citing review output path and
line" from `## Context` as the one recorded friction, the recorded client
(`agy`), and the recorded conversation session ID. Then make the smallest fix
inside the `## In scope` boundary below. If root-causing shows the fix lies
outside that boundary, surface it for re-planning instead of expanding scope.

## Critical files
- `.agents/skills/create-follow-up-plans/SKILL.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to
  `.agents/skills/create-follow-up-plans/SKILL.md` (`## Inputs`)

## Out of scope
- The landed change the session produced
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior — `/create-follow-up-plans` brief input
contract); escalate if the fix reaches build/bootstrap coordination. Never
embed transcript paths or home paths. No C++, shader, determinism/CRC,
serialization, wire, build, or live `/agent-harness` exposure.

## Acceptance criteria
- A representative new `/create-follow-up-plans` implementer brief authored
  from the updated `.agents/skills/create-follow-up-plans/SKILL.md` `## Inputs`
  (for a review finding or diagnostic/harness residual backed by a readable
  output or retained measurement file) cites the output path plus finding ID,
  line, or `##` section selector alongside the disposition or proven root
  cause, and does not copy finding evidence or raw measurement series inline
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
