<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:55:43.717Z","dependsOn":[],"tier":2} -->
# Let a client's other subscriptions proceed when a replay cell retires

## Context

During replay playback, one retired cell can stop a client from ever receiving
its other newly subscribed cells. The player sees neighbouring cells stay empty
until playback ends, the retired cell is unsubscribed, or the cell comes back.

Root cause, confirmed from source at `6c50196bb` in
`ServerSessionRuntime::SendNewSubscriptionFullStates`
(`Engine/Source/Network/Server/ServerSessionRuntime.cpp:201`):

- The server serves one queued subscription per client at a time. It sends the
  cell's static data, waits until ENet reports delivery
  (`OnStaticDataPacketFreed`, line 188, sets `bStaticDataDelivered`), then sends
  the full state and erases the entry.
- When a replay reader reaches its terminal tick, `Replay::SyncReplayTick`
  erases that cell from `mCells` (`Engine/Source/File/Replay.cpp:829`). The
  client's slot stays active, so its queue entry stays too.
- If that happens after the static data was sent but before the full state, the
  entry has `bStaticDataDelivered` set and no cell. The missing-cell branch
  (lines 222-227) skips it on every pass without clearing the flag.
- The turn check (lines 237-240) counts any entry with that flag as being
  served, so every other entry of that client waits behind it.

Nothing else frees the turn. Playback does not create cells for subscriptions
(`Engine/Source/GameBase.cpp:479`), a resync skips slots that are still queued
(line 164), and the client deliberately never times out waiting for a full state
(`Engine/Source/Network/Client/ClientSubscriptions.cpp:97`).

One way to reach it: a player zooms out during playback, so the client requests
several neighbour cells at once, and the recording retires the first of them
within the round trip that delivers its static data. Live play does not retire a
cell a client is subscribed to, so only playback is affected.

The unmet condition is that a queued entry which cannot be served must not keep
the client's turn once nothing of it is in flight. The defect was found by
reading the code; the evidence records no reproducing run.

## Design

Recommended: in the branch that skips an entry whose cell is missing or whose
navigation data is not built, set `rSubscription.bStaticDataDelivered = false`
before moving on. The entry stays queued and restarts from static data when its
cell is ready again, which is how a re-subscribed slot already restarts.

- Clearing the flag for the whole branch, not only for a missing cell, is
  correct. Navigation data is never unbuilt in place, so a delivered entry whose
  cell has none belongs to a cell that was retired and created again.
- Leave `pStaticDataPacket` alone. While that packet is in flight the entry
  keeps the turn; its delivery sets the flag, and the next pass clears it.
- The client may receive static data for the same slot twice. It already accepts
  that while waiting for the full state, and the later copy replaces the earlier
  one (`Engine/Source/Network/Client/ClientSessionRuntime.cpp:164`).

Update the comment at the top of the function and the subscription bullets in
`Engine/Source/Network/Server/AGENTS.md` `## Buffered State` so they say that a
delivered entry whose cell is gone restarts and gives up the turn.

Tier 2 trigger: a scoped runtime behavior change in one subsystem. Message
formats, replay files, threading, trust boundaries, and simulation state are
unchanged.

## Critical files

- `Engine/Source/Network/Server/ServerSessionRuntime.cpp`
- `Engine/Source/Network/Server/AGENTS.md`

## In scope

- `ServerSessionRuntime::SendNewSubscriptionFullStates`: the missing-cell or
  unbuilt-navigation branch and the function's leading comment.
- The queued-subscription bullets in `Engine/Source/Network/Server/AGENTS.md`
  `## Buffered State`.

## Out of scope

- Creating cells for subscriptions during playback, or answering the client that
  a cell is unavailable.
- Client timeouts, resync servicing, and replay retirement.
- Serving more than one entry per client at a time.

## Acceptance criteria

By reading:

- A client with entries A and B, whose static data for A was delivered and whose
  cell A was then retired, starts sending static data for B no later than the
  second servicing pass after that, provided cell B is ready.
- While A's static-data packet is still in flight, B is not served.
- When cell A returns, A gets fresh static data before its full state.
- An entry whose cell stays ready sends exactly one static-data packet and one
  full state, as before.

The BrokenEngineSandbox server builds through `/compile`.

## Notes

No determinism, CRC, wire-format, save, or `.pack` exposure. The code runs on
the server main thread.
