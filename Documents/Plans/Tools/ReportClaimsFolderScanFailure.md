<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T21:37:59.240Z","dependsOn":[],"tier":2} -->
# Report a claims folder that healing could not list

## Context

`HealClaims` (`Tools/WorktreeCli/PlanSchedulerClaims.cpp:194-243`) deletes stale
Plan claim records. It walks the scheduler's `claims` folder while
`!error && it != end`, then returns `true` without looking at `error` (`:242`).
If the folder cannot be opened, or listing it stops partway, healing still
reports success. `Tools/WorktreeCli/AGENTS.md` `## Coordination State` says a
directory-scan error aborts the operation. That rule is the unmet criterion.

`FindSessionClaim` (`:688-718`) has a second copy of the loop and checks the
error at its end: a missing folder is fine, any other error returns `false`,
which its callers report as `claim-scan-failed`.

### What was observed

In a throwaway repository with its own `LOCALAPPDATA`, the `claims` folder was
replaced by an empty file named `claims`, so it could not be listed:

- `plan validate` exited 0 with code `ok`.
- `plan claim-status` exited 1 with code `claim-scan-failed`.
- With the `claims` folder absent, and with it present but empty,
  `plan validate` exited 0 with code `ok`, which is correct.

A listing that fails partway was not reproduced; that case is read from the
source.

### How much this matters

Little. No known program makes the folder impossible to list, and no real
session has recorded this fault. `plan claim-next` already stops: after healing
it calls `FindSessionClaim`, which hits the same lasting error and returns
`claim-scan-failed` (`Tools/WorktreeCli/PlanScheduler.cpp:600-618`). The gain is
that `plan validate` stops reporting a clean result, and that healing follows
the documented rule. Rejecting this Plan as not worth its change is a valid
outcome.

### Why the one-line fix is wrong

Returning `false` for a scan error would give the wrong message. `HealClaims`
already returns `false` when it cannot hash a Plan path (`:209-212`), and both
callers, `RunValidate` (`PlanScheduler.cpp:249-252`) and `RunClaimNext`
(`:600-603`), report that as `local-app-data-unavailable`. `claim-next` would
then lose the exact `claim-scan-failed` it gives today.

A new `plan validate` failure also reaches two scripts that do not expect it:

- `.agents/scripts/New-PlanFile.ps1:355-364` has branches for `busy` and
  `guard-unavailable`. Every other failure tells the author to fix the Plan
  body, which would be correct here.
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1:573` forgets its
  remembered claim only for `local-app-data-unavailable`. Healing that stopped
  partway may already have deleted that claim, and the failure result carries no
  `healedClaims`, so the script would report a claim as held without knowing.

`.agents/scripts/Invoke-PlanSchedulerStateCheck.ps1` passes the code and exit
status through, so it needs no change.

## Design

Recommended:

1. Have `HealClaims` return an exit result as `AcquireSchedulerGuard`
   (`PlanScheduler.cpp:152-169`) does: report the failure where it happens and
   return its exit code, or return `kiExitOk`. A failed path hash keeps
   `local-app-data-unavailable`. After the loop, any error other than
   `std::errc::no_such_file_or_directory` reports `claim-scan-failed`. Both
   callers return a result that is not `kiExitOk` unchanged. This needs no new
   WorktreeCli code and no second scan.
2. In `New-PlanFile.ps1`, add a branch for exit 1 with `claim-scan-failed`
   beside the `guard-unavailable` one. It returns its own code,
   `scheduler.claim-scan-failed`, and says that the claims folder could not be
   listed, that the Plan file was written and left staged, and that its body is
   not the problem. Add that code to the paragraph on scheduler outcomes in
   `.agents/references/new-plan-file.md` `## Result`.
3. In `Invoke-NextPlanClaim.ps1:573`, forget the remembered claim for
   `claim-scan-failed` too. The later `claim-next` branch (`:650`) already does.
   The script then stops with its existing `plan.validation-failed`, whose
   `validation.code` names the cause.

Alternative: move the folder loop into one shared scan that both `HealClaims`
and `FindSessionClaim` use, so the error check exists once. It removes the
duplicate loop that let the two differ, but it changes more code: one user
deletes records and visits all of them, the other stops at the first match. The
two failure codes and both script changes are still needed. The signature change
is recommended because it is smaller.

The parts belong in one change: the tool change alone would make the two scripts
give wrong messages.

Risk trigger: Tier 2, scoped behavior of one tool and the scripts that read its
result. Claim format, claim lifetime, the scheduler guard, lock order, the
landing lease, and remote claim refs do not change.

## Critical files

- `Tools/WorktreeCli/PlanSchedulerClaims.cpp`
- `Tools/WorktreeCli/PlanSchedulerClaims.h`
- `Tools/WorktreeCli/PlanScheduler.cpp`
- `.agents/scripts/New-PlanFile.ps1`
- `.agents/references/new-plan-file.md`
- `.agents/skills/next-plan/scripts/Invoke-NextPlanClaim.ps1`

## In scope

- `HealClaims`: its declaration, return type, path-hash failure return, and
  final return.
- The `HealClaims` calls in `RunValidate` and `RunClaimNext`.
- The validation-failure branches in `New-PlanFile.ps1`, and the matching
  paragraph in `new-plan-file.md` `## Result`.
- The condition at `Invoke-NextPlanClaim.ps1:573`.

## Out of scope

- Which claims healing deletes, and reporting or retrying a delete that fails.
- `FindSessionClaim`, unless the user picks the alternative design.
- `plan list`, `plan validate --lint-only`, and
  `Invoke-PlanSchedulerStateCheck.ps1`.
- Repairing or recreating a `claims` folder that cannot be listed.
- New self-test cases.

## Acceptance criteria

Run the first three with the built candidate in a throwaway repository that has
its own `LOCALAPPDATA`, so the real scheduler folder is never touched.

- With an empty file named `claims` in place of the folder, `plan validate` and
  `plan claim-next` both exit 1 with `claim-scan-failed`.
- With the `claims` folder absent, and with it present but empty,
  `plan validate` still exits 0 with `ok`.
- With the same file in place, `plan validate --lint-only` still exits 0 with
  `ok`.
- By code read: a failed path hash in `HealClaims` still reports
  `local-app-data-unavailable` from both commands, and an error partway through
  the listing reports `claim-scan-failed`.
- By code read: `New-PlanFile.ps1` does not tell the author to fix the body on
  `claim-scan-failed`, and `Invoke-NextPlanClaim.ps1` reports no claim as held
  after it.
- WorktreeCli builds and `WorktreeCli.exe self-test` passes.

## Notes

- The script criteria are code reads because `New-PlanFile.ps1` runs a supplied
  WorktreeCli with `--lint-only`, which skips healing, so a candidate build
  cannot reach the new branch through it.
- Build and test a candidate through `/compile`; a linked worktree never writes
  the provisioned WorktreeCli output.
- This fault was there before the change that deferred it, which touched other
  parts of the scheduler. It was left out there because the drafted one-line fix
  reported the wrong error.
