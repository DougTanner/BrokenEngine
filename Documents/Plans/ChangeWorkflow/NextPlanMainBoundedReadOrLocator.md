<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-13T15:09:30.335Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — main reads files directly instead of bounded read or locator

## Context
Owner: `.agents/skills/next-plan`. Three recorded incidents where the main
session read a file directly in violation of the bounded-read and `locator`
delegation rule in `.agents/references/change-workflow.md`
`### Resolving Ambiguity` (lines 160-175):

- 2026-12-11, `agy/09a8e4cc-177e-4a29-8eb1-1e7d0e5f7778`, `read_file` on a
  slice overflow file whole (6583 chars) instead of the cited summary section,
  and on an audit markdown 171-line range (18803 chars) instead of delegating
  row extraction to a `locator`.
- 2026-12-11, `claude/b6869fdf-75c3-4d85-a8d9-23107f8481b6`, two bounded `Read`
  calls on the claimed-Plan snapshot (`Verified context` and `Out of scope`)
  during `/plan-alternatives` comparison, where at most one bounded read per
  path per checkpoint span or one `locator` row was allowed; cost: extra
  main-context reads.
- 2026-12-13, `agy/b5debd65-315f-4505-996f-e49e6e00b3a0`, `read_file` on
  `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1:60-112` (4596
  chars, exceeding `$script:SmallReadMaxChars` in
  `.agents/skills/next-plan-checkpoint-review/scripts/Get-TranscriptProjection.ps1`)
  during `/next-plan` step 5 finding resolution while later briefs also cited
  that file, instead of delegating verification of the cited matching branches
  to a `locator` returning one evidence row per disputed finding.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: agy
- Conversation session ID: f66109b0-f7c6-4da3-a8bb-116afe17db2e
- Worktree/branch UUID: b5debd65-315f-4505-996f-e49e6e00b3a0
- Session branch: agy/b5debd65-315f-4505-996f-e49e6e00b3a0
- Worktree: .agy\worktrees\BrokenEngine\b5debd65-315f-4505-996f-e49e6e00b3a0
- Landing ref: agy/b5debd65-315f-4505-996f-e49e6e00b3a0. The review ref the
  invoker passes to /next-plan-review is the commit that added this Plan,
  resolved with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  (with `<ref>` omitted when the recorded ref is gone or the command prints
  nothing). Review it only when that commit belongs to the observing session
  above alone; never review an aggregate or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and the
recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

Recommendation (the author's, not binding): inspect why `/next-plan` steps 4
and 5 still lead main to issue multi-section, whole-file, or over-cap direct
reads on snapshots, audit outputs, and cited source files, and tighten the
routing in `.agents/skills/next-plan/SKILL.md` (and
`.agents/references/change-workflow.md` `### Resolving Ambiguity` if the
bounded-read vs. `locator` handoff rule needs a sharper trigger) — or add a
mechanical check if one is warranted within scope — so main routes disputed
finding checks and multi-section or over-cap reads to a `locator` returning one
evidence row per item. Rationale: all three incidents happened when main needed
to verify a cited range or section during `/next-plan` steps 4-5 and reached
for `Read`/`read_file` instead of a `locator`.

## Critical files
- `.agents/skills/next-plan/SKILL.md`
- `.agents/references/change-workflow.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to `.agents/skills/next-plan/SKILL.md`
  (steps 4-5) and `.agents/references/change-workflow.md`
  (`### Resolving Ambiguity`)

## Out of scope
- The landed change the session produced
- Changing `$script:SmallReadMaxLines` or `$script:SmallReadMaxChars`
  thresholds in `Get-TranscriptProjection.ps1`
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Tier 2 (scoped instruction change in `.agents/skills/next-plan/SKILL.md` and
`.agents/references/change-workflow.md` that changes agent behavior); escalate
if the fix reaches build/bootstrap coordination. Preserve progressive
disclosure (no copied thresholds owned by code) and never embed transcript
paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
