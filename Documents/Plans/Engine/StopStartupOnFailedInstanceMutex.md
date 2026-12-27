<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-27T16:04:51.288Z","dependsOn":[],"tier":2} -->
# Stop startup when the single-instance mutex cannot be created

## Context

`ProcessMain`'s single-instance check in `Engine/Source/Main.cpp` calls
`CreateMutex` with `engine::kpcInstanceMutexName` and then tests only
`GetLastError() == ERROR_ALREADY_EXISTS`. `CreateMutex` returns null on failure
with a different error, for example `ERROR_ACCESS_DENIED` when the mutex exists
but this process may not open it, or `ERROR_INVALID_HANDLE` when another kind of
kernel object holds the name. The client or server then logs nothing and starts
as if it were the only instance, which breaks the one-client, one-server policy
in `Engine/Source/AGENTS.md` and lets `engine::RenamePreviousCrashReport` move a
running instance's crash report.

The other two programs with such a check stop on a null handle: ModelViewer
(`Projects/ModelViewer/Source/Main.cpp`, the `handleMutex == nullptr` branch
beside its own `CreateMutex` call) and DataPacker (`ProcessMain` in
`DataPacker/Source/Main.cpp`).

The defect was found by reading the code during a C++ review. No failing
`CreateMutex` call has been observed in a real run.

## Design

Right after the `CreateMutex` call, save `GetLastError()`, as ModelViewer does.
When the handle is null, log the saved error at `kError`, show
`engine::ShowStartupError` under the same `BT_CLIENT` guard the neighboring
branch uses, and return 1. Test the saved error for `ERROR_ALREADY_EXISTS`
afterwards, with that branch otherwise unchanged. Recommended because it copies
the existing pattern and needs no helper; the nonzero result matches
ModelViewer and tells a supervisor that startup failed.

## Critical files

- `Engine/Source/Main.cpp`

## In scope

- The single-instance check in `Engine/Source/Main.cpp`: from the `pMutex`
  declaration through the `ERROR_ALREADY_EXISTS` branch.

## Out of scope

- ModelViewer and DataPacker, which already handle the failure.
- The mutex names, security attributes, and the return value or message of the
  "already running" branch.
- A shared helper for the three checks.

## Risk triggers and invariants

Tier 2: startup behavior of one subsystem. No simulation, CRC, wire,
serialization, or shader exposure. The check stays before
`engine::RenamePreviousCrashReport` and before any other thread starts.

## Acceptance criteria

1. With a null handle, startup logs the Win32 error and returns 1 before
   `engine::RenamePreviousCrashReport`; the diff settles this.
2. TestGame Client and Server build in Debug without errors or warnings.
3. One server and one client still start normally through `/agent-harness`. The
   recorded evidence has no live setup for the failing call.
