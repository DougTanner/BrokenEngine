<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T23:57:49.970Z","dependsOn":[],"tier":2} -->
# Fix: .agents/skills/compile/scripts/Get-CompileRewrittenPaths.ps1 — misses modified tracked data inputs in private project repos

## Context

- 2026-12-24, `agy/8fb842dd-debc-498c-8e71-4fdbce510704`,
  `.agents/skills/compile/scripts/Get-CompileRewrittenPaths.ps1`: across three
  `/compile` dispatches, `-Compare` exited `0` with empty stdout
  (`Changed files: none`) while each Local DataPacker build rewrote three
  tracked `.PreExport` data-input files inside a separate-repo private project
  clone under `Projects/<Project>/`. Round 1 `/coherence-review` flagged three
  unauthorized-scope findings (`CR-F-001`..`CR-F-003`), forcing three revert
  dispatches and two private-repo status checks across subsequent rebuilds.

Confirmed root cause in current source:

- `Get-ModifiedTrackedPaths`
  (`.agents/skills/compile/scripts/Get-CompileRewrittenPaths.ps1:26-44`),
  called once at line 49 with `$workingDirectory`, runs
  `git status --porcelain=v1 -z --untracked-files=no` only in the root
  worktree.
- Lines 61-65 iterate `Get-AgentGameProjects $workingDirectory`
  (`.agents/scripts/AgentScriptCommon.psm1:194-205`), which discovers every
  game project under `Projects/` including separate-repo private project
  clones, and test each path with `Test-AgentDataInputPath $path $_`
  (`.agents/scripts/AgentScriptCommon.psm1:254-263`), matching
  `Projects/<Project>/Data` and `Projects/<Project>/Data/...`.
- Because each private project clone under `Projects/<Project>/` is a nested
  Git repository ignored by the root worktree, root-repo `git status` never
  reports tracked files modified inside it.
- `.agents/scripts/AgentScriptCommon.psm1` (imported at line 24 of
  `Get-CompileRewrittenPaths.ps1`) already provides
  `Get-AgentPrivateProjectRepositories` (lines 209-231), returning
  `{ Name, Prefix, Root }` records where `Prefix` is `"Projects/$name/"` — the
  exact prefix `Test-AgentDataInputPath` expects.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:

- Client: agy
- Conversation session ID: 6b644768-79c3-4d27-a32f-8364653dbc62
- Worktree/branch UUID: 8fb842dd-debc-498c-8e71-4fdbce510704
- Session branch: agy/8fb842dd-debc-498c-8e71-4fdbce510704
- Worktree: .agy\worktrees\BrokenEngine\8fb842dd-debc-498c-8e71-4fdbce510704
- Landing ref: agy/8fb842dd-debc-498c-8e71-4fdbce510704. Worktree reuse moves
  this branch past its landing, so never review the ref itself. Resolve it to
  the commit that added this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`,
  and omit `<ref>` when the ref is gone or the command prints nothing. Review
  the result only when that commit is attributable to this session alone, never
  an aggregate or multi-session squash commit.
- Run any review before `/cleanup-worktrees` removes the worktree above.

## Design

First confirm that `Get-CompileRewrittenPaths.ps1` and
`Get-AgentPrivateProjectRepositories` still read as `## Context` states. Only
when the transcript is genuinely needed, run `/next-plan-review <review ref>`
in a new session in bounded friction mode, with the review ref the provenance
block defines, the client, and the conversation session ID.

The author recommends extending `Get-CompileRewrittenPaths.ps1` to collect
modified tracked paths from both the root worktree and each nested repository
returned by `Get-AgentPrivateProjectRepositories $workingDirectory`:

- Call `Get-ModifiedTrackedPaths` for `$workingDirectory` (unprefixed) and for
  each private repository's `Root`, prepending that repository's `Prefix`
  (`Projects/<Name>/`) to every path returned for it, then sort the combined
  list in ordinal order.
- Update the script header comment (lines 1-11) to document that it reads the
  root worktree and any nested private project repositories under `Projects/`.

