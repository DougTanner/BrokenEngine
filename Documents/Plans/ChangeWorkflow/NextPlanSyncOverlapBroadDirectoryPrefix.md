<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-12T00:48:20.692Z","dependsOn":[],"tier":2} -->
# Fix: /next-plan claim — sync overlap matches unrelated files under a broad directory the snapshot mentions

## Context
Owner: `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`. Three
recorded incidents, all on 2026-12-11, each costing one or more `/next-plan`
step 6 sync-overlap `planner` dispatches over unrelated paths:
- claude/78733314-cf84-43b7-9c8b-675e16a43331, final claim refresh
  (`-Plan`/`-SnapshotPath`): `sync.overlapPaths` listed three
  code-quality-metrics history files because the snapshot mentioned the
  `.agents/` directory; the overlap `planner` returned
  `Sync overlap: unchanged`.
- claude/e906c07a-55e1-4312-8be9-736ee93549ea, `-SnapshotPath` final refresh:
  `overlapPaths` matched `DataPacker/Source/ExportJobs/ExportShader.cpp`
  through a `DataPacker/` prefix the snapshot cited only to explain the build
  input filter; one extra overlap `planner` dispatch returned unchanged.
- claude/5349d1f1-947a-4c77-9800-7ea741dc7c42, claim refresh for an Engine
  DataPacker Plan: `sync.overlapPaths` listed 15 unrelated metrics, incident,
  and workflow Plan files because directory names in the snapshot's historical
  correction prose were treated as dependency prefixes; the `planner` checked
  the unrelated changes in a second sync-overlap review.

Observed mechanism (current source): `Get-SyncOverlapPath` collects every
token in the whole snapshot text that ends in `/` or `\` as a directory prefix
(the `$dirMatches` regex and `$dirPrefixes` list), whatever section or prose
context it appears in, and then marks any changed path that starts with any of
those prefixes as overlapping (the `$dirPrefixes` loop near the end of the
function). A one-segment mention such as `.agents/`, `Documents/`, or
`DataPacker/` therefore matches every changed file beneath it.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: afe5b082-2f3d-42ca-8b54-9a2530723f87
- Worktree/branch UUID: 5349d1f1-947a-4c77-9800-7ea741dc7c42
- Session branch: claude/5349d1f1-947a-4c77-9800-7ea741dc7c42
- Worktree: .claude\worktrees\BrokenEngine\5349d1f1-947a-4c77-9800-7ea741dc7c42
- Landing ref: claude/5349d1f1-947a-4c77-9800-7ea741dc7c42. The review ref the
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

Recommendation (the author's, not binding): narrow which directory mentions
count as dependency prefixes, for example by ignoring prefixes too broad to
name a dependency (a single top-level segment such as `.agents/` or
`DataPacker/`), so that a broad directory mention in prose no longer pulls in
every file beneath it. Rationale: every recorded incident traces to a broad
prefix, while full-path and file-name citations already match through the
other checks in the same function. The fix session confirms the choice against
the recorded cases before applying it.

## Critical files
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the directory-prefix collection and
  directory-prefix matching in `Get-SyncOverlapPath` in
  `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`, plus the comment
  above that function if one is added to explain the rule

## Out of scope
- The landed change the session produced
- The bare-file-name under-match that
  `Documents/Plans/ChangeWorkflow/NextPlanSyncOverlapBareFileNames.md` owns
- The `sync` result schema, its fields, and the claim result `schemaVersion`
- `/next-plan` step 6 routing in `.agents/skills/next-plan/SKILL.md` and
  `references/claim-results.md`
- Every other function in the claim script
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Tier 2 (scoped tool behavior in one script); escalate if the fix reaches
build/bootstrap coordination. It changes no claim, lock, or scheduler
coordination; `overlapPaths` only decides whether a `planner` runs, and the
result stays ordinal-sorted and unique. Never embed transcript paths or home
paths.

## Acceptance criteria
- The recorded symptom no longer reproduces under the documented invocation: a
  snapshot that mentions `.agents/` or `DataPacker/` only in prose, with a sync
  that changes `DataPacker/Source/ExportJobs/ExportShader.cpp` or a file under
  `.agents/`, yields neither path in `sync.overlapPaths`.
- A changed path the snapshot cites by its full repo-relative path still
  appears in `sync.overlapPaths`.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing
