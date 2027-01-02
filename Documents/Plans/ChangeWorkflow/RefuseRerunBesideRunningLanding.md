<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-02T00:20:24.565Z","dependsOn":[],"tier":2} -->
# Refuse a landing rerun while the same landing still runs

## Context

A rerun of a landing can report `landed`, and the landing can then disappear
from primary. This happens when the first run was taken for dead but is still
running. Line numbers below are those at commit
`557ab08884b2aaa98daf75b57e8b2f387867de42`, and without a file name they are in
`.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`. Find the
code by function name if they moved.

Sequence:

1. Run A moves the primary ref in `Advance-PrimaryExactCandidate` (`:498`). It
   still has to update the primary checkout and the session worktree.
2. Run B starts with the same arguments, finds A's commit on primary (`:870`),
   and enters `Complete-RecoveredLanding` (`:612`).
   `Acquire-RecoveryLandingLock` (`:254-274`) sees a live landing lock with the
   same session and worktree and takes it over as its own.
3. B finishes the recovery, records the new session baseline, deletes the Plan
   claim when asked to, releases the lock, and reports `landed`.
4. A then fails one of its checks after the advance. Its `catch` block
   (`:516-530`) moves primary back to the old tip (`:521`), resets the session
   worktree to the approved commit, and reports `candidate.postcondition-failed`.

The user was told that the change landed, but primary does not hold it, and the
Plan claim may be gone.

Root cause: the landing lock is a lease that outlives its process, so a live
lease of the same session does not show whether the run that took it is dead or
still working. Recovery treats both the same. Nothing else stops B:
`Register-WorktreeCliSession` allows two operations in one worktree
(`.agents/scripts/WorktreeCliSessionExclusion.psm1:156-158`). The route without
recovery takes over a live lease in the same way (`:899-907`, `:928-932`).

How a session gets there: a host timeout can end the shell call without a result
while the script it started lives on.
`.agents/skills/finalize-changes/references/scripts.md:216-222` describes this
for the lock claim script. The session then reruns the landing, as
`### Landing and recovery` there tells it to after a crash.

Observed in scratch repositories, with a stub history producer and a Git
`reference-transaction` hook that held run A right after its primary ref update
was committed, while run B ran to its end with the same arguments:

- With the script at the commit above, A's session branch move failed because B
  had already made it. B returned `ok`. A then returned exit 2,
  `candidate.postcondition-failed`, and primary was back on the old tip.
- With a copy of the script in which a lost branch move alone no longer fails
  the landing, and a tracked session file edited after B ended and before A went
  on, the result was the same. So tolerating the lost branch move does not close
  this.

No real landing was seen to lose its commit this way.

## Design

The script already records what is needed to tell the two cases apart. Every run
registers itself as `session landing` with its worktree and process (`:857`)
before it looks for a landed commit or touches the lock. Every read of that
record drops the entries of dead processes (`Remove-StaleClaims`,
`.agents/scripts/WorktreeCliSessionExclusion.psm1:72`).

Recommended change:

1. Right after the registration at `:857`, and before primary is read at `:863`,
   read the record with `Get-WorktreeCliExclusionStatus`. That function exists
   (`.agents/scripts/WorktreeCliSessionExclusion.psm1:172`), but the module does
   not export it (`:413`), so add it to the export list. When the record holds
   another entry, with a different owner, the label `session landing`, and the
   same canonical worktree, stop with exit 2, the new code
   `landing.already-running`, disposition `retryable-wait`, and a retry delay.
   The message names the process ID of the other run.
2. Add to `scripts.md` `### Landing and recovery` how to act on that code: keep
   the lease, because the running landing uses it, and rerun with the same
   arguments once that process has ended. The general `retryable-wait` rule there
   tells the worker to release the lease first, which would take it from the
   running landing.

Reasons for this form:

- Registering first and reading second leaves no gap. When two runs start
  together, at least one sees the other. Both may stop, which changes nothing and
  a rerun solves.
- One check at that place covers recovery and the normal route.
- The stop comes before the script claims the lock, so its cleanup releases only
  its own registration and leaves the lease alone.
- A crashed run has no live process, so its entry does not count and recovery
  works as today.

Rejected:

- Calling the exported `Wait-WorktreeCliSharedQuiescence` instead. It waits for
  the operations of every worktree, and with no wait time it fails when the
  record is briefly in use.
- Making the rollback check first whether another run finished the landing. The
  two runs would still change the same checkouts at the same time, and B would
  need a new record for A to read.
- Waiting inside the script. Two runs that both registered would wait for each
  other until the limit, and the limit needs the same stop anyway.

## Critical files

- `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`
- `.agents/skills/finalize-changes/references/scripts.md`
- `.agents/scripts/WorktreeCliSessionExclusion.psm1`

## In scope

- `Invoke-FinalizeLanding.ps1`, main flow: the check between the
  `Register-WorktreeCliSession` call and the first read of the primary ref.
- `Invoke-FinalizeLanding.ps1`: comments that say another run of this landing can
  run at the same time or share the lease, where the check makes them false.
- `scripts.md` `### Landing and recovery`: the handling of the new code.
- `WorktreeCliSessionExclusion.psm1`: `Get-WorktreeCliExclusionStatus` in the
  export list.

## Out of scope

- The rollback in `Advance-PrimaryExactCandidate`, the order of the landing and
  recovery steps, and which states recovery accepts.
- `Acquire-RecoveryLandingLock` and the lock rules: taking over the lease of a
  dead run stays as it is.
- Every function body in `WorktreeCliSessionExclusion.psm1`, its record format,
  and WorktreeCli.
- `Invoke-FinalizePrivateProject.ps1` and `Invoke-FinalizeLockClaim.ps1`.
- A Git child process that outlives a killed landing script.
- New unit tests.

## Acceptance criteria

Check in scratch repositories that never name the real repository, branch, or
lock.

- A run started while another run of the same landing is held after its primary
  ref update returns exit 2, `landing.already-running`, `retryable-wait`. It
  changes no ref, index, or file, and the landing lock is still live under the
  same owner.
- The held run then goes on and lands. A rerun after it also returns `landed`.
- When the held run instead fails after the advance, because of a tracked session
  file edited during the hold, it rolls primary back, and no run of that landing
  has reported `landed`.
- When the held run is killed, a rerun with the original arguments recovers the
  landing and reports `landed`, with the dead run's lease still live.
- A landing from one worktree is not stopped by this check while a landing from
  another worktree runs.

## Notes

- Tier 2: a check added to one script, one export, and an instruction on how to
  act on its result. The lock, the landed commit, and the recorded formats do
  not change.
- No determinism, CRC, wire, save, shader, or C++ build exposure.