Rationale: `AgentScriptCommon.psm1` is already imported by the script;
`Get-AgentPrivateProjectRepositories` is the repository's existing nested-repo
discovery helper (used by `Get-AgentPlansLayoutViolation` and
`Get-AgentLivePlanPaths`); prepending `Prefix` yields the `/`-separated
root-relative paths `Test-AgentDataInputPath` expects; and both helpers invoke
Git through `Invoke-AgentProcess` with `GIT_OPTIONAL_LOCKS=0`, preserving the
lock-free read and fail-closed exit-`1` contract.

An alternative is running `git -C` in each `Get-AgentGameProjects` directory
without checking repository boundaries. That is not recommended: tracked game
projects such as `BrokenEngineSandbox` share the root Git repository, so it
would re-scan the root worktree per tracked game project and diverge from
`Get-AgentPrivateProjectRepositories`.

If root-causing shows that the fix lies outside `## In scope`, surface it for
re-planning instead of expanding scope.

## Critical files

- `.agents/skills/compile/scripts/Get-CompileRewrittenPaths.ps1`

## In scope

- Confirming the root cause as `## Design` states
- `.agents/skills/compile/scripts/Get-CompileRewrittenPaths.ps1`: header
  comment (lines 1-11), `Get-ModifiedTrackedPaths` (lines 26-44), and the
  snapshot/compare path collection (lines 47-65)

## Out of scope

- `.agents/scripts/AgentScriptCommon.psm1` (`Get-AgentGameProjects`,
  `Get-AgentPrivateProjectRepositories`, `Test-AgentDataInputPath`,
  `Get-AgentDataInputChanges`)
- `.agents/skills/compile/SKILL.md`,
  `.agents/skills/compile/references/worker.md`, and other build or finalize
  scripts
- DataPacker export behavior and why Local builds rewrite `.PreExport` files
- Any private project repository files or private project Plans
- The landed change the observing session produced; any transcript path or
  transcript text in the repository

## Risk tier and invariants

Tier 2: scoped tool behavior in one `/compile` helper script, with no
determinism/CRC, wire, serialization, save/replay, threading, trust-boundary,
or cross-session build/bootstrap coordination surface. Escalate if the fix
reaches build/bootstrap coordination.

Invariants:

- Every `git` invocation runs with `GIT_OPTIONAL_LOCKS=0` so reads never take
  an index lock a concurrent build or Git call needs.
- Without `-Compare`, the script writes only `-SnapshotPath`; with `-Compare`,
  it writes nothing to disk.
- Any nested-repo discovery or `git status` failure exits `1` with stderr so
  `/compile` fails closed (`Status: BLOCKED`) rather than reporting
  `Changed files: none`.
- Output stays ordinal-sorted, filtered by `Test-AgentDataInputPath` across
  `Get-AgentGameProjects`, and omits paths already modified before the
  snapshot.
- Never embed transcript paths, home paths, or private project names in the
  repository.

## Acceptance criteria

- Without `-Compare`, `Get-CompileRewrittenPaths.ps1` writes modified tracked
  paths from both the root worktree and every nested private project repository
  under `Projects/<Project>/` (prefixed with `Projects/<Project>/`) to
  `-SnapshotPath` in ordinal order.
- With `-Compare`, a tracked file under `Projects/<Project>/Data/` first
  modified in a nested private project repository between the snapshot and
  compare runs is printed once as `Projects/<Project>/Data/...`, while a file
  already modified before the snapshot or outside data inputs is not printed.
- Root-worktree data-input modifications (`Common/DataFile.h`, `DataPacker/...`,
  `Engine/Data/...`, `Projects/BrokenEngineSandbox/Data/...`) continue to be
  detected identically, and a worktree with no nested private project
  repositories exits `0` with no errors.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row
  the change triggers passing.

## Notes

Exempt from `Documents/Investigations/ChangeWorkflow/WorkflowIncidents/` per
`Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md` because the
script breaks its documented contract.

No live `/agent-harness` run is needed; verifying `-SnapshotPath` and
`-Compare` against both root-worktree and nested-repo tracked data-input
modifications, plus the static-checks runner, settles the acceptance criteria.
