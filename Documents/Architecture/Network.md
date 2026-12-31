# Network Architecture

**IMPORTANT**: Every Frame must be independent from all others, except for
generating/consuming StatusChange events.

## Server

- Coordinate static delivery uses the
  [compact cell codec](../../Engine/Source/Frame/AGENTS.md#terrain-and-navigation)
  and
  [server-owned cached body](../../Engine/Source/Network/Server/AGENTS.md#buffered-state).
  `NetworkMessages::ServerCoordStaticDataMessage` owns raw/LZ4 framing. The
  client rejects stale load, slot, coord, and epoch envelopes before
  decompression or static-data decoding.
- Multi-threaded Frame Tick update, spread over cores via
  `common::gpMultithreading->Dispatch` (`GameBase::BuildAndDispatchFrameTicks`)
- Each Tick is simulated exactly once: previous Frame Tick(`sharedCrc`) +
  StatusChanges → new Frame Tick(`sharedCrc`)
- When a Tick is ready, send its StatusChanges + `sharedCrc` to the client (one
  unreliable packet per active subscription slot)
  - Client confirms ASAP via an ACK stream carrying, per-slot,
    `(slot, epoch, floor, bitfield-low, bitfield-high)`, followed by a single
    trailing 8-byte client timestamp the server echoes back to drive pipeline
    RTT. The bitfield covers `kiNetworkBufferSize` ticks above the floor
  - **Epoch**: `AckState.uiEpoch` guards against ghost ACKs reactivating a slot
    that has been reassigned to a different coord. An ACK whose epoch doesn't
    match the current slot epoch is dropped
- After per-cell dispatch, the live post-tick transfer tail harvests requests,
  validates destination formation and liveness, adds the spawns decided outside
  the tick that are queued for that tick, sorts the batch by type, materializes
  it into destination frame state, recomputes each changed destination's
  `sharedCrc`, and then swaps/publishes the frames. Replay transfer publication
  follows the same post-dispatch ordering: a batch harvested at event tick `E`,
  its spawns included, is recorded at `E` in the replay difference stream's
  post-dispatch channel, and playback loads that exact tick, applies the
  recorded batch, recomputes the destination CRC, and publishes after dispatch
  at `E`. The destination may therefore be publication-only at `E` and enter the
  simulation dispatch set at `E + 1`; its update still uses the existing
  `GridUpdateData`/per-slot route, with no wire-format, client-starvation, or
  subscription rule change.
- An active subscription can outlive a coordinate's buffered delta stream. After
  a returned coordinate has been transferred into current state and buffered for
  tick `E`, but before that slot serializes its delta, the server recognizes a
  restarted stream when the ring begins at `E`, the slot has a nonnegative ACK
  floor, and `E` is more than one tick above that floor. Sending a slot's first
  full state while its ACK floor is still negative sets that floor to the full
  state's tick, so a restart before the client's first ACK is recognized like
  any other. The server sends the existing reliable coordinate full state from
  the authoritative current Frame at `E` and holds both new updates and resends
  for that slot. Only a slot whose floor is still negative, because no full
  state has been sent on it, retains the ordinary path, and a continuous ring
  retains its ordinary delta path.
- The pending full-state tick is the hold target. A later restart detected while
  held sends its newer full state and supersedes that target. If an explicit
  resync already sent the same tick's full state earlier in the completion
  cycle, restart detection arms the hold without duplicating the send. Only a
  matching-epoch accepted ACK whose floor reaches the current target releases
  the hold and clears the pending tick; a wrong epoch, rejected regression,
  floor below a superseding target, or ACK for an older restart cannot release
  it. The existing accepted bounded backward rebaseline also clears the
  full-state hold. Client ACKs continue periodically while deltas are held, so
  release does not depend on resumed delta traffic. The accepted ACK that
  releases the hold also triggers the hold-release burst: before the next update
  is sent, the server resends once, as `kServerCoordinateResend` packets on the
  slot's unreliable coordinate channel, every tick above the accepted floor
  through the latest buffered tick that the coordinate ring still holds,
  stopping at `kiNetworkBufferSize` (128) ticks above the floor. Ordinary
  resends recover any of those ticks that are lost. This recovery keeps the slot
  coordinate, epoch, packet formats, and the client's 128-tick gap rule
  unchanged.
- **Resend**: per client, scan each slot's ACK bitfield for unset bits above the
  floor (oldest-first) and re-send only those specific missing ticks as
  `kServerCoordinateResend` packets, capped at `kiMaximumResendFrames = 8` **per
  slot** per call (the resend counter resets per slot, so a client with N active
  slots can receive up to 8 × N resends per tick). The server does NOT blindly
  re-send the entire range from oldest-unacked — only the exact gaps the client
  reported. The hold-release burst above is the one exception to each of these
  rules: it resends the held range without a bitfield scan, outside the
  per-slot cap. Because the scan is
  oldest-first and the floor never advances past an unacked tick, the oldest gap
  is always prioritized: if >8 gaps exist, newer ones wait for the next
  `SendResends` call. The resend source is a per-coord
  ring buffer of compressed frame deltas; an unacked tick keeps getting retried
  until it either arrives or is evicted from that ring buffer (logged as
  `Evicted frame`), at which point the client can only recover via full state
- **Chat relay**: `Server::ClientChat` formats the sender's committed player
  name and text into one `kServerChat` message and sends it on the reliable
  channel to every handshaken client, sender included. Validation and the rate
  limit are in the `kClientChat` contract row below. Chat runs inside network
  poll, while player-name persistence and replies follow
  `Engine/Source/Network/Server/AGENTS.md` `## Session Invariants`; neither
  touches Frame, `FrameInput`, CRC, grid-save, or replay state, and a client
  that connects later receives no earlier message

## Debug Load Generation

- Protocol 15 carries a one-byte `uiLoadGeneration` immediately after the packet
  type in client subscribe requests, connection responses, load notifications,
  subscribe accepts, coordinate static/full state, and the shared update/resend
  layout. The server owns `int64_t miLoadGeneration`, starts at generation 0,
  and stamps connection responses, load notifications, subscribe accepts,
  coordinate static/full state, and update/resend traffic with its current
  value; the client stamps subscribe requests with its committed value. Each
  successful debugging load, and a successful startup load of the autosave,
  advances the generation; `Server::AdvanceLoadGeneration` owns the limit, and
  the attempt past it asserts before increment, notification, or reset-state
  mutation, with no wraparound path. Slot epochs, ACK packets,
  Frame/save/replay versions, and CRC contents are unchanged.
- The first accepted connection response seeds the client's committed
  generation, including for a client joining after an earlier load. A repeated
  accepted Hello reports the same current server generation but leaves the
  already accepted client's slots, game frames, and subscription policy
  unchanged.
- After accepting a load notification, the client commits the newest notified
  generation and resets the old world before its normal subscription update
  sends replacement requests. The server rejects a subscribe request whose
  generation is not current before coordinate lookup, slot allocation,
  acceptance, or publication.
- The client logs a Network warning and drops any subscribe accept, coordinate
  static/full state, update, or resend whose generation is not its committed
  generation. The check runs before slot, epoch, cancellation, ACK, timing,
  receive-buffer, subscription, or game-state mutation. Load reset discards all
  delayed coordinate traffic for the reset slots; ordinary same-generation setup
  and resend recovery remain unchanged.

## Client Global

- Client sim runs strictly **behind** `estimatedLatestServerTick`
  (`ClientSessionRuntime::EstimatedLatestServerTick`) by `miCurrentTargetBehind`
  ticks. The estimate is `-1` when there is no `latestServerTick`, and otherwise
  `latestServerTick + min(floor(runningSinceStamp / scaledTickWallTime), kiMaximumEstimatedServerTickLead)`
  (`NetworkProtocol.h`), with `scaledTickWallTime` as defined under
  `miCurrentTargetBehind` below. Both the `mLatestServerTickArrival` stamp and
  `EstimatedLatestServerTick()` use the client's pause-frozen server-running
  clock (`Client::ServerRunningNow`), which excludes the client-observed
  interval between handling pause and unpause while `kServerPaused` is set, so
  the estimate advances one tick per tick of active server-running time through
  an arrival gap up to the cap and client-observed pause time contributes no
  lead (a delayed poll that handles both pause and unpause together can still
  count the preceding stall toward the cap; a late authoritative tick can still
  raise the estimate). The stamp is the server-running arrival time of
  `latestServerTick`, backdated by the estimate's lead over that tick when it
  arrived: a newer tick that arrives below the estimate (an out-of-order
  arrival, or the first arrival after a gap) leaves the estimate unchanged, so
  at a constant time scale it never steps down. Each later newer arrival
  restarts the tick phase, which eases the lead back, and a newer tick at or
  above the estimate clears it. A time-scale change re-divides the backdated
  lead, even while paused, so slowing time can step the estimate down. In
  zero-loss steady state, the server's packet carrying a StatusChange for tick N
  always arrives before the client has simulated tick N, so StatusChanges fold
  in on the first simulation of that tick and reconcile never has to replay
	- Network simulation states with simulated packet loss will sometimes cause
	  genuine re-simulations of Ticks
- **`miCurrentTargetBehind`**: pure jitter buffer, computed as
  `ceil((3 * measuredJitterUs + kiJitterSafetyMicroseconds) / scaledTickWallTime)`,
  where the divisor is the wall duration one sim tick occupies at the current
  time scale (`TimeStep::SimulationToWall(kTickNanoseconds)`, equal to the fixed
  tick period at the 1:1 default; the division is done in nanoseconds), and
  where `kiJitterSafetyMicroseconds` is a wall-clock margin midway between two
  whole tick periods at `kiTickRate`, deliberately off the tick boundary so the
  zero-jitter floor at the 1:1 default is the next whole tick count rather than
  one more. The measured jitter counts 3× because it
  is the *mean* |interarrival deviation|, which understates the one-way arrival
  tail the buffer must cover. RTT is deliberately NOT in the formula — it is
  already built into `latestServerTick` lagging server wall clock by one-way
  latency, so `targetBehind` only needs to cover arrival jitter plus a fixed
  safety margin. Update rule (`EvaluateClock`): the first computed value is
  adopted instantly; afterwards a higher computed value raises
  `miCurrentTargetBehind` by exactly +1 per call (so the sim ceiling never drops
  more than a tick at a time), and a lower computed value is adopted only after
  it has held continuously across a streak of `common::Smoothed::kiCapacity`
  sim ticks (in seconds, that count divided by `kiTickRate`) — jitter samples
  arrive one per coord update, so at
  tick cadence that spans roughly one full jitter window (packet loss delivers
  fewer samples, so it is an approximation, not a guarantee that every
  higher-jitter sample has aged out of the average). The streak is measured in
  sim ticks, not `EvaluateClock` calls, so the wait does not shrink at high
  frame rates. Any call where computed ≥ current resets that streak, as does any
  sim-tick discontinuity — a backward tick step, a forward step of at least
  `kiClockSnapThreshold` such as a clock snap, or an interval with no clock at
  all (no `latestServerTick` or no `kActive` slot)
- **Hard ceiling**: `GameBase::ClientUpdate` computes the ceiling directly from
  the public `ClientSessionRuntime::EstimatedLatestServerTick()` and
  `miCurrentTargetBehind` clock state, then clamps `miTickCounter` so it can
  never advance past
  `estimatedLatestServerTick - miCurrentTargetBehind + kiSimulationCeilingSlackTicks`
  (= 3, `NetworkProtocol.h`). The slack sits above the clock-servo target so
  per-packet arrival jitter and the single-tick `targetBehind` raise step are
  absorbed by gradual correction instead of stalling the sim, and the estimate
  keeps the ceiling advancing through ordinary loss bursts, so the sim does not
  stall in them — the clamp freezes the sim until the next arrival only once an
  arrival gap outlasts `kiMaximumEstimatedServerTickLead`, such as a server
  stop. While a lead left by a gap or a server hitch longer than the server's
  `kiMaximumAccumulatorTicks` cap is above the slack, the estimate eases back by
  holding still at some arrivals, and each such hold stalls a sim that sits at
  the ceiling. Ticks simulated inside the slack (past the bare target) may run
  before their server update arrives; they resolve through the normal
  mismatch/replay path. Excess wall-clock time is absorbed back into the tick
  accumulator (bounded by the existing `kiMaximumAccumulatorTicks` cap). During
  a clamp, rendering only interpolates within the current render window and
  never extrapolates past committed ticks
  (`RenderInterpolation::AdvanceRenderClock`)
- **Clock error** =
  `preReconcileTick - (estimatedLatestServerTick - miCurrentTargetBehind)`.
  Positive error up to `kiSimulationCeilingSlackTicks` is normal steady state
  (the ceiling bounds it there — must stay below the |error| ≥ 4
  aggressive-correction threshold); negative error means sim is behind the
  target and needs to catch up. Small errors are corrected gradually by nudging
  the tick accumulator ≤ 0.5 tick/frame (`4 * tickNs / 8` at the |error| ≥ 4
  aggressive rate; `< 4/64` tick when `|error| < 4`). Extreme negative errors
  (≤ `-kiClockSnapThreshold`, `NetworkProtocol.h`) hard-snap `miTickCounter`
  forward to `estimatedLatestServerTick - miCurrentTargetBehind` (the bare servo
  target, slack below the ceiling) and clear the accumulator — this covers
  first-packet initialization (sim = 0, target = ~1356 → snap fires) and
  long-stall recovery. The snap never moves the tick backward: a sim ahead of
  the target by any amount, such as after a time-scale increase raises
  `miCurrentTargetBehind` or while the estimate eases back after a gap, is held
  by the ceiling and the gradual correction until the server catches up,
  because a backward snap would drop the tick below ring frames already
  simulated and rendered. The snap keeps `miLatestServerTick`, and the ceiling
  clamps whenever a server-tick estimate exists, even when the computed ceiling
  is negative, so it remains active across a snap and any following loss burst

## Client per Frame

- Ring buffer of Ticks, saving old Ticks + their `sharedCrc`, plus a separate
  buffer of received server updates (StatusChanges + `sharedCrc`) awaiting
  validation
- **Fast-path drop (CRC match)**: walk the ring oldest-first; for each Tick with
  a matching server `sharedCrc`, advance `iConfirmedTick` past it and drop it
  from the ring (always keep at least the most recent). Validated server updates
  are consumed from their buffer in the same pass
- **`iHighWaterValidatedTick`**: once a Tick's `sharedCrc` has matched the
  server, it is never re-simulated — even if a later rollback's target would
  reach back past it. Enforced in `ReconcileReplayTick.cpp`
- **Mismatch path (rollback + replay)**: when the oldest un-confirmed Tick's
  `sharedCrc` disagrees with the server's:
  1. Rollback to `iConfirmedTick`. The `Replayed: true` field in
     `Reconcile post-replay` log lines means the rollback-and-replay pipeline
     ran (non-fast-path)
  2. Replay each buffered server update tick-by-tick. `RunFrameTick` completes
     first; spawn and transfer StatusChanges are then applied in the post-tick
     tail, removed from the replay input, and any frame changed by them has its
     `sharedCrc` recomputed before CRC validation against the server's
     `sharedCrc`. Matching ticks advance `iConfirmedTick` in the same pass
  3. If a replayed Tick still CRC-fails *with* its StatusChanges applied, that
     is a genuine desync → escalate to resync/disconnect
  4. This is strictly better than "re-simulate forward with empty inputs":
     buffered server updates carry StatusChanges that must be folded in,
     otherwise every subsequent Tick would immediately mismatch again and thrash
     reconciliation every frame until the buffer drains
- **Per-frame replay bound**: replay per call runs to `iMaximumConsecutive` (the
  validated replay range, capped at `iTargetTick`), and `ReconcileCatchUpCoord`
  then forward-sims toward `iTargetTick` in the same frame, stopping early if
  the remaining ring budget it calculates runs out. Capping replay count
  therefore does **not** bound per-frame `RunFrameTick` cost
- **Pending full-state handling**: a pending state ahead of `iTargetTick` stays
  queued and is excluded from every pending-induced replay gate, so it cannot
  advance confirmed or rendered time. For a due state, replay computes the
  uncapped consecutive update endpoint before applying the target cap. If the
  endpoint reaches the state tick, matching-tick injection replaces the
  speculative timeline there; if a real update gap leaves the state tick
  unreachable, the authoritative state becomes the logical ring base with
  confirmed offset zero, confirmed/high-water/last-full-state ticks reset to its
  tick, obsolete updates through that tick erased, and normal catch-up
  continuing from it. Some full states are rejected on arrival;
  [Game Reconciliation](GameReconciliation.md#pending-full-state-injection)
  says which
- **`kRecalculated` frame flag**: set on each re-simulated tick (at or before
  the pre-reconcile ring tail) and cleared on first-time ticks, so that tick's
  PostRender audio and GPU-particle spawning are suppressed instead of repeated;
  replay CRC validation and catch-up clear it before render
- **Visual error offset smoothing**: after a full replay of the cell holding the
  focused owned entity (`Game::ClientOwnedEntityIdentifier`, the flagship or
  another fleet member), that entity's pre/post position delta is accumulated
  into the camera's visual-error offset (`CameraBase::AddVisualErrorOffset`)
  when both positions are available, so the correction is spread over several
  render frames instead of snapping
- **Forward sim**: from the most recent Tick remaining, simulate empty-input
  ticks until the ring tail is less than one Tick behind the target time
  (`miTickCounter`, advanced by `TickRealtime()` before Reconcile runs).
  Forward-sim advances through ticks with pending server updates, folding their
  StatusChanges into the speculative state; the next frame's CRC fast path
  promotes matching updates without replay.
- **Render**: the frame `kiRenderBehindTicks` behind the ring tail
  (`GameBase::RenderFrame`) is used as the base Frame; the render clock's
  sub-tick offset into that frame (`RenderInterpolation::AdvanceRenderClock`)
  is passed as `fDeltaTime` to each collection's
  `game::FrameInterpolate::Update(...)`
  (`RenderInterpolation::UpdateRenderInterpolation`), which does
  per-collection sub-tick smoothing (positions, orientations, animation state)
  rather than a single global velocity extrapolation

## Login

A client proves which player it is with a secret key file, `PlayerKey.bin`,
which it makes at its first start. This login is temporary, for early testing; a
store or platform login replaces it.

1. When a client connects, the server sends it a fresh random number, used for
   this one login, in `kServerChallenge`.
2. The client answers with its one `kClientHello`, which carries its versions,
   its public key, and a signature over a fixed purpose text, the protocol
   version, the random number, and the public key. A client that cannot sign
   sends no Hello, shows a message, and disconnects.
3. `Server::ClientHello` checks the versions and the pack token, then the
   signature against the random number it stored for that connection. Any
   failure goes through `Server::RejectHello`, which sends the reason and
   disconnects.
4. Only then does the server compute the player ID (`ClientGuid`) from the
   SHA-256 of the public key, replace older connections with that ID, load the
   saved name, and accept.

- **Second login**: the new login wins. `Server::ClientHello` passes every other
  logged-in connection with the same player ID to `Server::RejectHello`, and
  that client shows "This player logged in on another computer".
  `Server::RemoveDisconnectedClients` removes a refused or replaced record later
  in the same poll, before the game handles the new client.
- **Fixed part of the protocol**: the layout of `kServerChallenge` must stay the
  same in every later protocol version, like its type value, for the reason the
  `static_assert` on `PacketType::kServerChallenge` states.
- **Open gaps**: neither one reveals the key. A hostile server the player
  connects to can pass the real server's random number on to the client and use
  the signature for one session. Someone who can read the traffic and send
  packets with a false sender address can take over a running session.

## Client → Server Contract

The server treats every inbound client packet as hostile/corruptible. A
declarative per-packet contract is checked once at each dispatch choke point —
engine types (`< kGamePacketStart`) at `Server::Receive` via
`GetClientPacketContract` (`NetworkProtocol.h`); game types at
`ServerSessionBase::DispatchDeferredClientPackets` via `GetGamePacketContract`
(`GamePacketType.h`). Both return a
`ClientPacketContract {iMinimumSize, iMaximumSize, iMaximumPerTick, bRequiresHandshake, bOverCapCountsViolation}`;
sizes are the full packet including the type byte.

**Enforcement model** — drop + count + escalate:
- **Gates (in order at `Server::Receive`)**: (1) unknown client id, or a
  client whose peer is no longer connected → silent drop; (2) global per-update
  budget `kiMaximumClientPacketsPerTick = 256` packets /
  `kiMaximumClientInboundBytesPerTick = 64 KiB` (all types incl.
  game-range, except a handshaken client's
  `kClientSubscribe`/`kClientUnsubscribe`, which skip it and neither count
  toward nor drop at it because they are reliable with no client retry, a
  handshaken client's `kClientCrashReport`, which skips it the same way because
  one report can exceed the byte budget, and a handshaken client's
  `kClientAcknowledgmentStream` handled before the deadline of the stall window
  below, which skips it the same way because the acks a stall queues can use up
  the budget and drop the requests behind them; gates 3–5 still bound them by
  size and a per-type cap, violation-counted for all but acks; ones handled
  before the server has accepted the client's login stay budgeted because gate 4
  drops them uncounted) → one violation recorded at the first crossing per
  update window (packet and byte budgets counted independently), with all
  further over-budget packets that update dropped silently; a server stall (more
  than `kBudgetStallGrace` plus the scheduled update interval between two
  consecutive `enet_host_service` calls of `Server::Poll`, in one poll or across
  two) opens a stall window whose deadline is `kBudgetStallGrace` plus that
  interval later. The first such call after the server starts opens the same
  window. Until the deadline, all non-exempt over-budget packets still drop, but
  a crossing records no violation; a flood that keeps crossing the budget after
  the window ends still escalates to disconnect. Slow motion lengthens only the
  scheduled interval, so it never opens that window; slow motion stops at 1/32
  (`TimeStep::kiMaximumTimeDivide`), because below it an honest client's queued
  acks can cross the budget outside a window; (3) engine-type contract lookup —
  sentinel row (`iMaximumSize == 0`, not client-sendable) or size outside
  `[min, max]` → corrupt violation (an unhandshaken peer sending a wrong-size
  `kClientHello` also disconnects immediately without a reply, while other
  Gate 3 size violations — including a wrong-size `kClientHello` from an
  already-handshaken peer — follow normal `kiCorruptViolationDisconnectCount`
  escalation); (4) handshake gate → **silent drop, no count** (pre-Hello ack
  race, below); (5) per-type per-tick cap → drop, violation only if
  `bOverCapCountsViolation`. Game-range types skip gates 3–5 at `Receive`
  (kept opaque): there they take only a handshake gate of their own (silent
  drop, no count); at the deferred drain
  `ServerSessionBase::DispatchDeferredClientPackets` looks up the contract row
  and `Server::AdmitGamePacket` applies its sentinel, size, and per-type cap
  checks.
- **Per-update reset**: `Server::Poll` zeroes each client's
  `iTickPacketCount`/`iTickByteCount` and `puiTickTypeCounts`, but only in
  `ServerPollMode::kUpdateStart` — the tick-boundary poll continues the same
  window, so one budget window ≈ one tick window even though an update polls
  twice. `puiTickTypeCounts` is one 256-entry array shared by both dispatch
  points — engine and game type bytes are disjoint ranges, so sharing is
  coherent.
- **Violation policy** (`Server::RecordContractViolation`): each violation is
  one of two kinds with its own count, and the counts never feed each other.
  **Corrupt data** — a sentinel row, a size outside the contract, a dispatch
  catch, a deferred-packet handler throw, or the ack-stream cross-check —
  increments a **lifetime** count (never reset) that disconnects at
  `kiCorruptViolationDisconnectCount = 4`. A datagram damaged in transit never
  reaches this count, because ENet's datagram checksum drops it before dispatch.
  **Too fast** — a gate-2 packet or byte budget crossing, a violation-counted
  per-type cap, or a repeat crash report on one connection — increments a count
  that loses one strike per `kRateViolationDecayInterval`, applied when the next
  too-fast strike is recorded, and disconnects at
  `kiRateViolationDisconnectCount`, so a sustained flood outside a stall window
  reaches it within about that many updates (at 1:1, in seconds, that count
  divided by `kiTickRate`). Each kind logs `kWarning` lines naming it
  (`Kind: corrupt` or `Kind: rate`), with no per-packet spam: one `First` line
  each time its count reaches 1 (for the too-fast count, again after it decays
  to zero) and one `Disconnecting` line at its limit. At either limit the server
  calls `enet_peer_disconnect` and keeps the client record; the client's
  remaining queued packets drop uncounted, and after the deferred drain
  `Server::RemoveDisconnectedClients` removes every record whose peer is no
  longer connected, each through `RemoveClient`, which notifies the game client
  manager synchronously (so fleet state persists). An ENet DISCONNECT event that
  arrives before that sweep removes the record through the same `RemoveClient`;
  a later one is a safe no-op. Legitimate clients produce zero corrupt-data
  strikes, and their automatic traffic zero too-fast strikes at every allowed
  timescale while each update keeps its scheduled length and handles that
  traffic at the rate the client sends it. Accepted limit: acknowledgments that
  pile up and are handled outside the stall window still count toward gate 2, so
  enough of them in one update can record a too-fast strike whatever delayed
  them, for example when the network alone held them back, when they were still
  waiting as the window ended, or when a long drain of other packets had no
  single gap long enough to open the window. A person can also cause too-fast
  strikes honestly, for example by sending more chat messages than the
  `kClientChat` per-type cap, submitting more player-name edits than the
  `kClientSetPlayerName` per-type cap, or on a Debug server pressing one debug
  key more times than its per-type cap, with the sends reaching the server
  within one update window (`TimeStep::SimulationToWall(kTickNanoseconds)`,
  longest in slow motion, or bunched by a server stall). Each dispatch
  `try/catch` records a corrupt-data violation (engine `Server::Receive` as
  `"corrupt payload"`, the deferred drain
  `ServerSessionBase::DispatchDeferredClientPackets` as
  `"deferred packet handler threw"`).
- **Pre-handshake silent drop**: `Client::SendAcknowledgement` streams
  legitimately arrive before Hello completes, so a handshake-gated packet seen
  pre-handshake is dropped **without** counting a violation.
- **Tick-rate-locked client ack cadence**: `Client::SendAcknowledgement` sends
  at most one ack per sim-tick interval (derived from `game::kiTickRate`, not
  a hardcoded Hz), so ack packet rate is independent of render framerate. A
  multi-second server stall can still deliver many wall-seconds of tick-rate
  acks in one poll; those handled before the stall window's deadline skip the
  budget under gate 2's exemption above.
- **`kbDebugInput` gate**: the seven debug-control engine packets (save, load,
  reset, replay record, replay playback, pause, timespeed) contract-resolve to
  the sentinel at gate 3 on a server built with `kbDebugInput == false` → a
  violation, so no handshaken client can reset/pause/re-speed a non-debug
  server. Because gate 3 precedes the handshake gate, a pre-handshake
  debug-control request that fails its row is a violation, not a silent drop.
  `Server::Receive` checks the pause and timespeed byte before queuing and
  appends every admitted debug-control request, type byte removed, to the same
  deferred list as game packets, so both run in arrival order at the deferred
  drain. The accepted `kServerConnectionResponse` carries the server's
  `kbDebugInput` flag (layout owned by
  `ServerConnectionResponseMessage::Visit`); a Debug client sends no
  debug-control request to a server that does not accept them.
- **Replay playback byte**: the accepted `kServerConnectionResponse`, after its
  `kbDebugInput` byte, and every `kServerLoadNotification`, after its load
  generation, carry one byte (0 or 1) saying whether the server plays a replay.
  The client keeps the latest value, which every playback start and end updates
  because each runs the load reset that sends the notification; the game
  disables its simulation-affecting controls while it is set. Accepted limit: a
  replay loop re-read that fails on replay files changed during playback ends
  playback with no load notification, so the client keeps the set value until
  the next notification or reconnect.

**Contract table** (sizes = full packet incl. type byte):

| Packet | Min | Max | /tick | Handshake | Over-cap | Residual semantic validation |
|--------|----|----|------|-----------|----------|------------------------------|
| `kClientHello` | `NetworkMessages::ClientHelloMessage::kiFixedSize` | `NetworkMessages::ClientHelloMessage::kiFixedSize` | 4 | no | violation | wrong-size initial `kClientHello` disconnects immediately at Gate 3 as corrupt with no reply; `kiProtocolVersion` → `game::kiGameProtocolVersion` (game packets, `GameMessages`, and `StatusChange` wire payloads; no automatic signature) → `game::Frame::kiVersion` → ordered `Islands.manifest`, `Model.manifest`, then `HitShape.manifest` chunk-table integrity-token gates (any mismatch rejects+disconnects); idempotent re-Hello; any other Hello must then pass the signature check in [Login](#login) |
| `kClientAcknowledgmentStream` | 10 | 1738 | 128 | yes | **silent** | exact size `2 + count*27 + 8` (`BoundedCursor`); per-slot epoch match; floor clamped ≤ the later of the latest buffered tick and the slot's current floor; an equal floor merges its received bitfield into the stored one; floor must not go backward, except the one backward floor a client's coord-full-state adoption produces, admitted no lower than that full state's own tick; timestamp echoed as received |
| `kClientSubscribe` | 10 | 10 | 64 | yes | violation | load generation must match the server's current generation before mutation; a coord already holding an active slot is answered with that slot's accept and not queued again (every in-generation subscribe gets exactly one reliable answer); grid distance at most 1 (`GridDistance`) from an authorized coord, that coord or one of its six edge neighbours (`kOriginCoordinate` always allowed); slot clamped to `kiCoordinateSlots` |
| `kClientUnsubscribe` | 4 | 4 | 64 | yes | violation | slot index + epoch; after existing-client lookup, ACK every syntactically valid request; free only an in-range active slot with matching epoch |
| `kClientResynchronizationRequest` | 1 | 1 | 4 | yes | violation | — |
| `kClientDesynchronizationReport` | 33 | 33 | 8 | yes | violation | negative tick → corrupt, rejected before the cooldown; independent per-client two-second wall-clock cooldown after contract validation; immediate repeats silently drop |
| `kClientDebugFrameRequest` | 17 | 17 | 8 | yes | violation | negative tick → corrupt, rejected before the cooldown in every build; independent per-client two-second wall-clock cooldown; otherwise a no-op when `kbDesynchronizationDebugFrames == false` |
| `kClientCrashReport` | 6 | 1048581 | 1 | yes | violation | declared `int32` report size other than the remaining packet bytes → corrupt; a report whose header is not the one `HandleException` writes, including its crash-report version line, → corrupt; one report per connection, a repeat counts a rate violation and is not stored; at most 32 stored per UTC calendar day, counted in memory so a restart resets the count, further reports log `kWarning` and are not stored; payload written verbatim to `CrashReport-*.txt` in the app-data root; GitHub posting: `Engine/Source/AGENTS.md` `## Crash Reporting`; the server sends no reply |
| `kClientChat` | 2 | 257 | 8 | yes | violation | `IsValidChatText` on the whole text after the type byte (1–256 bytes of well-formed UTF-8 per Unicode Table 3-7, no C0, DEL, or C1 control) → corrupt, rejected before the token bucket; per-client token bucket (burst 5, refill 1 per `steady_clock` second) drops excess silently with no violation |
| `kClientSetPlayerName` | `NetworkMessages::ClientSetPlayerNameMessage::kiMinSize` | `NetworkMessages::ClientSetPlayerNameMessage::kiMaxSize` | `GetClientPacketContract` | yes | violation | `IsValidPlayerName` on the whole name after the type byte → corrupt, rejected before mutation; silent no-op when it already matches the committed name with no edit pending; otherwise handled per `Engine/Source/Network/Server/AGENTS.md` `## Session Invariants` |
| `kClientFleetNavigation` | `GameMessages::FleetNavigationRequestMessage::kiSize` + 1 | `GameMessages::FleetNavigationRequestMessage::kiSize` + 1 | 8 | yes | violation | nav delay non-finite or outside `[0,60]` → corrupt, never clamped; behaviour byte at or above `FleetBehaviour::kCount` → corrupt; hold coordinate (0,0) → corrupt; fleet-guid lookup |
| `kClientCreateFleetRequest` | `GameMessages::CreateFleetRequestMessage::kiSize` + 1 | `GameMessages::CreateFleetRequestMessage::kiSize` + 1 | 4 | yes | violation | per-client fleet cap 4 (over-cap `kWarning`) |
| `kClientSpawnIntoFleetRequest` | `GameMessages::SpawnIntoFleetRequestMessage::kiSize` + 1 | `GameMessages::SpawnIntoFleetRequestMessage::kiSize` + 1 | 8 | yes | violation | ship-type byte at or above `ShipType::kCount` or equal to `ShipType::kBattleship` → corrupt; fleet-guid lookup; no open squadron of that type (`FindOpenFleetSquadron`) → refused with a warning |
| `kClientDestroyFleetMemberRequest` | `GameMessages::DestroyFleetMemberRequestMessage::kiSize` + 1 | `GameMessages::DestroyFleetMemberRequestMessage::kiSize` + 1 | 8 | yes | violation | global ID ≤ 0 → corrupt; consumption: `Projects/TestGame/Source/Network/Server/AGENTS.md` |
| `kClientMapFleetMarkersRequest` | `GameMessages::MapFleetMarkersRequestMessage::kiSize` + 1 | `GameMessages::MapFleetMarkersRequestMessage::kiSize` + 1 | 2 | yes | **silent** | none; consumption: `Projects/TestGame/Source/Network/Server/AGENTS.md` |
| `kClientSquadronOrdersRequest` | `GameMessages::SquadronOrdersRequestMessage::kiSize` + 1 | `GameMessages::SquadronOrdersRequestMessage::kiSize` + 1 | 8 | yes | violation | global ID ≤ 0 or an orders bit outside `kSquadronOrderBits` → corrupt; consumption: `Projects/TestGame/Source/Network/Server/AGENTS.md` |
| `kClientSaveRequest` / `LoadRequest` / `ResetRequest` / `ReplayRecordRequest` / `ReplayPlaybackRequest` | 1 | 1 | 2 | yes | violation | **`kbDebugInput`-gated** — sentinel (violation) on a non-debug server |
| `kClientPauseRequest` | 2 | 2 | 4 | yes | violation | **`kbDebugInput`-gated**; pause byte other than 0 or 1 → corrupt (`"corrupt payload"`, at `Server::Receive` before queuing) |
| `kClientTimespeedRequest` | 2 | 2 | 8 | yes | violation | **`kbDebugInput`-gated**; direction byte other than 0 or 1 → corrupt (`"corrupt payload"`, at `Server::Receive` before queuing) |

Server→client types (including `kServerPlayerName`) and unknown type bytes
resolve to the sentinel (not client-sendable). The current wire-protocol
version is `kiProtocolVersion`.
Version 62 added `kServerChallenge` directly after `kServerConnectionResponse`,
so every later packet type moved up one value, and replaced the `kClientHello`
GUID with a public key and a signature ([Login](#login)). An older server never
sends the challenge, so a client of this version gets no version message from
it.
Version 61 added `ClientHelloMessage::uiGameProtocolVersion` to split engine
wire compatibility (`engine::kiProtocolVersion`) from per-game wire
compatibility (`game::kiGameProtocolVersion`) and tightened `kClientHello`
admission to exact `ClientHelloMessage::kiFixedSize` (removing the legacy
oversized-Hello ceiling).
Version 58 removed `uiFlightPlane` from the Fighters, Omnis, and Battleships
`SpawnInfo` `Fields()` lists, removed `uiTargetFlightPlane` from the
`UpdateShipData` `Fields()` list, and made `kServerCoordinateStaticData`
serialize `CellStaticData::navigationData` (contents owned by
`game::kNavigationGraphSpecs`).
Version 57 moved the squadron settings out of the FleetSync member flags into
one 16-bit `ShipOrders` value per squadron at the end of each FleetSync fleet
header, and made the `kClientSquadronOrdersRequest` settings a 16-bit
`ShipOrders` mask; version 56 added a pause byte after the time ratio to
`kServerTimespeedUpdate`; version 55 removed the island placements from the
`kServerCoordinateStaticData` body, which now carries navigation only, removed
the `kClientHello` build-configuration string, made the `kClientHello` and
accepted `kServerConnectionResponse` GUID a fixed field, and carried
`kClientChat` and `kServerChat` text to the end of the packet with no
terminator; version 54 removed `navigationDelay` from the three ship `SpawnInfo`
payloads and `animationTime` from the Omni one, and the shared collection
columns lost the ship `pNavigationDelays` and
`OmnisInterpolate::pAnimationTimes`; version 53 renamed the fighter-orders
request `kClientSquadronOrdersRequest` and its status change
`kUpdateSquadronOrders`, which gained a ship-type byte; the request now also
carries the Omni squadron settings (`kOmniOrderFlags`), which FleetSync member
flags also gained, and the status change the `ShipOrders` bits `kPatrolCell` and
`kPatrolTogether`; version 52 appended the `kClientFighterOrdersRequest` packet
and the `kUpdateFighterOrders` status change, and FleetSync member flags gained
the `kFighterOrderFlags` bits; version 51 renamed the fleet navigation-delay
request `kClientFleetNavigation` and added the fleet behaviour byte and hold
coordinate to it and to each FleetSync fleet header; version 50 appended the
`kClientMapFleetMarkersRequest` and `kServerMapFleetMarkers` packets; version 49
removed the `kSpawnExplosion` status change and its
`ExplosionsPostRender::SpawnInfo` payload, so every later `StatusChangeType`
value moved down one; version 47 added a squadron byte to each FleetSync member;
version 43 made the `kServerCoordinateStaticData` count one navigation graph per
game `kNavigationGraphs` entry (clearance tier and flight plane) instead of one
per flight plane; version 42 added the missile cooldown `nextMissileFireTime` to
the Battleship `SpawnInfo` `Fields()`; version 41 removed the client
update-owned-entity request, so every later game packet type moved down one
value, and dropped the weapon-mode fields from the `UpdateShip` payload and the
Omni `SpawnInfo` `Fields()`; version 40 replaced the beam cooldown
`nextBeamFireTime` in the Battleship `SpawnInfo` `Fields()` with the missile
tube slot `uiNextMissileTube`; version 39 replaced the two Battleship blaster
cooldowns in the Battleship `SpawnInfo` `Fields()` with the one beam cooldown
`nextBeamFireTime`; version 38 made every cell a flat-top hexagon: each
`GridCoord` on the wire carries axial coordinates (`iQ`, `iR`), every cell-local
position is local to its hexagon, and a `kClientSubscribe` coord must lie within
grid distance 1 of an authorized coord; version 37 added the replay playback
byte to the accepted `kServerConnectionResponse` and to
`kServerLoadNotification`; version 36 dropped `bIsFlagship` and
`flagshipGlobalId` from the `UpdateFleetData` `Fields()` list and removed
`kClientRespawnInFleetRequest` and `kClientDeleteFleetRequest`, shifting the
later `GamePacketType` values; version 35 made the `kClientCrashReport` payload
a crash report whose header, including its crash-report version line, the server
parses and rejects as corrupt when it does not match; version 34 added
`uiFlightPlane` to the Fighters, Omnis, and Battleships `SpawnInfo` `Fields()`
lists (commit `a1b4bbb91`); version 33 made the `kServerCoordinateStaticData`
payload carry one navigation graph per flight plane (an `int32_t` plane count,
then each plane's `NavData`); version 32 added `uiTargetFlightPlane` to the
`UpdateShipData` `Fields()` list; version 31 dropped the three wind-trail fields
from the `BlastersPostRender::SpawnInfo` `Fields()` list; version 30 split the
ship collections into Fighters, Omnis, and Battleships: it replaced the
`StatusChangeType` tag set with per-type ship spawn and transfer tags and the
`kDestroyShip`, `kUpdateShip`, and `kUpdateFleet` tick-input tags addressed by
ship type and uuid, gave every ship `SpawnInfo` its controller, orders, and
fleet fields, and added a ship-type byte to `kClientSpawnIntoFleetRequest` and
to each FleetSync member; version 29 dropped `flags` from the
`BlastersPostRender::SpawnInfo` `Fields()` list and added `lifecycleFlags` to
the `ExplosionsPostRender::SpawnInfo` one; version 28 let one cell's per-tick
status-change batch exceed `kiMaximumStatusChangesPerCell`: the server sends it
whole and the client's decode scratch grows to fit; version 27 replaced the
`StatusChangeType` tag set with spawn, transfer, and tick-input tags and made
each spawn and transfer payload its collection's `SpawnInfo` `Fields()` list;
version 26 moved the owned-entity state notification and the seven debug-control
requests to engine packet types and folded the assign notification into each
`Spawned` and `ChangedCell` state; version 25 removed the frame clock from
full-state frames and made `ExplosionsInterpolate::pStartTimes` 64-bit integer
nanoseconds; version 24 dropped the per-frame main-menu flags from every
full-state frame; version 23 inserted the engine `kClientChat` and `kServerChat`
types before `kGamePacketStart`; each FleetSync member carries a member flags
byte whose `kIsDead` bit marks a dead member; the FleetSync flagship names a
fleet member by its global ID, not its list position; omni and spaceship
transfer payloads carry the arrival grace their source sets. Protocol 16 is one
deliberate generation break taken with cell-local geometry: `kiProtocolVersion`
bumps together with the navigation-data version
(`Engine/Source/Frame/NavBuild.h`), the `Frame::kiVersion` base term, and
`FrameInput::kiVersion` (`Projects/TestGame/Source/Frame/AGENTS.md`),
transfer payloads are destination-local, and the static stream follows the
cell-shape rule in `Engine/Source/Frame/AGENTS.md`. Every older save, replay,
navigation blob, and connection is rejected by those gates; no compatibility
path reads the previous generation. The separate `FrameInput::kiVersion` gates
replay-input compatibility; `Frame::kiVersion` is the Hello gate for
deterministic-Frame/save/replay compatibility. Neither replaces the
`game::kiGameProtocolVersion` gate for wire-only `StatusChange` payload
(`SpawnInfo` `Fields()`) layouts. The two fleet request packets that name a
fleet address it by its stable `FleetGuid` rather than a vector index;
`kClientUnsubscribe` carries a slot index plus epoch, and Hello carries an
8-byte integrity token derived from the manifest `ChunkLocation` tables its
`kClientHello` row lists. The gate runs pre-sim and server-authoritative — no
deterministic simulation/shared-CRC exposure; the client ack throttle is
send-timing only (acks are not CRC'd).

The desync diagnostic cooldown is handler-local and uses `steady_clock`, so
pause and timescale do not affect it. The existing eight-per-update contract
caps and violation/disconnect policy still run first.
`kbDesynchronizationDebugFrames` only removes full-frame buffering, serving,
requesting, and client stalling when disabled; packet bytes, enums, protocol
version, deterministic/CRC state, and the delta resend ring are unchanged.

## Session Ownership and Phase Order

`game::ClientSession` and `game::ServerSession` inherit the non-virtual engine
session bases `engine::ClientSessionBase` and `engine::ServerSessionBase`, which
hold the engine runtimes and call game functions by name through
`game::gpClientSession`/`game::gpServerSession`. The engine names the game
Frame/status/game packet types, the game protocol and frame versions, and the
frame codec directly; no virtual function or runtime type erasure is involved.

- `ClientSessionRuntime` owns the connection, the player key file, discovery,
  subscription and clock state, transport polling, load reset, generic received
  full-state/delta adoption, received-update ring/buffer/confirmation mechanics,
  static→full-state→delta drain order, ACK, conditional flush, and applying
  clock correction. `ClientSessionBase` owns the desync core, static-data
  application, owned-entity event application, `Reconcile`, and the resync,
  disconnect, and server-load session resets. `game::ClientSession` owns the
  reconciler, each owned-entity event's gameplay effect, per-frame gameplay
  hydration, and UI transitions.
- `ServerSessionRuntime` owns host/discovery/pacing lifetime and enforces poll,
  tick, paused, resend, and flush order. `ServerSessionBase` owns the
  owned-entity rebuild from the Frame ownership layers into each client
  record's list, tick preparation, timescale stepping, the active set's
  ownership step, the load reset, and the deferred client-packet drain with the
  debug-control request handlers. `game::ServerSession` owns the client and
  fleet managers, the game packet handlers, and the game half of the load
  reset. Hello acceptance always sends the engine-owned `kServerTimespeedUpdate`
  synchronously, and every later pause or time-scale change broadcasts it; it
  carries the server's current time ratio and pause state, which the client
  adopts. Tick publication view lifetime:
  [Transfers and Publication](../../Engine/Source/Network/Server/AGENTS.md#transfers-and-publication).
- `gpClient`/`gpServer` expose safe queries and ordinary sends. Polling, receive
  drains, ACK/flush, buffering, resend, and persistent queue drains are
  runtime-only operations surfaced through the session bases or game session
  only where gameplay managers require typed data.

## See Also

- [Game Reconciliation](GameReconciliation.md) — detailed reconciliation
  pipeline walkthrough
- [Frame Update Pipeline](FrameUpdatePipeline.md) — per-frame phase ordering
