<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-28T03:14:36.336Z","dependsOn":[],"tier":3} -->
# Investigate player accounts with usernames and passwords

## Context

The server cannot tell whether a connecting client is the player it says it is.
Found while completing a private project change; the user then asked for an
investigation into usernames and passwords. The gap is in the engine and affects
every game on it, `Projects/TestGame` included.

What the code does today:

- `Server::ClientHello` (`Engine/Source/Network/Server/Server.cpp:807-854`)
  takes the client GUID from the Hello. It refuses the GUID only when another
  connected client already uses it (lines 821-835). Any other nonzero GUID is
  accepted, and the matching player name is loaded (lines 847-851). Nothing in
  the Hello proves the sender owns the GUID:
  `NetworkMessages::ClientHelloMessage`
  (`Engine/Source/Network/NetworkMessages.h:410-427`) carries only the packet
  type, three versions, the pack token and the GUID.
- The GUID alone decides what a player owns.
  `ServerSessionBase::RebuildOwnedEntities`
  (`Engine/Source/Network/Server/ServerSessionBase.cpp:185-232`, the match at
  line 198) gives a client every row that carries its GUID, and those rows set
  which cells the client may subscribe to.
- Other clients receive that GUID. `ServerBufferedFrames::SendCoordinateFullState`
  (`Engine/Source/Network/Server/ServerBufferedFrames.cpp:156-187`) writes the
  whole `game::Frame` at line 179. In TestGame the frame includes `pClientGuids`
  through `SharedMembers()`, for example
  `Projects/TestGame/Source/Frame/Collections/Battleships/Battleships.h:219`.
  The comments there call the column server-local, but only the CRC subset and
  the spawn payload leave it out. `ServerBufferedFrames::SendDebugFrame` sends
  the same bytes when `kbDesynchronizationDebugFrames` is on.

So a client that has shared a cell with a player holds that player's GUID. It
can connect with that GUID while the player is offline and act as them. The
route is proven from the code; no attack was run.

Facts the investigation starts from:

- ENet traffic is not encrypted. Both hosts set only a checksum
  (`Server.cpp:123` and `Engine/Source/Network/Client/Client.cpp:37`), and no
  engine code adds encryption. LAN discovery is unauthenticated, so a client
  also cannot prove which server it reached.
- The client keeps its GUID in plain form in `ClientGuid.bin`
  (`Engine/Source/Network/Client/ClientSessionRuntime.cpp:29-51`).
- GUIDs are written to the client log (`ClientSessionRuntime.cpp:36`,
  `Client.cpp:697`), the server log (`Server.cpp:813` and `:853`), player name
  file names (`Server.cpp:45-48`), stored crash report file names
  (`Server.cpp:1018`), grid saves and replays. TestGame's save keys its owner
  records by GUID (`Projects/TestGame/Source/Save/GameSaveState.h`).
- On the client, a search of the engine and TestGame found one reader of another
  player's GUID: the check in `ValidateShipPostRenderPostRead`
  (`Projects/TestGame/Source/Frame/Collections/Ships/ShipBehaviours.h:195-198`).
- The Server Monitor channel already proves a shared key without sending it, by
  an HMAC challenge (`Common/ServerMonitorProtocol.h`,
  `Engine/Source/Server/AGENTS.md` `## Monitor Channel`). Windows BCrypt is
  already linked (`Common/ExternalHeaders.h`).

## Design

Two portions, in order:

1. Investigate. Answer every question in `## Unresolved decisions` from current
   code and authoritative external sources. Give the user, for each question,
   the options, what each costs, and a recommendation. Then stop and wait for
   the user's choices. Change no code in this portion.
2. Implement only what the user chose, after the normal Tier 3 plan reviews. If
   the chosen work splits into stages that each build and pass on their own,
   write one Plan per stage as `Documents/Plans/AGENTS.md` `## Plan files`
   directs. Move the acceptance criteria below into the Plans that satisfy them.

Keep one current behavior and no backward compatibility, as root `AGENTS.md`
`## Directives` requires. Old clients, saves, replays and identity files are
rejected through their version numbers. No path accepts a GUID without
credentials for the sake of older data.

## Unresolved decisions

This Plan chooses no design. The options are starting points, and the only
recommendation made here is the order: settle questions 1 to 4 first, because
the others depend on them.

1. **Kind of credential.** Are usernames and passwords the right fit? A
   password moves between computers, but the player must manage it and the server
   must protect it. A secret key made per installation needs no typing, but is
   lost with the computer. A platform login leaves passwords to the platform,
   but ties the game to that platform and its library.
2. **Account creation and names.** Who may create an account, and where: in the
   client, on first connection, or by the server owner? How are names kept
   unique, including upper and lower case and look-alike letters? Is the login
   name the same as the display name that `Server::ClientSetPlayerName` sets?
