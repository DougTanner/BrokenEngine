<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-29T14:50:06.721Z","dependsOn":[],"tier":3} -->
# Prove who a player is with a key file at login

## Context

The server cannot tell whether a connecting client is the player it says it is.
This was found by reading the code; no attack was run.

- `Server::ClientHello` (`Engine/Source/Network/Server/Server.cpp`) accepts any
  nonzero player ID that no other connected client holds. "Player ID" here is
  the 128-bit `engine::ClientGuid`.
- That ID alone decides what a player owns
  (`ServerSessionBase::RebuildOwnedEntities`,
  `Engine/Source/Network/Server/ServerSessionBase.cpp`) and which saved name is
  loaded (`LoadPlayerName`, `Server.cpp`).
- The ID is not secret. `ServerBufferedFrames::SendCoordinateFullState` writes
  the whole frame, owner IDs included, to every client subscribed to a cell. The
  client also sends its ID to whichever server it reaches, and
  `NetworkDiscoveryScanner::Poll` takes the first computer that answers the
  local-network search.
- A server can also replace a client's stored identity. The client saves
  whatever ID an accepting server returns (`Client::ServerConnectionResponse`,
  then `PersistClientGuidToDisk` in
  `Engine/Source/Network/Client/ClientSessionRuntime.cpp`).
- An unreadable `ClientGuid.bin` counts as no file (`LoadClientGuidFromDisk`),
  and a new identity is then saved over it.

Today a client connects only to a server on its own computer or found on the
local network, so that is who could do this now.

### What the user decided

The user's own words:

- On the credential, choosing a secret key file the client creates on each
  computer: "Option 2, but we will mark that as temporary for early testing,
  when we post a game-demo or early access version to Steam we will switch over
  to that ecosystem, even if we don't go with Steam (or in addition to) we may
  set up Google/Apple/Facebook/... etc login flows"
- On accounts: "No login name, players can just edit their in-game name any
  time"
- On network protection, choosing to sign a fresh random number at each login:
  "Option 1 now". The user then also asked for every packet to be protected,
  which is separate later work and not part of this Plan.
- On the player ID, choosing an ID computed from the public key, with old saves
  and replays refused by a raised version: "Saves and replays are for debugging
  on DEBUG servers" and "Option 1 (a) I guess"
- On a second login for the same player: "Option 2", the new login replaces the
  old connection.

Settled by the agent that asked, shown to the user, and not objected to:

- An unreadable or damaged key file stops the client with a message and is never
  overwritten.
- The new login replaces the old connection only after it has proven that it
  holds the key.
- A lost key file without a copy is a lost account. There is no guess limit. A
  wrong login answer closes the connection.
- The server stores nothing new for accounts.
- IDs that reach other clients stay where they are.
- Automated and local runs get no special route.
- No third-party library.
- All of it lives in the engine, marked temporary. Nothing is built now for the
  later logins, and testers start over when the platform login arrives.

## Design

Everything in this section is the author's recommendation.

Key file. The client makes a P-256 signing key pair with Windows CNG
(`bcrypt.lib`, already linked in `Common/ExternalHeaders.h`) and saves it with
`WriteVersionedFile` in its own app-data folder. Use a new file name,
`PlayerKey.bin`, instead of raising the version of `ClientGuid.bin`. Every
existing key file is then one worth protecting, so the stop rule needs no
exception for old identity files, and nothing reads `ClientGuid.bin` any more.

Load or create the key at client startup:

- No file: make a key and save it. If the save fails, stop the same way as for a
  damaged file, because playing on with an unsaved key loses the account.
- A file that exists but cannot be opened, has the wrong version or size, or
  does not hold a valid key: stop and never write to it. Throw
  `std::runtime_error` with a message that names the file, so `Main.cpp` shows
  it through `ShowStartupError`. `ReadVersionedFile` returns the same `false`
  for a missing file and a damaged one, so the code must test first whether the
  file exists.

Only the client writes this file. Delete `mpGuidAssignedCallback` and
`PersistClientGuidToDisk`.

Login, in order:

1. `ClientHelloMessage` carries the public key instead of the player ID.
2. `Server::ClientHello` keeps its version and pack checks, stores the public
   key and a fresh 32-byte random number (`BCryptGenRandom`) on the connection,
   and sends the random number in a new packet. A repeated Hello before
   acceptance gets a new random number. After acceptance it is answered as
   today.
3. The client signs a fixed purpose text, the protocol version, the random
   number and its public key, and sends the signature in a second new packet.
4. The server checks the signature. Each random number allows one answer. A
   wrong answer, or one with no random number waiting, goes through
   `RejectHello`, which closes the connection.
5. Only after a correct signature does the server compute the player ID as the
   first 16 bytes of the SHA-256 of the public key (`common::Sha256Hasher`),
   replace an older connection with that ID, load the name and accept.

The server stops making IDs (`UuidCreate`). Signing and checking took about
0.14 ms and 0.11 ms through CNG on a Ryzen 9 9950X3D, so both can stay on the
main thread.

Three details that are easy to get wrong:

- Set `ClientConnection::clientGuid` only after the signature is checked.
  `RemoveClient` passes it to `ServerClientManager::OnClientDisconnected`, so an
  unproven connection holding a real player's ID would mark that player
  disconnected when it closes.
- Remove the old connection with `RemoveClient` before accepting the new one, so
  that its disconnect notice cannot clear the new connection.
  `RemoveClient` moves the last record into the freed place, so look the new
  connection up again by its client ID afterwards. Fleets are kept by player ID,
  so nothing else is handed over. The replaced client shows the existing
  "Connection lost" message.
