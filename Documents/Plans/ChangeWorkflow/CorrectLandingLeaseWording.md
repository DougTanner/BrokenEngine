<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T23:40:19.551Z","dependsOn":[],"tier":1} -->
# Correct the landing lease wording in scripts.md

## Context

Two sentences about the landing lease in
`.agents/skills/finalize-changes/references/scripts.md`
`### Landing and recovery` need a correction. Both were found by reviews that
read the file. Line numbers are those of the tree this Plan was added to.

- Lines 360-362 say that when a landing acquired the lock but did not release it
  (`lock.claimed` true, `lock.released` false), "the claim is retained". That is
  not always true. `Release-LandingLockIfSafe`
  (`.agents/skills/finalize-changes/scripts/Invoke-FinalizeLanding.ps1:277-296`)
  also leaves `lock.released` false when the lease refresh or the release
  fails, and the refresh fails when the lease is already gone. The release
  paragraph at lines 409-420 describes this correctly: the release is
  unconfirmed, and `Invoke-FinalizeLockClaim.ps1 -Release` passes for a lease
  that is already gone.
- Lines 415-417 say that omitted-token claims are found only on an exact match
  of the derived session and worktree, and that foreign or unverifiable claims
  stay untouched. Lines 309-318 of the same section already state both rules in
  full.

## Design

These are the author's recommendations.

1. In lines 360-362, say that the release is unconfirmed instead of that the
   claim is retained. Keep the instruction to follow the release paragraph
   before claiming anew.
2. In the parenthesis at lines 414-417, keep the part about supplied tokens and
   `-Release`. Replace the part about omitted-token, foreign, and unverifiable
   claims with a short reference to the rule for landings without `-OwnerToken`
   earlier in the section.

## Critical files

- `.agents/skills/finalize-changes/references/scripts.md`

## In scope

- `scripts.md` `### Landing and recovery`: the sentence at lines 360-362, and
  the parenthesis at lines 414-417.

## Out of scope

- Every other sentence of the section, including the rules at lines 309-318.
- `.agents/skills/finalize-changes/references/worker.md` and every script.
- When a landing releases or keeps its lease.

## Risk triggers and invariants

Tier 1: the edit clarifies instructions, changes no behavior, and adds no net
text (`.agents/references/risk-tiers.md` `### Risk tiers`).

- A caller still follows the release paragraph before it claims the lock anew.
- An omitted-token claim is still matched only on the exact derived session and
  worktree, and a foreign or unverifiable claim is still left alone.

## Acceptance criteria

1. No sentence of the section says that `lock.released` false proves a retained
   lease.
2. The section states the match rule for omitted-token claims, and the rule for
   foreign and unverifiable claims, once.
3. The static-checks `instruction-size` row reports no net increase.

## Notes

- Rewrap only the edited paragraphs.
