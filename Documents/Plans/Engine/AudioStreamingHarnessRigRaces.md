<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T15:32:48.268Z","dependsOn":[],"tier":3} -->
# Fix Three Races in the Audio Streaming Harness Rig

## Context

The Debug client's `audio_streaming_harness_rig` command breaks three statements
of its own reference,
`.agents/skills/agent-harness/references/command-reference.md:215-231`. Each was
confirmed by reading the source at commit `4db49c061`; none has been reproduced
live. In this Plan, "the rig" is
`Engine/Source/Agent/Commands/AudioStreamingHarnessRig.cpp`, and "loader" is one
of the two pack loader threads.

- **An abandoned `clear_history` leaves the rig half reset.** The reference says
  `scenarioGeneration` counts completed `clear_history` calls and that
  `clear_history` releases the read hold and the loader stall. The first
  `BeginHistory` call (rig line 167) turns recording off, moves
  `muiScenarioGate` to the next generation, releases both controls, and sets
  `mbResetPending`. If a read is still in flight, the reply is deferred
  (`Engine/Source/Agent/Commands/AgentCommandsAudioStreaming.cpp:320-336`), and
  only a later poll finishes the reset. `AgentCommandServer::Drain` discards that
  poll without telling the rig when the peer disconnects
  (`Engine/Source/Agent/AgentCommandServer.cpp:299-304`) or the drain-count
  timeout expires (lines 311-318). Afterwards recording stays off and `inspect`
  reports a generation that never completed. If an agent then sends `hold_read`
  or `stall_loaders`, the next `clear_history` skips the release because
  `mbResetPending` is still true. When the new control is holding a read or
  stalling a queued one, that `clear_history` cannot finish and times out.
- **A reset can finish before an old read has finished reporting.** The
  reference says `clear_history` waits until no Audio read and no record write is
  in flight. For a cancelled read, `PackChunks::LoadAudioRead` frees the pool
  entry (`Engine/Source/File/PackChunks.cpp:769-774`) before it writes the final
  record and clears the held index (lines 778-779). Between those steps
  `HasOccupiedAudioRead` finds the pool empty and `miActiveWriters` is zero, so
  `BeginHistory` (rig lines 178-191) completes the reset. The loader then reads
  the new gate in `RecordEntry` (rig lines 263-273) and writes the old read's
  `refill_cancelled` record into the new history. A held read also leaves
  `miHeldIndex` set until line 779, so an immediate `hold_read` can fail in
  `ArmHold` (rig line 197). An uncancelled read has the same gap: once the loader
  publishes it as ready (line 768), the main thread can take the data and free
  the entry (line 600) before the loader writes its `refill_ready` record.
- **An outdated claim can make `hold_read` miss its read.** The reference says
  `hold_read` holds the next Audio read of exactly that range. In
  `HoldAudioRead`, loader A can match a hold and pause after its last token check
  (rig line 478). `release_read` then sees an idle hold with no held index and
  replies, and a new `hold_read` arms another range. A resumes and claims
  `miHeldIndex` (line 484). Loader B, starting the newly armed range, fails that
  claim and returns `false`, so its read runs without being held. A then fails
  the token exchange (line 490) and clears the index. The new hold stays armed,
  but its read has already gone.

Existing threads and commands can perform all three orderings, so
`.agents/references/change-workflow.md` `### Resolving Ambiguity` requires
removing them by construction.

## Design

The three fixes are separate and share only the rig's synchronization state. The
approaches below are the author's recommendations; the required behavior is in
`## Acceptance criteria`.

- **Abandoned reset.** Advance the generation only when the reset completes, and
  leave nothing for a discarded poll to clean up. Recommended: release the hold
  and the stall once per `clear_history` command, keep recording into the current
  history while waiting, and close the old gate, wait for the last short record
  writes, reset, and open the new gate in one main-thread step once no Audio read
  is in flight. `Shutdown` (rig lines 92-100) already waits for writers that way.
  `mbResetPending` is then unnecessary, and an abandoned command leaves the old
  history complete and still recording. Turning recording back on after an
  abandoned wait is not equivalent: records skipped during the wait take no
  sequence, so `gapFree` would be true for a history with missing records.
