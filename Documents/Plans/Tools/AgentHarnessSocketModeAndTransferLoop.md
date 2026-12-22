<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T17:24:21.508Z","dependsOn":[],"tier":2} -->
# Simplify AgentHarness socket mode and transfer loops

## Context

A review of `Tools/AgentHarness` found two pieces of redundant socket code, both
confirmed in the source at commit `499addef0`. The unmet criteria are KISS and
DRY in root `AGENTS.md` `## Directives`. Neither gives a wrong result today.

### 1. Nonblocking mode is undone and set again

`ConnectWithTimeout` (`AgentHarness.cpp:313-352`) makes the socket nonblocking
before `connect`, then restores blocking mode when the connection succeeds
(`:350-351`). Its only caller, `ExchangeFramedSocketCommand`, immediately makes
the same socket nonblocking again (`:542-547`). Nothing uses the socket while it
is blocking. A failure to restore blocking mode also discards a good connection
and retries.

A successful `connect` does not reset the mode, so the first call is enough.
Microsoft documents `FIONBIO` as enabling the mode with a nonzero value and
disabling it with zero, and does not list `connect` among the calls that change
it
(<https://learn.microsoft.com/en-us/windows/win32/winsock/winsock-ioctls>). That
`connect` leaves the mode alone is inferred from this, not stated in one
sentence.

### 2. Two copies of the transfer loop

`SendAll` (`:233-263`) and `ReceiveAll` (`:265-295`) are the same loop. Apart
from the function name, they differ only in the constness of the span, the
readiness direction, and the `send` or `recv` call. The rules for partial
progress, deadline renewal, heartbeat refresh, and retry after `WSAEWOULDBLOCK`
are written twice, so each change to them needs two equal edits.

## Design

1. Set nonblocking mode once on each created socket, before `connect`, and never
   restore blocking mode. Remove the second `FIONBIO` call and its error
   message, which can then no longer occur.
2. Keep one implementation of the transfer rules, used for both directions. The
   executing session chooses its shape.

Risk trigger: Tier 2. The change is meant to preserve behavior, but it rewrites
the loop that enforces the deadline and harness ownership rules in
`Tools/AgentHarness/AGENTS.md`, and Tier 1 excludes invariant exposure. The wire
format, threading, and trust boundaries do not change, so Tier 3 does not apply.

## Critical files

- `Tools/AgentHarness/AgentHarness.cpp`

## In scope

- The blocking-mode restore at the end of `ConnectWithTimeout`.
- The `FIONBIO` block after the connect loop in `ExchangeFramedSocketCommand`.
- `SendAll`, `ReceiveAll`, and their four call sites in
  `ExchangeFramedSocketCommand`.

## Out of scope

- Connect timeout rounding, attempt length, and the connect retry loop.
- `WaitForSocketReadiness`, `CheckDeadlineAndRefreshHeartbeatAfterNoProgress`,
  `RefreshHeartbeatIfDue`, and `FailSocketOperation`.
- Message framing, size limits, command-line options, and exit codes.

## Acceptance criteria

- `AgentHarness.cpp` calls `ioctlsocket` with `FIONBIO` in one place, before
  `connect`, and never with zero.
- The transfer loop exists once. Partial progress renews the deadline. Without
  progress, the deadline is checked first, then the heartbeat; after both pass,
  `WSAEWOULDBLOCK` retries, and any other error or a closed peer is a transport
  failure.
- The socket error is still read directly after the failed call, before the
  heartbeat refresh can overwrite it.
- Send and receive failures print the same messages and exit `1` as before.
- AgentHarness builds, and the built candidate completes one command against a
  running game through `/agent-harness`. The review was by source reading only,
  so no reproducing harness setup is recorded.
- Against a loopback listener that accepts and never replies, the candidate
  exits `1` with `no response (timed out or peer closed)` after about
  `--timeout-ms`.

## Notes

- Build and test a candidate through `/compile`; a linked worktree never writes
  the provisioned AgentHarness output.
- The two parts do not depend on each other.
