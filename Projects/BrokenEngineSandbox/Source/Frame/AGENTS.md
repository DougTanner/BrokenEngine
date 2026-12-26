# Frame - Game Simulation

## Overview

Game frame state extends the engine base with space-combat collections and
deterministic phase hooks.

Update `../../../../Documents/Architecture/FrameUpdatePipeline.md` when phase
order or participation changes.

## Invariants

- The tick phases implemented here are called by engine-owned `RunFrameTick`
  (`../../../../Engine/Source/Frame/AGENTS.md`). CRC-affecting fixed-tick
  decisions use `Frame`, `FrameInput`, `CellStaticData`, or explicit phase
  parameters, not `game::gpGame`, wall-clock time, or client render state; if
  required input is unavailable, stop and resolve ownership.
- Game Interpolate Update receives its own cell's `CellStaticData` explicitly
  from both the fixed-tick and render callers and forwards it through the game
  collection tuple.
- Every game collection pair registers in the tuples in `FrameCollections.h`;
  no collection has explicit per-collection dispatch. Register new collections
  in the correct tuple and preserve deterministic ordering: the three ship types
  follow in `ShipType` order, which `ForEachShipType` and
  `Frame::OwnershipLayers` share. The client's tuples alone append the
  client-only Wrecks after Battleships (`Collections/Battleships/AGENTS.md`
  `## Wreck Invariants`). `GameServerInterpolateCollections` and
  `GameServerPostRenderCollections` list the collections both builds hold;
  `Frame::kiVersion`, `Crcs`, `LogDifferences`, and `ServerRead` with its pair
  check walk only them, and a server-build `static_assert` keeps them equal to
  the server's build-local tuples. `FrameInterpolate::Values()` and
  `FramePostRender::Values()` list the game frame-wide values under the engine
  `Values()` rule (`../../../../Engine/Source/Frame/AGENTS.md`
  `## Collection and Serialization Invariants`).
- `SharedCrcMembers()` is a subset of `SharedMembers()`. Full `Write()`/`Read()`
  is build-local; `ServerRead()` consumes the shared cross-build format. Both
  `Read()` and `ServerRead()` require exact Interpolate/PostRender count and
  capacity parity across every collection pair they read and rebuild ID maps
  (`../../../../Engine/Source/Frame/Collections/AGENTS.md`); build-local reads
  replace the destination only after the full frame passes that check.
- `Frame::kiVersion` composes the navigation version, the simulation tuning
  fingerprint (`kiSimulationTuningFingerprint`), and collection versions. Bump
  its base when CRC semantics change without a contributing version bump.
- At save/replay read boundaries, reject a non-finite ship-spawn timer or one at
  or above `kfShipSpawnInterval` as a corrupt stream, and leave smaller finite
  values unchanged before the loop that repeatedly subtracts the interval. Also
  reject a mirror-fleet uuid range (below) whose first value exceeds its end or
  whose end exceeds `uiNextUuid`.
- A cell's random-spawn ships form two mirror fleets, each sized per type by
  the cell's non-dying fleet ships of that type, up to the wave cap
  `kiMaximumFleetSize`. A fleet is known by its own `FramePostRender` range of
  `uiNextUuid` values its last spawn used
  (`uiMirrorFleet<N>FirstUuid`/`uiMirrorFleet<N>EndUuid`): it is alive while a
  non-dying ship row's registry id lies in that range, and each spawn attempt
  respawns whole, one wave per type in `ShipType` order, every fleet that is
  not; a short or partly destroyed fleet is never refilled. Random-spawn ships
  are never removed when the fleet shrinks or leaves the cell. Each ship a wave
  places draws one coin toss right before its `Spawn` call, and a skipped
  chevron slot draws none; a win sets its `ShipOrders::kTargetFlagship`
  (`Collections/Ships/AGENTS.md`).
- At the same read boundaries (`ValidatePushers`), non-dying Fighters, Omnis,
  and Battleships must own the Pushers rows one-to-one through nonzero
  `pPushers` handles; dying ships must have zero handles. Reject missing,
  duplicate, or orphan ownership, and any Pushers row with nonzero
  `pLifecycleFlags` or non-finite horizontal position or radius, after
  rebuilding ID maps. The
  [shared ship policy](Collections/Ships/AGENTS.md#ship-invariants) owns the
  death transition. Build-local reads also validate blaster and missile
  kinematics (`ValidateProjectileKinematics`): every position and velocity must
  pass `common::IsValidVector` (four finite lanes and canonical W); blasters
  and living missiles must lie inside `engine::IsInsideCell`, while dying
  missiles must lie inside `engine::IsInsideElevationGrid`; a flying missile —
  neither falling nor dying — must have zero velocity Z (any finite height is
  valid during its return to the base height,
  `Collections/Missiles/AGENTS.md` `## Invariants`); every missile row (flying,
  falling, or dying) must satisfy the squared-magnitude bound shared with
  `ValidateShipPostRenderPostRead` (`Collections/Ships/ShipBehaviours.h`) on
  `pVecVelocities` and `pfAccelerations`, its `pVecDestinations` entry must be
  either `XMVectorZero()` or a `common::IsValidVector<true>` position, its
  `pVecTargetOffsets` entry must pass `common::IsValidVector<false>` with zero Z
  and a finite squared-magnitude bound, and its `pDestroyedTimes` entry must be
  exactly the live sentinel `MissilesPostRender::Spawn` sets when not dying, or
  a positive countdown of at most `kMissileDestroyTime` when dying. They also
  reject any row of a `GameServerPostRenderCollections` collection with
  `kTransfer` set.
- Navigation and elevation are deterministic derived data excluded from both the
  CRC and persisted frame payload. The game derives the clearance tiers and each
  tier's `engine::NavigationGraphSpec` entry (`TerrainUtils.h`) and hands them
  to engine startup, the only way engine navigation gets them. A tier's
  clearance comes from the packed hull reach of the ship types it serves, and
  its contour height from their deepest packed hull bottom
  (`Collections/Ships/ShipHitboxes.h`); the escort tier serves a fleet
  Battleship escorted by Fighters and the server's fleet spawn candidates, and
  random waves use their type's tier (`ShipNavigationTier`). Clearances above
  `kfCellLandMarginMeters` are an accepted limit (`NavigationClearanceMeters`).
  `../../Data/TuningConstants.json` defines `kfBaseHeightMeters` under the
  engine's base-height contract (`../../../../Engine/Source/Frame/AGENTS.md`
  `## Architecture`).