- **Reset completing early.** Count an Audio read as in flight until its final
  record is written and its held index is cleared, for cancelled and uncancelled
  reads alike. If this is tracked beside the pool, the read must become counted
  before its entry leaves the loading state, and the reset must check the count
  after it sees the pool empty. Do not wait for whole-chunk loads: the reference
  does not promise that.
- **Missed hold.** When a matching loader loses the held-index claim, let it try
  again for as long as the token it matched is unchanged and still armed. It
  stops when another loader consumes that hold or the hold is released. Keep the
  existing rule that only the loader that claimed the index clears it.

## Critical files

- `Engine/Source/Agent/Commands/AudioStreamingHarnessRig.cpp`
- `Engine/Source/Agent/Commands/AudioStreamingHarnessRig.h`
- `Engine/Source/Agent/Commands/AgentCommandsAudioStreaming.cpp`
- `Engine/Source/File/PackChunks.cpp`

## In scope

- `AudioStreamingHarnessRig::BeginHistory`, `ResetHistory`, `RecordEntry`,
  `HoldAudioRead`, and `CompleteAudioRead`; `mbResetPending`; and the rig state
  needed to count an Audio read as in flight.
- The `clear_history` branch of `CommandAudioStreamingHarnessRig`.
- `PackChunks::LoadAudioRead`: only the harness hooks inside its
  `kbAudioStreamingHarnessRig` blocks.

## Out of scope

- `AgentCommandServer`, including how it discards or times out a deferred poll.
- The Audio read ownership transitions and loader scheduling in `PackChunks` and
  `PackChunkLoader`.
- Snapshot copying and ordering in `InspectFile`, the command's schema and
  fields, and `HoldOwner`.
- Any new harness command or unit test.

## Acceptance criteria

- **Abandoned reset:** after a deferred `clear_history` is discarded by a
  disconnect or a timeout, `scenarioGeneration` has not advanced, recording is in
  the state it had before the command, and the next `clear_history` releases a
  hold or stall set in between. Settled by code reading.
- **Reset completing early:** `clear_history` cannot complete until every Audio
  read a loader started has written its final record and cleared its held index,
  so no such record enters the new history and an immediate `hold_read` is not
  refused because of the old read. Settled by code reading.
- **Missed hold:** a loader starting the armed range is held even while a loader
  from an already released hold still has the held index. Settled by code
  reading.
- The BrokenEngineSandbox client compiles in Debug and Release, and ModelViewer
  compiles.
- An ordinary Debug client run through `/agent-harness` still works. The commands
  below come from the command reference, not from a run that reproduced a defect;
  the supplied evidence records none. `audio_resume`; then, through
  `audio_streaming_harness_rig`, `play` track A, `clear_history`, `hold_read` for
  offset 0 and length 16384 of track B, `play` track B, `inspect` until
  `holdState` is `consumed`, `clear`, `clear_history`. The last reply shows
  `scenarioGeneration` one higher than the first `clear_history` reply, an idle
  hold, a null `heldPoolIndex`, and no `refill_` records. A second `hold_read`
  and `play` of track B is then held again, and `release_read` replies with an
  idle hold and a null `heldPoolIndex`.

## Notes

- Tier 3: the change alters how the main thread and the loader threads
  synchronize, and Tier 2 excludes threading changes.
- The rig exists only in Debug clients with `kbAudioStreamingHarnessRig` enabled.
  There is no determinism, CRC, wire, serialization, `.pack`, replay, or shader
  exposure.
- Keep teardown working: `Shutdown` and `PrepareLoaderDrain` release the hold and
  the stall so the loaders can drain, so no new wait may outlast that release.
