<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T18:09:28.424Z","dependsOn":["Documents/Plans/ChangeWorkflow/RouteSharedBranchReviews.md"],"tier":3} -->
# Land Sessions on Shared Branches

## Context

A session on a pushed `shared/<name>` branch can start, claim, and be reviewed,
but no script can publish its work or merge main into the branch. The scripts
that land on main refuse such a session, because they need its target open in
the primary checkout, and they stay unchanged. This Plan adds one new script,
`Invoke-SharedBranchLanding.ps1`, that does both.

It is the fourth of five Plans; the approved design is
`Documents/Plans/ChangeWorkflow/DocumentSharedBranches/Design.txt`. Read
`## Decisions`, `## Target branch`, `## Landing`, `## Bringing main in`,
`## Shared outputs`, `## Invariants`, `## Risks and accepted limits`, and
`## External claims` there.

`Complete-LandedState` in
`.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1` is the
model for the last step, with one difference. It reads only the result `code` of
`plan unclaim` and never `remoteFailure`. For a main landing that hides little,
because the marker stays until main is pushed. A shared landing expects its
marker to be gone, so the new script reports `remoteFailure` as a residual.

## Design

Write the script to `Design.txt` `## Landing`, `### After a refused push`, and
`## Bringing main in`. It has three modes: landing (with the message file and
optional `-ReleasePlanClaim`), `-MergeMain`, and `-PushMerge` with
`-ReviewedMerge`. Move the three roots (`ThirdParty/`, `Common/DebugDefines.h`,
`Common/ErrorUtils.h`), the case rule, and the Markdown exclusion that
`Get-ContextRecommendedTargets` in
`.agents/skills/compile/scripts/Resolve-CompileContext.ps1` holds now into
`Test-AgentThirdPartyInputPath` in `.agents/scripts/AgentScriptCommon.psm1`;
that function and the new script call it. Reuse the session module's fetch and
shared-target test, `Test-AgentThirdPartyInputPath`,
`Get-SessionChangeInventory.ps1 -Landing`, `Invoke-PlanSchedulerStateCheck.ps1`,
and `Get-FinalizePlanDependencyState`; write no second version of any of them.
Each result code's `message` names the next action, so the documents need not
list the codes.

The change is Tier 3 (`.agents/references/risk-tiers.md`): it publishes to the
remote, releases Plan claims other sessions wait for, and spans independently
owned subsystems.

## Critical files

- `.agents/skills/finalize-changes/scripts/Invoke-SharedBranchLanding.ps1` (new)
- `.agents/scripts/AgentWorktreeSession.psm1`
- `.agents/scripts/SessionChangeInventory.psm1`
- `.agents/scripts/AgentScriptCommon.psm1`
- `.agents/skills/compile/scripts/Resolve-CompileContext.ps1`
- `.agents/scripts/FinalizeWorkflowCommon.psm1` (read only)

## In scope

- The new script, all three modes.
- In `AgentWorktreeSession.psm1` and `SessionChangeInventory.psm1`, an exported
  function or parameter the script needs and cannot reach otherwise, without a
  change for a main target.
- `Test-AgentThirdPartyInputPath` and its caller in
  `Get-ContextRecommendedTargets`, without a change to what the compile context
  decides.

## Out of scope

- Every existing file under `.agents/skills/finalize-changes/scripts/`, and
  `.agents/scripts/FinalizeWorkflowCommon.psm1`.
- Instructions and documents; the last of the five Plans adds them.
- `Tools/WorktreeCli/` and every record format.
- Pushing main, and deleting any branch.
- New unit tests.

## Acceptance criteria

The fixture is `Design.txt` `## Check fixture`. No check touches the real
remote.

### Landing and race

Three shared sessions are prepared from one tip; the first holds the claim of a
finished Plan. Run the script for the first before its acceptance round closes,
then close every round. `primaryA` has an uncommitted file. For the third
landing, a `pre-push` hook in `primaryA` once pushes a prepared commit from
`primaryB`. Land them in turn; on `target.moved`, run the sync, the step script,
what it prints, and land again.

- Before the acceptance round closes, the script refuses the first change and
  the remote does not move.
