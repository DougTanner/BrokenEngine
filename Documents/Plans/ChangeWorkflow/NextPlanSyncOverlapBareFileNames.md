<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-11T00:51:33.336Z","dependsOn":[],"tier":2} -->
# Fix: /next-plan claim — sync overlap misses snapshot files cited by bare file name

## Context
2026-12-10, session branch claude/e906c07a-55e1-4312-8be9-736ee93549ea, step 6
(sync-overlap check) of a `/next-plan` run. A claim refresh synced the session
from 73a011fbd to 632668443. That sync changed 9 files the claimed-Plan snapshot
cited, outside `sync.overlapPaths`. The snapshot cited them by bare file name
(`CameraBase.h`, `Game.cpp`, `ModelViewer.vcxproj`,
`ModelViewerApplication.cpp`, `Render.h`, `TextureManager.cpp`,
`WaterFoamUniforms.cpp`, `WaterUniforms.cpp`). Two of those citations went
stale: `CameraBase::kfFramingMaximum` moved to `game::kfFramingMaximum`, and a
`ModelViewer.vcxproj:142` line citation moved to `:143`. The planner found them
only because `overlapPaths` held other paths. Had it been empty, `/next-plan`
step 6 (`.agents/skills/next-plan/SKILL.md`) would have finished with zero
subagents and skipped the overlap check.

Confirmed root cause: `Get-SyncOverlapPath` in
`.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1` marks a changed path
as overlapping in only four cases:
- it is the claimed Plan;
- its whole repo-relative path appears in the snapshot text;
- it lies under a directory prefix the snapshot cites;
- for `.agents/skills/<skill>/` paths only, its relative path or skill is cited,
  or its file name appears beside the skill name.

A changed path outside `.agents/skills/` that the snapshot cites only by file
name never matches. The bare-file-name check exists, but only inside the
`.agents/skills/` branch.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 647d2a99-d181-4952-a58c-973230a987bf
- Worktree/branch UUID: e906c07a-55e1-4312-8be9-736ee93549ea
- Session branch: claude/e906c07a-55e1-4312-8be9-736ee93549ea
- Worktree: .claude\worktrees\BrokenEngine\e906c07a-55e1-4312-8be9-736ee93549ea
- Landing ref: claude/e906c07a-55e1-4312-8be9-736ee93549ea. The review ref the
  invoker passes to /next-plan-review is the commit that added this Plan,
  resolved with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  (with `<ref>` omitted when the recorded ref is gone or the command prints
  nothing). Review it only when that commit belongs to the observing session
  above alone; never review an aggregate or multi-session squash commit.
- Run the review before /cleanup-worktrees removes the worktree recorded above.

## Design
The root cause above is confirmed from current source, so no transcript review
is needed. Recommended fix: in `Get-SyncOverlapPath`, apply the bare-file-name
match to every changed path rather than only inside the `.agents/skills/`
branch. Mark a changed path as overlapping when its last path segment appears
in the snapshot text, using the same token boundaries the existing file-name
match uses. Then remove the skill-gated file-name branch, which the general
match makes redundant. Keep the other checks (claimed Plan, full path,
skill-relative path, `/<skill>` reference, directory prefix) unchanged.

Rationale: an extra overlap costs one bounded `planner` dispatch at step 6,
while a missed overlap leaves stale snapshot citations unchecked. Common names
such as `AGENTS.md` will therefore report overlap more often; that is an
accepted cost. If root-causing in the fix session shows the fix lies outside
`## In scope`, surface it for re-planning instead of widening scope.

## Critical files
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`

## In scope
- The matching logic of `Get-SyncOverlapPath` in
  `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`
- The comment above the function, if one is added to explain the file-name
  match

## Out of scope
- The `sync` result schema, its fields, and the claim result `schemaVersion`
- `/next-plan` step 6 routing in `.agents/skills/next-plan/SKILL.md` and
  `references/claim-results.md`
- Every other function in the claim script
- Any transcript path or transcript text in the repository

## Risk tier and invariants
Tier 2: scoped tool behavior in one script. It changes no claim, lock, or
scheduler coordination; `overlapPaths` only decides whether a `planner` runs.
The result stays ordinal-sorted and unique.

## Acceptance criteria
- A snapshot citing `Render.h` alone, with a sync that changes
  `Engine/Source/Graphics/Render/Render.h`, yields that path in
  `sync.overlapPaths`.
- Paths that matched before the change still match.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing.
