<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T18:08:12.417Z","dependsOn":[],"tier":3} -->
# Keep unguarded lock readers from failing a landing-lock update

## Context

A review of `Tools/ToolCommon` found that a session that only lists Plans can
make another session's landing stop. It is confirmed in the source at commit
`32bacf3af`. The false condition: a reader of the landing lock must not make a
valid change to that lock fail.

`IsLandingOrBatchActive` (`PlanSchedulerClaims.cpp:149-188`) reads the landing
lock record through `coordination::ReadMetadata`
(`CoordinationStore.cpp:281-297`) without holding the landing guard.
`RunValidate`, `RunList`, and `RunClaimNext` call it that way
(`PlanScheduler.cpp:203`, `:213`, `:291`, `:373`, `:526`, `:583`). Only the
call at `:710` holds the landing guard.

Landing-lock updates hold the guard and publish the new record with
`WriteBytesAtomic`, which replaces the file through one `MoveFileExW` call with
`MOVEFILE_REPLACE_EXISTING` (`CoordinationStore.cpp:304-326`). While a reader
has the record open, that replace fails, and nothing retries it:

- `HandleRefresh` (`LandingLockCommands.cpp:190-194`), `HandleRecover`
  (`:220-224`), and the takeover of an expired lease in `WaitForLandingClaim`
  (`:319-323`) print a Windows error and exit 1.
- `HandleRelease` (`:241-245`) has the same cause: its delete fails while the
  reader is open, and it also exits 1.

The finalize scripts treat the first group as final. `Refresh-LandingOwner`
(`Invoke-FinalizeLanding.ps1:249-255`) stops the landing with
`landing-lock.refresh-failed`, and any claim exit code other than 0 or 2 becomes
the terminal `landing-lock.claim-failed`
(`.agents/scripts/FinalizeWorkflowCommon.psm1:393-395`). A failed release
becomes a residual (`Invoke-FinalizeLanding.ps1:317-319`), and the lease stays
live until it expires.

Observed on Windows 11 build 26300 with NTFS, with a second handle open on the
target file:

| Reader's sharing | `MoveFileExW` replace | `DeleteFileW` |
|---|---|---|
| read and write | fails, error 5 | fails, error 32 |
| read, write, and delete | fails, error 5 | succeeds |

The first row is what `ReadMetadata` uses today: MSVC opens a `std::ifstream`
with `_SH_DENYNO` (STL 14.52.37025 `crt/src/stl/fiopen.cpp`), which the runtime
maps to `FILE_SHARE_READ | FILE_SHARE_WRITE` (UCRT 10.0.26100.0
`lowio/open.cpp:304-305`). A failed replace left the target unchanged, and the
replace succeeded once the reader had closed. No Microsoft documentation was
found that states the replace results, so treat them as observed behavior.

## Design

The required outcome: a session reading the landing lock at the same moment
never makes a refresh, recovery, takeover, or release fail, and `plan list`
still takes no guard. The way to reach it is open; see
`## Unresolved decisions`.

Opening the reader with delete sharing is not enough by itself. The second row
of the table shows that the replace still fails.

Risk trigger: Tier 3. The change alters how the landing lock is published, which
is coordination that can block other sessions. The lock record format, lease
rules, guard names, and lock order do not need to change.

## Unresolved decisions

How a landing-lock update gets past a short concurrent read:

- **Retry the replace and the delete for a short, bounded time** when Windows
  reports a sharing or access error, while still holding the guard. This is the
  recommendation: readers hold the file only while parsing a small record, the
  lock is never missing from disk, and no reader changes. The cost is that the
  guard is held slightly longer, so the limit has to stay well below the guard's
  default wait.
- **Replace the file by another Windows call** that accepts an open reader with
  delete sharing, such as a rename with POSIX semantics. This would need no
  retry, but it changes the reader as well, and its behavior on the supported
  Windows versions has not been checked.
- **Delete the old record, then move the new one into place.** Not recommended:
  a reader in between sees no landing lock and can heal claims during a landing,
  and a crash in between loses the lease.
- **Make the readers take the landing guard.** Not recommended:
  `Tools/WorktreeCli/AGENTS.md` says `list` takes no guard and creates no
  storage.

## Critical files

- `Tools/ToolCommon/CoordinationStore.h`
- `Tools/ToolCommon/CoordinationStore.cpp`
- `Tools/WorktreeCli/LandingLockCommands.cpp`

## In scope

- `ReadMetadata`, `WriteBytesAtomic`, and `WriteMetadataAtomic`, as far as the
  chosen mechanism needs.
- The record write in `HandleRefresh`, `HandleRecover`, and
  `WaitForLandingClaim`, and the record delete in `HandleRelease`.
- `IsLandingOrBatchActive` in `Tools/WorktreeCli/PlanSchedulerClaims.cpp`, only
  if the chosen mechanism changes how it reads the record.
- The matching statement in an owning `AGENTS.md`, only if the change makes it
  wrong.

## Out of scope

- A guard for `plan list` or `plan validate --lint-only`.
- The lock record format, lease length, expiry and recovery rules, guard wait
  limits, and lock order.
- Reads and deletes of scheduler claim files.
- The finalize scripts' handling of a failed lock command.
- New self-test cases.

## Acceptance criteria

- With another process holding the landing-lock file open for a short read,
  using the sharing `ReadMetadata` uses, `lock refresh`, `lock recover` of an
  expired lease, a waiting `lock claim` that takes over an expired lease, and
  `lock release` each exit 0 with their normal result.
- When the file stays open past any limit the change adds, the command still
  exits 1 with a Windows error, and the previous record is intact.
- A reader never sees the lock missing or partly written during a refresh,
  recovery, or takeover.
- `plan list` still takes no guard and creates no storage.
- AgentHarness lock commands, which share these functions, give the same results
  as before.
- WorktreeCli and AgentHarness build, and `WorktreeCli.exe self-test` passes.

## Notes

- Test with a throwaway repository, so no real landing lock is touched. Build
  and test a candidate through `/compile`; a linked worktree never writes the
  provisioned WorktreeCli output.
- No landing stopped by this collision has been recorded in a real session. The
  evidence is the source and the file-sharing probe.
