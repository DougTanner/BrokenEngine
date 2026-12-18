<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T15:13:53.352Z","dependsOn":[],"tier":3} -->
# Fix Concurrent Read-Write Race in LogWriteRingBuffers and LogTail

## Context

The wrapping log ring buffers have a reachable C++ data race between background
logging writers and main-thread agent `get_logs` reads:

- `common::Log` (`Common/Log/Log.h:159-193`) formats each line into a
  thread-local buffer and calls `LogWriteRingBuffers`
  (`Common/Log/Log.cpp:401-416`) on every logging thread.
- `LogWriteRingBuffers` reserves slots in the wrapping per-category ring
  (`gpcLogRingLines` / `gpiLogRingWritePositions`) and the wrapping
  cross-category agent ring (`gpcLogAgentLines` / `giLogAgentWritePosition`)
  through `LogAcquireLine<true>` (`Common/Log/Log.h:21-33`), which executes
  `riWritePosition.fetch_add(1, std::memory_order_relaxed)` (`:24`) and returns
  `rpcLines[iPosition % LINE_COUNT]` (`:32`) before copying bytes with
  non-atomic `std::memcpy` (`Common/Log/Log.cpp:409`).
- Main-thread agent command dispatch (`AgentCommandServer::Drain` at
  `Engine/Source/Agent/AgentCommandServer.cpp:270`, invoked from
  `GameBase::ServerUpdate` at `Engine/Source/GameBase.cpp:430-433` and the
  client main loop) serves `get_logs` via `CommandGetLogs` and
  `CollectLogLines` (`Engine/Source/Agent/AgentCommandsShared.cpp:64-96`,
  `114-150`).
- `CollectLogLines` calls `common::LogTail` (`Common/Log/Log.h:40-58`), which
  loads `riWritePosition` relaxed (`:44`), checks `pLine[0] != '\0'` (`:52`),
  and returns raw `const char*` pointers directly into the live ring arrays
  (`:54`). `CollectLogLines` then dereferences those mutable slots for
  `std::regex_search` (`:78`) and `std::string_view` / `std::string` copy
  (`:89-94`).

Two concurrent overlap windows exist under supported execution:

1. A writer increments `riWritePosition` before copying bytes, so `LogTail` can
   immediately observe the new index and expose a slot whose bytes are being
   overwritten concurrently (including mid-write non-NUL-terminated or torn
   bytes).
2. Because `LogTail` hands out raw pointers into mutable ring slots rather than
   copying stable lines into reader-owned storage, subsequent logging wraps can
   overwrite a slot after `LogTail` returns while `CollectLogLines` is still
   running regex matching or copying the string.

Active background logging actors exist in supported runs on both client and
server, including the server monitor worker
(`Engine/Source/Server/ServerMonitorHost.cpp:322`), the agent listener thread
(`Engine/Source/Agent/AgentCommandServer.cpp:157,165,200`), crash-report
posting (`Engine/Source/CrashReport.cpp:479,532`), and client background worker
threads. Under the repository's reachable-race rule, a reachable concurrency
race must be removed by construction rather than tolerated as a torn read.

This pre-existing race was surfaced during plan review of log-truncation work
and deferred to a dedicated follow-up Plan so wrapping-ring synchronization can
be designed and verified independently. The race is unchanged at baseline
`aea60e28803e1c8b8c2c39df8168a113a6e36bc8`.

## Design

Recommended design (author's recommendation; confirm against
`## Unresolved decisions` during Tier-3 plan review): give wrapping-ring slots
nonblocking per-slot atomic reader/writer ownership and change `LogTail` to
copy completed lines into caller-owned storage instead of returning pointers
into live ring slots.

Rationale and key mechanics of the recommended approach:

1. Keep `LogWriteRingBuffers` (`Common/Log/Log.cpp:401-416`) strictly lock-free
   (no blocking mutex or unbounded spin-wait) and allocation-free so logging
   remains safe during exception handling, static initialization/destruction,
   foreign-thread calls, and allocation-tracked loops
   (`Common/Log/AGENTS.md` `## Failure and Concurrency Rules`).
2. Pair each wrapping ring (`gpcLogRingLines[i]` and `gpcLogAgentLines`,
   `Common/Log/Log.h:94-98`) with a `constinit` array of per-slot atomic state
   counters (encoding writer-active vs. active reader count, verified
   `is_always_lock_free`).
3. On a wrapping write, acquire a slot with bounded nonblocking atomic CAS
   probes (advancing past any slot temporarily pinned by a reader or active
   writer, or dropping the ring copy if all probed slots are contended rather
   than blocking), copy the NUL-terminated line (`std::memcpy`) while holding
   exclusive writer ownership, and release writer ownership with
   `std::memory_order_release`.
