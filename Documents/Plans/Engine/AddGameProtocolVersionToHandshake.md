<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-25T23:19:55.532Z","dependsOn":[],"tier":3} -->
# Add Game-Owned Network Protocol Version to Client-Server Handshake

## Context

`ClientHelloMessage` (`Engine/Source/Network/NetworkMessages.h:407-427`) carries
only the shared engine protocol version (`uiProtocolVersion`, set from
`engine::kiProtocolVersion` in `Engine/Source/Network/NetworkProtocol.h:48`),
the deterministic frame version (`iFrameVersion`, set from
`game::Frame::kiVersion`), the packed-data integrity token
(`uiPackIntegrityToken`), and the client GUID (`guid`). Both
`Client::SendHello` (`Engine/Source/Network/Client/Client.cpp:1114-1130`) and
`Server::ClientHello` (`Engine/Source/Network/Server/Server.cpp:756-795`)
exchange and validate only those four fields.

Because `kClientHello` has no game-owned wire version, every incompatible
game-layer wire change — changing `GamePacketType` enumerators, `GameMessages`
payloads, or any `StatusChange` wire payload (`StatusChangeType` set/order or
any `StatusChangeData` arm's `Fields()`) — currently requires incrementing
shared `engine::kiProtocolVersion` (`Engine/Source/Network/AGENTS.md:28-40`,
`Projects/BrokenEngineSandbox/Source/Network/AGENTS.md:39-44`,
`Documents/Architecture/Network.md:415`). `Frame::kiVersion` and
`FrameInput::kiVersion` gate deterministic Frame/save/replay and replay-input
compatibility respectively and are not substitutes for the wire protocol gate.

Coupling game-layer wire evolution to shared `engine::kiProtocolVersion` forces
every game wire change to touch `Engine/Source/Network/NetworkProtocol.h` and
invalidates connections across unrelated game projects sharing the engine.
Adding a game-owned protocol version (`game::kiGameProtocolVersion`) to the
handshake lets each game project version its own packets and `StatusChange`
wire payloads independently while `engine::kiProtocolVersion` continues to gate
shared engine transport and packet layouts.

## Design

### Recommended game-owned constant and ownership split

- **Game contract constant (recommended):** define
  `inline constexpr int64_t kiGameProtocolVersion = 1;` in `namespace game`
  inside each game project's `Source/Network/GamePacketType.h` (for example,
  `Projects/BrokenEngineSandbox/Source/Network/GamePacketType.h`). Rationale:
  `Source/Network/GamePacketType.h` already owns the game wire packet enum
  (`game::GamePacketType`) and contract table (`game::GetGamePacketContract`),
  compiles in both `BT_CLIENT` and `BT_SERVER` builds, is already included
  directly by `Engine/Source/Network/Server/ServerSessionBase.cpp:13`, and sits
  outside `Pch.h` so incrementing `game::kiGameProtocolVersion` avoids a full
  PCH rebuild.
