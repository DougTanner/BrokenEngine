<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T14:50:11.694Z","dependsOn":["Documents/Plans/Engine/ProvePlayersWithKeyFile.md"],"tier":3} -->
# Encrypt game traffic with a key made at login

## Context

Game traffic between client and server is not encrypted. Both ends only add a
checksum (`mpHost->checksum = enet_crc32` in the `Server` and `Client`
constructors). The prerequisite Plan makes the player prove at login that they
hold a secret key, by signing a random number from the server. Two gaps remain
after that. Both were found by reading the code; no attack was run.

- Passed-on login. A hostile computer that answers the local-network search
  first (`NetworkDiscoveryScanner::Poll`) can take the real server's random
  number, have the player sign it, and send the answer back. It is then logged
  in as that player for one session. It never gets the key.
- Session takeover. ENet accepts a packet when the sender address, a small
  session number and a checksum seeded with the connection number match
  (`ThirdParty/enet/protocol.c`). The connection number is sent in the open, so
  someone who can read the traffic and send packets with a false sender address
  can add commands to a running session.

### What the user decided

The question put to the user was a login that uses the private key once and
creates a temporary shared key protecting every packet both ways. The user's own
words: "ok go with whatever is safest (as long as performance doesn't suffer on
the server for say 1000 players at once)".

Settled by the agent that asked, shown to the user, and not objected to:

- Every packet is encrypted and sealed with that shared key, and numbered so an
  old packet cannot be sent again.
- The key that identifies the server itself is a question for this Plan.
- This Plan compares Windows CNG with a reviewed library and asks the user
  before adding any dependency.
- The server accepts at most 64 connections today. Raising that is separate.

The same agent also set this condition, not in the user's own words: a public
server, including the Remote Server button in
`Documents/Features/Network/ConnectClientToHostedServer.md`, stays off until
this Plan lands.

### Measurements

Taken once on a Ryzen 9 9950X3D, through .NET on Windows CNG, in microseconds
for packets of 100 and 1200 bytes:

| Operation | 100 bytes | 1200 bytes |
|---|---|---|
| P-256 sign | 140 | 152 |
| P-256 check | 108 | 131 |
| AES-GCM encrypt and seal | 0.17 | 0.29 |
| AES-GCM check and decrypt | 0.16 | 0.37 |

The game's real packet counts and a rented server were not measured. As
arithmetic only: 1000 players with all `kiCoordinateSlots` (16) slots getting
one 1200-byte packet per tick is 16,000 packets, or about 4.6 ms of sealing in a
31 ms tick on that computer. That is not small enough to accept without
measuring, and a rented server is likely to be slower.

## Design

Everything in this section is the author's recommendation.

Login. Client and server each make a temporary P-256 key pair for the
connection and exchange the public halves in the login packets. The player's
signature covers a fixed purpose text, the protocol version, the server's random
number, both temporary public keys and the player's public key. A computer in
the middle must then either put in its own temporary key, and the real server
refuses the signature, or pass the real one on, and then it can neither read
nor send protected packets. SSH key logins use the same idea (RFC 4252, section
7). That it holds for this engine is an inference, so ask for
`/verify-external-claims` on the final message layout during plan review.

Derive one key per direction from the shared secret and everything the signature
covers. Never reuse a key across connections. Keep the key agreement separate
from the player's proof, because the key-file login is temporary and a platform
login will replace only the proof.

Packets. Encrypt with AES-GCM, using a 64-bit number that rises for each packet
in one direction and never repeats under one key. The number and the 16-byte
seal add 24 bytes per packet. The packet's ENet channel is covered by the seal,
so that a packet cannot be moved to another channel.

- The receiver accepts a number only when it is higher than the last accepted
  one on that channel. This works if ENet hands over the packets of one channel
  in sending order and drops late ones, which
  `enet_peer_queue_incoming_command` in `ThirdParty/enet/peer.c` appears to do.
  Confirm that first, for reliable and unreliable packets sharing a channel. If
  it does not hold, use a window of recent numbers.
- A packet that fails the check is dropped without a contract violation, so that
  someone injecting packets cannot get the real player disconnected.
- Once a side has the key, it accepts no unprotected packet. Only the login
  packets, and a refusal sent before the key exists, are in the open.

Where it goes:

- Sending: every packet leaves through `NetworkManager::SendPacket`, which
  receives only the ENet peer, so it needs a route from the peer to the
  connection's key. The senders include `send_raw_packet`
  (`Engine/Source/Agent/AgentCommandsClientGeneric.cpp`) and the crash report
  (`Client::SendCrashReport`).
- Receiving: open the packet before `Server::DispatchIncoming` and its client
  counterpart hand it to the network simulation, whose delays and drops then act
  on opened packets.
- `ClientPacketContract` sizes describe the opened packet.
- ENet turns an unreliable packet larger than one datagram into reliable
  fragments (`enet_peer_send`). The 24 extra bytes move a few packets over that
  limit. Count how many in the measurement below.

