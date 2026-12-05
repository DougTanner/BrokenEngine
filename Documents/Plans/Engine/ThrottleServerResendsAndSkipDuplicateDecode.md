<!-- broken-engine-plan/v2 {"createdUtc":"2026-12-04T14:28:58.905Z","dependsOn":[]} -->
# Throttle Server Resends and Skip Duplicate Client Decode

## Context

Under high-latency, lossy network conditions (`Profile` build with
`keNetworkSimulation = kChina`: 300-500 ms ping and 2.5% packet loss), two
coupled inefficiencies amplify resend traffic and waste client decode CPU:

1. `ServerBufferedFrames::SendResends`
   (`Engine/Source/Network/Server/ServerBufferedFrames.cpp:361-386`) scans
   every missing bit in `rAcknowledgmentState` and transmits up to
   `kiMaximumResendFrames` `PacketType::kServerCoordinateResend` packets on
   every 32 Hz server tick with no per-tick resend cooldown. Because a client's
   ACK for a resent tick takes one full round-trip time (300-500 ms, or 10-16
   server ticks at 32 Hz) to reach the server, the server re-transmits the same
   missing ticks on every tick during the RTT window (10-16x resend
   amplification).
2. `Client::ServerCoordinateUpdateOrResend`
   (`Engine/Source/Network/Client/Client.cpp:605-618`, inside its local
   `Receive` lambda) eagerly runs `DecompressStatusChangeBatch` (LZ4
   decompression) and copies `mStatusChangeScratch` into `update.statusChanges`
   for every arriving coordinate update or resend before checking whether the
   tick was already received or acknowledged.
   `ClientSessionRuntime::ApplyReceivedUpdates`
   (`Engine/Source/Network/Client/ClientSessionRuntime.cpp:624-627,643-647`)
   only discards duplicates (`rUpdate.iTick <= iConfirmedTick` or already
   present in `serverUpdates` / `rPending.updates`) after decompression and
   heap allocation have already occurred.

In `BrokenEngineSandbox` `kChina` stress runs (Run 1: 1 cell, 207 client drops
and 104 server drops; Run 2: 3-4 cells with up to 77 omnis, 25 fighters, and
87 blasters, 851 client drops and 143 server drops), `Server::SendResends`
triggered 38 transitions (Run 1) and 145 transitions peaking at `Count: 8`
(Run 2), with 19 `FloorStallResolved` events spanning 15-18 stalled ACKs.

## Design

Recommended approach (two complementary local changes with no wire format
change):

1. **Server per-frame resend cooldown (`ServerBufferedFrames::SendResends`):**
   Add fixed-size parallel arrays
   `int64_t piLastResentFrame[kiNetworkBufferSize]` and
   `int64_t piLastResentTick[kiNetworkBufferSize]` (initialized to `-1`,
   indexed by `iMissingFrame % kiNetworkBufferSize`) to
   `ClientConnection::SlotState`
   (`Engine/Source/Network/Server/Server.h:38-49`). Before calling
   `SendBufferedFramePacket` in `ServerBufferedFrames::SendResends`, compute
   the cooldown in server ticks as
   `std::clamp(static_cast<int64_t>(std::ceil(pPeer->roundTripTime *`
   `kiTickRate / 1000.0)), kiMinResendCooldownTicks, kiMaxResendCooldownTicks)`
   (`kiTickRate` from `Engine/Source/Frame/TimeStep.h`, with
   `kiMinResendCooldownTicks = 4` and `kiMaxResendCooldownTicks = 32`). Skip
   `iMissingFrame` when `piLastResentFrame[iRingIndex] == iMissingFrame` and
   `(iTick - piLastResentTick[iRingIndex]) < iCooldownTicks`; otherwise send
   and update both arrays with `iMissingFrame` and `iTick`. Reset both arrays
   to `-1` in `ClientConnection::FreeSlot` and on full-state
   reset/hold-release so a reused slot or hold-release burst is never
   suppressed.