4. Replace raw-pointer `LogTail` (`Common/Log/Log.h:40-58`) with a copy-out
   API invoked by `CollectLogLines`
   (`Engine/Source/Agent/AgentCommandsShared.cpp:64-96`). For each candidate
   slot in chronological order, atomically try to increment the reader count
   with `std::memory_order_acquire` only when no writer holds the slot; if a
   writer is active, skip the contended slot. While the read pin is held, copy
   the NUL-terminated line into reader-owned storage (for example, one
   reusable line buffer followed by regex filtering and retaining the last
   `iCount` matching `std::string`s, avoiding any `LINE_COUNT * kiLogBufferSize`
   stack array; `AgentCommandServer::Drain` already suppresses allocation
   tracking at `Engine/Source/Agent/AgentCommandServer.cpp:270`), then release
   the read pin with `std::memory_order_release`.
5. Keep crash-path `LogDumpBuffers` (`Common/Log/Log.cpp:418-434`) and
   `LogDump` (`Common/Log/Log.h:60-88`, called from `HandleException` at
   `Engine/Source/CrashReport.cpp:224`) strictly lock-free, allocation-free,
   and safe even if another thread crashed or froze while holding a slot's
   writer bit: `LogDump` must never wait on per-slot state and should keep
   best-effort crash-dump reads of non-empty slots (optionally skipping a slot
   known to have an active writer only if it cannot hide crash diagnostics, or
   reading best-effort without mutating atomic state).
6. Keep the non-wrapping freeze buffer (`spcLogGlobalLines` /
   `siLogGlobalWritePosition` at `Common/Log/Log.cpp:32-33`), which is read
   only by crash-path `LogDump<false>` (`Common/Log/Log.cpp:421`), untouched.

Exposure:

- Threading: changes synchronization and memory ordering on wrapping log ring
  buffers shared across all logging threads and main-thread `get_logs`.
- Allocation: `LogWriteRingBuffers` and `LogDump` stay allocation-free;
  `CollectLogLines` stays inside `AgentCommandServer::Drain`'s existing
  `ScopedSuppressAllocationTracking` scope.
- Build affinity: `Common/Log/Log.h` (included via `Common/Common.h` in every
  PCH) and `Common/Log/Log.cpp` compile into `BrokenEngineSandbox` Client and
  Server, `ModelViewer`, and `DataPacker`; `AgentCommandsShared.cpp` compiles
  into `BrokenEngineSandbox` Client and Server.
- Determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire protocol,
  and shaders: unaffected (log rings are diagnostic state excluded from
  simulation state, CRCs, saves, replays, and network/agent JSON framing).

## Unresolved decisions

### Wrapping-ring synchronization protocol

How should wrapping-ring writers and `LogTail` readers prevent C++23 data races
on slot bytes while keeping writes lock-free and allocation-free?

- **Option 1 (Recommended) — Nonblocking per-slot atomic reader/writer
  ownership with copy-out**: Each wrapping slot has a `constinit` atomic state
  tracking writer-active and reader-count bits. Writers claim an uncontended
  slot via bounded CAS probes (skipping a pinned slot rather than blocking) and
  copy with `std::memcpy`. `LogTail` acquires a nonblocking read pin per slot,
  copies the line into caller-owned storage before releasing the pin, and skips
  slots currently held by a writer.
  - Pros: Strictly data-race-free under the C++23 memory model while keeping
    fast `std::memcpy` payload copies; minimal static storage overhead (one
    atomic word per wrapping slot); writers and readers never block each other.
  - Cons: Under extreme ring wrap contention during `get_logs`, a writer skips
    a reader-pinned slot (advancing to another slot or dropping the ring entry)
    and a reader skips a slot mid-write; requires checking slot-ordering edge
    cases when writers probe past a pinned slot.
- **Option 2 — Atomic-word seqlock with writer slot claim and copy-out**: Store
  wrapping-slot payload bytes as atomic words paired with a per-slot monotonic
  atomic sequence counter. Writers claim exclusive odd sequence state via CAS,
  write payload words atomically, and publish the next even sequence with
  release semantics. `LogTail` reads sequence (even, acquire), copies atomic
  words into caller-owned storage, and validates that sequence is unchanged
  (skipping or bounded-retrying on mismatch).
  - Pros: Readers never force writers to skip or probe around pinned slots;
    strictly data-race-free under C++23 through atomic word operations.
  - Cons: Replaces `std::memcpy` with atomic word copy loops on every `LOG()`
    write and `LogTail` read; still requires writer-side slot exclusion when
    multiple writers wrap the full ring concurrently.

