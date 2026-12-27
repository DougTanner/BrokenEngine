<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T17:03:38.510Z","dependsOn":["Documents/Plans/Tools/NameMainForSharedClaims.md"],"tier":3} -->
# Keep the Claim Refs of Finished Plans When Another Branch Is Checked Out

## Context

A computer's remote claim ref (`refs/plan-claims/<hash>`) must stay on the
remote while its Plan is finished on local main and not pushed yet. Otherwise
another computer, whose main still holds the Plan, can claim it and do the work
again. `Tools/WorktreeCli/AGENTS.md` `### Remote claim refs`, **Lifetime**,
states this rule.

A session that lands on main breaks the rule when the primary checkout has
another branch open that tracks `origin/main`. Its next `plan claim-next` or
`plan unclaim` then deletes the ref of every Plan finished here and not pushed.

### Root cause

`ListLeftoverRefs` in `Tools/WorktreeCli/PlanRemoteClaims.cpp` decides what is
"finished here and not pushed" by comparing two trees each time it runs: a Plan
counts when it is present at the upstream tip and absent at
`RemoteClaimRepository::primaryCommit`. Every other ref of this computer without
a local claim file is deleted. Both sides of the comparison come from whatever
branch the primary checkout has open at that moment:

- `ResolvePrimaryUpstream` (`PlanSchedulerClaims.cpp`) reads the upstream of the
  branch `HEAD` names.
- `RunClaimNext` (`PlanScheduler.cpp`) takes `primaryCommit` from
  `ResolveSessionTarget`, which for a main session follows the same `HEAD`
  through `ResolvePrimaryReference`. For a private project it takes the `HEAD`
  commit of that project's primary repository.
- `RunUnclaim` calls `ReleaseRemoteClaim`, which resolves `HEAD` itself.

A branch newly created from `origin/main` holds the finished Plan again on both
sides, so the Plan looks unfinished. Nothing recorded says otherwise: the local
claim file is gone after the landing, and the remote record holds only
`schemaVersion`, `computer`, and `claimedAt`.

`ReleaseRemoteClaim` also reads that `HEAD` to decide whether the released Plan
itself is finished. When the branch is switched before a landing's `unclaim`
runs, the same wrong answer follows. This last route is read from the code, not
run.

### Observed behavior

Two clones of one bare remote stood for two computers, A and B, each with its
own scheduler data. Steps, in order:

1. In A, a main session runs `plan claim-next --plan` for `MainNew`, then
   `plan complete`, and commits. A's local main is fast-forwarded to that commit
   and not pushed. The session runs `plan unclaim`. The ref of `MainNew` is
   still on the remote, as it should be.
2. In A's primary checkout: `git switch -c inspect --track origin/main`.
3. In A, another main session runs one of the two commands in the table.
4. In B, a main session runs `plan claim-next --plan` for `MainNew`.

The released Plan in the `unclaim` rows was claimed before step 1.

| Command in step 3 | Step 2 done | Ref of `MainNew` after step 3 | Step 4 |
|---|---|---|---|
| `unclaim` of `MainOld` | yes | deleted | `claimed` |
| `claim-next --plan` for `MainOld` | yes | deleted | `claimed` |
| `unclaim` of `MainOld` | no | kept | `none` with `remoteHold` |
| `claim-next --plan` for `MainOld` | no | kept | `none` with `remoteHold` |

All four rows were run with the provisioned WorktreeCli from before shared
branch targets were added, so the defect is older than those. The `claim-next`
rows gave the same results with the program that added them. Sessions
whose target is a `shared/<name>` branch do not have it: they delete only the
ref of the claim they release (`FetchDeletableRefs`).

### Why another comparison alone is not enough

For four histories, the table shows where the Plan is present and what comparing
the upstream tip with local main itself, rather than with `HEAD`, would do.
"Base" is the merge base of `origin/main` and the primary checkout's `HEAD`.

| History | Base | `origin/main` | `HEAD` | Local main | Ref must | Two-tip result |
|---|---|---|---|---|---|---|
| Finished here, `inspect` open | yes | yes | yes | no | stay | stays |
| Claim abandoned, Plan not finished | yes | yes | yes | yes | go | goes |
| Shared Plan shipped to main, local main behind | no | yes | no | no | go | stays |
| Plan added and finished here, only its addition published by hand | no | yes | no | no | stay | stays |

- The first two rows are the same in the three places today's rule can see. Only
  local main tells them apart.
- The last two rows are the same in all four places, but need opposite results.
  No comparison of these trees can separate them.
- Starting the comparison at the merge base (`A...B`) gives the wrong result for
  the last row, and a program that did so deleted that ref: B's claim then
  returned `claimed`. Today's two-tip comparison keeps it from a main session.
- The records of an abandoned and a finished claim were read from the remote.
  Both held the same three fields, so the ref does not tell them apart either.

## Unresolved decisions

**How does the scheduler know that a Plan is finished here and not pushed?**
Recording it changes a stored format, so the user chooses.

1. **Record it on this computer (recommended).** The scheduler keeps a finished
   state in the local claim record, or in a record beside it, and cleanup keeps
   the ref while that state is there.
   - For: it separates the last two histories above. Only this computer deletes
     its own refs, so no other computer needs the state. The `unclaim` of a
     landed Plan still needs no network.
   - Against: `kiClaimLifetimeTicks`, `HealClaims`, `FindSessionClaim`, and
     every reader of a claim file treat a record as a live claim today, so a
     finished state in the same file needs handling in each. A change to the
     claim format bumps its `schemaVersion`; healing then deletes the claims of
     sessions running at that moment.