- The client times its first round trip from `miHelloSendTimeNanoseconds` to
  acceptance (`Client::ServerConnectionResponse`). Restart that time when the
  signature is sent, or the clock starts with too large a delay.

Versions. Raise `kiProtocolVersion`. Raise the leading constant of
`kiFrameBaseVersion` (`Engine/Source/Frame/FrameBase.h`), which refuses old
saves and replays in every game. The Hello size changes, so the server closes an
old client's connection without a version message. That is the existing
wrong-size Hello rule in `Engine/Source/Network/AGENTS.md`
`## Transport Contracts`.

A refused autosave does not stop the server: it starts a new world and later
saves over the old file. The session tells the user this before landing.

Temporary marking. One comment at the key-login code, and one paragraph in
`Documents/Architecture/Network.md`, say that this login is for early testing
and that a store or platform login replaces it.

Also write the two gaps this login leaves open into `Network.md`: a hostile
server can pass one login on to the real server as it happens, and someone who
can read the traffic and send packets with a false sender address can take over
a running session. Neither one reveals the key.

Public server condition. The Plan text in
`Documents/Features/Network/ConnectClientToHostedServer.md` says that no
handshake or trust change is involved. Add that its Remote Server button stays
off until game traffic is encrypted.

Keep the code in existing files. A new engine source file would need a project
membership edit in every game project.

## Critical files

- `Engine/Source/Network/NetworkMessages.h`
- `Engine/Source/Network/NetworkProtocol.h`
- `Engine/Source/Network/Server/Server.cpp`
- `Engine/Source/Network/Server/Server.h`
- `Engine/Source/Network/Client/Client.cpp`
- `Engine/Source/Network/Client/Client.h`
- `Engine/Source/Network/Client/ClientSessionRuntime.cpp`
- `Engine/Source/Network/Client/ClientSessionRuntime.h`
- `Engine/Source/Frame/FrameBase.h`
- `Documents/Architecture/Network.md`

## In scope

- The player key file: making, loading, saving and the damaged-file stop, in
  the client session code, and the removal of `ClientGuidFile`,
  `LoadClientGuidFromDisk`, `PersistClientGuidToDisk` and
  `mpGuidAssignedCallback`.
- `ClientHelloMessage`, the two new login packets, their `PacketType` values
  below `kGamePacketStart`, and their contract rows.
- `Server::ClientHello`, the new login-answer handler, the login fields of
  `ClientConnection`, and the replacement of an older connection.
- `Client::SendHello`, the client's reply to the random number, and the
  round-trip timer.
- `kiProtocolVersion`, the leading constant of `kiFrameBaseVersion`, and the
  `ClientGuid` static-assert texts that name `ClientGuid.bin`.
- The login text of `Documents/Architecture/Network.md`,
  `Engine/Source/Network/AGENTS.md` and its `Client/` and `Server/` siblings,
  `Projects/TestGame/Source/Network/Client/AGENTS.md` `## Session Policy`, and
  `Projects/TestGame/Documents/AgentHarness/launch.md`
  `## Client persisted state`.
- The public server condition in
  `Documents/Features/Network/ConnectClientToHostedServer.md`.

## Out of scope

- Encrypting or sealing game traffic, and proof of the server's identity.
- Unique in-game names and the saved name files.
- Steam or any other platform login, and any hook, setting or account record
  for one.
- Keeping fleets across a lost key or the later login change.
- Limits on new accounts, and a time limit for connections that never log in.
- Removing player IDs from what other clients receive.
- The Server Monitor and agent command channels, beyond keeping both working.
- Reading or converting older identity files, saves or replays.

## Acceptance criteria

1. A client that knows another player's ID or public key but not the key file is
   refused and its connection closes. It gains none of that player's ships,
   cells or name, and an online player stays connected.
2. No packet, log, replay, save or crash report holds the private key, and the
   server stores no secret. Check by reading every server-to-client message, the
   login packets and every log line in the changed code.
3. A player who connects, saves, and reconnects after the server restarts gets
   the same ships back.
4. A second login with the same key replaces the first connection and gets the
   same ships. A failed login changes nothing for the connected player.
5. A key file with a wrong version, a wrong size or damaged contents stops the
   client with a message and is byte-identical afterwards. A missing file makes
   a new key.
6. Harness runs, auto-connect, local play and replay playback work with nobody
   typing, and no server option skips the login.
7. A client with the old protocol version, an old save and an old replay are
   each refused, and `ClientGuid.bin` is never read.

No harness run of the impersonation has been recorded, so no reproducing setup
exists. Recommended method for criterion 1, using `/agent-harness`:

- Windows allows one client per session (`kpcInstanceMutexName`,
  `Engine/Source/LaunchOptions.h`), so run client A, then client B, each with
  its own app-data root, against one running server. A's fleet stays in the
  origin cell after A leaves.
- Before the change, copy A's `ClientGuid.bin` into B's folder and connect. B
  gets A's fleet, which shows the fault.
- After the change, no harness command can present another player's key. Build B
  with a temporary local edit that sends A's public key and signs with B's own
  key, check the refusal, and remove the edit.
- Settle the case where A is still online, and the replacement in criterion 4,
  with a second computer or by reading the code, and say which was used.

## Notes

- Tier 3. The triggers in `.agents/references/risk-tiers.md` are the trust
  boundary (who the server accepts as a player), the wire format (Hello and two
  new packets), and save and replay compatibility.
- The server validates every login field under
  `Engine/Source/Network/AGENTS.md` `## Corrupt Input Policy`.
- The simulation is unchanged. Owner IDs stay out of the shared CRC.
- The key file is stored as plain data on purpose: a player who copies it to
  another computer keeps the account, and whoever else copies it has the account
  too.
