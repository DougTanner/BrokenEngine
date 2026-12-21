<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:26:33.634Z","dependsOn":[],"tier":2} -->
# Fix three plan scheduler defects in claim reads, deleted Plans, and healing

## Context

A review of `Tools/WorktreeCli` found three defects in the Git-backed plan
scheduler. All three are confirmed in the source at commit `90a062e4d`. The
unmet criteria are the rules in `Tools/WorktreeCli/AGENTS.md`
`## Coordination State`, `Tools/ToolCommon/AGENTS.md`, and
`Documents/Plans/AGENTS.md` `## Git-backed scheduler`.

### 1. A claim reader can make another session's claim delete fail

`ReadBytes` (`PlanMetadata.cpp:45-62`) opens the file with `std::ifstream`.
MSVC opens such a stream with `_SH_DENYNO` (`include/xiosbase:73`), which the
runtime maps to `FILE_SHARE_READ | FILE_SHARE_WRITE` (UCRT
`lowio/open.cpp:304-305`), so `FILE_SHARE_DELETE` is missing. While such a
handle is open, another process cannot delete the file: a `DeleteFileW` probe on
NTFS failed with error 32, and succeeded once the reader shared delete access.
`std::filesystem::remove`, which the scheduler calls, opens the file with delete
access first (MSVC `crt/src/stl/filesystem.cpp:559-586`), so the same sharing
rule applies.

`ReadClaim` (`PlanSchedulerClaims.cpp:121-138`) uses `ReadBytes`, and `RunList`
calls it for every Plan row (`PlanScheduler.cpp:401`) without the scheduler
guard. `plan list` is started by `Get-NextPlanList.ps1:19` and
`Invoke-NextPlanClaim.ps1:127` and `:554`, so one session listing Plans can
collide with another session that holds the guard and deletes a claim:

- `RunUnclaim` returns `delete-failed` (`PlanScheduler.cpp:858-861`). After a
  landing, `Invoke-FinalizeLanding.ps1:793-802` turns that into a residual and
  the claim stays on disk until it is healed or expires.
- `HealClaims` ignores the failed delete (`PlanSchedulerClaims.cpp:236-240`),
  so the record stays and is not reported.

`Tools/ToolCommon/AGENTS.md` already requires `ReadBinaryFile` for binary
coordination files. That function (`ToolCliCommon.cpp:591-616`) shares read,
write, and delete access, but has no size limit, while `ReadBytes` rejects a
file above 4 MiB before allocating for it.

Claim writes were checked too, because replacing an open file with
`MoveFileExW` fails even when the reader shares delete access (probe: error 5).
No claim write normally replaces a record that a `list` reader has open:
`RunClaimNext` skips a Plan whose claim path holds any readable JSON record
(`PlanScheduler.cpp:687-691`), so the write at `:725` normally targets an absent
path. The exception is an unreadable or unparsable record that healing
earlier in the same run failed to delete; there the replace can still fail and
returns `claim-write-failed`. A shared reader removes the `list` reader as the
cause of that failed delete. After a delete under a delete-sharing reader the
name is free at once: a probe moved a new file onto the path while the reader
was still open.

### 2. A deleted but unstaged Plan still counts as present in `plan validate`

`BuildPlans` (`PlanMetadata.cpp:251-300`) takes its paths from
`git ls-files -z -- Documents/Plans`, which lists every path in the index,
including one whose file was deleted without staging. `ParsePlan` (`:219-229`)
marks that file `missing`, and `BuildPlans` still inserts it into the map
(`:297`). Then:

- `MarkCycles` (`:480-504`) treats it as an invalid dependency and excludes
  every dependent Plan with `dependency-excluded`;
- `RunValidate` reports no `stale-dependency` notice for it
  (`PlanScheduler.cpp:248-254`);
- `RunValidate` accepts it as a target (`:173`) instead of returning
  `plan-not-found`.

The scheduler rules say a missing dependency is a satisfied stale edge, and an
absent target exits 2 with `plan-not-found`.

`/next-plan` reaches this state by design. `Complete-NextPlan.ps1:36` runs
`plan complete` or `plan reject`, which deletes the Plan without staging
(`PlanScheduler.cpp:963`). If `/next-plan` runs again before that work lands
and the session is behind primary, the held claim passes the dirty-tree check
(`Invoke-NextPlanClaim.ps1:362`, `:452`) and the script runs `plan validate`
(`:529`).

