<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T23:15:30.948Z","dependsOn":[],"tier":3} -->
# Stop Counting Map Marker Requests Against Honest Clients After a Server Stall

## Context

While TestGame's map is open, the client asks the server for the fleet markers
once per second by itself. When the server stops polling for a few seconds, the
queued requests arrive together, and those above the per-type cap count as
too-fast violations against a client that did nothing wrong.

How it happens, proven by reading the code and not yet observed at runtime:

- `ClientSession::ProcessReceivedGamePackets`
  (`Projects/TestGame/Source/Network/Client/ClientSession.cpp:129`) sends
  `kClientMapFleetMarkersRequest` every `kMapFleetMarkersRequestInterval` of
  wall-clock time. It does not wait for a reply, so it keeps sending while the
  server is stalled.
- `ClientSessionRuntime::SendGameRequest`
  (`Engine/Source/Network/Client/ClientSessionRuntime.h:55`) sends it on the
  reliable channel, so every queued request arrives.
- They all fall into one cap window, because `Server::Poll`
  (`Engine/Source/Network/Server/Server.cpp:205`) resets `puiTickTypeCounts`
  only at `ServerPollMode::kUpdateStart`.
- The marker row in `GetGamePacketContract`
  (`Projects/TestGame/Source/Network/GamePacketType.h:32`) allows two requests
  per window and leaves `bOverCapCountsViolation` at its default, which is true.
  `Server::AdmitGamePacket` (`Server.cpp:630`) therefore records one violation
  for each request above two.
- The stall grace, `mBudgetGraceDeadline`, is read only in gate 2 of
  `Server::Receive` (`Server.cpp:359`, `:370`), so it does not cover this cap.

A stall of just over two seconds can already queue three requests, and one of
three seconds or more always does. A single stall short enough for ENet to keep
a fast connection costs a few violations, not the whole
`kiRateViolationDisconnectCount`. They add up over repeated stalls, because
only one is forgiven per `kRateViolationDecayInterval`, so several such stalls
close together can disconnect the player.

`Documents/Architecture/Network.md` `## Client → Server Contract` says that
legitimate clients' "automatic traffic" produces "zero too-fast strikes at every
allowed timescale", and lists only actions of a person as honest sources. This
Plan trusts that documented intent over the current code.

## Design

Recommended: set `.bOverCapCountsViolation = false` on the
`kClientMapFleetMarkersRequest` row, as the `kClientAcknowledgmentStream` row in
`Engine/Source/Network/NetworkProtocol.h` already does for the other packet the
client sends on a timer. Extend the comment above the row with the reason, and
set the row's Over-cap column in `Network.md` to silent.

Why this is recommended:

- Dropping the extra requests loses nothing. Each reply is the full marker list,
  so the two admitted requests already bring the map up to date.
- A flood is still stopped. Requests above the cap are dropped before any reply
  is built, and gate 2 counts every one of them and still records a violation
  when the packet or byte budget is crossed.
- Raising the cap would only move the stall length at which this happens.
- Applying the stall grace to every per-type cap would also change the outcome
  for actions of a person, which the contract text accepts as honest sources.
- Making the client wait for a reply before it asks again would need a timeout,
  because the reply travels on an unreliable channel.

## Critical files

- `Projects/TestGame/Source/Network/GamePacketType.h`
- `Documents/Architecture/Network.md`

## In scope

- `GetGamePacketContract`: the `kClientMapFleetMarkersRequest` row and its
  comment.
- `Network.md` `## Client → Server Contract`: the Over-cap column of the
  `kClientMapFleetMarkersRequest` row in the contract table.

## Out of scope

- The value of the cap, every other contract row, and the violation counts and
  decay.
- `Server::AdmitGamePacket`, gate 2, and the stall grace.
- The client's request timer, and the marker request's channel and reply.
- Packet layouts and both protocol versions.

## Risk triggers and invariants

Tier 3: the change alters which client traffic the server counts as a violation,
at the client-to-server trust boundary.

- The server still answers at most the capped number of marker requests per
  client per update window.
- A marker request flood that crosses the packet or byte budget outside the
  stall grace still records violations and still disconnects the client.
- A marker request of a wrong size still records a corrupt-data violation.
- No wire, determinism, CRC, save, or replay change.

## Acceptance criteria

1. With the map open in a joined TestGame game, a server stall that queues more
   marker requests than the cap adds no violation for the client, and the
   markers update again after the stall.
2. TestGame client and server build.

The supplied evidence records no harness setup for criterion 1. A suggested one:
join a game, open the map with `TAB`, suspend the server process for about 4 s,
then resume it. The unfixed server logs `Server::RecordContractViolation First`
with the reason `game packet per-tick cap exceeded`; confirm that first. The
fixed server logs no such line.

## Notes

- Origin: found by code reading during a review, outside the scope of the change
  under review. The code above predates that change.
- `Documents/Plans/Engine/SeparateAcknowledgmentBudget.md` is a separate fix: it
  changes gate 2 and leaves the per-type caps as they are. Either can land
  first.
