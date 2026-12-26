# Game Network - Sessions and Game Wire Payloads

Game-layer packet extensions, status-change payload formats and their per-type
read/write (`StatusChangeCodec`), and multiplayer orchestration. Engine
transport, channels, ACK state, cursors, hostile-input enforcement, and the
status-change batch envelope, ordering, and framing are owned by
`../../../../Engine/Source/Network/AGENTS.md`.

## Game Packet Contracts

- `GamePacketType` starts at `engine::PacketType::kGamePacketStart`; enumerator
  order is wire order and new values append. Every client-to-server type needs a
  game contract row and follows the engine validation and rate-limit checklist.
  Incompatible changes to `GamePacketType`, `GameMessages`, or `StatusChange`
  wire payloads increment `game::kiGameProtocolVersion` in `GamePacketType.h`.
- Drained game packets arrive with their type byte removed. A server-to-client
  fixed payload has no contract row, and the client trusts its size under the
  corrupt-input policy; client-to-server sizing follows
  `../../../../Engine/Source/Network/AGENTS.md` `## Transport Contracts`.
  Variable payloads decode through the engine-owned
  `NetworkMessages::MessageReader`, whose bounded-read rules are in that same
  section.
- Fleet synchronization consumes matching raw packets and replaces the whole
  destination with each decoded sync; an empty fleet list is still an applied
  result.
- The server sends a map fleet marker list only in answer to a client's
  `kClientMapFleetMarkersRequest`, on the unreliable channel; the client
  replaces its whole marker list with each one it decodes, so the next request's
  reply replaces a lost one.

## Status-Change Wire Format

- `StatusChangeType` is declared with Frame status data, but its wire
  compatibility contract is owned here: enumerator order is wire order, and any
  change to the set or order also takes the `FrameInput::kiVersion` bump.
  `StatusChangeCodec` is table-driven (it writes and reads each payload's
  `Fields()` list through the engine field codec), so adding a type requires a
  `StatusChangeData` variant arm whose payload has `Fields()` and default-data
  handling in `DefaultDataForType`; keep the per-item maximum large enough for
  every payload.
- Any incompatible `StatusChange` payload (any `StatusChangeData` arm's
  `Fields()`) layout change — enumerator set or order, type tag, field order,
  field width, variant arm membership, or per-item wire size — requires the game
  codec author to increment `game::kiGameProtocolVersion` in `GamePacketType.h`;
  Engine Network owns the Hello rejection gate.
- The `game::kiGameProtocolVersion` gate is distinct from
  `engine::kiProtocolVersion` (engine wire compatibility),
  `FrameInput::kiVersion` (replay-input compatibility), and `Frame::kiVersion`
  (deterministic-Frame/save/replay compatibility); neither Frame version
  substitutes for the game protocol bump.
- Client-only values still occupy identical server-side wire space.
- A `StatusChange` payload member the codec deliberately never writes or reads
  occupies no wire bytes, so it takes no protocol bump; the server supplies such
  a member locally.
- `GameMessages` owns the field order and byte size of game payloads. Each
  message struct carries one `Visit` descriptor that both the writing and the
  reading side route through, plus a `static_assert`ed `kiSize`. Add or change a
  game payload there rather than hand-writing a write on one side and a matching
  read on the other, which is how the two sides drift apart.

## Layering

- Top-level code owns packet identifiers, shared game payload codecs, and
  side-agnostic parsing.
- `Client/AGENTS.md` owns reconciliation and client game-session behavior.
- `Server/AGENTS.md` owns fleets, client management, and the game policy the
  engine-owned transfer and broadcast machinery works on.
- Detailed rollback and packet flow belong in
  `../../../../Documents/Architecture/GameReconciliation.md` and
  `../../../../Documents/Architecture/Network.md`.
