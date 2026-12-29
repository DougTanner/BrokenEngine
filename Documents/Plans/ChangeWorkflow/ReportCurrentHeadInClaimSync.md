<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T20:33:31.639Z","dependsOn":[],"tier":2} -->
# Report the Current Session Head in a Carried Claim Sync

## Context

`Invoke-NextPlanClaim.ps1` can return a `sync.to` older than the session's
actual `HEAD`. `.agents/skills/next-plan/references/claim-results.md`
`## Session baseline and the sync object` tells main to set the session baseline
to `sync.to`, so the run would adopt a baseline behind its own worktree.

Observed on 2026-12-29 in one session, on its claim script runs:

1. A bare claim fast-forwarded the session from
   `630d5ef11e9a5188771ce20f10e3530d327cf036` to
   `20e1dd2fbd2ad046228f3f432d050ff0823b2deb`, then exited 1 with `claim.failed`
   because another process held `WorktreeCli.exe` open.
2. The next run returned the same `sync.to`, and its message said the earlier
   fast-forward in sync remains applied. Both values were correct at the time.
3. The session then landed `c77d780a9b9f2b5d956c2f4c2266aaba7ee2cb79`, which put
   both primary and the session `HEAD` on that commit.
4. The next claim succeeded but returned `sync.to`
   `20e1dd2fbd2ad046228f3f432d050ff0823b2deb`, with `planChanged` and
   `buildInputsChanged` both `true`. `git rev-parse` and the reflog showed the
   session at `c77d780a9` before that claim ran. Main had to check Git itself
   and use `c77d780a9`.

Root cause, confirmed by reading
`.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1` at `c77d780a9`; the
state file itself was not captured:

- `Save-PartialSync` (line 466) writes the sync range to
  `Temp/next-plan-partial-sync.json`. A run that fails or stops after its
  fast-forward leaves the file for the next run.
- The next run reads that file (line 446) and copies its `to` into
  `$result.sync` (lines 455-456).
- Only `Record-EngineSync` (line 474) replaces `to`, and it is called only
  where the session `HEAD` differs from the primary tip (line 572). When the
  session reached the tip by another route, here its own landing, nothing
  replaces the stale value.
- Private project clones have the same gap: the carried range is restored
  (lines 457-462), and a clone already at its upstream is skipped (line 596)
  before `Record-PrivateSync` can refresh its `to`.

The two booleans are computed from the carried ranges (lines 759-760). Carrying
the start of the range is deliberate, so that a retry still reports changes the
failed run pulled in. In the observed run the engine range did contain changed
build inputs (`Tools/WorktreeCli/PlanRemoteClaims.cpp`), so `true` is not itself
shown to be wrong. The stale end of the range means a change landed after it
would be missed.

## Design

Keep the carried start of each range and refresh its end once the repository is
known to be at its target. Recommended, because both functions already keep the
earliest start and the existing `Save-PartialSync` call at line 605 then stores
the result:

- Where the session `HEAD` already equals the primary tip and `$result` holds a
  `sync`, call `Record-EngineSync`.
- Where a private project clone's `HEAD` already equals its upstream and
  `$privateSync` holds a range for it, call `Record-PrivateSync` with the
  clone's current head before continuing to the next clone.

Placing the refresh here, after the uncommitted-work and divergence stops,
rather than where the file is read, keeps an unlanded session commit from being
reported as a baseline.

## Critical files

- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`

## In scope

- In `Invoke-NextPlanClaim.ps1`, the fast-forward part of `:retryLoop`: the
  `$context.SessionHead -cne $context.PrimaryTip` block and the private project
  clone loop after it.

## Out of scope

- The start of a carried range, and when the partial-sync file is written or
  deleted.
- The result schema and the meaning of `planChanged` and `buildInputsChanged`.
- `sync.to` on a result that stops before the fast-forward part runs.
- The `WorktreeCli.exe` file-in-use failure that ended the first claim.

## Acceptance criteria

Run each check in a session worktree that holds a live claim, with the engine
and every private project clone at their primary tips. Write
`Temp/next-plan-partial-sync.json` by hand, then run the claim script with
`-Plan '<held Plan>'`:

- With `from` set to `HEAD~2` and `to` to `HEAD~1`, as full hashes, the run
  returns `nextAction: prepare`, `sync.to` equals `git rev-parse HEAD`, and the
  file is gone afterwards. The unedited script returns the `HEAD~1` hash.
- When the session has a private project clone: with the engine `from` and `to`
  both set to the session `HEAD`, and a `privateProjects.<name>` range with
  `from` set to the clone's `HEAD` and `to` to its `HEAD~1`, the run returns
  `buildInputsChanged: false`. The unedited script returns `true`.
- With no partial-sync file, the run returns `reused` without `sync`, as before.

## Notes

Expected Tier 2: scoped behavior of one workflow script, with no change to the
result format, claim storage, or locking. No game, engine, or build exposure.
