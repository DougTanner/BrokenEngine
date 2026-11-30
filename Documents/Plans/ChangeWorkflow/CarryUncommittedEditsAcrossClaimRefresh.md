<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T23:47:43.748Z","dependsOn":[]} -->
# Fix: Invoke-NextPlanClaim.ps1 — refresh stops on a mergeable dirty file

## Context
- 2026-11-29, session branch `claude/381b336f-dbaa-4d7e-bf92-dcd8f41b18e1`,
  `/next-plan` step 6 final claim refresh,
  `pwsh -NoProfile -NonInteractive -File .agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1 -Plan '<held Plan>'`:
  exit 2, `status: blocked`, `code: claim.worktree-dirty`,
  `nextAction: stop-report-to-user`. The message said fast-forwarding the
  session from `d8e78fe4c` to the primary tip `127e41631` would touch 1 retained
  path, `Documents/Investigations/ChangeWorkflow/WorkflowIncidents.md`, that no
  new Plan was claimed and the worktree was not touched, and that the user
  decides how to resolve it; the held claim remained held.
- Why the path was uncommitted: the run's checkpoint had already run (the run
  first stopped on an unconfirmed root cause, then continued), and
  `.agents/skills/next-plan/references/run-checkpoint.md` `## Follow-up routing`
  has main append a row to that log, which stays uncommitted until landing.
  Other sessions landed rows in the same log meanwhile, so the primary advance
  changed the same file. Any `/next-plan` run whose checkpoint row is written
  before a later claim refresh, while another session lands a row, meets the
  same stop.
- Workaround: main stopped and asked the user. On the user's direction the row
  was removed, the same command then returned `status: pass`, `code: reused`,
  `sync.fastForwarded: true` (`d8e78fe4c` to `127e41631`), and the row was
  re-appended verbatim after the log's new last row with no conflict.
- The user's direction for this Plan, recorded by the authoring agent: this is
  not something a user should be asked; the agent should be able to handle the
  rebase.
- Code: the held-claim run is exempt from the dirty-worktree gate
  (`Invoke-NextPlanClaim.ps1` `$exempt`, the `if($dirty.Count -ne 0)` block),
  but the overlap check after it refuses whenever any dirty path is in
  `git diff --name-only <session head> <primary tip>`, whether or not the two
  changes conflict; the Coretide clone has the parallel check against
  `@{upstream}`. The fast-forward itself is `git merge --ff-only` further down.
  `claim-results.md` `### Reuse, dirty-worktree, fast-forward, and integrity`
  documents this refusal. `Repair-AgentWorktreeForkPoint` in
  `.agents/scripts/AgentWorktreeSession.psm1` already saves local work under a
  uniquely tagged stash, moves the branch, and restores it with its index.

Session provenance (machine-local; not reproducible after cleanup). The Client
through Worktree fields name the session that observed the friction — the
session `/next-plan-review` must reach — while the `Landing ref` line names a
ref whose tree actually contains this Plan:
- Client: claude
- Conversation session ID: 53678d0f-8ebc-434c-96b4-cc26c7e3c5f4
- Worktree/branch UUID: 381b336f-dbaa-4d7e-bf92-dcd8f41b18e1
- Session branch: claude/381b336f-dbaa-4d7e-bf92-dcd8f41b18e1
- Worktree: .claude\worktrees\BrokenEngine\381b336f-dbaa-4d7e-bf92-dcd8f41b18e1
- Landing ref: claude/381b336f-dbaa-4d7e-bf92-dcd8f41b18e1, which survives
  exactly as long as the worktree recorded above.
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
  Claude review requires the conversation session ID above.

## Design
First root-cause the friction from the current tree and this Plan's
`## Context`. Only when the transcript is genuinely needed, in a new session run
`/next-plan-review <review ref>` in bounded friction mode, with the review ref
the provenance block above defines, supplying the recorded client and the
recorded conversation session ID. Then make the smallest fix inside the
`## In scope` boundary below. If root-causing shows the fix lies outside that
boundary, surface it for re-planning instead of expanding scope.

Goal: when the session's uncommitted edit and the primary advance change the
same file without conflicting, the claim run carries the edit across the
fast-forward itself and proceeds; it stops only on a real conflict, leaving the
uncommitted edit intact. The author recommends deciding the mechanism from the
code, preferring reuse of the existing save-move-restore path in
`Repair-AgentWorktreeForkPoint` (or Git's own autostash on the fast-forward)
over a new merge routine, and recommends keeping the stop, with its current
message, for a conflict.

## Critical files
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`
- `.agents/skills/next-plan/references/claim-results.md`
- `.agents/scripts/AgentWorktreeSession.psm1` (only if the fix reuses its
  save-and-restore helpers)

## In scope
- Root-cause investigation as `## Design` states
- The smallest resulting fix, confined to the files named above: the
  retained-path overlap checks and the session and Coretide fast-forwards in
  `Invoke-NextPlanClaim.ps1`, the matching paragraphs of `claim-results.md`
  `### Reuse, dirty-worktree, fast-forward, and integrity` (and `## nextAction`
  only if a result code or route changes)

## Out of scope
- The landed change the session produced
- The scheduler-input gate for uncommitted paths under either Plans root
- `run-checkpoint.md` `## Follow-up routing` and when the incidents-log row is
  written
- Unrelated skills/scripts; any transcript path or transcript text in the repo

## Risk tier and invariants
Expected Tier 2 (scoped tool behavior: one claim script's sync step); escalate
if the fix reaches build/bootstrap coordination. The uncommitted edit is never
lost: on any failure the worktree holds it byte-identically, as the refusal
does today. Never use bare `git stash`; the stash stack is shared between
worktrees. Never embed transcript paths or home paths.

## Acceptance criteria
- With a held claim, the session behind the primary tip, and an uncommitted
  edit to a file the primary advance also changed without conflict (such as
  rows appended to `WorkflowIncidents.md` on both sides), the documented step 6
  invocation returns `status: pass` with `sync.fastForwarded: true` and the
  uncommitted edit is still present on top of the primary tip's version
- With a held claim, the session behind the primary tip (a held claim at the
  tip returns the early `reused` without touching the clone), the session
  Coretide clone behind its upstream, and an uncommitted clone edit to a file
  the upstream advance also changed without conflict, the same invocation
  returns `status: pass` with that path in `retained.paths` (the result reports
  no Coretide fast-forward), and afterwards
  `git -C Projects/Coretide rev-parse HEAD '@{upstream}'` prints one commit
  twice and the clone edit is still present on top of the upstream's version
- When the two changes conflict, in the session or the Coretide clone, the run
  stops without claiming and the worktree or clone holds the uncommitted edit
  unchanged
- The static-checks runner, invoked as `.agents/references/change-workflow.md`
  `#### Step 5 — Run targeted pre-review checks` documents it, reports every
  row the change triggers passing
