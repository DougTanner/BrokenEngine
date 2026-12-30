# `/Engine/Source/Network/Client/` - Client Networking

## Overview

Client-only (`BT_CLIENT`) ENet peer, `ClientSessionRuntime`, and
`ClientSessionBase`. The peer owns wire dispatch, slots, ACK/timing/bandwidth
state, and receive buffers. The runtime owns the connection, the player key file
`PlayerKey.bin` (loaded once at client startup, made only when absent, and never
overwritten), connection outcomes (the modal message for a rejected, failed, or
lost connection, and the frame transitions into a game on accept and back to the
main menu on loss), discovery, the client's cell, the client active set and its
visible-neighbor cache, the desired coordinates derived from them, the harness
viewer pin, subscription and clock state, generic full-state and delta adoption,
received-update buffering and confirmation, ordered receive draining, ACK/flush,
resets, and live terrain preparation. `ClientSessionBase`, which the game client
session inherits, holds the runtime and the desync core and owns static-data
application, owned-entity event application, `Reconcile`, and the resync,
disconnect, and server-load session resets. Like `GameBase::ResetSession`,
`ClientSessionBase::ResetSessionForServerLoad` discards the camera tracking
caches and clears smoke, particles, and water foam so those previous-world
visuals do not carry into the new world.
`ClientSessionBase::OnRuntimeDisconnected` resets only the reconciler and
desync core, leaving `mCells` intact so failed or rejected connections preserve
the main-menu cell; returning to the menu from a game rebuilds `mCells`
separately. This directory also owns replay and desync machinery and the client
crash-report upload. The game client session (the game project's own
`Source/Network/Client/AGENTS.md`) owns the reconciler, each owned-entity
event's gameplay effect, gameplay hydration, UI, and gameplay policy. Collection
hydration rules are in the game collection detail (the game project's own
`Source/Frame/Collections/AGENTS.md`).

## Receive Paths

Server updates use separate delta, full-state, static-data, debug-frame,
owned-entity event, and load-notification buffers. `Client::Receive` decodes
each owned-entity state into `mReceivedOwnedEntityEvents`, which `Client::Poll`
entry and a load notification clear, so events received before a load in the
same poll are discarded; `ClientSessionBase::ApplyOwnedEntityEvents` hands them
to the game before the game's raw packets are processed. After both,
`ClientSessionRuntime` drains static data, full states, then deltas into durable
main-owned staging. Terrain preparation and the matching initial frame gate
publication; the game session hydrates gameplay on main at publication.
A delta at or below its coord's confirmed tick is skipped,
and buffering is keyed by tick, so a repeat of an already buffered tick keeps
the first arrival.

## Subscription Receive Invariants

`ClientSubscriptions` (`ClientSubscriptions.h`) centralizes full-state,
coord-update, and subscribe-accept decisions in `ClassifyFullState`,
`ClassifyCoordinateUpdate`, and `ClassifySubscribeAccept`; static data applies
the same checks inline.

