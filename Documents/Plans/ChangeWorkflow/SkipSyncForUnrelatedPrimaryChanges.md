<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T03:14:49.945Z","dependsOn":[],"tier":2} -->
# Fix: .agents/scripts/Get-ChangeWorkflowSteps.ps1 — requires a branch advance before a review round even when main only gained Documents or history files

## Context

When a review round is owed, `Get-SessionBehind` in
`.agents/scripts/Get-ChangeWorkflowSteps.ps1` reports the session as behind if
its branch lacks the primary tip, or if a private project clone's upstream has
moved. It never looks at which files changed. The default run and `-StartRound`
then print only the `Repair-SessionForkPoint.ps1 -Advance` row, so no round
starts until main has synced and run the script again. Three sessions report
this:

- 2026-12-23, `claude/1df16273-68dc-4a69-a7f4-a60e7c517a98`: the default run
  printed only the sync row twice, the second time solely because a private
  project clone's upstream had moved, although the change touched no private
  file. Cost: two dispatches, two script reruns, and repeated static checks.
- 2026-12-23, `claude/49200d96-8e7a-4d93-90bf-840dd8a7fc71`: four `-StartRound`
  runs froze nothing for this reason. Of nine advances, five brought in only
  `Documents/` and code-quality history files. Cost: eight dispatches (328,292
  subagent tokens, 321 s) and script reruns.
- 2026-12-23, `claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99`: the default run
  after the last review round closed printed only the sync row, for a primary
  tip whose 7 changed paths were workflow, metrics, and `Documents/` files. The
  session changed engine files. Cost: one sync blocked by a live harness run,
  then a second sync.

Commit `36d0d0e59` has since made main run the sync itself instead of
dispatching an `implementer`. That removes most of the dispatch cost. It left
`Get-SessionBehind` and the conditions for printing the row unchanged, so each
unrelated primary change still costs a sync, a rerun with a new baseline, and
any checks repeated on the moved tree, and can still collide with a live harness
run.

Every landing also writes the three code-quality history files, so no primary
advance is ever free of them.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction, while the
`Landing ref` line names a ref whose tree contains this Plan:

- Client: claude
- Conversation session ID: 89ce23a1-c337-4c7f-9580-53ce1162c2b1
- Worktree/branch UUID: f78a6450-0a31-41e9-8221-45fe2cd7cb99
- Session branch: claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99
- Worktree: .claude\worktrees\BrokenEngine\f78a6450-0a31-41e9-8221-45fe2cd7cb99
- Landing ref: claude/f78a6450-0a31-41e9-8221-45fe2cd7cb99. Worktree reuse moves
  this branch past the landing, so first resolve it to the commit that added
  this Plan with
  `git log --follow --diff-filter=A -n 1 --format=%H <ref> -- <this plan path>`
  and pass that commit to `/next-plan-review`. When the ref is gone or the
  command prints nothing, run it again without `<ref>`. Review the result only
  when its diff is limited to this session's files; never review an aggregate or
  multi-session squash commit.
- Run any such review before `/cleanup-worktrees` removes the worktree above.

## Design

First confirm `Get-SessionBehind` still behaves as `## Context` states. Run
`/next-plan-review` in bounded friction mode only if the facts above are not
enough. If the fix proves to lie outside `## In scope`, surface it for
re-planning instead of widening scope.

Recommended fix: have `Get-SessionBehind` give a reason only when the missing
change can matter to the review. The rules below are the author's
recommendation.

Primary: list the paths that differ between the session baseline and the primary
tip, with renames shown as a delete and an add. Give no reason when none of them
is a path the session changed, untracked files included, and each is one of:

- a file under `Documents/Plans/`, `Documents/Features/`, or
  `Documents/Investigations/`, or under
  `.agents/skills/code-quality-metrics/references/history/`;
- a workflow file (root `AGENTS.md`, or anything under `.agents/`, `.claude/`,
  or `.codex/`), when the session itself changes no workflow file.

The first group is records that no review checks code against. The second covers
the third incident, where a session that changed only engine files synced for
workflow edits. The rest of `Documents/` still asks for a sync, because reviews
read the style guide, the determinism rules, and `Documents/Architecture/`.
Keep the reason when the context's `OrphanedBaseline` is set or the baseline is
not an ancestor of the primary tip: primary history was rewritten, and the sync
repairs that.

Private project clone: `git ls-remote` returns only a commit, so the script
cannot see which files moved. Give no reason when the session changes nothing in
that clone (no commit its tracking ref lacks, no working-tree change) and
nothing under `Common/`, `DataPacker/`, or `Engine/`, which private projects
build on.

`-StartRound` also refuses when `-Baseline` differs from the primary tip. A
session with only ignored changes missing would then be refused, so compare
`-Baseline` with the `Baseline` of `Get-AgentWorktreeSessionContext` instead. It
equals the primary tip whenever the branch holds that tip.

Landing already accepts primary changes that share no path with the session
(`primary.disjoint-needs-review` in
`.agents/skills/finalize-changes/references/scripts.md`
`### Primary movement check`), and it rebases onto the live primary tip itself.
The skipped sync therefore leaves nothing new for landing to handle. Confirm by
reading that `Test-ReviewRoundCoverage` accepts a last round whose `Baseline` is
older than the primary tip, as it must today when primary moves after the last
round.

## Critical files

- `.agents/scripts/Get-ChangeWorkflowSteps.ps1`

## In scope

In `.agents/scripts/Get-ChangeWorkflowSteps.ps1`:

- `Get-SessionBehind` and its comment.
- The `-StartRound` comparison of `-Baseline` with the primary tip, and its
  refusal message.
- The header comment's sentences on when the sync row prints and when
  `-StartRound` freezes nothing or refuses.

## Out of scope

- The sync row's text and role, and every other row.
- `.agents/scripts/Repair-SessionForkPoint.ps1` and
  `.agents/references/session-fork-point-repair.md`.
- `.agents/scripts/SessionChangeInventory.psm1`,
  `.agents/scripts/ReviewRounds.psm1`, and every `/finalize-changes` script.
- The landed change the session produced; any transcript path or transcript text
  in the repository.

## Risk tier and invariants

Tier 2: scoped tool behavior in one workflow script
(`.agents/references/risk-tiers.md` `### Risk tiers`). It touches no Tier 3
surface. Escalate if the fix reaches build or bootstrap coordination.

- A primary change to a path the session also changed still asks for a sync.
- A primary change to C++, GLSL, build, or data files still asks for a sync.
- A rewritten primary history still asks for a sync.
- A round never records a baseline other than the session's own.

## Acceptance criteria

Settle the first four in a scratch repository or by reading the code; no
`/agent-harness` run is needed.

- With a round owed and primary ahead only by `Documents/Plans/`,
  `Documents/Investigations/`, and code-quality history files the session does
  not change, the default run prints the prepare rows and `-StartRound` freezes
  the round.
- The same holds when primary is also ahead by workflow files and the session
  changes none; it prints the sync row when the session changes one.
- With primary ahead by an `Engine/` source file, or by any path the session
  changes, both runs still print only the sync row.
- With only a private project clone's upstream ahead, a session that changes
  nothing in that clone and nothing under `Common/`, `DataPacker/`, or `Engine/`
  gets no sync row; otherwise it does.
- The static-checks runner, invoked as the Run targeted pre-review checks step
  in `.agents/references/change-workflow.md` documents it, reports every row the
  change triggers passing.

## Notes

The fix changes no simulation, serialization, wire, shader, or build surface.
