<!-- broken-engine-plan/v2 {"createdUtc":"2026-11-29T00:23:36.159Z","dependsOn":[]} -->
# Route the diverged-session claim message through landing the replay

## Context

`.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1` stops with
`claim.session-diverged` when the session is not at the primary tip and
`git merge-base --is-ancestor <session HEAD> <primary tip>` fails (the
ancestry check before the session fast-forward, about line 176), that is,
whenever session HEAD holds any commit the primary tip lacks. Its message
(about line 182) names the recovery for a primary branch rewritten under the
session: run `.agents/scripts/Repair-SessionForkPoint.ps1` "followed by a
rerun of this command". For a refused repair it says only that the repair
"on every other refusal reports fork-point.repair-refused with the cause in its
own message", with no rerun advice of its own.

Gap, found by code reading (nothing was run): that advice does not lead to a
claim. A successful plain-mode repair runs
`git rebase --onto <primary tip> <fork point> <session branch>`
(`Repair-AgentWorktreeForkPoint`, `.agents/scripts/AgentWorktreeSession.psm1`,
the `rebase --onto` call) and records the primary tip as the session baseline
(`Complete-FinishedReplay`, `Repair-SessionForkPoint.ps1`). The session HEAD is
then the primary tip plus the replayed session commits, so it is still not an
ancestor of the primary tip, and a rerun of the claim reports
`claim.session-diverged` again with the replayed commits' new hashes. Only when
the replay dropped every session commit as already on primary does the session
end at the primary tip, where a rerun proceeds. The claim cannot instead carry
the commits forward: WorktreeCli's claim path requires the session HEAD to be
an ancestor of the primary tip (the comment above the ancestry check), and the
`/finalize-changes` route already treats the repaired branch as work to land
(`.agents/skills/finalize-changes/references/worker.md` `## Recovery`, the
rewritten-history bullet).

The "followed by a rerun of this command" text predates the session that
recorded this Plan; that session's own review rounds raised the same gap and
it rewrote only the refusal wording of the same message (quoted above as
rewritten), which lands before this Plan can be claimed. Cite and edit the
message as it stands at the claiming session's tree.

## Design

Recommended (the author's choice; rationale: the claim's behavior is correct,
since a session holding unlanded commits must land them before a claim, so
only the advice is wrong, and a message-only fix is the smallest change that
makes it true):

In the `claim.session-diverged` message for the session branch, make the one
rerun the recovery tail names follow landing: after a passing repair, any
replayed commits still ahead of the primary tip are the session's ordinary
unlanded commits, landed before this command is rerun. Recommended wording:
replace "followed by a rerun of this command" with "after which any replayed
commits still ahead of the primary tip are ordinary unlanded commits to land
before rerunning this command". Keep the code, `status`, `nextAction`, the
commit list, the `fork-point.not-recoverable` and `fork-point.repair-refused`
clause, and the closing "Otherwise these are ordinary unlanded commits to
land." unchanged.

Change Workflow tier: Tier 1 — the trigger is documentation-equivalent,
behavior-preserving work: one result message's text, with the result schema,
code, exit, and claim behavior unchanged. No C++, shader, build, `.pack`,
replay, wire, or live-verification exposure.

## Critical files

- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`

## In scope

- The message string of the session-branch `Complete-Claim ...
  'claim.session-diverged'` call after the ancestry check, only its
  "followed by a rerun of this command" clause.

## Out of scope

- The session Coretide clone's `claim.session-diverged` message.
- The ancestry check, the fast-forward, and every other claim behavior.
- `.agents/scripts/Repair-SessionForkPoint.ps1`,
  `Repair-AgentWorktreeForkPoint`, and their result contract in
  `.agents/skills/finalize-changes/references/scripts.md`
  `### Session fork-point repair`.
- `.agents/skills/next-plan/references/claim-results.md`, whose
  `claim.session-diverged` paragraph names the repair route without the rerun
  advice and stays accurate.

## Acceptance criteria

- The diff changes only that message's rerun clause, and no clause of the
  message tells the caller to rerun the claim directly after a passing repair.
- The static-checks runner passes for the changed file.

## Notes

- Line numbers above are approximate, from the tree that recorded this Plan.
