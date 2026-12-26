<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-26T19:06:36.936Z","dependsOn":[],"tier":3} -->
# Validate saved uiNextUuid and server collection pIds in engine Frame

## Context

`FramePostRenderBase::MakeUuid` (`Engine/Source/Frame/FrameBase.h:212-216`)
packs each cell's 16-bit `uiFrameIdentifier` into the upper 16 bits and the low
48 bits of `uiNextUuid++` into the lower 48 bits. Server-side `kIdToIndex`
collections (`Pushers` in `Engine/Source/Frame/Collections/Pushers/` and game
server collections such as `Fighters`, `Omnis`, and `Battleships` in
`Projects/BrokenEngineSandbox/Source/Frame/Collections/`) mint every row ID
from `uiNextUuid` through `AddIndexableElement`
(`Engine/Source/Frame/Collections/CollectionLifecycle.h:77-83`).

The shared engine frame read path does not currently validate `uiNextUuid` or
server `kIdToIndex` row IDs against the frame's counter and identifier:

- `FramePostRenderBase::Read` (`Engine/Source/Frame/FrameBase.cpp:99-104`)
  deserializes `uiNextUuid` (`Engine/Source/Frame/FrameBase.h:200,268`) with no
  lower or upper bound check, admitting `uiNextUuid == 0` or values above the
  48-bit headroom limit `engine::kuiUuidCounterLimit` (`1ui64 << 47`), which is
  currently defined only in the server agent header
  `Engine/Source/Agent/Commands/FrameEdit.h:17` and checked only by
  `edit_frame`
  (`Projects/BrokenEngineSandbox/Source/Agent/Commands/ServerFrameEdit.cpp:198`).
- `ValidateBaseCollectionPairs` (`Engine/Source/Frame/FrameBase.cpp:140-143`)
  and `ValidateCollectionPair` (`Engine/Source/Frame/FrameUtils.h:413-424`)
  call `OptionalIdToIndex::RebuildFromIds`
  (`Engine/Source/Frame/Collections/Collection.h:167-182`), which rejects only
  zero and duplicate IDs. It does not check that each saved server row ID's
  upper 16 bits equal `uiFrameIdentifier` or that its low 48-bit counter is
  nonzero and strictly below `uiNextUuid`.
- When a corrupt grid save supplies `uiNextUuid == 0`, a wrapped/excessive
  counter, or a rewound `uiNextUuid` at or below a live row's counter,
  `AddGeneratedIndexableElement`
  (`Engine/Source/Frame/Collections/CollectionLifecycle.h:69-71`) calls
  `idToIndexMap.insert_or_assign(newId, iSpawnIndex)`, silently overwriting a
  live row's map entry and breaking the `idToIndexMap` bijection (or minting an
  invalid zero UUID when `uiFrameIdentifier == 0`).

This follow-up originated as an `/over-engineering-review` design suggestion
approved for filing as a shared engine Plan so every game enforces one UUID
counter and live-row ID validator in the engine frame save-read path rather
than duplicating it per game.

## Design

Recommended: move `kuiUuidCounterLimit` into `Engine/Source/Frame/FrameBase.h`
alongside `uiNextUuid` and `MakeUuid`, validate `uiNextUuid` on server
build-local frame reads, and validate server `kIdToIndex` `pIds` inside the
shared pair-validation helpers in `Engine/Source/Frame/FrameUtils.h` and
`Engine/Source/Frame/FrameBase.cpp`. Keeping the new checks under
`#if defined(BT_SERVER)` on the build-local read path enforces the server save
trust boundary for every game while leaving two client paths untouched:
(1) `Frame::ServerRead` (`Engine/Source/Network/Client/Client.cpp:412`), which
trusts server-to-client snapshots under ENet's checksum per
`Engine/Source/Network/AGENTS.md` `## Corrupt Input Policy`, and (2) client
`TransferViaStream` callers (`ClientDesyncProbe.cpp:124`,
`ReconcileReplayTick.cpp:196`), whose `Collections()` include client-only
`kIdToIndex` collections (`AreaLights`, `Billboards`, `HexShields`,
`PointLights`, `SmokeTrails`, `WindTrails`, `Sounds`) minted from
`uiNextVisualUuid` or `uiNextSoundUuid` rather than `uiNextUuid`.

- **`Engine/Source/Frame/FrameBase.h`**:
  - Move `inline constexpr uint64_t kuiUuidCounterLimit = 1ui64 << 47;` beside
    `uiNextUuid` / `MakeUuid` (and share a named low-48-bit mask constant, such
    as `kuiUuidCounterMask = 0x0000'FFFF'FFFF'FFFFui64`, between `MakeUuid` and
    the validator so the bit layout has one definition).
