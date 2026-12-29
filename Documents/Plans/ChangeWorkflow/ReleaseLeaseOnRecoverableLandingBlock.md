<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T12:51:21.708Z","dependsOn":[],"tier":2} -->
# Release the lease on a recoverable landing block

## Context

Two passages of `.agents/skills/finalize-changes/references/worker.md` restate
landing lease rules that `.agents/skills/finalize-changes/references/scripts.md`
`### Landing and recovery` owns, and both restatements are wrong or incomplete.
Reviews that read both files found them. Line numbers are those of the tree this
Plan was added to.

- `worker.md:312-313`, in the `## Recovery` bullet for an engine `recovery` or
  `review-round` result, says: when `lock.released` is true, return for fresh
  preparation at step 4; otherwise "retain blocker and lease and stop".
  `scripts.md` says otherwise. `lock.released` false means only that the release
  is unconfirmed, and every caller-owned lease is released through
  `Invoke-FinalizeLockClaim.ps1 -Release` before an open-ended user wait, except
  on `rebase.abort-failed` or a `Landing lock retained` residual. The script
  agrees with `scripts.md`:
  - In `.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1`,
    `Assert-NoHistorySourceChanges` throws `history.source-changed` with
    disposition `recovery` (line 384). Its first call (line 866) runs before
    the landing takes over the caller's lease (lines 906 and 967), so
    `Release-LandingLockIfSafe` (lines 277-296) returns without releasing
    anything. The result has `lock.claimed` and `lock.released` false while the
    lease the worker claimed in step 9 is still live.
  - `Release-LandingLockIfSafe` also leaves `lock.released` false when the lease
    refresh or the release fails.
  - The script keeps the lease on purpose only when
    `$script:LandingRestorationUnproven` is set. Every throw that follows
    setting it uses disposition `terminal`, so a `recovery` or `review-round`
    result never carries a deliberately kept lease.

  A worker that follows `worker.md` therefore stops a landing that could
  recover, and leaves a live lease that blocks other sessions' landings until it
  expires.
- `worker.md:21-24` restates how a landing without `-OwnerToken` finds or claims
  its lease. `scripts.md:309-318` states the same rule in full. The copy leaves
  out the condition that an adopted lease must last at least the landing
  duration, so the two already differ.

History: in commit `b851e1f35` the first rule covered only `rebase.conflicted`
and `rebase.patch-not-identical`, both raised after the landing takes over the
lease, and it kept the lease when restoration or release was unproven. The rule
now covers every `recovery` and `review-round` result, including one raised
before that point. No commit message found gives a reason for keeping the lease
when only the release is unproven, or for repeating the second rule.

## Design

These are the author's recommendations. `scripts.md` stays the owner of both
rules, because the script agrees with it and root `AGENTS.md` `## Directives`
keeps each fact in one place.

1. In the `worker.md` `## Recovery` bullet, replace the `lock.released` sentence.
   When `lock.released` is not true, the worker releases its lease as
   `scripts.md` `### Landing and recovery` directs. Once the lease is released,
   it returns for fresh preparation at step 4. When the release does not pass,
   it stops with that blocker, which `SKILL.md` `### Post-confirmation stops`
   `(a)` already lists as an unproven release.
2. In `worker.md` `## Bundled scripts`, replace the sentence that starts
   "Without `-OwnerToken`" with a short reference to `scripts.md`
   `### Landing and recovery`. Keep the ownership rule in the next paragraph:
   `scripts.md:307-308` cites it as its owner.

The `plans.outdated-dependency` bullet follows "the `lock.released` rule above"
for an engine refusal, so it takes the corrected rule without an edit.

## Critical files

- `.agents/skills/finalize-changes/references/worker.md`

## In scope

- `worker.md` `## Recovery`: the `lock.released` sentence of the bullet for an
  engine `recovery` or `review-round` result (lines 312-313).
- `worker.md` `## Bundled scripts`: the sentence about landing without
  `-OwnerToken` (lines 21-24).

## Out of scope

- `scripts.md`, `SKILL.md`, and every script.
- The ownership rule at `worker.md:26-28`.
- The `## Recovery` bullet for a blocked `Invoke-FinalizePrivateProject.ps1
  -Land`, and every other `worker.md` sentence.
- When a landing script releases or keeps its lease.

## Risk triggers and invariants

Tier 2: the edit changes what an agent does after a recoverable landing block,
in an instruction file covered by root `AGENTS.md` `Instruction changes`
(`.agents/references/risk-tiers.md` `### Risk tiers`). It changes no lock code
and no lease format.

- A lease is still kept on `rebase.abort-failed` or a `Landing lock retained`
  residual.
- A worker releases only a lease it owns, by its owner token.
- Primary never changes before a fresh table and `SKILL.md`
  `### Landing confirmation` complete, and prior landing arguments are never
  reused.

## Acceptance criteria

1. Reading `worker.md` `## Recovery` for a `history.source-changed` result with
   `lock.claimed` and `lock.released` false leads to releasing the lease and
   returning for fresh preparation at step 4, not to keeping the lease and
   stopping.
2. The same reading for a release that does not pass leads to a stop with that
   blocker.
3. No sentence of `worker.md` treats `lock.released` not being true as proof of a
   held lease.
4. The rule for a landing without `-OwnerToken` is stated in full only in
   `scripts.md`, and `worker.md` refers to it.
5. The static-checks `instruction-size` row reports no net increase.

## Notes

- Rewrap only the edited paragraphs.
- No live landing was observed to fail this way; the evidence is the script and
  the two documents.
