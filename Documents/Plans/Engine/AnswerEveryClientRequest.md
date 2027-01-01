<!-- broken-engine-plan/v3 {"createdUtc":"2027-01-01T01:55:17.548Z","dependsOn":[],"tier":3} -->
# Answer every client request

## Context

The user's rule, in the user's own words: "Server should always reply to a
client request (unless we're filtering spam)". The code does not keep it yet.
All facts below come from reading the code; no run was recorded.

### TestGame refuses five request kinds without an answer

`SendFleetSync` sends a fleet sync only when its bytes changed
(`Projects/TestGame/Source/Network/Server/ServerFleetSerialization.cpp:16-35`).
A refused request changes nothing, so no sync goes out. Lines without a path are
in `Projects/TestGame/Source/Network/Server/ServerFleetManager.cpp`:

| Request | Refused without an answer when |
| --- | --- |
| `kClientCreateFleetRequest` | the player is at the fleet cap (`:176-180`) |
| `kClientSpawnIntoFleetRequest` | the fleet is gone or has no open squadron (`:199-216`) |
| `kClientDestroyFleetMemberRequest` | the member is gone or is a Battleship (`:233-241`) |
| `kClientSquadronOrdersRequest` | the member is gone, the setting is of another type, or nothing changes (`:259-275`) |
| `kClientFleetNavigation` | the fleet is gone (`:736-746`); a request that changes no value also changes no sync |

`ServerSession::HandleGamePacket` also refuses all five without an answer while
a replay plays. Only `kClientMapFleetMarkersRequest` always gets a reply.

The controls wait for something that is not the answer
(`Projects/TestGame/Source/Ui/Screens/HudScreen.cpp`): the create button for a
different fleet count (`:234`), the spawn, remove, and squadron controls for any
applied sync (`:280-281`, `:453`), and the navigation controls for different
navigation settings (`:379`). So after a refusal a control stays disabled until
something unrelated changes, and a wait can also end at a sync that is not the
answer.

### Some engine requests get no answer

| Request | No answer when |
| --- | --- |
| `kClientSetPlayerName` | the name is the one already saved and no other name is waiting to be saved (`Server::ClientSetPlayerName`) |
| `kClientDebugFrameRequest` | the frame or its cell is no longer buffered, or the build keeps none (`ServerBufferedFrames::SendDebugFrame`); the client then waits for `kDesyncDebugTimeout` |
| `kClientSaveRequest`, `kClientReplayRecordRequest` | always (`ServerSessionBase::HandleDebugControlPacket`) |
| `kClientLoadRequest`, `kClientReplayPlaybackRequest` | refused or failed |
| `kClientPauseRequest`, `kClientTimespeedRequest` | nothing changes (`Server::BroadcastTimespeedIfChanged`) |

No control waits for these: the name editor closes as it sends
(`ChatScreen.cpp`), and `GameBase::ProcessInput` sends the debug requests and
moves on.

### What already exists

`ClientConnection::iReceivedGamePacketCount`
(`Engine/Source/Network/Server/Server.h`) counts every game packet of a
connection in `Server::Receive`, before the shared budget can drop it. The
engine only counts; a game answers by sending the count back.

## Design

These are the author's recommendations, apart from the user's rule.

### Game requests: number the requests and send the count back

- **Client number.** `Client` counts the game packets it sends, and
  `ClientSessionRuntime::SendGameRequest` returns the new count, or 0 when it
  sent nothing. Game packets are reliable and arrive in order, and both counts
  start at zero with each connection, so this number is the value the server's
  count reaches when that request arrives.
- **Server count.** `FleetSyncMessage` carries an `int64_t` answered count
  before the fleets. A new count changes the bytes, so a sync goes out at the
  next `SendChangedFleetSyncs` even when the request changed nothing. No new
  packet and no new send is needed.
- **Never before the work is done.** Destroy-member and squadron-orders requests
  wait for the next advancing tick (`ServerSession::BuildAdvancingFrameInputs`),
  while a sync already goes out after the poll. So while either queue holds a
  request of a client, its sync repeats the last answered count, kept in
  `ConnectedOwner`; otherwise it takes `iReceivedGamePacketCount`. On a paused
  server such a request therefore keeps waiting until a tick runs, as today.
- **Controls.** Each of the five pending marks in `FleetSelection` becomes the
  number of its last request, and the control is disabled while that number is
  greater than the last answered count. Comparing numbers is needed because the
  open map sends a marker request every second: a mark that ends at any change
  of the count could take the answer to a marker request for its own.
  `miAppliedFleetSyncCount` and `FleetNavigationKey` then have no use and go.
- **Load and reset.** `FleetSelection::Clear` still clears the marks. That is
  safe: a later request has a higher number than any earlier answer. The answered
  count starts at zero with a new connection.
- **Failed send.** `SendFleetSync` stores the checksum before it sends, so a send
  that fails is never repeated. Store it only after `SendPacket` returned a
  packet.
- The cost is one more small fleet sync for each request, marker requests
  included, and at most one for each poll and tick.
- Bump TestGame's `game::kiGameProtocolVersion`.

### Engine requests

- **Same name.** Answer with the existing `SendPlayerName`.
- **Missing debug frame.** Answer with the existing `ServerDebugFrameMessage`, an
  uncompressed size of 0, and no payload, also in a build without these frames.
  The client takes that as "no frame": it skips the comparison and at once does
  what its timeout does. The timeout stays for a request the cooldown drops.
- **Debug controls.** Add one engine packet, `kServerDebugControlResponse`, after
  `kClientTimespeedRequest`: the request's type and whether the server took it.
  `HandleDebugControlPacket` sends it for all seven requests, and the client
  writes it to the log. Existing load notifications and time speed updates stay.
- Bump `engine::kiProtocolVersion` once.

### Limits and the written rule

What each limit lets through stays the same. A dropped game request still raises
the count, so the next sync ends its wait. The chat, debug frame, and
desynchronization report cooldowns may stay silent, because no control waits on
them.

Write the rule into the admission bullet of `Engine/Source/Network/AGENTS.md`
`## Transport Contracts`, in these terms: the server answers every client
request, a refused one and one that changes nothing included. Deliberate spam
filtering may drop a request without its own answer, but then no client control
may wait on it for good: a game request is answered through
`iReceivedGamePacketCount`, and an engine request needs a client timeout or no
waiting control. Acknowledgments and reports ask for nothing.

## Critical files

- `Projects/TestGame/Source/Network/GameMessages.h`, `GamePacketType.h`
- `Projects/TestGame/Source/Network/Server/ServerFleetManager.cpp`, `.h`,
  `ServerFleetSerialization.cpp`, `.h`
- `Projects/TestGame/Source/Network/Client/ClientSession.cpp`, `.h`
- `Projects/TestGame/Source/FleetSelection.cpp`, `.h`, `Game.cpp`
- `Projects/TestGame/Source/Ui/Screens/HudScreen.cpp`
- `Engine/Source/Network/NetworkProtocol.h`, `NetworkMessages.h`
- `Engine/Source/Network/Client/Client.cpp`, `.h`, `ClientSessionRuntime.h`,
  `ClientDesyncCore.cpp`
- `Engine/Source/Network/Server/Server.cpp`, `.h`, `ServerBufferedFrames.cpp`,
  `ServerSessionBase.cpp`
- `Engine/Source/Network/AGENTS.md`, `Documents/Architecture/Network.md`

## In scope

- TestGame: the answered count in `FleetSyncMessage`, its writing in
  `SendChangedFleetSyncs` and `SendFleetSync` with the two-queue rule and the
  checksum order, its reading in `ParseFleetSynchronization`, the five pending
  marks and every place that sets, clears, or tests them (`HudScreen.cpp`, and
  the map hold pick in `Game.cpp`), and the protocol version.
- Engine: the sent count and the return value of `SendGameRequest`; the three
  answers under `### Engine requests` with their client side; the protocol
  version.
- The rule in `Engine/Source/Network/AGENTS.md`, and the text this change makes
  wrong in the contract and version sections of `Documents/Architecture/Network.md`
  and in the TestGame `AGENTS.md` files that describe fleet syncs and pending
  controls.

## Out of scope

- What each request does, which values are corrupt, what a violation costs, and
  what each limit lets through.
- `ClientConnection::iReceivedGamePacketCount` itself.
- A text that tells the player why a request was refused.
- `Engine/Source/Ui/NetworkUiControl.h` and any control outside TestGame.
- The already answered requests (`kClientHello`, `kClientSubscribe`,
  `kClientUnsubscribe`, `kClientResynchronizationRequest`) and the packets that
  ask for nothing (acknowledgments, desynchronization reports, crash reports).
- Unit tests and backward compatibility.

## Acceptance criteria

1. Each refusal in the TestGame table, and each request a replay refuses, is
   followed by a fleet sync whose answered count reaches that request.
2. No sync reports a destroy-member or squadron-orders request as answered
   before the tick that handled it.
3. Each of the five controls becomes usable again at the answer to its own
   request, never at a sync that only answers a marker request, and also when the
   shared budget or a per-type cap dropped the request.
4. Each row of the engine table gets an answer, and a missing debug frame ends
   the client's wait without the timeout.
5. `Engine/Source/Network/AGENTS.md` states the rule, and no text in the named
   documents contradicts it.
6. The TestGame client and server build, and both protocol versions are raised.

Criteria 1 to 4 can be settled by reading the code. The normal controls hide
most refusals, and no setup that reproduces one is recorded.

## Notes

- Tier 3, because the change alters wire formats and both protocol versions
  (`.agents/references/risk-tiers.md`).
- The counts are transport state. They stay out of `Frame::Crc`, the fleet
  checksum, grid saves, and replay records, so no frame or save version changes.
- All of this runs on the main thread, where network work already runs.
- `Documents/Plans/Game/SwapShipModules.md` plans another control that waits for
  the next fleet sync. Whichever Plan lands second should use the request number
  for it.
