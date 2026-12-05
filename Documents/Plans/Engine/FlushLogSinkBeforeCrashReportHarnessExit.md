<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-05T01:39:51.353Z","dependsOn":[]} -->
# Flush Async Log Sink Before Crash Report Harness Rig Exit

## Context

`engine::CommandCrashReportHarnessRig`
(`Engine/Source/Agent/Commands/CrashReportHarnessRig.cpp:14-30`) is a
`kbDebugInput`-only developer agent command that invokes
`HandleExceptionAndSend()` at line 27 and then terminates the process with
`ExitProcess(0)` at line 28.

When `HandleException()` succeeds, `HandleExceptionAndSend()` attempts to upload
(client) or post (server) the crash report (`Engine/Source/Main.cpp:102-111`)
and can emit asynchronous log records such as the `TryUploadCrashReport`
diagnostics (`Engine/Source/Network/Client/ClientCrashReport.cpp:79,83,86`) and
`CrashReportPoster::Post` diagnostics
(`Engine/Source/CrashReport.cpp:615,624,630`). With `common::ScopedAsyncLogSink`
(`Common/Log/Log.h:121-139`) draining records on a background worker thread,
calling `ExitProcess(0)` immediately can terminate the worker thread while a
queued diagnostic has not yet flushed to `--log-file` and the debugger sink.

This finding (`ADV010`) was raised during Change Workflow Step 6 adversarial
review of revision `426034661643a3460cc1281d8f13d45d2e816d4f`, confirmed by
root-cause diagnosis, and deferred as a separable follow-up. An audit of the
engine's in-process abrupt-exit paths confirmed no other non-crash abrupt-exit
sites exist.

## Design

The recommended fix is to call `common::FlushLogSink()`
(`Common/Log/Log.h:139`) in `engine::CommandCrashReportHarnessRig` immediately
between `HandleExceptionAndSend()` and `ExitProcess(0)`
(`Engine/Source/Agent/Commands/CrashReportHarnessRig.cpp:27-28`). This reuses
the existing synchronous drain point on `common::ScopedAsyncLogSink` without
altering `HandleExceptionAndSend()`, the crash-report write path, or the
asynchronous log sink implementation.

## Critical files

- `Engine/Source/Agent/Commands/CrashReportHarnessRig.cpp` —
  `engine::CommandCrashReportHarnessRig` (`HandleExceptionAndSend()` followed
  by `ExitProcess(0)` at lines 27-28).
- `Common/Log/Log.h` — read-only contract reference for
  `common::FlushLogSink()` (line 139).

## In scope

- Adding a `common::FlushLogSink()` call between `HandleExceptionAndSend()` and
  `ExitProcess(0)` in `engine::CommandCrashReportHarnessRig`
  (`Engine/Source/Agent/Commands/CrashReportHarnessRig.cpp:27-28`).

## Out of scope

- Changes to `Common/Log/Log.h` or `Common/Log/Log.cpp`.
- Changes to `HandleException()`, `HandleExceptionAndSend()`,
  `TryUploadCrashReport()`, or `CrashReportPoster::Post()`.
- Changes to real crash or abort handlers where taking the log sink lock is
  unsafe.
- Adding new agent harness commands or automated unit tests.

## Acceptance criteria

- Code inspection confirms `common::FlushLogSink()` executes between
  `HandleExceptionAndSend()` and `ExitProcess(0)` in
  `engine::CommandCrashReportHarnessRig`
  (`Engine/Source/Agent/Commands/CrashReportHarnessRig.cpp`).
- `/compile` succeeds for `BrokenEngineSandbox` client and server in
  `Debug|x64`, `Profile|x64`, and `Release|x64`.

## Notes

- Change Workflow tier: Tier 2 (scoped behavior). Trigger: changes the runtime
  exit-path behavior of one subsystem's developer harness command
  (`engine::CommandCrashReportHarnessRig`).
- Exposure: no determinism/CRC, serialization/`.pack`/`kiVersion`, replay,
  wire, client/server affinity, allocation-tracking, shader, or trust-boundary
  exposure. `CrashReportHarnessRig.cpp` compiles into both client and server
  and gates the command body on `kbDebugInput`; `common::FlushLogSink()` is
  already available through `Pch.h` (`Common.h` -> `Log/Log.h`).
