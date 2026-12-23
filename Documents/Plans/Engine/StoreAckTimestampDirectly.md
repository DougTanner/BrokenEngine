<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T21:54:25.769Z","dependsOn":[],"tier":3} -->
# Store the ACK timestamp without an ordering check

## Context

`ServerBufferedFrames::ApplyAckStream`
(`Engine/Source/Network/Server/ServerBufferedFrames.cpp:528-534`) copies the
client timestamp from each ACK into `ClientConnection::iClientTimestampNanoseconds`
only when it is larger than the stored one. The server's only use of the value
is to echo it to the same client
(`Engine/Source/Network/Server/ServerBufferedFrames.cpp:251`).

The check is redundant. Its false branch changes nothing for a client running
this repository's code:

- The client stamps every ACK from `steady_clock`, which never goes backward,
  and sends them all on `NetworkManager::kiChannelUnreliable`
  (`Engine/Source/Network/Client/Client.cpp:954-964`).
- ENet delivers one channel in order: it discards an unreliable packet that is
  not newer than the last one delivered (`ThirdParty/ENet/peer.c:913-915`) and
  sorts those still queued (`ThirdParty/ENet/peer.c:917-948`).
- The developer-only network simulation keeps that order. `EnqueueOrDrop` in
  `Engine/Source/Network/NetworkSimulation.h` releases a kept packet no earlier
  than the last queued packet of the same peer and channel, and the fast-forward
  path in `DispatchOrEnqueue` appends in arrival order.
- A new connection starts with a new `ClientConnection`, so no older value
  carries over.

Even a smaller stored value would do no harm.
`Client::ServerCoordinateUpdateOrResend` uses an echo only when it is newer than
the last one it used (`Engine/Source/Network/Client/Client.cpp:567`). Only a
modified client could send a smaller value, and only that client receives it
back. The check is not input validation either: it already accepts any larger
value, however wrong.

An over-engineering review found this while the simulation's packet order was
being fixed. ACK logic was outside that change's approved scope, so no
acceptance criterion was left unmet.

## Design

In `ApplyAckStream`, replace the local variable and the `if` with one assignment
of `rMessage.iTimestampNanoseconds` to `rClient.iClientTimestampNanoseconds`.
Shorten the comment to say that the timestamp is stored for the echo in
`SendUpdate`, dropping the sentence that says it only increases.

The `kClientAcknowledgmentStream` row of
`Documents/Architecture/Network.md` `## Client → Server Contract` lists
"timestamp echo monotonic" among the server's checks. Recommended: replace those
words with "timestamp echoed as received", so the row still states how the server
treats the field.

Keep the client's own comparison. Several updates can echo the same timestamp,
and updates for different cells arrive on different channels with no order
between them, so the client still needs it to use each echo once.

## Critical files

- `Engine/Source/Network/Server/ServerBufferedFrames.cpp`
- `Documents/Architecture/Network.md`

## In scope

- The timestamp store and its comment at the end of
  `ServerBufferedFrames::ApplyAckStream`.
- The words "timestamp echo monotonic" in the `kClientAcknowledgmentStream` row
  of `Documents/Architecture/Network.md`.

## Out of scope

- The ACK floor, bitfield, epoch, full-state, and resend logic in
  `ApplyAckStream`.
- `Client::ServerCoordinateUpdateOrResend`, including its echo comparison and
  its round-trip assertion.
- `Engine/Source/Network/NetworkSimulation.h` and ENet.
- The packet layout and `engine::kiProtocolVersion`, which do not change.

## Acceptance criteria

- `ApplyAckStream` stores `rMessage.iTimestampNanoseconds` with no comparison,
  and no comment or contract row says the server keeps the value increasing.
- The client's echo comparison is unchanged.
- The BrokenEngineSandbox server builds without warnings or errors.

## Notes

- Tier 3 trigger: trust boundary. The change removes a rule the client-to-server
  contract row lists for a value a client supplies. `risk-tiers.md` keeps only
  added or tightened checks at Tier 2. The edit itself is a few lines and the
  expected runtime effect for an unmodified client is none.
- Under `Engine/Source/Network/AGENTS.md` `## Corrupt Input Policy`, an older
  timestamp is reordered traffic rather than corruption, so no rejection or
  violation count replaces the check.
- The value does not enter the simulation, so there is no determinism, CRC,
  save, or replay exposure.
