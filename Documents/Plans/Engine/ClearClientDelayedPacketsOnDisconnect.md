<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:21:39.093Z","dependsOn":[],"tier":2} -->
# Clear the client's simulated packet queue on disconnect

## Context

With network simulation switched on, the client can crash when the server
connection drops. `keNetworkSimulation` is `kDisabled` in every checked-in
configuration (`Engine/Source/EngineSwitches.h:97`), so only a developer build
with simulation switched on is affected. Other builds compile the affected code
out.

Root cause, confirmed from source in
`Engine/Source/Network/Client/Client.cpp`:

- `Client::Poll` handles `ENET_EVENT_TYPE_DISCONNECT` by setting
  `mpServerPeer = nullptr` (line 139). It leaves received packets that are still
  waiting out their simulated delay in `mDelayedPackets`; at most it erases one
  `kServerConnectionResponse` (line 132).
- The same `Poll` call then runs `NetworkSimulation::ProcessOrFlush` (line 153),
  which hands every packet now due, or every packet during fast-forward, to
  `Client::Receive`.
- Two handlers answer an unwanted subscription by sending an unsubscribe
  straight through `mpServerPeer` without checking the connection:
  `kRejectAsGhost` in `ServerCoordinateFullState` (line 456) and `kRejectGhost`
  in `ServerSubscribeAccept` (line 758).
- `NetworkManager::SendPacket` passes the pointer on unchanged, and
  `enet_peer_send` reads `peer -> state` before any null check
  (`ThirdParty/enet/peer.c:114`).

One way to reach it: a cell's full state, which travels on a different channel,
activates the slot while the subscribe accept is still queued. The client then
unsubscribes from that cell, and the server disconnects. If the accept is due in
the same `Poll`, it finds the slot unsubscribing, is classified as a ghost
(`ClientSubscriptions.cpp:203`), and sends through the null peer.

The unmet condition is that nothing sends through the peer after the disconnect
event clears it. The server already meets it: `Server::Disconnect`
(`Engine/Source/Network/Server/Server.cpp:256-262`) removes the leaving peer's
delayed packets.

The defect exists at commit `90a062e4d` and was found by reading the code in a
findings-only review of `Engine/Source/Network/Client`. No crash was observed,
and the evidence records no reproducing run.

## Design

Recommended: in the disconnect case of `Client::Poll`, inside the existing
`if constexpr` simulation block, call `mDelayedPackets.clear()` after the
`if (!(mStateFlags & ClientStateFlags::kConnectionAccepted))` block, and remove
the single `mDelayedPackets.erase(it)` it replaces. The clear must also run for
an accepted connection, so it goes outside that inner block. A queued rejection
is still delivered first, as the existing comment there says.

This fixes the cause once, the way the server does, instead of adding a
connection check to each handler that sends. The dropped packets belong to a
connection that has ended.

Tier 2 trigger: a scoped runtime behavior change in one subsystem. The wire
format, trust boundaries, threading, and simulation state are unchanged.

## Critical files

- `Engine/Source/Network/Client/Client.cpp`

## In scope

- The `ENET_EVENT_TYPE_DISCONNECT` case of `Client::Poll`: replace the single
  erase with a clear of the whole queue.

## Out of scope

- Connection checks in `ServerCoordinateFullState`, `ServerSubscribeAccept`, or
  `NetworkManager::SendPacket`.
- `NetworkSimulation.h`, the server, and the checked-in value of
  `keNetworkSimulation`.

## Acceptance criteria

- By reading: after the disconnect case runs with simulation enabled,
  `mDelayedPackets` is empty whether or not the connection had been accepted.
  When it had not, a queued `kServerConnectionResponse` was passed to `Receive`
  first.
- The BrokenEngineSandbox client builds through `/compile` as checked in, and
  also with `keNetworkSimulation` temporarily set to a level other than
  `kDisabled`, because the changed lines are discarded otherwise. The final diff
  does not contain that temporary edit.

## Notes

No determinism, CRC, wire, save, or `.pack` exposure. Verification is code
reading plus the two builds: the crash needs a ghost packet to come due in the
same `Poll` as the disconnect, and no recorded setup produces that timing.
