<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T19:00:43.968Z","dependsOn":[],"tier":1} -->
# Correct two texts about the login time limit

## Context

`Server::RemoveDisconnectedClients` (`Engine/Source/Network/Server/Server.cpp`)
disconnects a client that is not accepted within `kHandshakeTimeout`. Two texts
about that limit need a correction. Neither changes what the server does. A
review of the change that added the limit found both, and they were accepted as
separate follow-up work.

- The comment in `Server::Receive` (`Server.cpp:342`), above the disconnect of a
  wrong-size Hello, says a mismatched client otherwise "waits for
  kHandshakeTimeout after one strike". That is false. The age is
  `mPreviousPollEnd - rClient.connectTime` (`Server.cpp:544`), and
  `Server::Connect` sets `connectTime`, so the limit runs from the connect event
  and not from the strike. `Documents/C++StyleGuide.txt` rule 64 requires every
  statement in a comment to be true.
- The first bullet of `Engine/Source/Network/Server/AGENTS.md`
  `## Session Invariants` ends its sentence about the limit with "so a Hello
  handled in that poll counts even after a server stall". The comment in
  `Server::RemoveDisconnectedClients` (`Server.cpp:543`) already gives that
  reason. Root `AGENTS.md` `## Directives` keeps each fact in one place and
  leaves local reasons to code comments.

## Design

The author's recommendation:

- Change the `Server::Receive` comment to: "Disconnect an unhandshaken
  wrong-size Hello immediately; otherwise a mismatched client waits until
  kHandshakeTimeout has passed since its connect event."
- In the `AGENTS.md` bullet, remove the clause that starts with "so a Hello
  handled in that poll" and end the sentence after "only after that poll's
  packets". The limit and the order of the check stay, because they are the
  invariant. Rewrap only that bullet.
- Leave the comment in `Server::RemoveDisconnectedClients` as it is. It is then
  the only place that gives the reason.

## Critical files

- `Engine/Source/Network/Server/Server.cpp`
- `Engine/Source/Network/Server/AGENTS.md`

## In scope

- The one comment above the wrong-size Hello disconnect in `Server::Receive`.
- The sentence about `kHandshakeTimeout` in the first bullet of
  `Engine/Source/Network/Server/AGENTS.md` `## Session Invariants`.

## Out of scope

- Any code, including the limit, its value, and when it is checked.
- Every other comment in `Server.cpp` and every other sentence in that
  `AGENTS.md`.

## Notes

- Tier 1 (`.agents/references/risk-tiers.md`): documentation only, with no
  behavior, signature, or invariant change.
- No determinism, protocol, save, replay, threading, or build exposure. The diff
  is decisive, so no live run is needed.
