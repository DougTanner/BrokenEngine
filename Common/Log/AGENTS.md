# Common Log

Shared logging, formatting, diagnostic-file, and difference-reporting
implementation. Call-site level meanings and allocation rules remain at the
Common hub.

## Contracts

- `LOG` first applies each project's minimum log level per category, fixed at
  compile time, then the atomic runtime threshold. Runtime levels default to
  `kInfo` (`kVerbose` in DataPacker); `kTemp` is the one exception and defaults
  to `kVerbose` in every build, so its messages always emit. `kReplay` instead
  pairs a `kVerbose` compile floor with the ordinary `kInfo` runtime default, so
  its per-tick checksum lines are compiled in but silent until an agent lowers
  that category's runtime level. The agent command may raise or lower them only
  within the compiled range.
- The log core formats into the thread's `ThreadLocal` log buffer, or a
  thread-local fallback line buffer on a thread with none — a foreign thread, a
  crash handler, or static initialization/destruction. Workbuffer-backed
  formatters have no fallback and ASSERT a live `ThreadLocal`. Sink emission is
  serialized; the non-wrapping global crash buffer and wrapping per-category
  crash rings are private to `Log.cpp` and read solely by `LogDumpBuffers`
  (invoked by `HandleException` on crashes and live `crash_report_harness_rig`
  calls, with no other live reader). Crash-dump ring writes and dumps stay
  lock-free, bounded, and allocation-free via `LogSlotState` per-slot atomic
  ownership and per-slot positions so writers never collide on wraparound or
  overwrite newer entries and `LogDumpBuffers` skips busy or mismatched slots
  without waiting. Keep formatting allocation-free before entering either
  buffer.
- Tick scopes, and scopes that set their indent level directly rather than by
  nesting, propagate simulation context across worker dispatch.
  `ScopedLogIndent` is the separate delta-based scope for ordinary nesting.
- `LogFormatters.h` owns formatters for Common-visible types. Paths, wide
  strings, and the fixed-precision `Wb` and `WbV2` wrappers format through the
  workbuffer; plain floats and vectors log directly, in allocation-free
  round-trip form. Higher-layer types stay with their owning aggregation hub.
- `DiagnosticLog` writes explicitly initialized per-file diagnostics with
  allocation tracking suppressed. `LogDifference` compares deterministic state
  under a scoped section label; add structured comparisons there instead of
  building ad hoc desync strings. It labels its first operand Client and its
  second Server positionally, not by which process produced either side, so a
  replay comparison of two server-side snapshots still carries those labels and
  any summary line emitted beside a comparison must order its operands the same
  way.
- `EnableLogFile` mirrors emitted lines to a flushed file sink (`Log.h` owns
  its startup-order contract). Treat sink setup as startup/diagnostic work, not
  a tracked-loop operation.
- `ScopedAsyncLogSink` drains emitted lines asynchronously to the file sink,
  attached-debugger output, and `stdout` (`kbAlsoLogToPrintf`) and drains
  pending records on destruction; outside its lifetime, `LogWrite` emits
  synchronously. Call `FlushLogSink` when enqueued records must reach the file
  and debugger sinks before continuing (for example, before breaking into an
  attached debugger or returning from session shutdown). The agent `flush_logs`
  command calls `FlushLogSink` so previously enqueued records reach `--log-file`
  when the file sink opened and writes succeed, without reporting open or write
  failures.

## Failure and Concurrency Rules

Logging may run during exception handling. Do not introduce recursive logging,
heap-dependent crash formatting, or unsynchronized DbgHelp use. The engine's
debug-string emission is marked so the vectored exception handler does not
re-log it.

`Log.cpp` initializes in the library phase (`init_seg(lib)`), so ordinary static
initializers and destructors may log. Out-of-lifetime and reentrant calls must
stay lock-free and avoid file/`stdout` sinks; `LogWrite` owns that fallback
behavior.

When adding a category, update the enum, names, per-project compile floors (each
project's `Pch.h`; the game's in `Engine/Source/EngineSwitches.h`),
runtime-level storage, and any agent-facing parsing together.

## See Also

- `../Threading/AGENTS.md` - thread-local buffers and context lifetime
