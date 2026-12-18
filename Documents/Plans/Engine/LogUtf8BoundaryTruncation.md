<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-18T00:10:51.553Z","dependsOn":[],"tier":2} -->
# Trim Incomplete Trailing UTF-8 Sequences on Truncated Log Lines

## Context

`common::Log` (`Common/Log/Log.h:158-182`) formats each log line into a fixed
buffer reserving two bytes for `'\n'` and `'\0'`
(`pEnd = pLogBuffer + kiLogBufferSize - 2` at `Common/Log/Log.h:162`, with
`common::kiLogBufferSize` owned by `Common/Threading/ThreadLocal.h:31`). At
`Common/Log/Log.h:173-174`, `std::format_to_n(pWrite, pEnd - pWrite, ...)`
truncates at raw byte count `pEnd - pWrite` without checking UTF-8 code-point
boundaries. When a formatted line containing multi-byte UTF-8 text exceeds
`pEnd - pWrite` and the byte boundary lands inside a 2-, 3-, or 4-byte UTF-8
sequence, `common::Log` appends `'\n'` and `'\0'` (`Common/Log/Log.h:176-177`)
and publishes the invalid trailing byte sequence into every ring buffer
(`LogWriteRingBuffers` at `Common/Log/Log.cpp:395-410`) and sink (`LogWrite` at
`Common/Log/Log.cpp:335-393`).

This breaks strict UTF-8 consumers — concretely, the agent `get_logs` command.
`CollectLogLines` (`Engine/Source/Agent/AgentCommandsShared.cpp:89-95`, called
by `CommandGetLogs` at `:114`) strips only the trailing `'\n'` and inserts the
truncated bytes into `rLines`. `AgentCommandServer::Drain`
(`Engine/Source/Agent/AgentCommandServer.cpp:389-411`) calls
`PublishResponse` (`:411`) outside the command handler's `try`/`catch` block
(`:389-407`), and `PublishResponse` (`:423`) serializes the envelope with
`response.dump()`. `nlohmann::json::dump()` defaults to
`error_handler_t::strict` and throws `nlohmann::json::type_error`
(`invalid_utf8`) on an incomplete trailing UTF-8 sequence
(`ThirdParty/json/single_include/nlohmann/json.hpp:28921-28937,32812-32815`),
which escapes `Drain` into `MainThread`'s top-level exception handler
(`Engine/Source/Main.cpp:510-517`) and terminates the process with crash
reporting.

The failure is reachable on existing server paths: `AgentCommandServer` accepts
request payloads up to `kiMaximumRequestBytes`
(`Engine/Source/Agent/AgentCommandServer.h:70`), and `BareFilenameParameter`
(`Engine/Source/Agent/AgentCommandsServerGeneric.cpp:52-73`) admits long
multi-byte UTF-8 bare filenames for `save` (`:143-151`) and `load` (`:153-160`).
When the oversized filename fails to open in `FileManager::WriteFileAtomically`
(`Engine/Source/File/FileManager.h:214`, via `ServerSaveLoad::ServerSave` at
`Engine/Source/File/ServerSaveLoad.cpp:23` and `WriteGridSave` at
`Engine/Source/File/GridSave.cpp:19`) or `ReadGridSave`
(`Engine/Source/File/GridSave.cpp:58`, via `ServerSaveLoad::ServerLoad` at
`Engine/Source/File/ServerSaveLoad.cpp:33`), the formatted log line exceeds
`kiLogBufferSize - 2` bytes, truncates mid-codepoint, and crashes the server on
the next `get_logs` query.

Originating gap: discovered during adversarial review of diagnostic UTF-8 path
formatting and deferred as a pre-existing `Common/Log/Log.h` defect (already
reachable on baseline with `std::setlocale(LC_ALL, "en_US.utf8")` at
`Engine/Source/Ui/LocalizationBase.cpp:289` and existing UTF-8 path logs such
as `Engine/Source/File/GridSave.cpp:58`). The originating review verified this
path statically and did not record a live `/agent-harness` reproduction run.

## Design

Recommended design (author's recommendation; the claiming session's plan review
may revise it):

1. Add a small, allocation-free helper declared in `Common/Log/Log.h` (beside
   `LogPrefix`) and defined in `Common/Log/Log.cpp` — for example,
   `char* TrimIncompleteTrailingUtf8(char* pStart, char* pEnd)` — so the
   trimming logic is not duplicated across every `common::Log<...>` template
   instantiation.
2. In `common::Log` (`Common/Log/Log.h:173-175`), record `pFormatStart = pWrite`
   and `iAvailable = pEnd - pWrite` before calling `std::format_to_n`. Only
   when truncation occurred (`formatResult.size > iAvailable`), call
   `pWrite = TrimIncompleteTrailingUtf8(pFormatStart, pWrite)` before writing
   `'\n'` and `'\0'`. Checking `formatResult.size > iAvailable` keeps the
   untruncated fast path to one comparison and avoids altering non-truncated
   lines.