- After it closes, the first is `landed`, and its claim and marker are gone.
- The second gets `target.moved` before any push. The third's push itself is
  refused, then it gets `target.moved`.
- Both land after sync and recheck. All three are single-parent commits in
  order.
- Main, the primary checkout, and the three metrics-history files are unchanged,
  and the landing lock is never taken.
- The landed commit holds the message file's `Evaluate:` lines. A commit made by
  hand before the message file was edited is replaced by one with the edited
  message. A Plans-only change lands without a review round.

### Failed and interrupted landings

One prepared shared session with a finished claim per case, each ending with the
script run until it reports `landed`:

- a server hook refuses pushes to `shared/`: `target.push-refused` with the
  hook's message, then, without the hook, `landed`;
- `remote.git` is renamed away, then restored: `target.fetch-failed` with
  nothing committed or pushed, then `landed`;
- lost reply: `remote.origin.receivepack` in `primaryA` names a wrapper that
  runs the real `git-receive-pack`, points `remote.origin.url` at a missing
  path, and exits 1; both settings are then restored. The push exits nonzero
  (otherwise the case was not reached), `target.push-unconfirmed`, then `landed`
  with the same commit ID. Without the changed URL: `landed` in one run;
- the commit is made by hand as the script makes it: the same commit ID lands;
- that commit is also pushed by hand: `landed` with no second commit;
- after a push by hand, a peer shared session runs `plan validate`, which heals
  the local claim: `landed`, and the marker is still there; then a main
  session's `claim-next` in `primaryA` deletes it;
- a server hook refuses deletes under `refs/plan-claims/`: `landed` in one run
  with the hook's message as a residual, the baseline recorded, no local claim,
  and the marker still there; then, without the hook, a second `unclaim` from
  that shared session returns `already-absent` and leaves the marker, and after
  it a main session's `claim-next` in `primaryA` deletes the marker.

In the first five cases the claim stays held until `landed`.

### Refusals

Each stops with its own code and the remote does not move: a dirty private
clone; a changed submodule pin; a changed `Common/ErrorUtils.h`; an unreviewed
edit; an unpushed merge commit; the script run in a main session. A Plan that
still names a deleted one stops with `plans.outdated-dependency` and the
corrected line in the worktree; the second run lands one commit that holds it.

### Main in

- Advance and push main, `-MergeMain`, `-PushMerge`, and repeat after a second
  main change to the same lines: two-parent commits, and no old conflict
  returns.
- A conflicting edit: the paths are listed, and publishing works once the
  resolution is reviewed and its commit ID passed.
- A landing between the two calls: `target.moved`, then published with the
  resolution kept.
- `-PushMerge` with an ordinary commit on top is refused.
- A clean merge amended with an unrelated edit, and a conflict merge amended
  after its review, are both refused; the second is published once the new
  commit ID is reviewed and passed.
- With local main ahead of pushed main, no unpushed main commit is published.
- With a branch open in `primaryA` that tracks a remote branch older than main,
  `-MergeMain` still merges pushed main.
- Main moves `Tools/MainOld.md` to `Tools/MainRenamed.md` with the same
  `createdUtc`: `-MergeMain` lists the name, `-PushMerge` refuses, and after the
  correction and review it publishes with SharedTwo `blocked` by the new name. A
  main Plan that arrives is `excluded`. Once MainRenamed is finished on main and
  brought in, SharedTwo is `eligible` with no edit.

### Main landing untouched

- The difference shows only the new file under
  `.agents/skills/finalize-changes/scripts/` and no change to
  `FinalizeWorkflowCommon.psm1`.
- By code read, `Test-AgentThirdPartyInputPath` has the same three roots, case
  rule, and Markdown exclusion as the code it replaces.
- `Invoke-StaticChecks.ps1` reports no failure.

## Notes

- Origin: the approved second part of shared branches, the landing script.
- Invariants this Plan can break: INV-1 to INV-3, INV-6, INV-7, and INV-9 in
  `Design.txt`.
- Exposure: no game code, determinism, network protocol, or save data.

## Coordination

`Documents/Plans/ChangeWorkflow/DocumentSharedBranches/` belongs to the last of
the five Plans, `DocumentSharedBranches.md`, and stays until that one is done.
