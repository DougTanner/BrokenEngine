<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-23T18:18:43.799Z","dependsOn":[],"tier":2} -->
# Assert That a Spawned Missile Is Inside Its Cell

## Context

`MissilesPostRender::Spawn`
(`Projects/BrokenEngineSandbox/Source/Frame/Collections/Missiles/Missiles.cpp:314-319`)
returns `false` without appending when `engine::IsInsideCell` fails for the
spawn position. No caller can reach that branch any more, and no caller reads
the result, so a position that did arrive outside the cell would drop the
missile with no sign of the bug.

Every route to `Spawn` already guarantees an inside position:

- Battleship launch: `BattleshipsPostRender::SpawnMissiles`
  (`Collections/Battleships/BattleshipsCombat.cpp:234`) skips the row when
  `vecTubePosition` is outside the cell, then passes the same vector to `Spawn`
  and ignores the result.
- `ApplySpawnStatusChange`
  (`Projects/BrokenEngineSandbox/Source/Frame/StatusChange.cpp:163`) discards
  the result. Its payloads come from these producers:
  - transfers, asserted inside the destination cell by
    `FramePostRenderBase::PrepareTransferRequest`
    (`Engine/Source/Frame/FrameBase.cpp:126`), after which the position is
    forwarded unchanged;
  - queued spawns, asserted by `ServerTransferManager::QueueSpawn`
    (`Engine/Source/Network/Server/ServerTransferManager.cpp:150`). The agent
    command `inject_payload` rejects an outside position before queuing it
    (`ValidateInjectedPosition`,
    `Projects/BrokenEngineSandbox/Source/Agent/Commands/ServerSimulationHarnessRigs.cpp:217`);
  - client reconcile and replay playback, which apply the batches the server
    harvested from those two producers. The client trusts server data, and
    replays are an exempt developer tool (root `AGENTS.md` `## Key Patterns`).

`Engine/Source/Frame/AGENTS.md` (the rule that an entity's position lies inside
its own cell) allows an overload to assert where an outside position is a bug.
`OmnisPostRender::Spawn` (`Collections/Omnis/Omnis.cpp:231-234`) already does.

This came from an over-engineering review suggestion. It was outside the change
under review, which edited only the Battleship launch; no acceptance criterion
was unmet.

## Design

These are the author's recommendations.

- Replace the refusal branch in `MissilesPostRender::Spawn` with
  `ASSERT(engine::IsInsideCell(rSpawnInformation.vecPosition));` and a one-line
  comment, in the form `OmnisPostRender::Spawn` uses. The position test stays
  first, before anything is appended or drawn from `randomEngine`.
- Keep the `bool` return, which is then always `true`: the engine rule says an
  asserting overload always reports success, and the `Omnis` overload matches.
- State in `Collections/Missiles/AGENTS.md` `## Invariants` that this is the
  asserting overload of the engine bounds rule, as `Collections/Omnis/AGENTS.md`
  does for its own.
- Before editing, search again for callers of `MissilesPostRender::Spawn` and
  producers of missile status changes. If one can legitimately pass an outside
  position, stop and report it instead of adding a test there.

Risk trigger: Tier 2. The edit changes what one collection's `Spawn` does when
the cell-containment invariant is broken, from a silent refusal to an assertion
that throws, so it is not Tier 1 work without invariant exposure. For every
reachable position the appended row, the random draws, and the frame CRC are
unchanged, so no Tier 3 surface changes and `Frame::kiVersion` needs no bump.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Missiles/Missiles.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Missiles/AGENTS.md`

## In scope

- The position test at the top of `MissilesPostRender::Spawn`.
- One `## Invariants` statement in `Collections/Missiles/AGENTS.md`.

## Out of scope

- The other `Spawn` overloads (Blasters, Fighters, Battleships, Explosions),
  their callers, and the Battleship launch's own cell test.
- `Spawn`'s signature, the rest of its body, and `Frame::kiVersion`.
- Transfer, queued-spawn, reconcile, replay, and agent command code.

## Acceptance criteria

- `MissilesPostRender::Spawn` asserts `engine::IsInsideCell` on the spawn
  position before it appends or draws anything, and has no refusal branch.
- The repeated caller search finds no route that can legitimately pass an
  outside position.
- The BrokenEngineSandbox client and server build.

## Notes

- `ASSERT` throws in every build configuration (`common::Assert`,
  `Common/ErrorUtils.cpp:21`), so the caller search is what makes this change
  safe.
