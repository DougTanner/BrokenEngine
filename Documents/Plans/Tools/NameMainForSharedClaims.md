<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T18:09:18.223Z","dependsOn":[],"tier":3} -->
# Name Main Without the Open Branch in Shared Claims

## Context

A session whose recorded target is a pushed `shared/<name>` branch must never
claim a Plan that came from main. WorktreeCli breaks this when the primary
checkout has a branch open whose upstream is older than pushed main. The session
then claims a main Plan as its own. When that Plan was finished on this computer
and main is not pushed yet, the claim also replaces the marker that holds the
Plan for other computers, `plan unclaim` deletes it, and another computer can do
the finished work again.

This is the first of five Plans that finish shared branches. The approved
design, the invariants, the user's decisions, and the settled review findings
are in `Documents/Plans/ChangeWorkflow/DocumentSharedBranches/Design.txt`. The
scheduler's shared targets are already on main; nothing sets such a target yet
except the case in `## Notes`. No shared session may start before this
correction is landed and its WorktreeCli is promoted.

### Root cause

A shared session excludes every Plan present at the merge base of the shared tip
and pushed main. Pushed main is read from the branch the primary checkout has
open:

- `ResolvePrimaryUpstream` (`Tools/WorktreeCli/PlanSchedulerClaims.cpp`) asks
  Git for the upstream of the branch `HEAD` names.
- `ResolveSessionTarget`, in the same file, takes the remote's name and
  `pushedMainCommit` from it. `ListInheritedPlans` and `IsPrimaryTipUnchanged`
  use that commit.
- `ResolveUpstream` (`Tools/WorktreeCli/PlanRemoteClaims.cpp`) takes from it the
  branch that `FetchClaimRefs` fetches. So real main is not fetched either, and
  a check for moved tips compares the wrong branch with itself.

An upstream cut before a main Plan was added gives a merge base without that
Plan. Nothing then marks it as main's.

### Observed behavior

Run with the first program that had shared targets, one new fixture per row, by
`SharedClaimCases.ps1` in the support folder above. `maintenance` is a remote
branch cut from main before `MainLate` was added; `shared/late` is cut from the
main that holds `MainLate`.

| Case | Primary checkout | Result in a shared session |
| --- | --- | --- |
| `control` | `main` | `MainLate` is `excluded`, its claim returns `none`; the marker of the finished Plan stays and the second computer gets `none` with `remoteHold` |
| `sametrack` | `inspect`, tracking `origin/main` | same as `control` |
| `maintenance` | `inspect`, tracking `origin/maintenance` | `MainLate` is `eligible` and `claimed`; its marker is replaced, then deleted by `unclaim`; the second computer gets `claimed` |
| `bare` | as `maintenance` | a claim that names no Plan takes `MainLate`, with no finished Plan or second computer involved |
| `flip` | one branch and commit, only its upstream setting changes | `origin/maintenance`: `claimed`; `origin/main`: `none`; no upstream: refused with `primary-revision-failed` |
| `stale` | as `maintenance`, and this computer has not fetched the newest main | the newest main Plan is `claimed`, not `landing-in-progress` |

A primary checkout with no branch open is refused with `git-identity-mismatch`.
With `inspect` tracking `origin/maintenance`, a session whose target is main is
refused with `git-identity-mismatch`, before and after shared targets existed.
`flip` shows that the upstream setting decides, not the open commit.

## Unresolved decisions

**How does WorktreeCli find pushed main for a shared target?** The approved
design took it from the branch open in the primary checkout. That definition
causes this defect and must change. The PowerShell scripts of the next Plan
follow the same answer.

What was read in local clones; every value is in the Git common directory, so a
session worktree sees the same one as its primary checkout. None changed when
the primary checkout switched branches:

| Data | Normal clone | Limits seen |
| --- | --- | --- |
| `branch.main.remote` and `branch.main.merge`, the upstream of local `main` | present | absent after `git clone -b <other branch>` and after `git init` with `git remote add`; the reader must know the name `main` |
| `refs/remotes/origin/HEAD` | present, names `origin/main` | absent after `git init`, `git remote add`, and a fetch that names its refspec; the remote may have another name; it keeps its old value when the remote's default branch changes |
| `refs/remotes/origin/main` | present | both the remote's name and `main` must be known |
| `brokenengine.session.targetBranch` | set per session worktree | a shared session records its shared branch, so it never names main there |

1. **The upstream of local `main`, by name (recommended).** For a shared target,
   ask Git for the upstream of `refs/heads/main` instead of the branch `HEAD`
   names. Refuse the operation when it has none.
   - For: the smallest change, one fixed ref in place of `HEAD` in an existing
     query. It gives the remote, the remote branch, and the tracking ref in one
     answer, and the user can see and set it with ordinary Git commands.
   - Against: it writes the name `main` into the tool.
   - Known limit: it trusts the configured upstream, so a local `main`
     deliberately set to track another remote branch is read as that branch.
     Whoever approves this rule decides whether to accept that or to require the
     upstream to be the remote's `main`.
2. **The remote's default branch, `refs/remotes/<remote>/HEAD`.**
   - For: no branch name in the tool.
   - Against: the remote's name must come from somewhere, and not from the open
     branch. A changed default branch on the remote goes unnoticed.
3. **A new repository setting that names main.**
   - For: explicit.
   - Against: something must write it. Written from the open branch at session
     start, it has the same cause as this defect.

