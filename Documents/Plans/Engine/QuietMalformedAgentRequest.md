<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T12:54:53.411Z","dependsOn":[],"tier":2} -->
# Keep a malformed agent request out of the crash log

## Context

A request on the agent command channel that is not valid JSON is a handled
error: `AgentCommandServer::ServeConnection` catches the parse exception and
`Drain` answers `{"id":null,"ok":false,"error":"malformed JSON"}`. The client
log nevertheless records a full exception report for it: `Vectored exception:
0xE06D7363`, a callstack through `ServeConnection`, and a `DEBUG_BREAK at`
line. `/agent-harness` searches each role's log for `DEBUG_BREAK at`, so a
criterion that requires no hits fails because of a typo in a request.

Root cause, confirmed from source and a live run at `5167d482d`:

- `ServeConnection` calls `nlohmann::json::parse(payload)`
  (`Engine/Source/Agent/AgentCommandServer.cpp:226`) with no
  `common::ScopedExpectedThrows` in scope.
- The vectored exception handler in `Common/Determinism.cpp:147-168` runs before
  any `catch`, and skips the callstack and `DEBUG_BREAK()` for a C++ throw only
  while `giExpectedThrowDepth` is above zero on the throwing thread.
- In the live run each malformed request added exactly one report, naming
  `ServeConnection` line 226, and each valid request added none.

The report is not intended. Nothing in the code or in
`Engine/Source/Agent/AGENTS.md` asks for one, and both other throwing paths of
this file (lines 322 and 403) already use the guard, with a comment calling
validation throws "a designed error path". The caller still learns of the
mistake from the reply.

This predates the work during which it was found, which changed nothing under
`Engine/Source/Agent` or `Common`.

## Design

Recommended: declare a `common::ScopedExpectedThrows` as the first statement of
the existing `try` block around the parse, as the two other sites in the file
do. The counter is `thread_local`, so the guard affects only the listener
thread, and the `try` block holds nothing but the parse and one assignment.

Tier 2 trigger: changes the runtime behavior of one subsystem, namely what the
agent command channel writes to the log. No determinism/CRC, wire,
serialization, `.pack`, `kiVersion`, save, replay, threading, or trust-boundary
surface changes.

## Critical files

- `Engine/Source/Agent/AgentCommandServer.cpp`

## In scope

- The `try` block around `nlohmann::json::parse` in
  `AgentCommandServer::ServeConnection`.

## Out of scope

- The `malformed JSON` reply and every other reply of the channel.
- The vectored exception handler, `ScopedExpectedThrows`, and its other users.
- The `/agent-harness` log check.

## Acceptance criteria

1. A malformed request is still answered `malformed JSON`, adds no `Vectored
   exception` or `DEBUG_BREAK at` line to the client log, and the next valid
   request on the channel succeeds.
2. The BrokenEngineSandbox client and server and ModelViewer build.

## Notes

- Setup that reproduced the report: launch the BrokenEngineSandbox server, then
  the client, through `/agent-harness`; send the client `window_state`; send a
  valid `dump_render_target` with
  `{"name":"SmokeOne","raw":true,"path":"<path with forward slashes>"}`; then
  send the same request with single, unescaped backslashes in `path`. Count
  `DEBUG_BREAK at` in the client log before and after each request.
