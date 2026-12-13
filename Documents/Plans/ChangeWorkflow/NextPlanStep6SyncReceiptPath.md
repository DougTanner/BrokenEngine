<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-13T15:09:38.459Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/next-plan — step 6 sync-overlap brief carries raw sync inline instead of a Temp/ receipt path

## Context
Owner: `.agents/skills/next-plan`. Three recorded incidents where the step 6
sync-overlap `planner` dispatch carried the raw `sync` object and
`sync.overlapPaths` inline in main's brief instead of passing a `Temp/` claim
receipt path and selector:

- 2026-12-10, `claude/808d0c22-0e30-4efd-98f0-2cf1d199a62d`, `/prepare-change`
  sync-overlap check dispatch: brief carried raw `sync` JSON and `overlapPaths`
  inline as `.agents/skills/next-plan/SKILL.md` step 6 directs; bounding:
  retain the claim refresh receipt under `Temp/` and pass its path plus the
  `sync` selector, returning only the new baseline and overlap count.
- 2026-12-11, `claude/95cff309-b325-436b-8bce-e0ac49c106e8`, `/next-plan` step
  6 sync-overlap dispatch: brief carried raw `sync` inline and
  `sync.overlapPaths` a second time, as step 6 directs; bounding: pass the
  revision range and overlap paths once.
- 2026-12-13, `agy/b5debd65-315f-4505-996f-e49e6e00b3a0`, step 6 sync-overlap
  `planner` brief carried raw `sync` and `overlapPaths` inline from
  `Invoke-NextPlanClaim.ps1`; bounding: persist the `sync` object to a `Temp/`
  file for the `planner` to consume by path and selector, returning only the
  new baseline and overlap count to main.

Observed mechanism (current source): `.agents/skills/next-plan/SKILL.md`
lines 124-127, `.agents/skills/next-plan/references/claim-results.md` lines
107-109 (`## Final-refresh sync brief`), and
`.agents/skills/prepare-change/SKILL.md` lines 87-89 (`## Inputs`
`mode: claimed-plan` sync-overlap check) all direct main to pass raw or merged
`sync` and `sync.overlapPaths` inline.
`.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1` (lines 397-452,
739) builds `$result.sync` with `overlapPaths` inside it and prints it directly
on stdout via `Complete-Claim` (line 35) without persisting a `Temp/` receipt
file for the `planner` to read.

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

Recommendation (the author's, not binding): have `Invoke-NextPlanClaim.ps1`
write the full `sync` object (including `from`, `to`, `privateProjects`, and
`overlapPaths`) to a `Temp/` receipt file when `sync` is present, and return a
compact `sync` summary on stdout (the new baseline `sync.to`, overlap count,
and the `Temp/` receipt path, bumping the claim result `schemaVersion` if its
shape changes per the no-backward-compatibility directive). Update
`.agents/skills/next-plan/SKILL.md` step 6,
`.agents/skills/next-plan/references/claim-results.md`
(`## Session baseline and the sync object` and `## Final-refresh sync brief`),
and `.agents/skills/prepare-change/SKILL.md` (`## Inputs` sync-overlap check)
so main passes the `Temp/` receipt path (or both receipt paths on
`claim.plan-moved`) instead of copying raw `sync` and `overlapPaths` inline.
Rationale: keeps `overlapPaths` and private-project revision ranges out of
main's context while preserving exact data for the `planner`.

## Critical files
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`
- `.agents/skills/next-plan/SKILL.md`
- `.agents/skills/next-plan/references/claim-results.md`
- `.agents/skills/prepare-change/SKILL.md`
- `.agents/skills/prepare-change/references/claimed-plan.md`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to `sync` receipt persistence and output
  projection in `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`,
  step 6 in `.agents/skills/next-plan/SKILL.md`,
  `## Session baseline and the sync object` and `## Final-refresh sync brief`
  in `.agents/skills/next-plan/references/claim-results.md`, the
  `sync-overlap check` input bullet in `.agents/skills/prepare-change/SKILL.md`,
  and `## Sync-overlap check` in
  `.agents/skills/prepare-change/references/claimed-plan.md`

## Out of scope
- The landed change the session produced
- `Get-SyncOverlapPath` matching heuristics in `Invoke-NextPlanClaim.ps1`
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Tier 2 (scoped tool and workflow contract behavior in `/next-plan` and
`/prepare-change`); escalate if the fix reaches build/bootstrap coordination.
Claim, lock, and scheduler coordination stay unchanged; if the `sync` JSON
schema changes, bump `schemaVersion` with no backward-compatibility branch.
Never embed transcript paths or home paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation: a
  step 6 claim refresh with non-empty `sync.overlapPaths` writes the `sync`
  details to a `Temp/` receipt file, returns the new baseline, overlap count,
  and receipt path to main, and the step 6 `/prepare-change` sync-overlap brief
  cites that `Temp/` receipt path without pasting raw `sync` or `overlapPaths`
  inline
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