With any answer, when main cannot be named, `plan list`, `plan validate`, and
`plan claim-next` of a shared session are refused instead of guessing.

## Design

1. Get the user's answer before any edit.
2. Run the cases `maintenance`, `bare`, `flip`, and `stale` with the provisioned
   WorktreeCli and keep the output as the run before the change.
3. Resolve pushed main and its remote for a shared target by the answer, in one
   function, and use it at both places that need it: `ResolveSessionTarget` and
   the `ResolveUpstream` call of a shared claim or a shared release. A main
   target keeps `ResolvePrimaryUpstream` with the open branch.
4. Make the refusal of a shared operation that cannot name main say so and say
   what sets it right. `primary-revision-failed` carries no message today, and
   the text in `ResolveUpstream` speaks of the branch that is open.
5. In `Tools/WorktreeCli/AGENTS.md`, remove the note that the exclusion of main
   Plans "fails while the primary checkout has a branch open whose upstream is
   older than pushed main" (`## Executable and Commands`, the `plan` item), and
   correct the Fetch only and Failure items of `### Remote claim refs` where
   they say which branch's upstream a shared claim uses. In
   `Documents/Plans/AGENTS.md` `## Git-backed scheduler`, change the words "the
   primary branch's remote-tracking ref" only when the answer makes them wrong.
6. Write the rule into the open line of `Design.txt` `## Target branch`, because
   the next Plan follows it.

This is a recommendation for the shape of the fix; the user's answer binds, the
rest may change when the code calls for it.

The change is Tier 3 (`.agents/references/risk-tiers.md`): it changes the
coordination that decides which session may take which Plan, and a wrong answer
frees or blocks other sessions' Plans on every computer.

## Critical files

- `Tools/WorktreeCli/PlanSchedulerClaims.cpp`
- `Tools/WorktreeCli/PlanSchedulerClaims.h`
- `Tools/WorktreeCli/PlanRemoteClaims.cpp`
- `Tools/WorktreeCli/PlanScheduler.cpp`
- `Tools/WorktreeCli/AGENTS.md`
- `Documents/Plans/AGENTS.md`
- `Documents/Plans/ChangeWorkflow/DocumentSharedBranches/Design.txt`

## In scope

No edit before the user answers. After the answer:

- `ResolvePrimaryUpstream` or one new function beside it, and the shared branch
  of `ResolveSessionTarget`.
- `ResolveUpstream`, `FetchDeletableRefs`, and `ReleaseRemoteClaim`: only how a
  shared target gets its remote, remote branch, and tracking ref, and the text
  of that refusal.
- `RunValidate`, `RunList`, and `RunClaimNext` in `PlanScheduler.cpp`: the
  branch that refuses a shared session when main cannot be named, and its
  message. Other callers there only where a changed signature needs it.
- The named sentences in the two `AGENTS.md` files and the open line in
  `Design.txt`.

## Out of scope

- What a session with a main target reads, claims, heals, or deletes. Its own
  dependence on the open branch is
  `Documents/Plans/Tools/KeepFinishedPlanClaimRefs.md`.
- The refusal when the primary checkout has no branch open.
- Which marker a shared session replaces or deletes, and every record format.
- Any script under `.agents/`.
- New `self-test` cases.

## Acceptance criteria

`SharedClaimCases.ps1` takes the program, a new folder under `Temp/`, and a case
name; its header states the call.

- With the changed program, the cases `control`, `sametrack`, `maintenance`,
  `bare`, `flip`, `stale`, `release`, `selection`, `healing`, and `computers`
  print only `MET`. Before the change, `maintenance`, `bare`, `flip`, and
  `stale` print `NOT MET`.
- `flip` never prints `claimed` for `MainLate`.
- In a fixture with valid Plans where main cannot be named under the chosen
  rule, a shared session's `plan validate`, `plan list`, and `plan claim-next`
  are each refused with a message that says so and what sets it right.
  `claim-next` writes no claim and pushes no ref.
- The case `main` prints the same `JSON` lines with the provisioned and the
  changed program.
- By code read, no function a shared target reaches takes the remote or pushed
  main from the primary checkout's `HEAD`.
- `Tools/WorktreeCli/AGENTS.md` no longer states the limit, and `Design.txt`
  states the rule.
- WorktreeCli builds as `Release|x64` through `/compile`, its `self-test`
  passes, and the promotion after the landing passes.

## Notes

- Origin: finding ADV005 of the adversarial review of the scheduler's shared
  targets, deferred on the user's word so that part could land first.
- The session launcher records the branch the primary checkout has open and
  tests no name. Run with a pushed `shared/late` checked out there, it recorded
  `shared/late` as the target. So a shared session can come about today only
  when someone opens a `shared/` branch in the primary checkout. None existed
  locally or on the remote when this was written; create none before this lands.
- Decided by the manager and not yet confirmed by the user when this was
  written: a shared `claim-next` may replace this computer's own leftover marker
  on the Plan it is claiming (`Design.txt` `## Decisions`). That rule turned
  this defect from a wrong claim into a lost marker. This Plan leaves it as it
  is.
- Exposure: only Plan coordination. No game code, determinism, network protocol,
  or save data is touched.

## Coordination

`Documents/Plans/ChangeWorkflow/DocumentSharedBranches/` belongs to the last of
the five Plans, `DocumentSharedBranches.md`, and stays until that one is done.