What stays open afterwards, to be written into
`Documents/Architecture/Network.md` in place of the two gaps: ENet's own control
messages are not protected, so someone who can read the traffic can still cut a
connection off, and see when and how much is sent. The player's public key is
visible at login.

Performance check, before the design is final and again at the end: count
packets and bytes per tick for one real client in a Release run, in and out.
Then time that load multiplied by 1000 with the real sealing code on the
server's main thread. Report milliseconds per tick beside the tick length, and
name the computer.

When this lands, replace the public server condition in
`ConnectClientToHostedServer.md` with a statement that game traffic is
encrypted.

## Unresolved decisions

Ask the user all three before any code changes.

1. Does the server prove its own identity, and how?
   - A. No proof. Costs nothing. The account is safe either way, because the
     signature covers both temporary keys, but a fake server can still show the
     player a fake world.
   - B. The client remembers each server's key from the first visit and warns
     when it changes. Works for every server without setup. The first visit is
     unprotected, and test servers that share an address or start with an empty
     data folder would cause false warnings.
   - C. The client has the public key of the game's own hosted server built in.
     The strongest choice for a public server, with no warnings. It does nothing
     for servers on the local network, and the server owner must keep a key file
     safe.

   Recommendation: C for the hosted server, added with the Remote Server button,
   and A for local servers. No hosted server exists yet, so there is no key to
   build in. The cost is one more change to the login messages later. The user's
   "whatever is safest" speaks for building C now, so say that when asking.
2. Windows CNG or a reviewed library?
   - CNG is already linked, needs no license review, and was fast enough per
     packet above. The danger is not weak encryption but arranging the pieces
     wrongly, and here the arrangement would be the project's own.
   - A library that supplies only the same building blocks leaves that danger in
     place. Only one that owns both the login exchange and the packet protection
     removes it. It must work over separate ENet packets that can be lost, allow
     the player's own proof, and have terms `ThirdParty/AGENTS.md`
     `## License Policy` accepts.

   Recommendation: CNG, unless the session finds a library that meets all of
   those conditions. No library has been compared yet, so the session does that
   first and shows the user the result. Adding one needs the user's yes.
3. What server cost is acceptable for 1000 players? The user gave the condition
   without a number.

   Recommendation: show the user the measured milliseconds per tick and let them
   decide. If the cost is too high, moving the sealing to worker threads is the
   next option, with its own plan review, because ENet sending is main-thread
   only today.

## Critical files

- `Engine/Source/Network/NetworkManager.h`
- `Engine/Source/Network/NetworkManager.cpp`
- `Engine/Source/Network/NetworkMessages.h`
- `Engine/Source/Network/NetworkProtocol.h`
- `Engine/Source/Network/Server/Server.cpp`
- `Engine/Source/Network/Server/Server.h`
- `Engine/Source/Network/Client/Client.cpp`
- `Engine/Source/Network/Client/Client.h`
- `Documents/Architecture/Network.md`

## In scope

- The library comparison, the performance check, and asking the three questions.
  Until the user answers, no code changes.
- After the answers: the login packets and their signature, the keys of a
  connection, sealing in `NetworkManager::SendPacket`, opening at the receive
  point of `Server` and `Client`, and `kiProtocolVersion`.
- The server identity key, only as far as the answer to question 1 asks.
- The matching text in `Documents/Architecture/Network.md`,
  `Engine/Source/Network/AGENTS.md` and its `Client/` and `Server/` siblings,
  and the public server condition in
  `Documents/Features/Network/ConnectClientToHostedServer.md`.

## Out of scope

- Hosting a public server or enabling the Remote Server button.
- Raising the limit of 64 connections.
- Replacing ENet, changing `ThirdParty/enet`, or protecting ENet's own control
  messages.
- The local-network search, the Server Monitor channel and the agent command
  channel.
- Any platform login.

## Acceptance criteria

1. After login, every packet in both directions is encrypted and sealed. A
   temporary local capture of sent bytes shows no readable chat text, and a
   reading of every send route finds none that skips the sealing.
2. A sealed packet delivered a second time, delivered on another channel, or
   changed by one bit is dropped and changes nothing. Show each case with a
   temporary local edit, then remove the edit.
3. A signature made for one connection is refused on another, so a login cannot
   be passed on. Show it with a temporary local edit that puts different
   temporary keys on the two sides.
4. Neither the private key, the shared secret nor a packet key appears in a
   packet, log, replay, save or crash report.
5. The user has seen the measured cost for 1000 players, with the computer
   named, and accepted it.
6. Connecting, reconnecting, chat, crash report upload, a debug load, and a run
   with network simulation enabled work as before, checked with
   `/agent-harness`. The server refuses a client with the old protocol version.

No reproducing setup exists for the two gaps, because no attack was run.

## Notes

- Tier 3. The triggers in `.agents/references/risk-tiers.md` are the wire format
  and the trust boundary.
- Exposure: `kiProtocolVersion`. Saves, replays, the simulation and the shared
  CRC are untouched.
- Allocation: sealing runs for every packet, so it must not add allocations
  beyond the ENet packet that `SendPacket` already creates.
