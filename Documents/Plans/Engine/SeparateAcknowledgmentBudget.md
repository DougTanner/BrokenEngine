<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T23:13:40.664Z","dependsOn":[],"tier":3} -->
# Keep Queued Acknowledgments From Dropping Player Requests

## Context

After the server stops polling for several seconds, the acknowledgments a
legitimate client kept sending use up that client's inbound budget. A player's
request queued behind them is then dropped with no reply, and a control waiting
for the answer can stay disabled.

How it happens, proven by reading the code and not yet observed at runtime:

- `Client::SendAcknowledgement` (`Engine/Source/Network/Client/Client.cpp:910`)
  sends one acknowledgment per tick interval, also while the server is stalled.
- All of them drain into one budget window, because `Server::Poll` resets
  `iTickPacketCount` and `iTickByteCount` only at `ServerPollMode::kUpdateStart`
  (`Engine/Source/Network/Server/Server.cpp:205`).
- Gate 2 of `Server::Receive` (`Server.cpp:352`) charges acknowledgments and
  requests to the same `kiMaximumClientPacketsPerTick` and
  `kiMaximumClientInboundBytesPerTick`. Past either limit it returns for every
  packet type that is not exempt. The stall grace
  (`mBudgetGraceDeadline`, `Server.cpp:223`) only stops the violation from being
  counted; the packet is still dropped.
- ENet has already acknowledged a reliable request when gate 2 drops it, so the
  client never sends it again. `ClientSessionRuntime::SendGameRequest` has no
  retry.
- `engine::NetworkUiControl::Update` (`Engine/Source/Ui/NetworkUiControl.h:18`)
  clears a pending mark only when the watched state changes. TestGame's
  create-fleet button watches the fleet count
  (`Projects/TestGame/Source/Ui/Screens/HudScreen.cpp:234`, `:266`), so a dropped
  request leaves it disabled until the fleet count changes or
  `FleetSelection::Clear` runs. The other fleet controls wait for a fleet sync or
  a changed fleet setting in the same way (`HudScreen.cpp:280`, `:379`, `:453`).

A connected client can reach this. The comment on `kBudgetStallGrace`
(`Server.cpp:26`) puts the shortest budget-crossing stall at about 4.6 s, which
is the byte limit with every coordinate slot active. With few slots the packet
limit is crossed first, after about 8 s. ENet's defaults, which the engine does
not change, disconnect a peer no earlier than 5 s after an unanswered reliable
send, and later on many round-trip times because the sixth send must also have
expired.

`Documents/Architecture/Network.md` `## Client → Server Contract` says such a
burst "costs a legitimate client nothing", and that the budget "tolerates" it.
Both are false for a request behind the acknowledgments. This Plan trusts that
documented intent over the current code.

## Design

Recommended: give acknowledgment streams their own per-update budget, so they
cannot use up the one that requests need.

1. In `ClientConnection`, keep a second packet count and byte count for
   `PacketType::kClientAcknowledgmentStream`. `Server::Poll` resets both pairs at
   `ServerPollMode::kUpdateStart`.
2. In gate 2 of `Server::Receive`, charge an acknowledgment stream to its own
   pair and every other non-exempt packet to the existing pair. Both pairs use
   the existing limits, the existing first-crossing violation, and the existing
   stall grace. Write the check once for both pairs.
3. Correct the comments and the contract text that describe one shared budget.

Why this is recommended:

- The stall backlog is acknowledgments, and losing some of them is harmless:
  gate 5 already drops them silently above their per-type cap, and later ones
  carry the current state.
- An acknowledgment flood outside the stall grace still counts violations and
  still disconnects. Exempting acknowledgments from gate 2 would lose that,
  because their per-type cap counts none.
- Admitting every packet during the stall grace would leave a client's parse and
  queue work unlimited for that time.
- Exempting game packets from gate 2 would let a flood fill
  `mDeferredClientPackets`, because their size and per-type checks run only at
  the deferred drain.
- A timeout or resend in `NetworkUiControl` would treat only the symptom, and a
  repeated create or spawn request is not safe to apply twice.

## Critical files

- `Engine/Source/Network/Server/Server.cpp`
- `Engine/Source/Network/Server/Server.h`
- `Engine/Source/Network/NetworkProtocol.h`
- `Documents/Architecture/Network.md`

## In scope

- `Server.h`: the per-update budget counters of `ClientConnection`.
- `Server.cpp`: the budget reset and its comments in `Server::Poll`, and gate 2
  and its comment in `Server::Receive`.
- `NetworkProtocol.h`: the comments on `kiMaximumClientPacketsPerTick` and
  `kiMaximumClientInboundBytesPerTick`.
- `Network.md` `## Client → Server Contract`: gate 2, the per-update reset, and
  the acknowledgment cadence item.

## Out of scope

- The values of the limits, the stall grace, the per-type caps, and the
  violation counts.
- The existing gate 2 exemptions, and gates 1 and 3 to 5.
- `NetworkUiControl`, the TestGame screens, and any client retry or timeout.
- Packet layouts, `kiProtocolVersion`, and `game::kiGameProtocolVersion`.
- ENet timeouts, and the cause of any server stall.

## Risk triggers and invariants

Tier 3: the change alters which client packets the server admits, at the
client-to-server trust boundary.

- Every packet of every client stays bounded per update window, by packet count
  and by bytes, except the existing exemptions.
- A sustained flood outside the stall grace still disconnects the client,
  whether it is made of acknowledgments, of other packets, or of both.
- Both polls of one update share one window.
- No wire, determinism, CRC, save, or replay change.

## Acceptance criteria

1. After a server stall whose queued acknowledgments exceed the packet limit or
   the byte limit, a game request sent during the stall by a client that stays
   connected is handled, and the control waiting on it becomes usable again.
2. That stall records no violation for the client.
3. Reading gate 2 shows that a flood of acknowledgments alone, and a flood of
   other packets alone, each still record a violation per crossed limit per
   window outside the stall grace.
4. TestGame client and server build.

The supplied evidence records no harness setup for criteria 1 and 2. A suggested
one: in a build that is not kept, lower the limits so that a stall of about 2 s
crosses them, suspend the server process for that long, press the TestGame
create-fleet button meanwhile, then resume the server. Confirm first that the
unfixed code drops the request under the same setup.

## Notes

- Origin: a review finding, outside the scope of the change under review. The
  code above predates that change.