- **Version ownership boundary:**
  - `engine::kiProtocolVersion` (`Engine/Source/Network/NetworkProtocol.h`):
    owns engine-layer wire compatibility — engine packet layouts in
    `NetworkMessages.h`, `PacketType` values below `kGamePacketStart`,
    `NetworkSerialization` status-change batch envelope/framing, and engine
    contract payload-header requirements.
  - `game::kiGameProtocolVersion` (`Source/Network/GamePacketType.h`): owns
    game-layer wire compatibility — `GamePacketType` set/order, `GameMessages`
    payload layouts, and `StatusChange` wire payloads (`StatusChangeType`
    set/order and any `StatusChangeData` arm's `Fields()`).
  - `game::Frame::kiVersion` and `game::FrameInput::kiVersion` keep their
    existing deterministic-Frame/save/replay and replay-input roles; neither
    substitutes for `game::kiGameProtocolVersion`.

### Handshake wire layout and shared protocol bump

- **`Engine/Source/Network/NetworkMessages.h` (`ClientHelloMessage`):**
  - Recommended field and position: add `uint32_t uiGameProtocolVersion = 0;`
    immediately after `uint32_t uiProtocolVersion = 0;`. Rationale: `uint32_t`
    mirrors `uiProtocolVersion` and follows `Documents/C++StyleGuide.txt` rule
    13 for serialized fixed-width fields, and placing it immediately after
    `uiProtocolVersion` keeps wire field order aligned with
    `Server::ClientHello` validation order (`uiProtocolVersion` ->
    `uiGameProtocolVersion` -> `iFrameVersion` -> `uiPackIntegrityToken` ->
    `guid`).
  - Update `ClientHelloMessage::kiFixedSize` to include the extra
    `sizeof(uint32_t)` (`25` bytes total), updating `kiMinSize`
    (`kiFixedSize + kiGuidSize`) from `37` to `41` bytes while retaining
    `kiMaxSize = 101`.
  - Update `ClientHelloMessage::Visit` to visit
    `rMessage.uiGameProtocolVersion` immediately after
    `rMessage.uiProtocolVersion`.
  - `GetClientPacketContract(PacketType::kClientHello)` in
    `Engine/Source/Network/NetworkProtocol.h:167` already derives
    `.iMinimumSize` and `.iMaximumSize` from `ClientHelloMessage::kiMinSize`
    and `kiMaxSize`, so the contract gate updates automatically.
- **`Engine/Source/Network/NetworkProtocol.h`:**
  - Increment `engine::kiProtocolVersion` from `60` to `61` because
    `ClientHelloMessage` itself gains a wire field.
  - Keep one current format with no backward-compatibility shim: a protocol-60
    client sending 37 bytes is rejected by the `kClientHello` minimum-size gate
    (`41` bytes), and any mismatched `uiProtocolVersion` within `[41, 101]`
    bytes is rejected by the `kiProtocolVersion` gate in `Server::ClientHello`.

### Client send and server validation

- **`Engine/Source/Network/Client/Client.cpp` (`Client::SendHello`):**
  - Include `"Network/GamePacketType.h"` in the game-include group (obeying
    `Documents/C++StyleGuide.txt` rule 47).
  - Populate `message.uiGameProtocolVersion` from
    `static_cast<uint32_t>(game::kiGameProtocolVersion)` alongside
    `message.uiProtocolVersion` in `Client::SendHello`.
- **`Engine/Source/Network/Server/Server.cpp` (`Server::ClientHello`):**
  - Include `"Network/GamePacketType.h"` in the game-include group.
  - Immediately after the `kiProtocolVersion` check and before the
    `game::Frame::kiVersion` check, compare
    `int64_t iClientGameProtocolVersion = message.uiGameProtocolVersion;`
    against `game::kiGameProtocolVersion`.
  - On mismatch, format
    `"Game protocol version mismatch: server is %u, client is %u"` with
    `static_cast<unsigned int>(game::kiGameProtocolVersion)` and
    `static_cast<uint32_t>(iClientGameProtocolVersion)`, log a `kNetwork`
    `kWarning` matching the `Server::ClientHello Rejecting Client:` format,
    call `RejectHello(rClient, pcMessage)`, and return.
  - Following `Engine/Source/Network/AGENTS.md` `## Corrupt Input Policy`, a
    game protocol mismatch is a protocol/version rejection handled by
    `RejectHello` (`kServerConnectionResponse` with `uiAccepted = 0`,
    `enet_peer_disconnect_later`, `RemoveClient`), not a contract violation.

### Documentation and contract updates

- `Engine/Source/Network/AGENTS.md`: update `## Transport Contracts` to split
  `engine::kiProtocolVersion` (engine wire layouts and packet types) from
  `game::kiGameProtocolVersion` (game packet types, `GameMessages`, and
  `StatusChange` payloads), and add `game::kiGameProtocolVersion` to the direct
  engine/game symbol list in `## Ownership`.
- `Engine/Source/Network/Server/AGENTS.md`: update `## Session Invariants` to
  include game protocol alongside engine protocol, Frame version, and manifest
  identity in the Hello acceptance rule.
- `Documents/Architecture/Network.md`: update the `kClientHello` row in
  `Client -> Server Contract` to reference
  `NetworkMessages::ClientHelloMessage::kiMinSize` / `kiMaxSize` (or the updated
  minimum size) and list `kiProtocolVersion` -> `game::kiGameProtocolVersion`
  -> `game::Frame::kiVersion` -> manifest integrity token, moving game
  `StatusChange` payload layout ownership to `game::kiGameProtocolVersion`, and
  document the protocol 61 `ClientHello` field addition and version split in
  the protocol history below the table.
- `Projects/BrokenEngineSandbox/Source/Network/AGENTS.md`,
  `Projects/BrokenEngineSandbox/Source/Frame/AGENTS.md`, and
  `Projects/BrokenEngineSandbox/Source/Frame/StatusChange.h:17`: update game
  wire-versioning statements to name `game::kiGameProtocolVersion` rather than
  `engine::kiProtocolVersion`.

### Invariants and non-impact

- **Tier trigger:** Tier 3 — invariant/integration
  (`.agents/references/risk-tiers.md`): changes the `kClientHello` wire layout
  (`ClientHelloMessage`), bumps `engine::kiProtocolVersion`, modifies the
  handshake trust-boundary gate in `Server::ClientHello`, and adds a new
  engine/game contract constant spanning Engine Network and game Network.
- **Determinism, CRC, saves, replays, and `.pack`:** none — `kClientHello` runs
  pre-simulation during connection bootstrap only; `Frame::kiVersion`,
  `FrameInput::kiVersion`, `uiSharedCrc`, grid saves, replay streams, and
  packed data files are untouched.
- **Affinity, threading, and allocation:** unchanged — `Client::SendHello`
  (`BT_CLIENT`) and `Server::ClientHello` (`BT_SERVER`) remain main-thread-only
  and workbuffer-backed with no new heap allocation.
- **Non-game targets:** `ModelViewer`, `ServerMonitor`, `DataPacker`, and
  `WorktreeCli` do not compile `Client.cpp` or `Server.cpp` and do not include
  `GamePacketType.h` (`ModelViewer` only includes `NetworkProtocol.h` /
  `NetworkMessages.h`).

## Critical files

- `Engine/Source/Network/NetworkProtocol.h` (`kiProtocolVersion`,
  `GetClientPacketContract`)
- `Engine/Source/Network/NetworkMessages.h` (`ClientHelloMessage`)
- `Engine/Source/Network/Client/Client.cpp` (`Client::SendHello`)
- `Engine/Source/Network/Server/Server.cpp` (`Server::ClientHello`)
- `Projects/BrokenEngineSandbox/Source/Network/GamePacketType.h`
  (`game::kiGameProtocolVersion`)
- `Projects/BrokenEngineSandbox/Source/Frame/StatusChange.h` (wire-bump comment)
- `Engine/Source/Network/AGENTS.md`
- `Engine/Source/Network/Server/AGENTS.md`
- `Documents/Architecture/Network.md`
- `Projects/BrokenEngineSandbox/Source/Network/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Frame/AGENTS.md`

## In scope

- Adding `uiGameProtocolVersion` to `NetworkMessages::ClientHelloMessage` and
  updating `kiFixedSize` / `kiMinSize` and `Visit` in
  `Engine/Source/Network/NetworkMessages.h`.
- Incrementing `engine::kiProtocolVersion` (`60 -> 61`) in
  `Engine/Source/Network/NetworkProtocol.h`.
- Sending `game::kiGameProtocolVersion` in `Client::SendHello`
  (`Engine/Source/Network/Client/Client.cpp`) and validating/rejecting it in
  `Server::ClientHello` (`Engine/Source/Network/Server/Server.cpp`).
- Defining `inline constexpr int64_t kiGameProtocolVersion = 1;` in
  `Projects/BrokenEngineSandbox/Source/Network/GamePacketType.h` (and in each
  other game project's `Source/Network/GamePacketType.h` present in the
  checkout so every game project satisfies the engine/game contract and
  compiles).
- Updating `Projects/BrokenEngineSandbox/Source/Frame/StatusChange.h:17`,
  `Engine/Source/Network/AGENTS.md`, `Engine/Source/Network/Server/AGENTS.md`,
  `Documents/Architecture/Network.md`,
  `Projects/BrokenEngineSandbox/Source/Network/AGENTS.md`, and
  `Projects/BrokenEngineSandbox/Source/Frame/AGENTS.md` to document the
  engine vs. game protocol split.

## Out of scope

- Backward-compatibility support for protocol-60 clients or dual-size Hello
  parsing.
- Automatic compile-time hashing of `StatusChange` or `GameMessages` layouts.
- Changing `game::Frame::kiVersion`, `game::FrameInput::kiVersion`,
  `Version.h::kiGameVersion`, `NetworkSerialization`, grid saves, replay
  streams, or `.pack` formats.
- Adding new AgentHarness commands or hand-edited test files solely to trigger
  handshake rejections.
- Changes to `ModelViewer`, `ServerMonitor`, `DataPacker`, or `WorktreeCli`.

## Acceptance criteria

- **AC-1 (Build and include order):** `BrokenEngineSandbox` and
  `BrokenEngineSandboxServer` (`Debug|x64`, plus any other game project present
  in the checkout) compile and link cleanly through `/compile`, and
  `Invoke-IncludeOrderCheck.ps1` reports `status: pass` with `0` violations on
  all modified C++ files.
- **AC-2 (Live loopback handshake):** Launching `BrokenEngineSandbox` client
  and server (`Debug|x64`, `--loopback-only`) through `/agent-harness`,
  connecting via loopback, and running past handshake completes cleanly:
  server logs `Server::ClientHello Accepted`, `status` reports
  `clientCount == 1`, and simulation ticks advance with zero
  `RecordContractViolation` entries and zero CRC/desync errors.
- **AC-3 (Mismatch rejection path):** Verified by direct code inspection of
  `ClientHelloMessage::Visit`,
  `GetClientPacketContract(PacketType::kClientHello)`, `Client::SendHello`,
  `Server::ClientHello`, and `RejectHello` (and optionally a temporary
  `// TEMP START` / `// TEMP END` verification build whose client/server
  `game::kiGameProtocolVersion` values differ while `engine::kiProtocolVersion`
  matches, restored before review): a mismatched `uiGameProtocolVersion` logs `Server::ClientHello Rejecting Client: ...` with
  `Game protocol version mismatch: server is <S>, client is <C>`, sends
  `kServerConnectionResponse` (`uiAccepted = 0`) with that message, disconnects
  and removes the client via `RejectHello`, and records zero contract
  violations.
- **AC-4 (Documentation and static checks):** All listed `AGENTS.md` files,
  `Documents/Architecture/Network.md`, and `StatusChange.h:17` accurately
  describe the `engine::kiProtocolVersion` vs. `game::kiGameProtocolVersion`
  split, and `Invoke-StaticChecks.ps1` passes with zero errors.

## Notes

- **Risk tier:** Tier 3 (`.agents/references/risk-tiers.md`) — wire protocol
  layout change (`ClientHelloMessage`), shared `engine::kiProtocolVersion`
  bump, handshake trust-boundary validation change, and engine/game contract
  extension.
- **Engine/game contract:** Because `Client.cpp` and `Server.cpp` directly read
  `game::kiGameProtocolVersion` from `Network/GamePacketType.h`
  (`Engine/Source/AGENTS.md` `## Hub Conventions`), every game project built on
  Broken Engine must define `inline constexpr int64_t kiGameProtocolVersion` in
  its own `Source/Network/GamePacketType.h`.
- **Packet sizing:** `ClientHelloMessage::kiFixedSize` increases from `21` to
  `25` bytes and `kiMinSize` from `37` to `41` bytes; `kiMaxSize` remains `101`.
