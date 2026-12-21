<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-21T23:55:48.573Z","dependsOn":[],"tier":2} -->
# Remove unused and redundant code from the network server

## Context

A review of `Engine/Source/Network/Server` found four pieces of code that do
nothing or repeat work already done. Each was confirmed from source at
`6c50196bb`. Removing them changes no behavior.

1. **Unused lookup.** `Server::FindClient(int64_t) const` (`Server.h:166`,
   `Server.cpp:484-494`) copies the non-const overload above it. Every caller
   uses a non-const `Server`, so the const one is never called.
2. **Unused arena.** `ServerSessionRuntime::CompleteTick`
   (`ServerSessionRuntime.cpp:263-264`) opens a workbuffer arena and passes it
   to `ServerBroadcaster::BuildTickPublication`, which marks the parameter
   `[[maybe_unused]]` and never reads it. The function makes its own allocation
   (`ServerBroadcaster.cpp:127`), which alone keeps the published data valid
   until `PublishTick` returns. `Documents/Architecture/Network.md:582-583`
   wrongly names the outer arena as the owner.
3. **Redundant coordinate array.** `BuildTickPublication` walks the published
   coordinates once to count them and again to copy them into a scratch array
   (`ServerBroadcaster.cpp:133-138`). It then reads that array to build the grid
   updates, and once more for the diagnostic full frames, looking up each cell a
   second time. Nothing outside the function sees the array.
4. **Redundant stall fields.** `ClientConnection` keeps `bFloorStalled` and
   `iPeakConsecutiveStallAcks` (`Server.h:82-83`) beside
   `iConsecutiveZeroAdvanceAcks`. Only the stall log in
   `ServerBufferedFrames::ApplyAckStream` (`ServerBufferedFrames.cpp:515-536`)
   uses them. The count only grows until an advance resets it, so in a run of
   three or more it equals the peak. A peak left over from a shorter run is at
   most two, far below `kiFloorStallLogThreshold`. The count alone therefore
   decides both whether the log appears and the number it prints.

## Design

Recommended:

- `Server`: delete the const `FindClient` declaration and definition.
- `BuildTickPublication`: remove the arena parameter from the declaration and
  definition, and the matching `Push` and argument from `CompleteTick`. Keep the
  `ScopedResumeAllocationTracking` scope there.
- `BuildTickPublication`: remove the coordinate array and its part of the block
  layout, so the grid updates start the block. Fill the grid updates, and when
  `kbDesynchronizationDebugFrames` is on the full frames too, inside the second
  `ForEachPublicationCoord` call, looking up each current frame once.
- `ApplyAckStream`: when the floor advances, log if
  `iConsecutiveZeroAdvanceAcks` has reached `kiFloorStallLogThreshold`, printing
  that count, then reset it. Otherwise, for a message with slots, increment it.
  Delete the two redundant fields.
- `Network.md`: name the broadcaster's publication allocation as what keeps the
  views valid, and say they are consumed before it is released.

Keep these unchanged:

- The counting pass and the capacity reservation before any view is formed,
  including `kiMaxCompressStatusChangeWorkbufferBytes`, and the 16-byte
  alignment of each region.
- Coordinate order, and frame-input changes before transfers within each cell.
- `PublishTick` consuming everything before the allocation ends, and clearing
  `mTransfers` after it.
- The text of the `BuildTickPublication` and `FloorStallResolved` logs. Replay
  verification reads the first one.
- An ACK message without slots leaving the count alone.

Tier 2 trigger: public signatures in one subsystem change, which Tier 1
excludes. No Tier 3 surface changes: published bytes, CRCs, and ACK handling
stay the same.

## Critical files

- `Engine/Source/Network/Server/Server.h`
- `Engine/Source/Network/Server/Server.cpp`
- `Engine/Source/Network/Server/ServerBroadcaster.h`
- `Engine/Source/Network/Server/ServerBroadcaster.cpp`
- `Engine/Source/Network/Server/ServerBufferedFrames.cpp`
- `Engine/Source/Network/Server/ServerSessionRuntime.cpp`
- `Documents/Architecture/Network.md`

## In scope

- `Server::FindClient(int64_t) const`.
- `ClientConnection::bFloorStalled` and
  `ClientConnection::iPeakConsecutiveStallAcks`.
- `ServerBroadcaster::BuildTickPublication` and its call in
  `ServerSessionRuntime::CompleteTick`.
- The stall log block in `ServerBufferedFrames::ApplyAckStream`.
- The last sentence of the `ServerSessionRuntime` bullet at
  `Documents/Architecture/Network.md:571-583`.

## Out of scope

- `ServerBroadcaster::ResetState`, packet admission in `Server.cpp`, the timer
  in `ServerSessionRuntime`, and splitting any file.
- The rest of `ApplyAckStream`, `PublishTick`, and both buffering functions.

## Acceptance criteria

- `bFloorStalled`, `iPeakConsecutiveStallAcks`, `rPublicationArena`, and
  `pPublicationCoords` no longer appear under `Engine/`, and one `FindClient`
  remains in `Server`.
- By reading: coordinate order, CRCs, status-change runs, and full-frame
  pointers passed to `PublishTick` are the same as before for live ticks and for
  replay ticks with publication-only coordinates.
- By reading: runs of 2, 3, 14, and 15 non-advancing ACKs followed by an advance
  log only for 15, with the same number as before.
- The BrokenEngineSandbox server builds through `/compile` as checked in, and
  also with `kbDesynchronizationDebugFrames` temporarily set to `true`, because
  the full-frame code is discarded otherwise. The final diff does not contain
  that temporary edit.

## Notes

No wire, save, replay-file, or `.pack` format change. All of this runs on the
server main thread.