3. **Protection in transit.** How is a password protected when ENet traffic is
   not encrypted? Options include an encrypted channel for the login or for all
   traffic, a password proof that never sends the password, and a challenge like
   the monitor's. Include how the client knows it reached the real server, how a
   recorded login is stopped from working again, and whether someone who can
   read or alter the traffic can take over a session after login.
4. **Storage on the server.** Which slow, salted password hash is used, with
   what cost, and in which file? The server never stores or logs the plain
   password. How is the hash run so that it does not stall the main thread,
   which handles all ENet traffic?
5. **Mapping to the player GUID.** How does a login lead to the existing GUID,
   and what happens to saved grids that already hold GUIDs? Options are to keep
   the GUID as the internal owner and add an account record that points to it,
   or to replace it. Say what happens to owners in a save that have no account.
6. **GUIDs sent to other clients.** Should owner GUIDs stop reaching other
   clients? Confirm what the client uses them for, starting from the one reader
   listed above. Compare leaving the column out of the network stream, sending
   zero, and leaving it in place once it no longer grants access.
7. **Lost passwords, attempt limits and simultaneous logins.** How does a player
   recover an account when the server holds no email address? What limits
   repeated attempts, per account and per address, without letting a stranger
   lock a player out? Does a second login get refused, as a duplicate GUID is
   today, or does it replace the first?
8. **Automated and local runs.** What do the agent harness, auto-connect
   (`StandardMenuState::kAutoConnect`), replays, play with client and server on
   one computer, and the Server Monitor channel need so that they still work
   without a person typing? Any shortcut must not be reachable on a server other
   computers can connect to.
9. **Third-party library.** Is one needed? Check first what Windows BCrypt
   offers for password hashing, key exchange and encryption. A new library needs
   the user's explicit approval and a license review (`ThirdParty/AGENTS.md`).
10. **Engine or game.** Which parts belong in the engine (credential check,
    account storage, login messages, a standard login screen) and which in each
    game (account rules, what an account owns)? Use the code placement rule in
    `.agents/references/cpp-conventions.md`.

## Critical files

- `Engine/Source/Network/Server/Server.cpp`, `Server.h`
- `Engine/Source/Network/NetworkMessages.h`, `NetworkProtocol.h`
- `Engine/Source/Network/Client/Client.cpp`, `ClientSessionRuntime.cpp`
- `Engine/Source/Network/Server/ServerSessionBase.cpp`,
  `ServerBufferedFrames.cpp`
- `Projects/TestGame/Source/Frame/Collections/` (the `pClientGuids` columns)
- `Projects/TestGame/Source/Save/`
- `Documents/Architecture/Network.md`

## In scope

- Answering the ten questions and presenting them to the user. Until the user
  answers, the realized change is empty.
- After the user answers, only the chosen parts of: the Hello and login exchange
  (`Server::ClientHello`, `ClientHelloMessage`, the client's connection start),
  account storage on the server, the client's stored identity, whether
  `pClientGuids` is sent to clients, and the matching TestGame and document
  changes.

## Out of scope

- Any code change before the user has chosen.
- Hosting a public server, which `Documents/Features/Network/` covers.
- Cheating by a correctly logged-in player.
- Authentication of the Server Monitor and agent command channels, beyond
  keeping both working.
- Reading or converting data written by older versions.

## Acceptance criteria

The investigation:

1. The user has an answer, options and a recommendation for each of the ten
   questions, and their choices are recorded before any code changes.

The implementation:

2. A client that knows another player's GUID but not their credentials is
   refused, whether that player is online or offline, and gains none of their
   owned entities, cells or name.
3. No other client receives anything sufficient to log in as a player, in full
   snapshots, tick updates, debug frames or any other message.
4. No password appears in a log, replay or save. The server's account data holds
   only the salted slow hash or its chosen equivalent.
5. The same player logging in again gets back the entities they owned, including
   after the server saves and loads.
6. Automated harness runs, auto-connect, local play and replay playback complete
   without a person typing, and any shortcut they use is refused from another
   computer.
7. Older clients and data are rejected by version; no compatibility path exists.

No harness run of the impersonation has been recorded. The implementation needs
one: connect client A, connect client B in the same cell, disconnect A, then try
to connect as A twice, without A's credentials: once with A's GUID, and once with
everything B received about A. Both must be refused. Give the test A's GUID
directly, not from B's received frames, so that the check holds whichever answer
question 6 gets.

## Notes

- Future Change Workflow tier: Tier 3. The triggers in
  `.agents/references/risk-tiers.md` are the trust boundary and the wire format.
- Exposure: `kiProtocolVersion` for any engine message change;
  `game::Frame::kiVersion` for any change to frame streams, which also rejects
  older saves and replays. Both rules are in
  `Engine/Source/Network/AGENTS.md` `## Transport Contracts`. The shared CRC
  already leaves `pClientGuids` out and must stay equal on client and server.
- The server validates every login field it receives, under
  `Engine/Source/Network/AGENTS.md` `## Corrupt Input Policy`.
