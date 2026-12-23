<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T20:23:05.303Z","dependsOn":[],"tier":2} -->
# Assert That a Spawned Fighter or Battleship Is Inside Its Cell

## Context

`FightersPostRender::Spawn(Frame&, const SpawnInfo&)`
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/Fighters.cpp:447-452`)
and `BattleshipsPostRender::Spawn(Frame&, const SpawnInfo&)`
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/Battleships.cpp:305-310`)
return `false` without appending when `engine::IsInsideCell` fails for the spawn
position. No route reaches that branch and no caller reads the result, so a
future bug that passed an outside position would lose the ship with no sign of
it. `.agents/references/cpp-conventions.md` requires an ASSERT, never an early
return, where code checks a value a caller inside the codebase passes in.

Each overload has two callers, and both ignore the returned `bool`:

- Random-spawn waves: `SpawnRandomShipWave`
  (`Projects/BrokenEngineSandbox/Source/Frame/Frame.cpp:539`) skips a ship when
  `IsSpawnPositionValid` fails (line 522), whose first test is `IsInsideCell`
  (line 386), then passes the same vector.
- `ApplySpawnStatusChange`
  (`Projects/BrokenEngineSandbox/Source/Frame/StatusChange.cpp:163`), whose
  payloads come from these producers:
  - Transfers: `FightersPostRender::Transfer` and
    `BattleshipsPostRender::Transfer` push a request only after
    `FramePostRenderBase::PrepareTransferRequest` has asserted the rewritten
    position inside the destination cell
    (`Engine/Source/Frame/FrameBase.cpp:126`). It is then forwarded unchanged.
  - Queued spawns: `ServerTransferManager::QueueSpawn`
    (`Engine/Source/Network/Server/ServerTransferManager.cpp:150`) asserts the
    position and is the only writer of `mPendingSpawns`. Its producers test
    first too: `ServerFleetManager::SpawnFleetMember`
    (`Projects/BrokenEngineSandbox/Source/Network/Server/ServerFleetManager.cpp:496`)
    skips a launch bay outside the cell, `ComputeFleetSpawnCandidates` (line 50
    of the same file) keeps only points inside the inset hexagon, and the agent
    command `inject_payload` rejects an outside position
    (`ValidateInjectedPosition`,
    `Projects/BrokenEngineSandbox/Source/Agent/Commands/ServerSimulationHarnessRigs.cpp:217`).
  - Client reconcile (`Engine/Source/Network/Client/ReconcileReplayTick.cpp:138`)
    and replay playback (`ServerTransferManager::PrepareReplayTransfers`) apply
    batches the server harvested from those two producers. The client trusts
    server data, and replays are an exempt developer tool (root `AGENTS.md`
    `## Key Patterns`).

`Engine/Source/Frame/AGENTS.md` `## Architecture` allows a `Spawn(SpawnInfo)`
overload to assert where an outside position is a bug.
`OmnisPostRender::Spawn` (`Collections/Omnis/Omnis.cpp:231-234`) already does.

This was found while preparing a change limited to another collection's `Spawn`
overload. It is pre-existing and was outside that change's scope; no acceptance
criterion was unmet.

## Design

These are the author's recommendations.

- Replace the refusal branch in each of the two overloads with
  `ASSERT(engine::IsInsideCell(rInfo.vecPosition));` and a one-line comment, in
  the form `OmnisPostRender::Spawn` uses. The test stays first, before anything
  is appended or drawn from `randomEngine`.
- Keep the `bool` return, which is then always `true`: the engine rule says an
  asserting overload always reports success, and the `Omnis` overload matches.
- State it once, in the `Collections/Fighters/AGENTS.md` `## Behavior Invariants`
  bullet that describes the `SpawnInfo` overload of `Spawn`, pointing to the
  engine rule. `Collections/Battleships/AGENTS.md` already says every Fighters
  invariant holds with the Battleship names, so it needs no copy.
- Before editing, search again for callers of both overloads and producers of
  Fighter and Battleship status changes. If one can legitimately pass an outside
  position, stop and report it instead of adding a test there.

One Plan covers both because Battleships are kept parallel to Fighters and the
root cause, routes, and check are the same.

Risk trigger: Tier 2. The edit changes what two mirrored ship collections do
when the cell-containment invariant is broken, from a silent refusal to an
assertion that throws, so it is not Tier 1 work without invariant exposure. For
every reachable position the appended row, the random draws, and the frame CRC
are unchanged, and no wire, save, or replay layout or trust boundary changes, so
no Tier 3 surface is touched and `Frame::kiVersion` needs no bump.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/Fighters.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Fighters/AGENTS.md`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Battleships/Battleships.cpp`

## In scope

- The position test at the top of `FightersPostRender::Spawn(SpawnInfo)`.
- The position test at the top of `BattleshipsPostRender::Spawn(SpawnInfo)`.
- The `SpawnInfo` overload bullet in `Collections/Fighters/AGENTS.md`
  `## Behavior Invariants`.

## Out of scope

- `BlastersPostRender::Spawn`, whose refusal is legitimate:
  `Collections/Omnis/OmnisCombat.cpp:228` passes an untested position and reads
  the result.
- Every other `Spawn` overload, and `engine::ExplosionsPostRender::Spawn`.
- The signatures and the rest of the bodies of the two overloads, and
  `Frame::kiVersion`.
- Wave placement, fleet spawning, transfer, queued-spawn, reconcile, replay, and
  agent command code.

## Acceptance criteria

- Both overloads assert `engine::IsInsideCell` on the spawn position before they
  append or draw anything, and neither has a refusal branch.
- The repeated search finds no route that can legitimately pass an outside
  position.
- The BrokenEngineSandbox client and server build.

## Notes

- `ASSERT` throws in every build configuration (`common::Assert`,
  `Common/ErrorUtils.cpp:21`), so the caller search is what makes this change
  safe. Nothing reaches the failing side, so no harness run can show it.