- **`Engine/Source/Agent/Commands/FrameEdit.h:15-17`**:
  - Remove the duplicate `kuiUuidCounterLimit` definition now that `FrameBase.h`
    provides `engine::kuiUuidCounterLimit` through `Frame/Frame.h`.
- **`Engine/Source/Frame/FrameBase.cpp:99-104`**:
  - In `FramePostRenderBase::Read`, right after `FrameValuesRead<false>`,
    under `#if defined(BT_SERVER)`, reject
    `uiNextUuid == 0 || uiNextUuid > kuiUuidCounterLimit` with
    `std::ios_base::failure` so `uiNextUuid` is already validated before game
    `FramePostRender::Read` checks such as `AdmitMirrorFleetUuids`
    (`Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp:25-32`).
- **`Engine/Source/Frame/FrameUtils.h:413-437` and
  `Engine/Source/Frame/FrameBase.cpp:140-143`**:
  - Extend the build-local pair-validation path (`ValidateBaseCollectionPairs`
    and an overload or parameter of `ValidateCollectionPairs` taking
    `const FramePostRenderBase&`) so that under `#if defined(BT_SERVER)`, for
    every `HasIdToIndex<INTERPOLATE>` collection pair, each row ID in
    `rPostRender.pIds` is checked to satisfy:
    - upper 16 bits (`static_cast<uint64_t>(rId.uuid.iValue) >> 48`) equal
      `rFramePostRender.uiFrameIdentifier`
    - `uiCounter = static_cast<uint64_t>(rId.uuid.iValue) & kuiUuidCounterMask`
      is nonzero and strictly less than `rFramePostRender.uiNextUuid`,
    throwing `std::ios_base::failure` on any mismatch.
  - Keep `ValidateBaseServerCollectionPairs` and the two-argument
    `ValidateCollectionPairs` used by `Frame::ServerRead` free of these
    save-boundary checks.
- **`Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp:889-890` and
  `Projects/BrokenEngineSandbox/Source/Agent/Commands/ServerFrameEdit.cpp:196`**:
  - Pass `loadedFrame.postRender` to `engine::ValidateCollectionPairs` in
    `Frame::operator>>` so game server `kIdToIndex` collections (`Fighters`,
    `Omnis`, `Battleships`) run the same engine validator as `Pushers`.
  - Update the comment at `ServerFrameEdit.cpp:196` (currently claiming the save
    reader does not check the counter) to state that `edit_frame` still
    enforces monotonicity (`>= uiPreviousNextUuid`) even when no live rows
    remain, while keeping its `engine::kuiUuidCounterLimit` bound check.
- **Other game projects**: update `Frame::operator>>` in any other game project
  present in the executing checkout to pass `loadedFrame.postRender` to
  `engine::ValidateCollectionPairs`, and remove any duplicate per-game
  `uiNextUuid` / `pIds` save validator or duplicate `kuiUuidCounterLimit`
  constant.
- **`Engine/Source/Frame/AGENTS.md` and
  `Engine/Source/Frame/Collections/AGENTS.md`**: document the shared
  `uiNextUuid` and server `kIdToIndex` `pIds` save-read validation contract
  (naming identifiers without copying numeric values).

## Critical files

- `Engine/Source/Frame/FrameBase.h`
- `Engine/Source/Frame/FrameBase.cpp`
- `Engine/Source/Frame/FrameUtils.h`
- `Engine/Source/Agent/Commands/FrameEdit.h`
- `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`
- `Projects/BrokenEngineSandbox/Source/Agent/Commands/ServerFrameEdit.cpp`
- `Engine/Source/Frame/AGENTS.md`
- `Engine/Source/Frame/Collections/AGENTS.md`

## In scope

- Moving `kuiUuidCounterLimit` from `Engine/Source/Agent/Commands/FrameEdit.h`
  to `Engine/Source/Frame/FrameBase.h` and sharing the low-48-bit mask with
  `MakeUuid`.
- Validating `uiNextUuid` (`[1, kuiUuidCounterLimit]`) on server build-local
  reads in `FramePostRenderBase::Read` (`Engine/Source/Frame/FrameBase.cpp`).