- Status changes are consumed here: `kUpdateShip`, `kUpdateFleet`,
  `kUpdateSquadronOrders`, and `kDestroyShip` in Update, after every ship
  Update; spawn and transfer status changes in the post-tick batch, outside the
  tick phases, through `ApplySpawnStatusChange` (`StatusChange.h`). Their
  serialized tags and wire rule are owned by game Network
  (`../Network/AGENTS.md`).
- `FrameInput` — the per-tick deterministic unit, a versioned serializable list
  of `StatusChange`s — is declared here (`FrameInput.h/.cpp`) and serialized by
  the engine stream functions in `FrameBase.h`, compiles in both builds, and
  feeds the tick pipeline, server broadcast, and replay
  (`../../../../Engine/Source/File/AGENTS.md`). Instances are never built from
  hardware input; the server, client reconciler, and replay reader generate
  them. Bump `FrameInput::kiVersion` on any change to the bytes a server build
  writes — the stream format, the `StatusChange` payload, or the replay
  difference stream's post-dispatch channel layout, whose records carry
  `FrameInput` payloads. The version is the only guard: replays validate it, and
  the difference stream checks no payload size. A `BT_CLIENT`-only member
  persists no byte and takes no bump; a wire-visible change also takes the
  separate `game::kiGameProtocolVersion` bump owned by `../Network/AGENTS.md`.
  `Crc()` serves the replay `DifferenceStream` (skipping identical consecutive
  differences) and diagnostics; reconciliation desync detection compares `Frame`
  CRCs, not `FrameInput::Crc()`.
- Variant read: reading a `StatusChange` must seat the correct `std::variant`
  alternative (via `DefaultDataForType`) before `common::Read` runs —
  `std::visit` assumes the active alternative already matches the type tag.
  After each payload read the engine replay reader (`engine::ReadFrameInput`,
  `../../../../Engine/Source/Frame/AGENTS.md`) calls
  `AdmitFrameInputStatusChange`, which rejects any payload failing
  `IsAdoptableStatusChange` (`StatusChange.cpp` owns the per-payload
  adoptability checks, including Omni `ShipFlags::kLaunching`) or any
  fleet-controlled ship spawn payload with global ID 0.
- Delayed behavior updates use countdowns that transfer with the entity;
  transfer and spawn status changes apply immediately. Destroy status changes
  follow the shared ship lifecycle contract (`Collections/Ships/AGENTS.md`
  `## Ship Invariants`).
- Battleship missile targeting is owned by `Collections/Battleships/AGENTS.md`
  and Missiles Update targeting by `Collections/Missiles/AGENTS.md`.
- `Frame::OwnershipLayers` maps the engine registry's ownership layer onto each
  ship type's PostRender columns, one layer per type; `Frame::OwnedEntityCount`
  counts a frame's fleet-controlled rows.
- Cell containment uses `engine::IsInsideCell`; a transfer producer calls
  `PrepareTransferRequest` only for a position that fails it, because
  `CellExitDirection` names no direction for an inside position.
- `GetServerCellStatistics` and its row labels `kServerEntityCountNames`
  (`ServerCellStats.h`, server-only) are the cell-statistics names the
  engine-owned Server Monitor snapshot consumes
  (`../../../../Engine/Source/Server/AGENTS.md`): it reads one cell's frame and
  returns its tick, time, and collection populations by value, the populations
  as `entityCounts` rows indexed by `ServerEntityCount`. Keep it observational —
  no stored state, no display knowledge — and add fields here rather than
  opening a second display path into game collections.
- `PublishServerEntityCounts` (same header) is the server's only writer of the
  Fighters, Omnis, Battleships, Blasters, and Missiles profile counters, which
  the client publishes from the render path instead. It runs once per advancing
  tick from the post-tick client-finalize hook (`../Network/Server/AGENTS.md`),
  so totals describe the tick that just finished; the Server Monitor snapshot
  must not become a second writer.

## See Also

- `../../../../Documents/Architecture/GameReconciliation.md`
