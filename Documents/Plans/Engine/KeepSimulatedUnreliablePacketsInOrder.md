<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T20:35:33.874Z","dependsOn":[],"tier":2} -->
# Keep simulated unreliable packets in order on each channel

## Context

The network simulation is a developer switch that adds delay and packet loss. It
is off in the checked-in build (`keNetworkSimulation` is `kDisabled`,
`Engine/Source/EngineSwitches.h:97`), so this affects only developers who turn it
on.

When it is on, two unreliable packets that arrive in order on one channel can be
delivered in reverse. `Engine/Source/Network/AGENTS.md` `## Timing and Polling`
says each channel preserves first-in, first-out (FIFO) release order.

Root cause, confirmed from source at `d8c1fb5ed`:

- `NetworkSimulation::EnqueueOrDrop`
  (`Engine/Source/Network/NetworkSimulation.h:146-176`) gives every packet that
  is not dropped its own random delay. The reliable branch (lines 172-174) never
  lets a release time fall below the channel's previous one, kept in
  `pChannelReleaseTimes`. The unreliable branch (line 168) skips that step.
- `EnqueueDelayed` sorts the queue by release time, and `ProcessOrFlush`
  delivers it in that order. A later packet with a shorter delay therefore
  overtakes an earlier one.

Example with the `kChina` preset: random draws 5 to 8 from the constant seed,
used for two consecutive packets on an unreliable channel whose previous packet
was not dropped, let both survive with delays of 208 ms and 169 ms. If they
arrive less than 39 ms apart, the second is delivered first.

Unreliable channels carry the server's coordinate updates and resends
(`Engine/Source/Network/Server/ServerBufferedFrames.cpp:267`) and the client's
ACK stream (`Engine/Source/Network/Client/Client.cpp:964`). A developer testing
reconciliation or ACK recovery therefore sees an arrival order that the
simulation should not produce. No gameplay failure was shown, and no live run
was made.

### Documentation contradiction for the approver

The comment above `EnqueueOrDrop` (line 145) promises per-channel order only for
reliable packets, while `AGENTS.md` promises it for each channel. This Plan
trusts `AGENTS.md`. Approving this Plan approves that choice.

## Design

Recommended: keep the unreliable drop branch, then compute the release time the
same way for every packet that survives, using the three lines the reliable
branch has today. Update the comment on `EnqueueOrDrop` to say that both kinds
keep per-channel release order, and the comment above `EnqueueDelayed` (lines
126-127), which calls this step reliable-only.

Two effects to expect:

- Delays on busy channels move toward the preset's maximum, because each packet
  waits for the slowest one before it. The delay never exceeds that maximum,
  since a stored release time is at most an earlier arrival plus the maximum.
- Random draws, drops, and queue handling while time is sped up do not change.

Tier 2 trigger: this changes the runtime behavior of one subsystem, the network
simulation. No packet format, simulation state, or threading changes.

## Unresolved decisions

Should the release times stay shared between clients on the server? Each `Server`
owns one `NetworkSimulationState`, so `pChannelReleaseTimes` has one entry per
channel for all connected clients. Reliable packets already work this way. Once
unreliable packets use it too, one client's long delay also holds back other
clients' ACKs on the same channel. The session that runs this Plan checks this
before editing.

- Keep it shared. Smallest change, the same rule for both kinds of packet, and
  the extra delay stays within the preset's maximum. Clients' delays are no
  longer independent when several connect.
- Track release times per client and channel. Clients stay independent, but this
  needs new state that is cleared when a client disconnects, and it changes
  reliable packets too.

Recommendation: keep it shared, unless the check finds that developers rely on
independent delays between several clients.

## Critical files

- `Engine/Source/Network/NetworkSimulation.h`

## In scope

- The release-time calculation in `NetworkSimulation::EnqueueOrDrop`, and the
  comments above `EnqueueOrDrop` and `EnqueueDelayed`.
- Only if release times per client are chosen: `pChannelReleaseTimes`, its
  comment, and clearing a leaving client's entries in `Server::Disconnect`
  (`Engine/Source/Network/Server/Server.cpp:250-265`).

## Out of scope

- The presets, `ShouldDrop`, the random generator, and the drop counters.
- `DispatchOrEnqueue`, `ProcessOrFlush`, and `PurgeDelayedForSlot`.
- Turning the simulation on in the checked-in build, or adding a setting for
  reordering.
- ENet's own ordering, and the resend and ACK logic.

## Acceptance criteria

By reading, with the simulation on:

- For surviving packets on one unreliable channel whose random delays decrease,
  release times never decrease and the packets are delivered in arrival order.
  Equal release times keep arrival order.
- Reliable packets behave as before under the shared option, and dropped packets
  do not change a release time.
- No packet is held longer than the preset's maximum one-way delay.

The BrokenEngineSandbox client and server build through `/compile` as checked in,
and also with `keNetworkSimulation` temporarily set to `kChina`. That switch
change is reverted before landing.

## Notes

The queues and their state are used only on the main thread. No determinism,
CRC, save, replay, `.pack`, or wire exposure.
