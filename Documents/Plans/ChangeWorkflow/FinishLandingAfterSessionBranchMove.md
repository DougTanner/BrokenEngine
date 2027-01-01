<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-01T22:13:48.580Z","dependsOn":[],"tier":2} -->
# Finish a crashed landing whose session branch already moved

## Context

`.agents/skills/finalize-changes/references/scripts.md`
`### Landing and recovery` says that re-invoking a crashed landing that left
primary advanced, with the original approved arguments, is idempotent. One crash
window breaks that promise. Line numbers below are those at commit
`5a21e82b74e7352fef7dc06330d52994ea4003dc` in
`.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`.

- `Advance-PrimaryExactCandidate` moves the primary ref (`:498`), updates the
  primary checkout (`:505`), moves the session branch from
  `$script:LandingCommit` to the landed commit with `update-ref` (`:511`), and
  only then runs `reset --hard` in the session worktree (`:513`).
- When the process dies between `:511` and `:513`, the session branch names the
  landed commit while the session index and files still hold the tree of
  `$script:LandingCommit`. The two trees differ in the three generated history
  files, because `New-HistoryOverlayTree` (`:406`) refuses an overlay that does
  not change all three.
- The rerun finds the landed commit and enters `Complete-RecoveredLanding`
  (`:612`). `Test-RecoveredSessionHead` (`:572`) accepts the session branch,
  since it equals the landed commit. `Assert-RecoveryCheckoutMatches` (`:628`)
  then compares the session checkout with that same commit, finds the three
  files different, and stops with `history.recovery-checkout-changed` (`:556`).
  Every further rerun stops the same way.
- `Complete-RecoveredLanding` has the same window itself: it moves the session
  branch at `:641` and updates the checkout at `:643`.

Root cause: recovery takes the session branch as the statement of what the
session checkout holds. That is wrong exactly when the branch has moved and the
checkout has not. The primary checkout has no such gap: recovery compares it with
the landed commit's parent (`:625`), the state before the move.

Evidence: read from the code, plus one scratch repository that moved a branch
from a work commit to a landed commit with `update-ref` and ran the same Git
commands as the script. `git diff --quiet`, with and without `--cached`, exited 1
against the landed commit and 0 against the work commit's tree; `git read-tree
-m -u <work tree> <landed commit>` exited 0 and left `git status` clean. No real
landing was seen to crash there.

Harm: the work is on primary and the primary checkout is right, but the landing
cannot finish on its own. The session worktree stays on old files, and the Plan
claim deletion and the other end steps do not run until someone repairs the
worktree by hand.

## Design

The author recommends that recovery recognize this one known state, in
`Complete-RecoveredLanding`:

1. When the session branch equals the landed commit and the session checkout
   does not match it, build the tree the checkout must still hold: the landed
   commit's tree with the three reserved history paths taken from its parent.
   That is the tree of `$script:LandingCommit`, with or without an internal
   rebase, because a landing candidate never changes those paths
   (`Assert-NoHistorySourceChanges`, `:378`) and the landed commit adds only
   them. Building it avoids having to find the rebased commit, whose ID the
   crashed process did not record.
2. Prove the session checkout against that tree with
   `Assert-RecoveryCheckoutMatches`, so a checkout in any other state still stops
   with `history.recovery-checkout-changed` and is not touched.
3. Pass that tree as the old revision to
   `Invoke-RecoveredSessionCheckoutTransition`, which updates only the index and
   files. The existing checks after it stay as they are. Both helpers hand the
   value to Git commands that accept a tree, so neither needs a change.

Build the tree through a temporary index, as `New-HistoryOverlayTree` does.
`$script:HistoryTempRoot` is set only by `Invoke-HistoryGenerate` (`:211`), which
recovery never runs, so the temporary index needs its own location and its own
cleanup.

Why not swap the two steps in `Advance-PrimaryExactCandidate`: with the checkout
updated first, a crash between the steps leaves the branch on the old commit and
the checkout on the new one, which the same check refuses.

## Critical files

- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`

## In scope

- `Complete-RecoveredLanding`: how it decides which state the session checkout
  must be in, and the old revision it passes to the session checkout transition.
- At most one new helper beside it that builds the tree of `## Design` item 1.

## Out of scope

- The order of steps in `Advance-PrimaryExactCandidate` and its rollback.
- Finding the landed commit (`Find-LandedCommit`), which session branch states
  are accepted (`Test-RecoveredSessionHead`), and primary checkout recovery.
- A crash in the middle of a checkout update, which leaves a mix of old and new
  files or a stale `index.lock`. Recovery keeps refusing that.
- Repairing or overwriting a session checkout that holds any other change.
- `.agents/skills/finalize-changes/scripts/Invoke-FinalizePrivateProject.ps1`.
- Result fields, schema versions, lock handling, and new unit tests.
- Instruction text: `scripts.md` `### Landing and recovery` already describes
  the behavior this Plan makes true.

## Acceptance criteria

Check in scratch repositories under `Temp/`, never with a real landing:

- With primary on the landed commit, the session branch on the landed commit,
  and the session checkout still on the candidate's tree, the rerun with the
  original approved arguments passes. The session worktree is then clean on the
  landed commit, and primary has not moved again.
- The same holds when the landing had rebased the approved commit before it
  advanced primary.
- The same state plus one edited tracked file, one staged edit, or one untracked
  file in the session worktree stops with `history.recovery-checkout-changed`
  and leaves refs, index, and files as they were.
- A rerun after a crash before the session branch moved, and one after the
  session checkout was updated, still pass.

## Notes

- Tier 2: the change is the behavior of one script, in a recovery step that runs
  under the landing lock it already holds and writes only the session's own
  index and files. It changes no lock, no primary ref or checkout, no record
  format, and no trust rule.
- Invariant: recovery never overwrites a checkout it has not proven to be in a
  known state.
- No game code, determinism, save, network, shader, or build exposure, and no
  live game run is needed.
