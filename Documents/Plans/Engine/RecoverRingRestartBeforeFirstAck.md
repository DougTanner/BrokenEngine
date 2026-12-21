<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:55:46.131Z","dependsOn":[],"tier":3} -->
# Recover a restarted update stream before the client's first ACK

## Context

A client watching replay playback can be disconnected about 128 ticks after a
cell leaves and re-enters the recording, if that happens just after the client
received the cell for the first time.

Each server cell has a ring of recent per-tick updates. When a cell disappears
and returns, its ring starts again and the ticks in between are lost, so the
server must send a new full state. `ServerBufferedFrames::SendUpdate`
(`Engine/Source/Network/Server/ServerBufferedFrames.cpp:291`) detects this only
when the slot's ACK floor is nonnegative, meaning the client has already
acknowledged something for that slot.

Root cause, confirmed from source at `6c50196bb`:

- `ServerSessionRuntime::SendNewSubscriptionFullStates` sends the first full
  state at tick T. `SendCoordinateFullState` records T in
  `iPendingFullStateTick` (line 165). The ACK floor stays negative until the
  client's first ACK arrives.
- A recording may end a cell at T and start it again at T+1. Playback then
  erases and recreates the cell in tick T+1
  (`Engine/Source/File/Replay.cpp:829-850`), but dispatches and publishes it
  only from T+2 (`Engine/Source/GameBase.cpp:492-498`). Without a recorded
  transfer into the cell at T+1, no update for T+1 exists.
- `BufferFrame` drops the old ring at T+1 (lines 73-77), and a new one starts at
  T+2. If the first ACK has not arrived by then, the negative floor makes
  `SendUpdate` treat the slot as a normal new subscription and send the update.
- Detection only looks at the tick on which the ring starts, so it never runs
  again. `SendResends` cannot supply T+1 either, because it was never buffered
  (lines 393-398).
- The client's floor stays at T. At T+129 `Client::TrackReceivedTick` finds a
  gap of `kiNetworkBufferSize` and disconnects
  (`Engine/Source/Network/Client/Client.cpp:295-301`).

A longer absence fails the same way. The unmet condition is that a restart after
a gap is recovered for every slot that has been sent a full state, acknowledged
or not. The defect was found by reading the code; the evidence records no
reproducing run.

### Documentation contradiction for the approver

- `Engine/Source/Network/Server/AGENTS.md` `## Buffered State` says that when an
  active slot's ring restarts after a gap, the server sends the full state
  before any delta or resend, with no condition on the ACK floor.
- `Documents/Architecture/Network.md:42-49` requires a nonnegative ACK floor and
  says initial subscriptions keep their negative-floor path.

This Plan trusts `AGENTS.md`, because following `Network.md` leads to the
disconnect above. Approving this Plan approves that choice. The negative-floor
path remains correct for a slot that has not been sent a full state yet.

## Design

Recommended: in `SendUpdate`, compare against the tick the client is known to be
receiving from. That is the ACK floor when it is nonnegative, otherwise
`iPendingFullStateTick`. The stream has restarted when the ring begins at the
current tick, that baseline is nonnegative, and the current tick is more than
one above it. Everything after detection stays as it is.

Why the rest already works:

- `iPendingFullStateTick` is -1 until the slot's first full state is sent, and
  freeing the slot resets it, so a slot still waiting for its first full state
  keeps today's path.
- After the recovery full state at tick R, an ACK carrying the older T is
  accepted but does not release the hold, because T is below R. The ACK that
  reaches R releases it and triggers the existing burst (lines 461-507).
- A further restart before any ACK compares against R and sends a newer full
  state, as the existing rule requires.
- A resync full state already sent for the restart tick makes the baseline equal
  to that tick, so nothing extra is sent and updates continue from it.

Use the pending tick only when the floor is negative. With a nonnegative floor
the pending tick may be old, and today's comparison is already correct.

In `Documents/Architecture/Network.md`, change the restart condition to match,
and limit the negative-floor statement to a slot that has not been sent its
first full state.

Tier 3 trigger: this changes the protocol rule, documented in `Network.md`, for
when the server sends a full state and withholds updates. Packet formats and
client code do not change.

## Critical files

- `Engine/Source/Network/Server/ServerBufferedFrames.cpp`
- `Documents/Architecture/Network.md`

## In scope

- The `bRestartedStream` condition in `ServerBufferedFrames::SendUpdate`.
- The restarted-stream bullet at `Documents/Architecture/Network.md:41-49`.

## Out of scope

- `ApplyAckStream`, `SendResends`, the hold-release burst, and
  `kiPendingFullStateWindowTicks`.
- The client's gap limit, resync request, and ACK handling.
- Publishing a replay cell on its activation tick, or any other replay change.

## Acceptance criteria

By reading, for an active slot with a negative ACK floor:

- Full state sent at T and ring restarted at T+2 or later: the server sends a
  full state for the restart tick, sends no update until an ACK reaches that
  tick, and then resends the held ticks.
- Full state sent at T and an update buffered for T+1: updates continue with no
  extra full state and no hold, including when the ring begins at T+1.
- No full state sent yet: behavior is unchanged.

With a nonnegative ACK floor, the condition gives the same result as before.

The BrokenEngineSandbox server builds through `/compile`, and a client that
connects to it in live play subscribes and keeps receiving updates without a
resync, desync, or disconnect.

## Notes

No determinism, CRC, save, replay-file, `.pack`, or packet-layout exposure. The
code runs on the server main thread.
