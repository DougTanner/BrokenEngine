# Engine Network - Transport and Protocol Infrastructure

Shared ENet transport, slot subscriptions, ACK state, discovery, wire cursors,
and hostile-input enforcement. Game packet payloads and reconciliation policy
belong to game Network, and flow and timing detail to Network architecture; both
are linked under `## See Also`.

## Transport Contracts

- Use `NetworkManager` channel helpers for control and per-coordinate
  reliable/unreliable channels. All sends go through `SendPacket`; a client game
  request goes through `ClientSessionRuntime::SendGameRequest`, which writes the
  game-defined message through `NetworkMessages::Write`, and engine packets use
  `NetworkMessages` layouts, except the debug-control requests, which
  `Client::SendSimplePacket` sends.
- Each coordinate slot has independent ACK floor, bitfield, and epoch state
  (epoch is the reuse counter). Epoch mismatch drops stale traffic after slot
  reuse; unsubscribe carries the observed epoch, so a stale request cannot free
  a reused slot while the server still ACKs the no-op.
- Load generation identifies the server's current debugging-load world across
  connection bootstrap and load-scoped subscription traffic. Both receivers
  compare it with their own before applying the slot epoch or mutating
  transport/game state; a mismatch logs a Network warning and returns. Epoch
  stays the reuse counter within one load generation. Wire and reset behavior:
  [Network architecture](../../../Documents/Architecture/Network.md#debug-load-generation).
- Engine packet types remain below `kGamePacketStart`; game packets are
  forwarded opaquely.
- Wire compatibility is split into two versions, both checked at the
  `Server::ClientHello` handshake gate (`Server/AGENTS.md`).
  `engine::kiProtocolVersion` is bumped here for any engine wire layout change,
  packet type change below `kGamePacketStart` (inserting there shifts game
  packet identifiers), `NetworkSerialization` envelope or framing change, or
  change to what an engine contract row requires of its payload content (such as
  a payload header the server parses and rejects on mismatch).
  `game::kiGameProtocolVersion`, defined in each game project's
  `Source/Network/GamePacketType.h`, is bumped by that game for incompatible
  changes to its `GamePacketType`, `GameMessages`, or `StatusChange` wire
  payloads (any `StatusChangeData` arm's `Fields()`). `Frame::kiVersion` is a
  separate deterministic-Frame/save/replay compatibility gate, not a substitute
  for either protocol-version bump.
- Cursor primitives are unchecked. A reader of client data validates exact fixed
  layouts or gates every variable-length read with `BoundedCursor` before
  passing its cursor to a primitive.
- A client-to-server packet is admitted only through its contract row, which
  owns size bounds, per-tick caps, handshake/debug gating, and violation
  reporting
  ([Client to Server Contract](../../../Documents/Architecture/Network.md#client--server-contract)).
  A new packet adds a row there; its handler keeps only the residual semantic
  validation the row names. Send commands at tick cadence, not render cadence;
  immediately flushing an already-authorized rare user request is permitted
  because it changes departure time, not packet count.
- Client and server both disable the ENet peer throttle, set 1 MB socket send
  and receive buffers, and set the ENet datagram checksum to `enet_crc32`. The
  pairing is deliberate; tuning the throttle or buffers on one side alone leaves
  the ends disagreeing about how much burst traffic they absorb. A build pair
  where only one side sets the checksum exchanges no datagram, so the connection
  times out in ENet before Hello can report anything; builds that both set it
  and send the expected Hello size but differ in `kiProtocolVersion` or
  `game::kiGameProtocolVersion` reach the `Server::ClientHello` rejection path,
  while on a wrong-size initial `kClientHello`, Gate 3 records a corrupt size
  violation and disconnects the unhandshaken peer immediately without a reply.
- Client and server builds must agree on the `kbDesynchronizationDebugFrames`
  value.
- ENet service, discovery polling, sends, and simulation queues are
  main-thread-only. Their workbuffer and state have no locking by design.

## Corrupt Input Policy

- A structurally valid packet rejected for protocol state or timing — stale or
  reordered traffic, epoch or slot reuse, subscription state, pre-handshake
  arrival, a rate limit, a protocol/version mismatch, a failed login, or an
  ordinary resync — is not corruption and keeps its own outcome.
- The server validates every client-to-server record before adopting it: a
  record whose layout, size, count, or value is invalid — a non-finite value,
  one outside its expected range, or a broken index or topology relationship —
  is corrupt, and the server rejects it under the bad-value rule
  ([C++ conventions](../../../.agents/references/cpp-conventions.md)).
- Server-to-client data travels under the ENet datagram checksum
  (`## Transport Contracts`), which drops a datagram damaged in transit before
  dispatch, so the client trusts what its server sends: client code adds no new
  value or structural checks on server data.
- Readers signal corruption one way: they throw `std::ios_base::failure` where
  they detect it rather than returning a sentinel or repairing the value
  ([C++ conventions](../../../.agents/references/cpp-conventions.md)), and the
  policy lives at the dispatch catches — the one exception being the server's
  ack-stream cross-check, which records its own violation locally.
- The two directions answer that signal asymmetrically. Corrupt data from its
  own server is fatal to the client: the dispatch `ASSERT`s, so the process ends
  through crash reporting. Corrupt data from a client is hostile but survivable
  to the server: its catches drop the packet before any mutation and count one
  violation through `RecordContractViolation` (`Server/AGENTS.md`), so no client
  can end the host.

## Timing and Polling

- Rendering smoothness takes priority over command round-trip latency: client
  simulation and presentation intentionally retain buffered committed ticks, so
  tuning must preserve smooth pacing rather than introduce stalls or bursts.
- Both peers drain transient poll outputs each poll, and a server update polls
  more than once, so a queue left unconsumed across a poll is lost or reapplied
  rather than carried to the end of the update. Resync requests persist until
  broadcast servicing, including the paused/zero-tick path; a new-subscription
  request persists across servicing passes until it leaves the queue
  (`Server/AGENTS.md`).
- Network simulation injects deterministic one-way delay and burst loss above
  ENet. Reliable packets may be delayed but never deliberately dropped, and each
  channel preserves FIFO release order.
- Wire serialization is little-endian x64. Network buffer capacity is
  tick-rate-independent; jitter safety is wall-clock time.

## Ownership

- The Server Monitor TCP channel is a separate, non-ENet protocol owned by
  `../Server/AGENTS.md` `## Monitor Channel`.

- `NetworkManager` owns ENet lifetime, channel math, and the
  allocation-suppressed send path.
- `NetworkProtocol` owns shared packet identifiers, compatibility constants,
  slot identity, ACK structures, and client-to-server contract rows.
- `NetworkDiscoveryResponder` (server) and `NetworkDiscoveryScanner` (client)
  own LAN discovery — a second, self-contained wire protocol that does not use
  ENet: raw non-blocking UDP on `kiDiscoveryPort` (`kiDefaultPort + 1`),
  carrying nothing but the 4-byte magic number `kiDiscoveryMagic` ("BRKN") each
  way. The two halves must change together: the reply carries no payload, so the
  client takes the server's address from the reply's sender and connects on the
  default game port. The scanner asks this computer first: a scan opens with
  only a loopback ping, and broadcasts to the LAN once, when Windows refuses
  that ping because nothing here listens on the discovery port, or when a scan
  window passes with no reply. The LAN then gets a full window of its own.
  `--loopback-only` stays symmetric — responder bound to loopback, scanner
  skipping the broadcast.
- `NetworkMessages` owns engine packet field order, sizes, and paired
  encode/decode; evolve an engine packet through its shared layout rather than
  mirroring fields in client/server leaves. Numeric `OwnedEntityState` values
  are serialized, so each `kpOwnedEntityStateDescriptors` row index equals its
  value; append a state and its row before `kCount`.
- `ChatText` owns `IsValidChatText`, `TrimPlayerName`, and `IsValidPlayerName`:
  `Client::SendChat` validates with `IsValidChatText`, `Client::SendPlayerName`
  trims with `TrimPlayerName` and validates with `IsValidPlayerName` before
  sending, and the server validates received wire text as-is (rejection
  outcomes live in the `kClientChat` and `kClientSetPlayerName` rows of
  [Client to Server Contract](../../../Documents/Architecture/Network.md#client--server-contract)).
- Client and server leaves own the side-specific transport peers, receive
  buffers, contracts, slots, and packet handling.
- `ClientSessionRuntime` and `ServerSessionRuntime` own transport, pacing, and
  phase order. The non-virtual `ClientSessionBase` and `ServerSessionBase`,
  which the game sessions inherit, hold the runtimes and own the reusable
  session state and mechanics; bases and runtimes call synchronous game
  functions by name through `game::gpClientSession`/`game::gpServerSession`
  ([Network
  architecture](../../../Documents/Architecture/Network.md#session-ownership-and-phase-order)).
  Neither base header is in `Engine.h`; each game session header includes its
  base directly. The bases' wire is engine packet types: the owned-entity state
  notification `kServerOwnedEntityState` and the seven debug-control requests
  (save, load, reset, replay record, replay playback, pause, timespeed), which
  `GameBase::ProcessInput` sends. Engine Network code names `game::Frame`,
  `game::StatusChange`, the frame version `game::Frame::kiVersion`, the frame
  codec (`game::Frame::ServerRead`, `game::operator<<`),
  `game::kiGameProtocolVersion`, `game::GamePacketType`, and
  `game::GetGamePacketContract` directly; the sessions use no virtual function,
  runtime type erasure, or additional global manager.
- `NetworkSerialization` owns the status-change batch codec: the per-type group
  envelope, the per-item size bound, and the LZ4 framing. Game Network owns the
  status-change type set and each type's payload read/write
  (`game::WriteStatusChangePayload`/`game::ReadStatusChangePayload`), which the
  codec calls directly per item. Those payload functions are table-driven: they
  call the engine field codec `StatusChangeFields.h`, which Engine Network owns,
  over each payload's `Fields()` list.
  Batches emit non-empty type groups in ascending `StatusChangeType` order,
  preserving input order within each type; published server tick inputs use that
  sequence because clients apply the wire order, so changing it can alter
  index-sensitive state and the CRC.
- `ServerTransferManager` and `ServerBroadcaster` own cross-cell transfer
  handling and per-cell publication assembly. They name `game::StatusChange`,
  whole game Frames, and the game functions and members listed in
  `Server/AGENTS.md`, which they call directly by name, never game entity types.
- A status-change batch is all-or-nothing: the server publishes every batch
  whole, growing past `kiMaximumStatusChangesPerCell` with a debug break, and
  the client decodes the batch it receives without checks under the
  corrupt-input policy above. Applying part of a batch would silently desync the
  cell.

## See Also

- Client (`Client/AGENTS.md`)
- Server (`Server/AGENTS.md`)
- Game Network (the game project's own `Source/Network/AGENTS.md`)
- Network architecture (`../../../Documents/Architecture/Network.md`)
- Game reconciliation (`../../../Documents/Architecture/GameReconciliation.md`)
