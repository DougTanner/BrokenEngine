<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T01:54:30.395Z","dependsOn":[],"tier":2} -->
# Keep the Call Stack When Any Export Job Faults

## Context

In every DataPacker run, one export job is treated as the DxDiag thread by the
crash handler. When that job crashes or throws, the log has no call stack for
it, and an attached debugger does not break. The other jobs log both.

### Root cause

- `WriteTemporaryExportFiles` (`DataPacker/Source/Main.cpp:555`) starts one
  worker per job and passes the job's `miId` to `common::ThreadLocal::Entry` as
  the thread ID.
- `miId` counts up from zero for each job built in the process
  (`DataPacker/Source/ExportJobs/ExportJob.cpp:5`, `:83`).
- Thread IDs are otherwise values of the `Threads` enum
  (`Common/Threading/ThreadLocal.h:8-21`), so the job whose `miId` equals
  `kThreadDxDiag` carries that thread's ID.
- The vectored exception handler (`Common/Determinism.cpp:155-169`) compares the
  thread ID with `kThreadDxDiag`. On a match it logs only `bDxDiagThread` and
  skips the exception type, the call stack and `DEBUG_BREAK()`. This applies to
  access violations and to C++ exceptions, which is how an export normally
  fails.

Observed in one run of the shader export in which several workers hit an access
violation: the worker whose log prefix was `4` logged
`Vectored exception: 0xC0000005` and then `bDxDiagThread`, with no stack. The
violations logged by other workers in that run and four similar ones all had a
stack ending in `ExportJob::RunExport`.

## Design

Required result: no export worker's thread ID equals a value of the `Threads`
enum, and each job's log lines still carry an ID unique to that job.

The author recommends passing `common::kThreadCount + rpExportJob->miId` at the
launch in `WriteTemporaryExportFiles`. It is one expression at the place that
causes the clash, and it stays correct when the enum grows. The number in front
of each worker's log lines (`Common/Log/Log.cpp:327-333`) shifts by a constant.

Passing no thread ID is not recommended: the prefix is what tells the mixed log
lines of parallel jobs apart. Changing the handler or adding a flag to
`ThreadLocal` is not recommended either, because the handler is correct for the
engine's own threads.

### Risks and invariants

Risk tier: Tier 2, scoped behavior of one tool. The change alters what
DataPacker logs on a fault and the ID in its log prefix, so it does not preserve
behavior. It does not change how threads are started, joined or synchronized.

- `miId` itself stays unchanged: `ExportScene` uses it in temporary file names.
- No chunk, manifest or pack byte changes, so no version changes. Determinism,
  the Frame CRC, the wire format, saves and replays are not affected.

## Critical files

- `DataPacker/Source/Main.cpp`

## In scope

- The thread ID argument of the `common::ThreadLocal::Entry` call in
  `WriteTemporaryExportFiles`, with a short comment giving the reason if the
  expression does not make it clear.

## Out of scope

- `Common/Determinism.cpp`, `Common/Threading/ThreadLocal.h` and
  `Common/Log/Log.cpp`.
- `ExportJob::miId` and its other uses.
- The handler skipping an exception while another thread holds its mutex.
- Unit tests.

## Acceptance criteria

1. DataPacker Release builds.
2. With a temporary `throw` in `ExportJob::RunExport` for the job whose `miId`
   equals `common::kThreadDxDiag`, a DataPacker run that exports that job logs
   the exception type and a call stack for it, and no `bDxDiagThread` line. The
   temporary `throw` is removed afterwards.
3. In the same log, lines from different export workers still have different ID
   prefixes.

## Notes

- The defect was there before the current launch code; the same ID was passed
  when the launch was in `RunDirtyExport`.