2. **Client early duplicate rejection (`Client::ServerCoordinateUpdateOrResend`):**
   In `Client::ServerCoordinateUpdateOrResend`
   (`Engine/Source/Network/Client/Client.cpp:592-618`), when
   `actions & ClientSubscriptions::CoordUpdateFlags::kTrackTick` is set,
   inspect `AckState` (`iAcknowledgmentFloor`, `uiReceivedBitfieldLow`, and
   `uiReceivedBitfieldHigh` on `mSubscriptions.mCoordinateSlots.at(slot)`)
   before `DecompressStatusChangeBatch` and `update.statusChanges.assign`. If
   `rMessage.iTick` is already at or below `iAcknowledgmentFloor` or its bit is
   already set in the received bitfield, return early without decompressing,
   allocating `update.statusChanges`, or pushing to
   `mReceivedCoordinateUpdates`. Keep `kDesynchronizationDebugMode` behavior
   intact and keep RTT timestamp processing (`bProcessRoundTripTime`) ahead of
   the early return so RTT sampling is unaffected.

Rationale: Adding a server-side per-tick resend cooldown removes the 10-16x
bandwidth amplification at its source without changing the ENet protocol or
`kiProtocolVersion`, while early duplicate rejection in
`Client::ServerCoordinateUpdateOrResend` prevents any remaining duplicate or
reordered packets from paying LZ4 decode and heap-copy costs.

## Critical files

- `Engine/Source/Network/Server/Server.h` (`ClientConnection::SlotState`,
  `FreeSlot`)
- `Engine/Source/Network/Server/ServerBufferedFrames.cpp`
  (`ServerBufferedFrames::SendResends`, hold-release / full-state paths)
- `Engine/Source/Network/Client/Client.cpp`
  (`Client::ServerCoordinateUpdateOrResend`, `Client::TrackReceivedTick`)
- `Engine/Source/Network/Client/ClientSessionRuntime.cpp` (verify interaction
  with `ApplyReceivedUpdates` duplicate checks)

## In scope

- Per-slot, per-missing-tick resend cooldown state on
  `ClientConnection::SlotState` in `Engine/Source/Network/Server/Server.h` and
  cooldown gating inside `ServerBufferedFrames::SendResends` in
  `Engine/Source/Network/Server/ServerBufferedFrames.cpp`, including clearing
  cooldown state on slot reuse and preserving hold-release burst behavior.
- Early duplicate-tick check against `AckState` in
  `Client::ServerCoordinateUpdateOrResend`
  (`Engine/Source/Network/Client/Client.cpp`) before
  `DecompressStatusChangeBatch` and `update.statusChanges.assign`, preserving
  RTT sampling, `kDesynchronizationDebugMode`, and `TrackReceivedTick`
  disconnect checks.

## Out of scope

- Any wire-format change, new packet type, or `kiProtocolVersion` bump.
- Changes to `Client::SendAcknowledgement` cadence, ENet peer throttle
  configuration, or `NetworkSimulation` loss/delay profiles.
- Refactoring `ClientSessionRuntime::ApplyReceivedUpdates` beyond verifying
  that its existing `iConfirmedTick` and `serverUpdates` duplicate checks
  remain safe as a secondary guard.

## Acceptance criteria

- `BrokenEngineSandbox` client and server build cleanly in `Debug|x64` and
  `Release|x64`.
- Under a live `/agent-harness` `kChina` stress run (launch `Profile` server
  and client, `set_log_level {"category":"Network","level":"Verbose"}` on both,
  zoom out to subscribe 3-4 cells, inject 48 `SpawnOmni` entities across the
  subscribed cells, and run for at least 30 seconds at `1/1` timescale):
  - No `CONFIRMED DESYNC`, server CRC mismatch, contract violation, or
    `DEBUG_BREAK` occurs.
  - Missing ticks are resent at most once per RTT-based cooldown interval per
    slot rather than on every consecutive 32 Hz server tick, while
    `FloorStallResolved` recovery still completes without disconnects or
    full-state resync storms.
  - Duplicate coordinate updates/resends that match already-tracked ticks in
    `AckState` do not execute `DecompressStatusChangeBatch` in
    `Client::ServerCoordinateUpdateOrResend`.

## Notes

- Risk tier: **Tier 2** — scoped runtime behavior change inside Engine Network
  (`Network/Server` and `Network/Client`) with no wire/protocol, CRC,
  serialization, threading, or trust-boundary changes.
- Preserve the `Engine/Source/Network/Server/AGENTS.md` hold-release burst
  invariant: a hold-release burst after full-state adoption is exempt from
  normal resend gating.
- Preserve allocation tracking discipline: keep per-slot cooldown storage
  fixed-size (no per-tick heap allocations inside `SendResends`).