Reproduced with the provisioned WorktreeCli in a throwaway repository: commit
`Documents/Plans/Tools/A.md` and `B.md`, with `B.md` depending on `A.md`; delete
`A.md`; run `plan validate --lint-only`. Before staging the deletion, the result
was `invalid-plans` with `dependency-excluded` for `B.md`, no notices, and exit
0, also with `--plan Documents/Plans/Tools/A.md`. After `git add -A` it was `ok`
with `B.md` listed and its `stale-dependency` notice, and the targeted run
exited 2 with `plan-not-found`.

`plan list` and `plan claim-next` are not affected. They read committed trees
through `BuildPlansAtCommit`.

### 3. Healing reports success after an incomplete directory scan

`HealClaims` (`PlanSchedulerClaims.cpp:194-243`) loops while `!error && it !=
end` and then returns `true` without looking at `error`. A failure to open the
directory leaves the iterator equal to `end` with `error` set. A failure in
`increment(error)` leaves the iterator unchanged (MSVC `include/filesystem`,
read from source), and only the `!error` test ends the loop. Either way an
incomplete scan is reported as complete. `Tools/WorktreeCli/AGENTS.md`
`## Coordination State` says a directory-scan error aborts the operation.

`FindSessionClaim` (`:688-718`) has the same loop and ends with the right check:
`return !error || error == std::errc::no_such_file_or_directory;`.

## Design

Recommended, as the smallest change for each defect:

1. Keep `ReadBytes` as the function that owns the 4 MiB limit, and have it read
   through `ReadBinaryFile`, extended with an optional size limit. Reject an
   oversized file before its excess bytes are stored. This reuses the reader
   the ToolCommon rule names and fixes both `ReadBytes` callers.
2. In `BuildPlans`, do not insert an entry whose file is confirmed absent.
   Keep inserting a file that exists but is invalid or cannot be read, with its
   current diagnostic.
3. End `HealClaims` with the same check `FindSessionClaim` uses. Its callers
   already turn `false` into `local-app-data-unavailable`
   (`PlanScheduler.cpp:226-229`, `:590-593`), and reusing that keeps the change
   to one line. A lasting scan failure in `claim-next` then reports that code
   instead of the later `claim-scan-failed`; `Invoke-NextPlanClaim.ps1:630`
   handles both alike.

Risk trigger: Tier 2, scoped behavior of one tool. The scheduler guard, lock
order, claim format, claim lifetime, and landing lease do not change.
AgentHarness also compiles ToolCommon, but its behavior does not change.

## Critical files

- `Tools/WorktreeCli/PlanMetadata.cpp`
- `Tools/WorktreeCli/PlanSchedulerClaims.cpp`
- `Tools/ToolCommon/ToolCliCommon.h`
- `Tools/ToolCommon/ToolCliCommon.cpp`

## In scope

- `ReadBytes` in `PlanMetadata.cpp`, and an include it leaves unused.
- `ReadBinaryFile`: its declaration, and an optional size limit.
- The handling of absent files in `BuildPlans`, including its directory-guidance
  branch and any `missing` handling this leaves unused.
- The final return of `HealClaims`.

## Out of scope

- `ReadMetadata`, `WriteMetadataAtomic`, and every landing or harness lock file.
- Retrying or reporting a claim delete that fails for another reason, and
  retrying the claim write.
- Taking the scheduler guard in `plan list`.
- `BuildPlansAtCommit`, the selection rules, and claim expiry.
- PowerShell callers and new self-test cases.

## Acceptance criteria

- Claim and Plan files are opened with read, write, and delete sharing. A file
  of exactly 4 MiB is still accepted by the reader and a larger one is still
  rejected without being read whole.
- `ReadBinaryFile` behaves as before for its existing callers in
  `GitTestFixture.cpp` and `SelfTestRunner.cpp`.
- With the two-Plan repository from defect 2 and `A.md` deleted but not staged,
  `plan validate --lint-only` returns `ok`, lists `B.md`, and reports its
  `stale-dependency` notice; with `--plan Documents/Plans/Tools/A.md` it exits 2
  with `plan-not-found`.
- In the same repository, a Plan that is present but has invalid metadata still
  reports `invalid-metadata`, still excludes its dependents, and as a target
  still exits 0 with an empty `plans` array.
- `HealClaims` returns `false` after a directory open or increment error, and
  still returns `true` when the `claims` directory does not exist.
- WorktreeCli and AgentHarness build, and `WorktreeCli.exe self-test` passes.

## Notes

- Build and test a candidate through `/compile`; a linked worktree never writes
  the provisioned WorktreeCli output.
- The sharing and iterator facts were checked with MSVC 14.52.37025, UCRT
  10.0.26100.0, git 2.54.0, and NTFS on Windows 11. The iterator increment
  behavior comes from the library source and was not probed.
- No failed claim delete caused by `plan list` has been recorded in a real
  session. The evidence is the source and the sharing probes.