## Critical files

- `Common/Log/Log.h` — `LogAcquireLine`, `LogTail`, `LogDump`, wrapping ring
  storage (`gpcLogRingLines`, `gpiLogRingWritePositions`, `gpcLogAgentLines`,
  `giLogAgentWritePosition`), and any per-slot atomic state declarations
- `Common/Log/Log.cpp` — `LogWriteRingBuffers`, `LogDumpBuffers`
- `Engine/Source/Agent/AgentCommandsShared.cpp` — `CollectLogLines`,
  `CommandGetLogs`

## In scope

- Adding nonblocking, data-race-free synchronization to the wrapping log ring
  buffers (`gpcLogRingLines` and `gpcLogAgentLines`) in `Common/Log/Log.h` and
  `Common/Log/Log.cpp` (`LogAcquireLine`, `LogWriteRingBuffers`, and wrapping
  ring state).
- Updating `common::LogTail` (`Common/Log/Log.h`) and its only caller
  `CollectLogLines` / `CommandGetLogs`
  (`Engine/Source/Agent/AgentCommandsShared.cpp`) so `get_logs` copies stable
  lines out of wrapping rings before regex filtering and JSON array assembly.
- Updating `LogDump` / `LogDumpBuffers` (`Common/Log/Log.h`,
  `Common/Log/Log.cpp`) only as required by the chosen wrapping-ring
  representation while preserving crash-path lock-freedom, allocation-freedom,
  and safety against crashed writers.
- Updating the `LogTail` comment (`Common/Log/Log.h:35-39`) and
  `Common/Log/AGENTS.md` if the documented ring concurrency contract changes.

## Out of scope

- Changing the non-wrapping crash-dump global buffer (`spcLogGlobalLines` /
  `siLogGlobalWritePosition` in `Common/Log/Log.cpp:32-33`), which has no
  concurrent runtime reader.
- Changing `LogWrite`, `ScopedAsyncLogSink`, `sLogMutex`, file/stdout/debugger
  sinks, or `common::Log` UTF-8 boundary truncation.
- Changing `common::kiLogBufferSize`, `kiRingBufferLineCount`,
  `kiAgentBufferLineCount`, or `kiGlobalBufferLineCount`.
- Changing `AgentCommandServer` framing, JSON schema, or adding a new harness
  command solely to stress-test ring contention.

## Acceptance criteria

1. **Data-race freedom and ordering (code inspection)**: Tracing
   `LogWriteRingBuffers`, `LogAcquireLine`, `LogTail`, and `CollectLogLines`
   confirms zero concurrent non-atomic reads and writes on any wrapping-ring
   slot byte under C++23, proper acquire/release ordering for payload
   visibility, no raw pointers into live ring storage escaping `LogTail`, and
   bounded stack usage in `CollectLogLines`.
2. **Lock-free, allocation-free write and crash paths (code inspection)**:
   Tracing `LogWriteRingBuffers` and `LogDump` / `LogDumpBuffers` confirms zero
   blocking mutexes, zero unbounded spin loops, zero heap allocations,
   `constinit` / `is_always_lock_free` static atomic metadata safe during
   static init/destruction, and crash-path safety if another thread crashed
   mid-write.
3. **Live `get_logs` behavior (`/agent-harness`)**: Launch
   `BrokenEngineSandboxServer` (`Debug|x64`, Shared data) via `/agent-harness`
   (no prior reproducer run recorded for the race itself; verify normal and
   filtered live tail behavior). Run `get_logs` unfiltered (`{"count":20}`),
   category-filtered (`{"category":"Network","count":20}`), and regex-filtered
   (`{"pattern":".+","count":20}`) while server activity emits logs, then
   `ping`. All commands return `ok: true` with chronologically ordered,
   complete lines and no crash or hang.
4. **Cross-target builds (`/compile`)**: `BrokenEngineSandbox` Client and
   Server (`Debug|x64`, `Profile|x64`), `ModelViewer` (`Debug|x64`), and
   `DataPacker` (`Release|x64`) all compile with zero errors.

## Notes

- Risk tier: **Tier 3** (`.agents/references/risk-tiers.md`). Triggers:
  (1) threading surface — changes concurrent access and synchronization on
  shared wrapping log ring buffers; (2) cross-subsystem change spanning
  `Common/Log` and `Engine/Source/Agent`.
- Repository invariants to preserve (`Common/Log/AGENTS.md`
  `## Failure and Concurrency Rules`, `Engine/Source/AGENTS.md`
  `## Crash Reporting`): ring writes stay lock-free and allocation-free, and
  crash-path `LogDump` stays safe during exception handling and heap
  corruption.