- Validating server `kIdToIndex` collection `pIds` (matching
  `uiFrameIdentifier`, nonzero low-48 counter, strictly below `uiNextUuid`)
  through `ValidateBaseCollectionPairs` (`Engine/Source/Frame/FrameBase.cpp`)
  and `ValidateCollectionPairs` (`Engine/Source/Frame/FrameUtils.h`).
- Updating `Frame::operator>>` in
  `Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp`, updating the comment
  in `Projects/BrokenEngineSandbox/Source/Agent/Commands/ServerFrameEdit.cpp`,
  and applying the matching update and duplicate-validator removal to any other
  game project present in the executing checkout.
- Synchronizing `Engine/Source/Frame/AGENTS.md` and
  `Engine/Source/Frame/Collections/AGENTS.md`.

## Out of scope

- Changing `Uuid` bit layout, `MakeUuid` generation semantics, serialization
  format, CRC inputs, or `Frame::kiVersion`.
- Adding trust-boundary UUID checks to `Frame::ServerRead` /
  `ValidateBaseServerCollectionPairs` on the client network path (trusted
  server-to-client data under ENet's checksum).
- Validating client-only `uiNextVisualUuid` or `uiNextSoundUuid` counters or
  client-only visual/sound collection `pIds`.
- Changing `edit_frame`'s monotonicity check
  (`uiNextUuid >= uiPreviousNextUuid`) or its error message contract.
- Adding a new agent harness command or hand-crafted corrupt save file solely
  to trigger the rejection path.

## Risk and invariants

Tier 3. Trigger: spans independently owned subsystems (`Engine/Source/Frame/`,
`Engine/Source/Agent/`, and game `Frame` / `Agent`), modifies the aggregated
header `Engine/Source/Frame/FrameBase.h` (rebuilding both client and server
PCHs), and updates the shared frame deserialization pair-validation contract
called by every game project's `Frame::operator>>`.

- Determinism/CRC, wire format, and on-disk save format remain unchanged; no
  `Frame::kiVersion` bump is required.
- On `BT_SERVER`, `Collections()` equals `ServerCollections()` (compile-checked
  by `static_assert` in `FrameBase.h:299` and `FrameCollections.h:53-54`), and
  every server `kIdToIndex` row mints from `AddIndexableElement` (`MakeUuid`
  with `uiNextUuid` and `uiFrameIdentifier`), including cross-cell transfers via
  `ApplySpawnStatusChange`.
- On `BT_CLIENT`, `TransferViaStream` (`ClientDesyncProbe`,
  `ReconcileReplayTick`) and `Frame::ServerRead` (`Client.cpp`) must not compare
  client-only visual or sound collection `pIds` against `uiNextUuid`.
- Any rejection throws `std::ios_base::failure` inside `Frame::operator>>`'s
  local `loadedFrame` before move-assignment, leaving live frame state
  untouched.

## Acceptance criteria

- `engine::kuiUuidCounterLimit` is defined once in
  `Engine/Source/Frame/FrameBase.h` (removed from
  `Engine/Source/Agent/Commands/FrameEdit.h`) and shared with `edit_frame`.
- On server build-local frame reads (`Frame::operator>>`),
  `FramePostRenderBase::Read` rejects `uiNextUuid == 0` or
  `uiNextUuid > kuiUuidCounterLimit` with `std::ios_base::failure`.
- On server build-local frame reads, `ValidateBaseCollectionPairs` and
  `ValidateCollectionPairs` reject any server `kIdToIndex` row whose `pIds`
  upper 16 bits differ from `uiFrameIdentifier` or whose low 48-bit counter is
  `0` or `>= uiNextUuid`, throwing `std::ios_base::failure`.
- Client `TransferViaStream` and `Frame::ServerRead` do not check visual/sound
  `kIdToIndex` `pIds` against `uiNextUuid`, and `Frame::ServerRead` adds no
  client-side trust-boundary validation.
- No game project present in the executing checkout keeps a duplicate
  `kuiUuidCounterLimit` or duplicate per-game `uiNextUuid` / server `pIds`
  save validator.
- `BrokenEngineSandbox` client and server (and any other game project present
  in the executing checkout) build cleanly with no errors or warnings.
- Live verification via `/agent-harness` (the supplied evidence records no
  prior run) confirms normal server `save` followed by `load` round-trips
  cleanly and `edit_frame` on `uiNextUuid` continues to enforce
  `[current, 2^47]` (corrupt-save rejection paths not reachable through normal
  saves are verified by code inspection).

## Notes

- Line numbers are from commit `234a0053923549fe5dc62d5eccddd0d35449b191`.
- Nothing was built or run when authoring this Plan.
