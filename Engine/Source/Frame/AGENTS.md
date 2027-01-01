# Frame - Base Simulation State

## Overview

Engine-owned frame state, fixed-tick phase orchestration, per-cell static data,
collision, terrain sampling, navigation, and generic collections.

## Architecture

- `RunFrameTick` and `ActiveFrameReference` are engine-owned; the phase bodies
  are game-implemented (the game project's own `Source/Frame/AGENTS.md`).
  `RunFrameTick` verifies the required floating-point environment before
  advancing deterministic state, and the shared CRC is stamped after the tick
  phases and before server transfer harvest.
- `FrameInterpolateBase` owns continuous state used for fixed-tick
  interpolation; `FramePostRenderBase` owns committed deterministic state and
  per-tick queues. Fixed-tick Interpolate state may feed `FramePostRenderBase`
  and shared CRC state; shared PostRender/CRC state must not derive from a
  client render-interpolated frame or client-only collection member. Stop when a
  proposed source crosses or obscures this boundary.
- `FramePostRenderBase::transferRequests` is the base frame's only data member
  that names a game type, a deliberate exception to the engine/game contract:
  the cross-cell payload `game::TransferRequest` is game-defined, while the
  per-tick queue and the producer calls that fill it are engine-owned. The queue
  stays outside `Collections()`, CRC, serialization, and difference logging.
  `PrepareTransferRequest` rewrites a request's position into the destination
  cell's local frame once, and no consumer downstream converts it again.
- A simulation instant (`SimulationTime`, `TimeStep.h`) is integer
  nanoseconds, and no clock is stored: compute the current instant from the tick
  in hand through `TickToSimulationTime`. Convert a float length with
  `common::FloatSecondsToNanoseconds` before adding it to an instant or
  comparing it with an instant difference, and convert a difference once with
  `common::NanosecondsToFloatSeconds` before float math; chrono's implicit
  common type of `nanoseconds` and `duration<float>` compiles silently into
  float nanoseconds.
- Each client conversion point rebases a cell-local position into the camera
  cell's frame through a `RenderBasis` (`GridCoord.h`): collection render bodies
  read the per-cell one the render entry point stamps on the interpolate copy,
  and every other conversion point builds its own with `MakeRenderBasis`
  (`../Graphics/CameraBase.h`); none is published render-wide. Convert once,
  where the position reaches the GPU or a cross-cell query; never rewrite the
  position columns. The basis is client-only and stays out of CRC,
  serialization, and difference logging.
- Static cell data derives from the grid coordinate and packed island assets;
  elevation is shared, while navigation is server-built. Every cell is the same
  flat-top regular hexagon, twice `kfCellApothem` tall, centred on its local
  origin, and `GridCoord` holds its axial coordinates (`iQ`, `iR`). The cell
  shape is one constant stored nowhere, the `kCellDirections` table
  (`GridCoord.h`): its six edge neighbours in the fixed order
  `common::HexDirections` (`../../../Common/Math/MathUtils.h`) defines, each
  with its axial delta and centre offset. Containment, exit, transfer direction,
  and centre offsets all evaluate that table through the `FrameUtils.h` wrappers
  (`IsInsideCell`, `TracePointToCellExit`, `CellExitDirection`,
  `CellCenterOffset`), and adjacency (`GridDistance`) is pure axial arithmetic,
  so no save file or network payload carries a cell shape to validate. Form a
  neighbour or transfer-destination coordinate through `TryAddGridCoordinate`
  (`FrameUtils.h`), which may report that none exists.
- Collision and area-damage queues are thread-local because coord ticks may run
  in parallel. The `thread_local` containers in `Collision.cpp` and
  `AreaDamage.cpp` are `common::StableVector`s (`../../../Common/AGENTS.md`)
  sized on first use, with no tracking suppression: their constructors run
  during mimalloc's `mi_process_init`, before the allocator is ready, so
  allocating there would crash at process start. An overflow site keeps its
  `DEBUG_BREAK` naming the pre-allocate constant to raise. The exception is the
  collision layers, whose count is fixed at compile time: a `std::vector` sized
  once under `ScopedSuppressAllocationTracking`, whose overflow logs `kError`
  and asserts rather than growing.
- An entity's position must lie inside its own cell's hexagon (`IsInsideCell`).
  A position on a shared edge or vertex belongs to the cell whose `IsInsideCell`
  accepts it, by the tie-break rule `IsInsideHex`
  (`../../../Common/Math/MathUtils.h`) owns; a position outside the hexagon
  belongs to the neighbour `CellExitDirection` names, so an out-of-cell entity
  transfers instead of being simulated locally. The collision and pusher grids
  span the hexagon's bounding rectangle (`kfCellHalfWidth`, `kfCellHalfHeight`),
  whose corners outside the hexagon belong to the neighbours: they hold no
  entity this cell spawns, and the zone grids there hold only this cell's own
  rows. The elevation grid spans that rectangle grown by
  `game::kfCellLandMarginMeters` (the game project's own
  `Data/TuningConstants.json`), and its samples past the hexagon grown by that
  margin keep the sea floor, so land there never depends on which neighbours
  list an island. Each collection's `Spawn(SpawnInfo)` tests the position
  before appending anything. An overload either refuses an outside
  position silently, never clamping, requeuing, or leaving the row to the
  transfer path, and returns whether it appended, or, where an outside position
  is a bug, asserts instead and always reports success. No caller is exempt. A
  producer must test `IsInsideCell` itself before calling `Spawn` when a side
  effect that cannot be undone precedes the append, or when the position comes
  from outside the simulation rather than another cell's transfer, because an
  asserting overload asserts rather than refusing.
- The produce and consume windows are fixed, not merely ordered: area damage is
  added during PostCollision and queried during AreaDamage, and `RunFrameTick`
  clears each queue right after the game's body for its owning phase returns, so
  every engine and game collection has run that phase first. Adding from
  AreaDamage, or querying from Update, silently drops the hit or delivers it a
  tick late.
- Collision gathers candidate events across every layer pair, sorts them
  globally by time of impact with layer and object indices as tiebreakers so the
  order is total and reproducible, and commits each accepted event to both
  sides. An object flagged destroy-on-collide accepts only its earliest event.
  Per-object maximum-time cutoffs are exclusive, reserving exact-time ties for
  terrain and cell-boundary outcomes. Collision owns those cutoffs and the
  outcome, so collections trace neither (`Collision::AddLayer`,
  `Collision::GetOutcome` in `Collision.h`). Per-pair collision masks must be
  bi-directional and same-layer collision is unsupported; both are asserted.
- In a `CollisionLayerFlags::kHitboxes` layer, the row radius is the first
  level, so it must enclose the row's outline prism, and the box must enclose
  the outline; for an outline row, a pair it accepts is narrowed by clipping the
  other row's path, as a point, against the box prism, which also supplies the
  row's Z range. An outline can be concave, so the row then moves the contact to
  where the path is first inside the outline rather than clipping against it.
  That pair must be swept with only one hitbox side, and the other layer's
  radius should be 0. `AreaDamage::Get` also reads the hitbox.
- Large terrain/nav allocations are lazy. Do not make frame constructors
  allocate proportional to world or mesh size.
- Each game project's `Data/TuningConstants.json` defines
  `game::kfBaseHeightMeters`, the absolute, terrain-independent base height
  available to both builds, read by simulation on both builds and by rendering
  on the client; `Engine.h` validates that it is positive via `static_assert`.

## Simulation and Visual State

- Simulation state is what a simulation decision reads: every
  `ServerCollections()` collection, every collection in the game's server tuples
  (the game project's own `Source/Frame/AGENTS.md`), every `SharedMembers()`
  column, and every frame value not marked `kbClientOnlyValue`. It is saved,
  replayed, and sent, and CRC'd through `SharedCrcMembers()` where a collection
  declares one. A row, column, or value no simulation decision reads is visual
  and does not belong there.
- Visual state is what a client shows or plays. It compiles only under
  `BT_CLIENT`. Visual state that must exist per tick, roll back with its cell,
  or own frame rows lives in the client-only part of the Frame: the
  collections `Collections()` adds to `ServerCollections()` and the game's
  build-local tuples add to its server tuples, `ClientMembers()` columns, and
  `kbClientOnlyValue` values. It ticks, rolls back, re-simulates, and
  interpolates with its cell, and carries no determinism guarantee. A cache
  derived once per rendered frame stays file-scope render state
  (`Collections/AGENTS.md` `## Runtime Rules`).
- Data flows one way. Visual code may read simulation state, the camera, and
  tuning wrappers. No simulation byte may depend on visual state, the camera, a
  wrapper, the visual UUID counter, or whether a frame was rendered.
- The exception is a client-consumed value that must cross cells with its
  entity, such as `MissilesPostRender::pfPitches` and
  `OmnisPostRender::pShieldDownSoundCooldowns`: it travels in the transfer
  payload, so it is simulation state.
- Random draws: a value simulation reads comes from
  `FramePostRenderBase::randomEngine`. A value only a client effect consumes
  comes from a local `common::RandomEngine` inside the `BT_CLIENT` guard,
  seeded from one `Uuid::GenerateVisual` mint per spawned effect, or, for a
  value an effect row redraws every tick, such as a missile's exhaust length,
  from that row's existing visual UUID mixed with the frame tick; its sequence
  may differ between clients and after a re-simulated tick.
- A tick's effect outside the Frame (a GPU particle, a one-shot sound) is
  skipped on a `FrameFlags::kRecalculated` frame.
- Off-screen: an explosion, and a point light, puff, or wind radial added
  through `AddControlled`, is not spawned when its position lies outside the
  camera's render visible area scaled by `kfSpawnVisibleAreaScale`.

## Frame Registry

- The frame registry (`FrameRegistry.h`) defines registry ids and the ownership
  layer, which binds columns the collections already own: it copies no records,
  allocates nothing, and keeps no state, so nothing it produces is serialized,
  CRC'd, or transferred.
- The caller holds an ownership layer by value and never retains it across a
  tick, a transfer, or a reallocation.

## Collection and Serialization Invariants

- `Collections()` order is a dependency order, not just a type list. A producer
  must precede an owned consumer; Explosions before SmokeTrails is the live
  example. Tuple-size and client/server type checks do not verify this ordering.
- `Write()`/`Read()` walk full `Collections()` and are build-local. Cross-build
  server snapshots use `ServerRead()` with `ServerCollections()` and shared
  members. Preserve tuple order, type parity, and member wire order together.
- A frame-wide value missing from its frame struct's `Values()` is never
  persisted. `Crcs()` and `LogDifferences()` list the values other than the
  `kbClientOnlyValue` ones by hand and change together with the list.
- `FrameBase.h` owns `engine::kuiUuidCounterLimit` and
  `engine::kuiUuidCounterMask`, shared by `FramePostRenderBase::MakeUuid`,
  `edit_frame`, and grid-save admission. Saved `uiNextUuid` and server
  `HasIdToIndex` issued-range row-ID validation runs only at the grid-save trust
  boundary ([Grid Saves](../File/AGENTS.md#grid-saves)), not in
  `Frame::ServerRead`, `TransferViaStream`, or `DifferenceStreamReader`.
- `ReadFrameInput` bounds the `statusChanges` count against the stream before
  resizing and rejects an unknown `StatusChange` type tag before seating the
  variant alternative, because a wrong alternative reads the wrong payload size
  and silently desyncs the rest of the stream; after each payload read it hands
  the change to the game's admission check (the game project's own
  `Source/Frame/AGENTS.md`).

## Terrain and Navigation

- Live clients prepare elevation and render queries before publishing a cell
  ([Live Terrain
  Preparation](../Network/Client/AGENTS.md#live-terrain-preparation)); a client
  tick neither checks nor repairs terrain. On the server, `RunFrameTick` keeps
  the synchronous tick fallback alongside subscription preparation
  ([Network Server](../Network/Server/AGENTS.md#session-invariants)).
- `CellStaticDataPreparer` tasks each exclusively own a complete
  `CellStaticData` record and read only immutable resident terrain inputs under
  a `ThreadLocal` floating-point environment. Callers poll without waiting and
  start no second task while a future is valid; destruction must join any
  in-flight task before `gpIslandTerrain` dies.
- An island-free cell is a supported state whose elevation samples all return
  the sea floor (no grid is built) and whose navigation data is built empty. A
  cell whose list holds only islands centred elsewhere is island-free to
  inside-cell decisions alone: its `CentredIslands` prefix is empty, and its
  terrain still reads the full list.
- `GenerateIslandChain` owns region growth (its declaration comment in
  `IslandChainPlacement.h`); two regions never overlap. Preserve each of its RNG
  streams' purpose and load-bearing draw order: separate streams keep one
  category from directly consuming another's RNG state, but placement control
  flow can still change later draws. The math is float, with sine and cosine
  only through `common::DeterministicSinCos` and a route tangent's angle only
  through `DeterministicAngle`, and the output depends only on the coordinate
  and the templates, so client and server agree in any generation order. Every
  caller stays on the main thread, because `IslandTerrain` memoizes each region.
- A cell's `islands` list holds every placement whose hull comes within
  `kfCellLandMarginMeters` of its hexagon, in that cell's local frame. An island
  that reaches several cells is an ordinary entry in each, so a position in the
  list can lie outside the hexagon; its copies hold equal CRC and rotation bits
  and equal positions to rounding, and its centre passes `IsInsideCell` in
  exactly one cell, to rounding. A cell with no centred island adds filler of
  its own, inset past the margin so no neighbour lists it; filler can fail,
  which leaves the island-free state above. A stable partition then puts
  placements centred in the cell first, and `CentredIslands` returns that
  prefix, whose indices are indices into the list. Gameplay and map decisions
  read the prefix; elevation, navigation, rendering, and spawn read the full
  list. Tick code still reads only its own `CellStaticData`: no per-site filter,
  owner flag, or neighbour lookup belongs on this path.
- `kiMaximumIslandsPerCell` is a ceiling the generator asserts at the end of
  cell listing, not a limit it enforces: region growth counts no cells. The
  client's placement arena, `kiMaxActivePlacements`, derives from that ceiling.
  Keep world/local transforms, the placement bound, and the
  west/east/north/south convention consistent across CPU sampling and shaders.
- Saves regenerate placements instead of storing them, so a code change to
  `GenerateIslandChain`'s output, or any change to the island set it picks
  from, an asset-only one included, bumps the game's `Frame::kiVersion` base
  literal. Nothing detects a missed bump: a re-pack that changes the island set
  moves regenerated land under saved ships.
  An edit to the `simulation` section of the game project's own
  `Data/TuningConstants.json` needs no bump: `kiFrameBaseVersion`
  (`FrameBase.h`) folds `game::kiSimulationTuningFingerprint`.
- Two terrain-sampling paths exist and must not be mixed. Simulation code calls
  `CellElevationSampler::Sample`/`CellNormal`, which read only the cell's own
  `CellStaticData` elevation grid, never `mCells` or a neighbouring cell, so
  parallel per-cell ticks cannot race terrain construction. Client render
  code may also call them on one cell's own static data, since render runs after
  the tick join. Render code reaches the other path through the client-only
  `ProjectToBaseHeight`, whose elevation query walks `mCells` and must never
  run from frame-tick code; it asserts on it.
- `ResolveDiscAgainstTerrain`, the simulation's swept-disc terrain query,
  resolves an overlapped start with the navigation snap (its declaration comment
  in `TerrainCollisionUtils.h` owns the snap and cell-exclusion behavior), but
  navigation polygons do not match the elevation grid: they come from inflated,
  simplified template contours the server traces once at startup at a different
  height and builds into each cell's polygons when
  `CellStaticData::BuildNavigationDataIfUnbuilt` first runs for the cell. A
  snapped start can therefore still overlap, and a start outside every polygon
  is not moved; the query searches no further.
- CPU and GPU terrain elevation deliberately disagree below sea level:
  `TerrainElevation.frag` applies a depth-compression curve to undersea samples
  that no CPU path mirrors, while the CPU folds raw max-blended samples from
  packed height data. Only downstream shaders and render-target capture read the
  texture, so the disagreement never reaches the simulation or the CRC. Do not
  port the curve into `BuildElevationGrid` or the `SamplePlacementHeightmap` it
  shares with `CellElevation`: it would change CRC'd sim positions for a purely
  visual effect. Do not assert stronger guarantees about the texture's sampling
  format here.
- Client terrain residency restores and evicts the GPU copies of island texture
  and mesh data; [Packed Assets](../File/AGENTS.md#packed-assets) owns CPU
  buffer lifetimes. Coordinate texture and mesh restoration or eviction only in
  the renderer's bindless write epoch after all pending adds and removes are
  processed; this visual residency stays outside the CRC. A template's elevation
  image is a raw copy of the resident heightmap: on a distinct transfer queue
  the upload thread uploads it after first mint and restoration waits until it
  is adopted; otherwise restoration records it. Eviction retires images and mesh
  ranges, so arena room returns only when retirement frees them; do not evict
  another template for arena room while earlier evictions are still retiring.
- Each `NavigationGraphSpec` entry (`IslandTerrain.h`) the server receives at
  startup gets one template contour and one cell graph, index-parallel with the
  entries (`IslandTemplate::navContours`, `CellStaticData::navigationData`). A
  caller picks a graph by passing it, and queries take waypoint Z from the query
  position, except where `NavQueryPath` (`NavQuery.cpp`) leaves the waypoint at
  its seed: the destination, with its own Z.
- The obstacle visibility graph is cell-wide, built in that cell's local meters
  over the obstacle polygons of every island the cell lists; island templates
  contribute contour geometry only, because per-template building would yield
  disjoint per-island graphs with inter-island routes unreachable. A clearance
  above `kfCellLandMarginMeters` can therefore miss, near a cell edge, a
  neighbour's island lying more than the margin past that edge. Polygons of
  different placements may overlap; `BuildNavigationAdjacency`
  (`NavCellData.cpp`) owns which perimeter edges the graph then links. Route
  legs end at `NavData::nodes` (`NavBuild.h`), which `BuildNavigationNodes`
  (`NavCellData.cpp`) places. On the server, a cell installs built navigation
  data once, keeping already-built live data if an in-flight preparation
  finishes after synchronous fallback ran. The graph has no cell boundary, so a
  path may leave through any edge. `NavQueryPath` (`NavQuery.cpp`) states what
  causes an A* miss. The declarations of `NavQueryEdgeReachable` and
  `NavQueryRoute` (`NavQuery.h`) state how each answers a miss; in
  `NavQueryRoute` a miss is expected, because its caller can fall back to
  another graph.
- The build path and the runtime query share one segment-blocked and one
  point-in-polygon predicate through `NavBuildInternal.h`, the latter over
  `common::PointInPolygon`. The comments of `NavData::nodes` (`NavBuild.h`) and
  `SegmentsIntersect` state what both predicates test against and what counts as
  a crossing. Keep them shared: a divergent crossing or boundary rule lets the
  graph claim a segment the query rejects, threading paths through obstacles.
- A path query also takes a span of per-query rectangles (`NavRectangle`,
  `NavQuery.h`), for obstacles that move: `NavData` stays immutable because its
  visibility edges are baked against every polygon and its polygons double as
  terrain. The `NavQueryDirection` declaration owns what a rectangle costs and
  what the caller leaves out of the span. Rectangles close no static node and
  remove no edge, so a rectangle never causes an A* miss. The span's order feeds
  the heap's tie-break, so it must derive from deterministic state. Snap, point,
  and segment-blocked queries ignore rectangles, and an empty span gives the
  same result as no rectangles, bit for bit.
- Navigation data arrives only from the server, which built it, so its
  deserialization trusts it under the corrupt-input policy
  (`../Network/AGENTS.md`); the acceleration build, runtime queries, and debug
  nav rendering must not validate it either.
- `WriteNavigationData`/`ReadNavigationData` (`CellStaticData.h`) own the
  network-only compact navigation encoding. Preserve vertex bits and polygon
  and visibility-edge order: polygon offsets use gaps, and visibility edges
  require source-grouped, ascending targets for gap encoding. The client
  rebuilds navigation acceleration, never visibility connections; elevation is
  not transmitted.
- The contour bake takes each `NavigationGraphSpec` entry's clearance distance
  and elevation threshold from the caller (the game project's own
  `Source/Frame/AGENTS.md`) and forwards them unchanged; engine navigation code
  must not reach back into game constants for them.
- Frame and gameplay geometry uses meters (one meter per engine unit); UV is
  only the normalized template representation. For navigation contours, union in
  UV, convert to centered local meters with the template's anisotropic
  footprint, apply clearance and simplification there, then map back to UV for
  storage; a scalar offset in UV makes the margin in meters depend on the
  footprint.
- Nav polygons in the cell frame wind clockwise, because placing a template
  mirrors Y; the template's own UV-space contour winds counter-clockwise. Derive
  orientation-dependent tests such as vertex convexity from measured winding
  rather than assuming the counter-clockwise convention the placement hulls
  carry.
- Navigation version changes invalidate derived data and contribute to the game
  frame version.