3. Implement `TrimIncompleteTrailingUtf8(char* pStart, char* pEnd)` as an O(1)
   backward scan of at most four bytes bounded by `pStart` (`LogPrefix` at
   `Common/Log/Log.cpp:280-333` and `kpcTempPrefix` at `Common/Log/Log.h:167`
   emit ASCII only, so `pStart` is always on a UTF-8 boundary):
   - If `pEnd <= pStart`, return `pEnd`.
   - If the last byte is ASCII (`(byte & 0x80) == 0`), return `pEnd`.
   - Walk backward over trailing UTF-8 continuation bytes
     (`(byte & 0xC0) == 0x80`), inspecting at most three continuation bytes
     without stepping past `pStart`.
   - Inspect the preceding non-continuation byte `pLead`:
     - If `(lead & 0xE0) == 0xC0`, expected code-point length is 2 bytes.
     - If `(lead & 0xF0) == 0xE0`, expected code-point length is 3 bytes.
     - If `(lead & 0xF8) == 0xF0`, expected code-point length is 4 bytes.
     - Otherwise (not a valid UTF-8 lead byte, or `pStart` reached while still
       on continuation bytes), return `pEnd` unchanged.
   - If `pEnd - pLead < iExpectedLength`, the trailing sequence was split by
     truncation; return `pLead`. Otherwise the final code point landed cleanly
     on `pEnd`; return `pEnd`.
4. Rationale for fixing in `Common/Log` rather than relaxing
   `nlohmann::json::dump()` in `AgentCommandServer::PublishResponse`: fixing
   truncation at the producer keeps every log sink and ring buffer
   (`gpcLogRingLines`, `spcLogGlobalLines`, `gpcLogAgentLines`, file sink, and
   `stdout`) valid UTF-8 instead of masking broken bytes only in JSON
   serialization.

Exposure:

- Runtime/allocation/threading: runs solely on the calling thread's private
  log buffer (`gpThreadLocal->mpLogBuffer` or `GetLogFallbackBuffer()`) before
  ring-buffer publication or sink locking; zero heap allocations, lock-free,
  and safe during exception handling, static initialization/destruction, and
  foreign-thread fallback logging (`Common/Log/AGENTS.md`).
- Determinism/CRC, serialization/`.pack`/`kiVersion`, replay, wire, shaders:
  no exposure (`common::Log` does not feed simulation state, CRC, network
  packets, or packed data, and `common::kiLogBufferSize` is unchanged).
- Build affinity: `Common/Log/Log.h` is aggregated via `Common/Common.h` and
  `Common/Log/Log.cpp` is compiled by all four PCH-backed targets:
  `BrokenEngineSandbox` Client, `BrokenEngineSandboxServer`, `ModelViewer`, and
  `DataPacker`.

## Critical files

- `Common/Log/Log.h` — `common::Log(...)` (`:158-182`) and declaration of the
  UTF-8 trim helper beside `LogPrefix` (`:142`)
- `Common/Log/Log.cpp` — definition of the UTF-8 trim helper

## In scope

- Adding the UTF-8 boundary-trimming helper declared in `Common/Log/Log.h` and
  defined in `Common/Log/Log.cpp`.
- Invoking that helper in `common::Log(...)` (`Common/Log/Log.h:173-175`) when
  `std::format_to_n` truncates (`formatResult.size > iAvailable`) so the
  published line never ends with an incomplete trailing UTF-8 sequence.

## Out of scope

- Changing `common::kiLogBufferSize` (`Common/Threading/ThreadLocal.h:31`) or
  log ring buffer capacities (`Common/Log/Log.h:89-91`).
- Changing `AgentCommandServer::PublishResponse`
  (`Engine/Source/Agent/AgentCommandServer.cpp:421-432`), `CollectLogLines`
  (`Engine/Source/Agent/AgentCommandsShared.cpp:89-95`), or
  `BareFilenameParameter`
  (`Engine/Source/Agent/AgentCommandsServerGeneric.cpp:52-73`).
- Changing `EmitDebugString` chunking (`Common/Log/Log.cpp:59-81`) or
  `EnableLogFile`'s warning call (`Common/Log/Log.cpp:182`).
- Sanitizing invalid UTF-8 bytes supplied by callers in untruncated log lines.

## Acceptance criteria

1. Code inspection: `common::Log(...)` (`Common/Log/Log.h`) trims an
   incomplete trailing UTF-8 sequence when `formatResult.size > iAvailable`
   without allocating, locking, or reading before `pFormatStart`; trace
   confirming complete 1-, 2-, 3-, and 4-byte UTF-8 endings remain intact,
   while truncated 2-byte (1 byte left), 3-byte (1 or 2 bytes left), and 4-byte
   (1, 2, or 3 bytes left) endings trim back to the lead byte before `'\n'` and
   `'\0'`.
2. Live `/agent-harness` verification on `BrokenEngineSandboxServer`: the
   originating evidence recorded no prior live run, so the executing session
   verifies red-before-fix and green-after-fix using `/agent-harness` with
   `BrokenEngineSandboxServer`: issue three `save` commands with bare filenames
   made of 0, 1, and 2 leading `'a'` characters followed by enough repetitions
   of a 3-byte UTF-8 character (for example `U+6F22`, exceeding
   `kiLogBufferSize` bytes, so at least one alignment cuts mid-codepoint
   regardless of the `[Tick: N] ` prefix length), then issue `get_logs` and
   `ping`. Expected: before the fix, `get_logs` triggers the `response.dump()`
   `invalid_utf8` crash; after the fix, `get_logs` succeeds with valid JSON
   containing the truncated log lines and `ping` confirms the server stays
   alive.
3. Builds: `/compile` succeeds with zero errors for `BrokenEngineSandbox`
   Client and Server (`Debug|x64`, `Profile|x64`), `ModelViewer` (`Debug|x64`),
   and `DataPacker` (`Release|x64`).

## Notes

- Tier 2, trigger: scoped runtime behavior change confined to a single
  subsystem (`Common/Log/`) with no determinism/CRC, wire/protocol,
  serialization/data-layout, save/replay, threading, trust-boundary, or
  build/bootstrap exposure.