- Seed the current load generation from the first accepted connection response.
  Load notification processing commits the newest generation and resets the old
  world before normal subscription updates run. Incoming load-scoped
  subscription traffic with any other generation logs a Network warning and
  returns before slot, epoch, cancellation, ACK, timing, receive-buffer, or
  game-state mutation
  ([Network architecture](../../../../Documents/Architecture/Network.md#debug-load-generation)).
- Exact epoch checks apply only after the server assigns an epoch. Slot clearing
  retains the last assigned epoch for the connection lifetime; a `kUnsubscribed`
  slot admits subscribe accepts, and a `kUnsubscribed` or `kUnsubscribing` slot
  admits out-of-order full/static state for a coord with a live subscribe
  request, only when their epoch is wrap-aware newer than the retained one. This
  prevents retired traffic from reactivating a slot.
- The client never picks a slot index for a subscribe: the client adopts the
  slot the server's accept or full state names. Record shape and consumption
  order are on `SubscribeRequests` (`ClientSubscriptions.h`), relying on the
  server's answer rule in
  [Server Session Invariants](../Server/AGENTS.md#session-invariants); leaving
  the desired set marks the coord's live record cancelled. An accept whose
  consumed record was cancelled or missing heals or commits and then
  unsubscribes. Full state and static data never consume a record. Out-of-order
  full state may claim a `kUnsubscribed` or `kUnsubscribing` slot only while its
  coord has a live record; otherwise it is a ghost on `kUnsubscribed`, which
  sends an epoch-qualified unsubscribe and retires its epoch there so the late
  accept for that subscription is dropped instead of committed, and it is
  dropped on `kUnsubscribing`. A same-coord active slot may heal its epoch on a
  legitimate re-subscribe. Load reset clears every record.
- Timeouts: a live record unanswered for `kSubscriptionTransitionTimeout` logs
  one warning and keeps waiting; it is never cancelled or resent. A
  `kWaitingFullState` slot has no client timeout
  ([Server Buffered State](../Server/AGENTS.md#buffered-state)). Only a
  `kUnsubscribing` slot is freed after the same timeout without its ACK.
- Static data requires matching coord identity and exact epoch on
  `kWaitingFullState`, and a live record plus a newer retained epoch on
  `kUnsubscribed` or `kUnsubscribing`. A coord mismatch drops silently because
  full state owns ghost unsubscribe. Static data buffers without slot mutation.
  The payload carries no cell shape; every consumer reads the one constant
  `kCellDirections` table ([Frame](../../Frame/AGENTS.md)).
- `kWaitingFullState` accepts deltas without advancing the ACK floor; only
  `kActive` tracks received ticks. A gap beyond `kiNetworkBufferSize`
  disconnects.
- Active-slot resync full state commits only on matching coord and epoch, resets
  the ACK floor, and buffers the new frame; mismatched active state, and
  `kUnsubscribing` state whose coord has no live record, is dropped. Resync is
  server full-state replacement; reconciliation is client rollback/replay
  ([Game Reconciliation](../../../../Documents/Architecture/GameReconciliation.md)).
- Transport activation and ACK commitment stay at acceptance. Transfer every
  accepted static/full/delta record into durable main-owned staging in that
  poll, carrying its coordinate, assigned slot, epoch and load generation before
  `Client::Poll` clears its buffers. Delayed publication must preserve accepted
  updates or initiate the existing bounded-overflow resync.

## Live Terrain Preparation

Main owns generation, residency requests, pending frames and published cells,
delegating terrain builds to `CellStaticDataPreparer` ([Terrain and
Navigation](../../Frame/AGENTS.md#terrain-and-navigation)). Main publishes only
current terrain paired with its initial frame, before computing active
membership so simulation and render selection see the same published cells.
Authoritative publication also requires navigation, either newly staged on the
pending cell or already built on its static data. A pending cell created where
a published cell already exists reuses that cell's terrain; any other takes its
placements from `GenerateIslandChain` when it is created. Any path that removes
a published cell must either erase its pending cell or move the published
static data into the pending cell first, because publication asserts that a
ready pending cell without its own static data has a published cell at its
coordinate. On resynchronization, `ClientSessionRuntime::ResetPendingFrames`
moves subscribed cells' static data (preserving built navigation) into pending
cells, drops local and stale entries, clears pending frames and updates, and
clears `mCells` and `mActiveCoordinates`, so subscribed cells republish on
their resync full state without rebuilding terrain or waiting for already-built
navigation. Received static data contributes only its navigation, a new
subscription identity at the same coordinate keeps the cell's terrain, and a
finished result goes to its coordinate's pending cell unless that cell is
already ready.

Invalidation clears staging, never an unfinished future; obsolete work stays
outstanding until ready, including across resets and offline/menu polling.
Pending cells never enter active, render or reconciliation state. Empty terrain
has explicit readiness.

## Transport Timing Inputs

`Client.cpp` seeds pipeline RTT from the handshake, refines it once per
monotonic echoed client timestamp on raw `steady_clock`, and excludes resends
because off-cadence arrivals would corrupt interarrival jitter. At load,
`ClientSessionRuntime.cpp` resets timing history and skips the first restored
interval so pre-load wall time cannot affect the new clock. Server-cadence
timing — both interarrival jitter and `EstimatedLatestServerTick` — reads
`Client::ServerRunningNow()`
([Client Global](../../../../Documents/Architecture/Network.md#client-global));
pause entry in `Client::ServerTimespeedUpdate` also restarts the arrival clock
and skips the next jitter interval (keeping the jitter history) so jitter
samples after pause entry cannot feed paused wall time into jitter. When no
active slot remains, the runtime clears `miLatestServerTick` because that
baseline sets the simulation ceiling; the clock reference the servo and ceiling
read is `EstimatedLatestServerTick`. Signed clock correction floors the
time-step remainder at zero so it cannot produce a negative target tick. Keep
these behaviors at their existing boundaries; formulas and simulation-ceiling
behavior are in [Network](../../../../Documents/Architecture/Network.md).

## Reconciliation Replay Chain

This directory owns CRC fast-path, rollback/ring orchestration, replay,
per-coord parallel dispatch, profiling merge, and selection of the first
unresolved mismatch in work-list order. Each worker writes only its coord. The
game supplies payloads, transfer materialization, and reconciliation/desync
policy; see
[Game Reconciliation](../../../../Documents/Architecture/GameReconciliation.md).

- `ReconcileReplayTick.cpp` applies the post-tick batch (spawn and transfer
  `StatusChange`s) after each replay tick in server Destroy/Spawn order and
  recomputes CRC after that batch; this ordering is required for the broadcast
  CRC ([server detail](../Server/AGENTS.md)).
- `ReconcileReplay.h` and `ClientDesyncCore.h` deliberately name game types
  because their payloads are game-defined while their machinery is engine-owned,
  matching the exception in the [server detail](../Server/AGENTS.md). Both stay
  out of `Engine.h` and consumers include them directly. `ClientSessionBase.h`
  includes `ClientDesyncCore.h`.

## Other

- `ClientDesyncCore` owns debug-frame correlation and repeated-desync escalation
  to disconnect. Real desync freezes ACK tracking and, only when
  `kbDesynchronizationDebugFrames` is enabled, clones the mismatching client
  frame for comparison and requests a debug frame; disabled builds do none of
  these. `ClientSessionBase` holds the core, polls it each drain, and hands it
  the desync record `Reconcile` gets back from the game reconciler; the
  reconcile dispatch fills that record (`ReconcileDispatchResult::desync`).
- Outside `Client::Poll`, `kConnectionAccepted` holds only while the peer is
  both connected and accepted: every path that clears `kConnected` clears it
  too, so a caller that needs an accepted connection tests it alone.
- `Client::mpcPlayerName` holds the server-authoritative display name received
  on accepted `kServerConnectionResponse` and updated by `kServerPlayerName`;
  `Client::SendPlayerName` never overwrites `mpcPlayerName` optimistically.
- `ClientSessionRuntime::SetClientGridCoordinate()` is the single write path
  for the client's cell: it invalidates the runtime's visible-neighbor cache
  and ignores every write while the harness viewer pin is set.
- Network fast-forward skips the simulated delay and flushes pending packets.
  Load reset purges affected coord channels and preserves the control channel
  ([`ClientSessionRuntime::ResetForServerLoad`](ClientSessionRuntime.cpp)); an
  unsubscribed slot's older delayed packets are left to the epoch checks,
  because the server may reuse the slot before its unsubscribe ACK arrives. A
  delayed reliable rejection is delivered before ENet disconnect teardown
  ([`Client::Poll`](Client.cpp)).
