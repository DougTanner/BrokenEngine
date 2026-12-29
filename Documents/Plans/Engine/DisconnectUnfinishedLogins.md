<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T14:50:02.088Z","dependsOn":[],"tier":2} -->
# Disconnect clients that connect but never log in

## Context

A client that opens a connection and never completes the login can keep it for
as long as it likes.

- `Server::Connect` (`Engine/Source/Network/Server/Server.cpp`) adds a
  `ClientConnection` with `bHandshakeComplete` false. No later code compares its
  age with any limit. ENet's own timeout does not help, because a program that
  keeps answering ENet stays connected.
- The server has 64 places (`enet_host_create` in the `Server` constructor), so
  one computer can fill them all and keep every player out.

This was found by reading the code; no attack was run. It matters before the
server is open to the public. The gap existed before the planned login work, and
the user has made no decision about it.

## Design

The author's recommendation:

- Store the connect time in `ClientConnection` in `Server::Connect`, from
  `std::chrono::steady_clock`.
- At the end of each `Server::Poll`, disconnect every connected client whose
  `bHandshakeComplete` is still false after a named limit of about 10 seconds.
  Use `enet_peer_disconnect`, as `RecordContractViolation` does, and let the
  existing cleanup remove the record. Log one line per client.
- Checking after the packets of that poll have been handled means a login that
  waited while the server was stalled is still accepted.
- Test only `bHandshakeComplete`. It stays false until the server accepts the
  login, so the limit also covers a login that takes more steps.

A client sends its Hello as soon as it is connected, so 10 seconds leaves far
more time than an honest login needs.

## Critical files

- `Engine/Source/Network/Server/Server.cpp`
- `Engine/Source/Network/Server/Server.h`

## In scope

- The connect time in `ClientConnection`, set in `Server::Connect`.
- The check at the end of `Server::Poll`, and its named limit.
- One sentence in `Engine/Source/Network/Server/AGENTS.md`
  `## Session Invariants`.

## Out of scope

- The login messages and what they prove.
- A limit on connections per address, and the number of places. One computer can
  still fill the server with connections that do log in.
- ENet's timeout settings.
- Time limits for logged-in players.

## Acceptance criteria

1. A client that connects and never sends a Hello is disconnected shortly after
   the limit, and its place is free again.
2. A normal client connects and stays connected well past the limit, also when
   the build has network simulation enabled.

No recorded run shows the fault. For criterion 1, use `/agent-harness` with a
client built with a temporary local edit that skips `Client::SendHello`: before
the change it stays connected past the limit, and after the change the server
log shows the disconnect. Remove the edit afterwards.

## Notes

- Tier 2 (`.agents/references/risk-tiers.md`): it adds one check inside the
  server's existing connection boundary, and the packet format and what the
  server trusts stay the same.
- No protocol, save, replay, CRC or threading exposure. `Server::Poll` is
  main-thread only.
