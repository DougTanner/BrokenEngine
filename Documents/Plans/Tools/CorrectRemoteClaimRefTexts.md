<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T19:16:43.938Z","dependsOn":[],"tier":1} -->
# Correct the Remote Claim Ref Comments and Lifetime Text

## Context

WorktreeCli decides which remote claim refs (`refs/plan-claims/<hash>`) of this
computer it may delete. The code is right, but five comments and one sentence of
its documentation describe it wrongly, incompletely, or twice.

The last review round of the change that made a finished Plan keep its ref until
the commit that finished it is pushed found these. The findings were accepted as
Medium and put off to this Plan, because each changes only words and none
changes behavior. Each was confirmed by reading the text beside the code; line
numbers are from that review and can move.

1. `Tools/WorktreeCli/PlanRemoteClaims.cpp:219`, the comment above
   `ReadFinishedPlans`, uses "a finish" as a noun. The established wording is a
   Plan that is finished in a commit (`Documents/C++StyleGuide.txt` rule 64
   requires the established term).
2. `PlanRemoteClaims.cpp:238`, in `ReadFinishedPlans` above `remoteMain`, uses
   the same noun.
3. `PlanRemoteClaims.cpp:414`, in `PrepareRemoteClaims` above the `DeleteRefs`
   call, says a refused delete is harmless "because a claim replaces this
   computer's ref that stayed". That is false for most leftover refs:
   `ClaimRemotePlan` replaces only the ref of the Plan it claims. A leftover ref
   of another Plan stays until a later command lists it again through
   `ListLeftoverRefs`, which `FetchDeletableRefs` calls only for a primary
   target.
4. `PlanRemoteClaims.cpp:561`, in `ReleaseRemoteClaim`, uses "the finish" as a
   noun.
5. `Tools/WorktreeCli/PlanRemoteClaims.h:41-42`, the comment on
   `RemoteClaimRepository::finishedPlans`, leaves out two conditions that
   `ReadFinishedPlans` applies: the branch must have an upstream, and the Plan
   must still be absent at the tip of that branch.
6. `Tools/WorktreeCli/AGENTS.md:197-198`, `### Remote claim refs`, the
   **Lifetime** item, says a failed delete "never stops the release". The
   **Failure** item of the same list already states this: `unclaim` still
   returns `released` and adds the failure text as `remoteFailure`.

## Design

Change only the named words. The texts below are the author's recommendation;
check each against the code as it stands when this Plan runs, and wrap it as the
surrounding comment is wrapped.

1. "Session branches have no upstream, so a Plan finished in a commit that never
   landed does not count." Keep the sentence before it.
2. "Another branch that tracks an older upstream can hold a Plan finished in a
   commit the remote's main already has."
3. "A refused delete does not fail the run: a later claim-next or unclaim with a
   primary target tries the leftover ref again, and a claim of its own Plan
   replaces it."
4. "The ref of a finished Plan must outlive the landing until the commit that
   finished it is pushed." Keep the sentence after it.
5. "Finished, rejected, or moved on this computer: absent at the tip of a local
   branch with an upstream, and deleted there in a commit that neither that
   upstream nor the main of its remote holds, whichever branch the primary
   checkout has open."
6. Remove ", and a failure there never stops the release" from **Lifetime**.
   Leave **Failure** as it is and add no reference to it, because both items are
   in the same short list.

The change is Tier 1 (`.agents/references/risk-tiers.md`): documentation and
comments only, with no change to a signature, an invariant, or what an agent
does.

## Critical files

- `Tools/WorktreeCli/PlanRemoteClaims.cpp`
- `Tools/WorktreeCli/PlanRemoteClaims.h`
- `Tools/WorktreeCli/AGENTS.md`

## In scope

- The four comments in `ReadFinishedPlans` (the one above the function and the
  one above `remoteMain`), `PrepareRemoteClaims`, and `ReleaseRemoteClaim` that
  `## Context` names.
- The comment on `RemoteClaimRepository::finishedPlans`.
- The clause in the **Lifetime** item of `### Remote claim refs` that
  `## Context` names.

## Out of scope

- Any code token, signature, message text, or behavior of WorktreeCli.
- Other comments in these files and other items of `### Remote claim refs`.
- Rows of `Documents/Investigations/Engine/RefactorCandidates.md`.

## Acceptance criteria

- The diff of the two C++ files changes only `//` comment lines.
- Each changed comment is true of the code it describes, including
  `ClaimRemotePlan`, `ListLeftoverRefs`, `FetchDeletableRefs`, and
  `ReadFinishedPlans`.
- `### Remote claim refs` states once, in **Failure**, that a failed remote
  cleanup leaves the claim released.

## Notes

- Exposure: none at run time. No game code, determinism, network protocol, save
  data, or stored claim format is touched.