2. **Record it in the remote record.** The record gains a finished field.
   - For: another computer could be told "finished there, not pushed" instead of
     today's "claimed, or finished and not pushed".
   - Against: the `unclaim` of a landed Plan needs a push while the landing lock
     is held, and that push can fail. The record's `schemaVersion` changes, and
     a record the program cannot read counts as held by another computer until
     its ref is deleted by hand, so every ref on the remote at that moment must
     be cleared.
3. **No new record: compare the session's recorded target branch instead of
   `HEAD`.** `brokenengine.session.targetBranch` names the branch the session
   lands on.
   - For: no format change, and the smallest diff. It gives the right result for
     the four runs above.
   - Against: a session created while `inspect` is open records `inspect` as its
     target, so its cleanup still deletes the ref. The ref of a shipped shared
     Plan stays until local main is updated.
4. **Leave the behavior and document the limit.** No code change; the user keeps
   main open in the primary checkout until it is pushed.

With option 1 or 2, two more points belong to the same answer, because each
decides whether a ref can be lost or left behind:

- When the state is set. `plan complete` runs before the landing, which may
  never happen; the landing's `unclaim` runs after it, but can be missed, and
  `HealClaims` then deletes the claim file. Recommendation: set it where a claim
  is released or healed and its Plan is gone from the branch recorded for the
  claim's worktree.
- When it is cleared: once the finish is on the remote's main, once it is undone
  on local main, or once this computer claims the Plan again. "The Plan is
  absent from `origin/main`" does not prove the first, because a Plan added here
  and never pushed is absent too. A commit id does not survive a history
  rewrite. Recommendation: when neither can be shown, keep the ref; the existing
  takeover then frees it.

## Design

1. Get the user's answer to `## Unresolved decisions` before any edit. For
   option 1 or 2, show the exact fields and the set and clear rules with it.
2. Repeat the first two rows of the behavior table to confirm the defect is
   still there.
3. Make the smallest change that follows the answer, in the places
   `## In scope` lists. Use one rule for both commands: `RunClaimNext` and
   `RunUnclaim` already meet in `FetchDeletableRefs` and `ListLeftoverRefs`.
4. Follow the no-backward-compatibility rule of the root `AGENTS.md`: a changed
   format bumps its version and older records are rejected.
5. Update the **Lifetime** and, for a changed record, the **Record** paragraph
   of `Tools/WorktreeCli/AGENTS.md`.

The change is Tier 3 (`.agents/references/risk-tiers.md`): the recommended
option changes the data layout of a stored coordination record. Re-derive the
tier when the user chooses option 3 or 4.

## Critical files

- `Tools/WorktreeCli/PlanRemoteClaims.cpp`
- `Tools/WorktreeCli/PlanRemoteClaims.h`
- `Tools/WorktreeCli/PlanScheduler.cpp`
- `Tools/WorktreeCli/PlanSchedulerClaims.cpp`
- `Tools/WorktreeCli/PlanSchedulerClaims.h`
- `Tools/WorktreeCli/AGENTS.md`

## In scope

No edit before the user answers. After the answer, only what the chosen option
needs from:

- The finished-Plan decision in `ListLeftoverRefs`, `FetchDeletableRefs`, and
  `ReleaseRemoteClaim`, and the inputs they take from `ResolveUpstream`,
  `PrepareRemoteClaims`, `RunClaimNext`, and `RunUnclaim`.
- Option 1: writing, reading, checking, and clearing the finished state in
  `RunClaimNext`, `RunUnclaim`, `ValidateClaim`, `HealClaims`, and the other
  readers of claim files in `PlanScheduler.cpp` and `PlanSchedulerClaims.cpp`.
- Option 2: `RemoteClaimRecord`, `ParseRecord`, `WriteRecord`, `DescribeHold`,
  and the push that sets the state where `RunUnclaim` releases a claim and where
  `HealClaims`, called by `RunClaimNext` and `RunValidate`, heals one.
- `Tools/WorktreeCli/AGENTS.md` `### Remote claim refs` and, when the local
  record changes, `## Coordination State`.

## Out of scope

- What a session with a `shared/<name>` target deletes.
- How Plans are selected, ordered, or blocked, and the takeover rules.
- Deleting another computer's ref, or any ref by age.
- Pushing main, or refusing to work when the primary checkout has another branch
  open.
- `self-test` cases, except a kept case that holds a record whose format
  changes.

## Acceptance criteria

Run the cases with two clones of one bare remote and a separate `LOCALAPPDATA`
for each computer, as `### Observed behavior` describes. For options 1 to 3:

- With `inspect` open, the ref of a Plan finished and not pushed stays after a
  main session's `plan unclaim` of another Plan, and after its
  `plan claim-next`. The other computer's `plan claim-next --plan` for the
  finished Plan returns `none` with `remoteHold`.
- The same two commands without the branch switch give the same results.
- The ref of an abandoned claim, whose Plan is not finished, is deleted by the
  next `plan claim-next` of a main session.
- After main is pushed with the finish, the next `plan claim-next` of a main
  session deletes the ref.
- A Plan added and finished here, whose addition alone was published by hand,
  keeps its ref through a main session's `plan claim-next` and `plan unclaim`.
- A session with a shared target still deletes only the ref of the claim it
  releases.

For option 1 or 2, the first criterion also holds for a main session created
while `inspect` is open.

For option 4, `Tools/WorktreeCli/AGENTS.md` states the limit and no code
changes.

## Notes

- Origin: the adversarial review of the change that let sessions land on shared
  branches found this deletion. That change fixed it for shared sessions and
  left main sessions as they were, so this Plan holds the rest.
- Exposure: only Plan coordination. No game code, determinism, network protocol,
  or save data is touched. Because every session uses the one provisioned
  WorktreeCli, a changed claim format reaches all running sessions at once.
