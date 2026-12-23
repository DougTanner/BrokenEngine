<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T21:42:40.425Z","dependsOn":[],"tier":2} -->
# Count every sample in the last second

## Context

`common::InTheLastSecond` is meant to return the total of every sample added in
the last second. It returns too little once more than `kiCapacity` samples
arrive in one second.

Root cause, confirmed in source: `InTheLastSecond::Set` (`Common/Smoothed.cpp`)
stores one ring entry per call. When the ring is full, its first branch drops
the oldest entry without checking its age, so samples still inside the second
are lost. With samples of 1 the total can never pass `kiCapacity` (1,024 in
`Common/Smoothed.h`).

What this shows wrongly:

- **`Pkt Loss` on the Network profile screen, in fast-forward.**
  `Client::TrackReceivedTick` adds one sample per received tick per active slot
  (`Engine/Source/Network/Client/Client.cpp`), and `FormatNetworkPeerMetrics`
  (`Engine/Source/Profile/ProfileNetworkScreen.cpp`) subtracts the total from
  tick rate x time scale x active slots. In BrokenEngineSandbox, 7 active slots
  at 8x speed expect 32 x 8 x 7 = 1,792 ticks a second, so a session that loses
  nothing reads about 43% loss. At normal speed all 16 slots expect 512, so the
  reading is right.
- **Counters fed once per frame, above 1,024 frames a second.** The render and
  interpolate counts stop at 1,024, and the client's byte totals lose bytes.
  Whether a real session renders that fast was not measured.

This existed before the change that found it, and was proven by reading the
code, not by a live run.

## Design

The author recommends joining samples that arrive close together, because it
keeps the ring's size and cost fixed at any sample rate:

1. In `Set`, drop entries older than one second first, as the existing loop
   does.
2. If an entry remains and the newest one is younger than
   `1'000'000'000ns / (kiCapacity - 1)`, add `iCount` to that entry, leave its
   time unchanged, and return.
3. Otherwise append a new entry. Entries are then at least that far apart, so
   the ring always has room and the branch that drops the oldest entry when full
   is removed.

A joined sample expires at most about one millisecond early, which these
readouts cannot show. `Get` needs no change.

Two simpler-looking options are not recommended. A larger ring only moves the
limit and makes every counter bigger. Joining samples only when the ring is full
puts a large share of a second into one entry, so the total drops sharply when
that entry expires.

Tier 2 trigger: changes what the profile and FPS readouts report. The counters
feed no simulation, CRC, wire, save, or threading surface.

## Critical files

- `Common/Smoothed.h`
- `Common/Smoothed.cpp`

## In scope

- `InTheLastSecond::Set`, and one private constant for the smallest gap between
  entries if it reads better than an inline expression.

## Out of scope

- `InTheLastSecond::Get`, the value of `kiCapacity`, and the one-second window.
- `Smoothed`.
- Every caller and reader of the counters, including the expected frame count
  behind `Pkt Loss`.

## Acceptance criteria

1. On a local connection with enough active slots and speed that the expected
   ticks exceed 1,024 a second, `Pkt Loss` reads below
   `100 x (1 - 1,024 / expected)` percent, the lowest value it can show today.
2. At normal speed, `Pkt Loss` and the FPS readouts read as they did before.
3. The BrokenEngineSandbox client and server build.

## Notes

- The evidence records no `/agent-harness` setup for criterion 1. The server's
  `timescale` command raises the speed one step per call. The server lowers the
  speed by itself when it falls behind (`TimeStep::TickRealtime`), so check the
  speed again when reading the value.
