<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T20:37:40.190Z","dependsOn":[],"tier":2} -->
# Show packet loss while no ticks arrive

## Context

`Pkt Loss` on the Network profile screen freezes when ticks stop arriving. After
a healthy second it keeps reading about 0% for the whole gap, when it should
rise to 100%.

Root cause, confirmed in source at `619bb6d54`:

- `common::InTheLastSecond::Set` (`Common/Smoothed.cpp:6-21`) is the only place
  that drops samples older than one second. `Get` (lines 23-31) adds up every
  stored sample without checking its age.
- `Client::mFramesReceived` gets a sample only when `Client::TrackReceivedTick`
  records a tick (`Engine/Source/Network/Client/Client.cpp:291` and `:312`). In
  a gap nothing calls `Set`, so `Get` keeps returning the last count.
- `FormatNetworkPeerMetrics`
  (`Engine/Source/Profile/ProfileNetworkScreen.cpp:78-80`) is the only reader
  and subtracts that count from the expected count.

The byte counters do not freeze: `Client::Poll` sets both on every call, with
zero when nothing arrived (`Client.cpp:161-162`).

Expiring the samples is not enough by itself. A paused server runs no ticks
(`Engine/Source/GameBase.cpp:453-457`), but the client's expected rate comes
only from the tick rate and time scale (`MakeNetworkTimeState`), so it stays
positive. A paused session would then read 100% loss.

An analysis of `Common` found this; no active change caused it.

## Design

1. Make the received count fall to zero in a gap. The executing session chooses
   between:
   - **Leave expired samples out in `Get` as well as `Set`.** This fixes the
     cause, for every counter. It touches a shared class, so the FPS and update
     counters also stop holding an old value if their writer stalls.
   - **Call `mFramesReceived.Set(0)` in every `Client::Poll`,** beside the byte
     counters. This stays in the client and follows an existing pattern, but a
     later counter can repeat the mistake. The zero samples also share the
     fixed `kiCapacity` ring with one sample per tick per active slot, so a
     high frame rate can push out samples less than a second old and show loss
     that did not happen.

   The author recommends the first. `Get` can skip old samples while adding,
   without changing the stored ones.
2. In `FormatNetworkPeerMetrics`, expect no frames while the client's
   `ClientStateFlags::kServerPaused` is set. The existing
   `iExpectedFrames > 0` test then gives 0%. The author recommends the same for
   `kDesynchronizationDebugMode`, in which `Client.cpp:604` skips
   `TrackReceivedTick` on purpose.

Tier 2 trigger: changes what one client profile readout reports. No simulation,
CRC, wire, save, or threading surface changes.

## Critical files

- `Common/Smoothed.h`
- `Common/Smoothed.cpp`
- `Engine/Source/Network/Client/Client.cpp`
- `Engine/Source/Profile/ProfileNetworkScreen.cpp`

## In scope

- For the chosen option only: `InTheLastSecond::Get` and any expiry code it
  shares with `Set`, or one `mFramesReceived.Set(0)` in `Client::Poll`.
- The expected frame count in `FormatNetworkPeerMetrics`.

## Out of scope

- The separate `Loss` value, which comes from ENet.
- `Smoothed`, `kiCapacity`, and the one-second window.
- Pause handling, the time scale, and `iExpectedUpdatesPerSecond` itself.
- The short high reading in the first second after a slot becomes active or a
  pause ends, while the window refills. It happens today too.

## Acceptance criteria

1. More than one second after the last received tick, with the peer still
   connected, a slot active, and the server not paused, `Pkt Loss` reads 100%.
2. With the server paused for more than one second, `Pkt Loss` reads 0%.
3. With ticks arriving normally, `Pkt Loss` reads as it did before.
4. The BrokenEngineSandbox client and server build.

## Notes

- The problem was proven by reading the code. No live run recorded it, so there
  is no recorded `/agent-harness` setup for criterion 1. It needs ticks to stop
  without a pause or a disconnect; the peer line disappears once ENet drops the
  connection.
