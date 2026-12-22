<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T14:13:16.970Z","dependsOn":[],"tier":2} -->
# Simplify ServerFleetManager lookup, navigation, and spawning

## Context

Three pieces of structure around `ServerFleetManager` add code to verify without
adding behavior, against the KISS and DRY directives in root `AGENTS.md`
`## Directives` and the reuse rule in `.agents/references/cpp-conventions.md`.
There is no wrong behavior today. Paths below are under
`Projects/BrokenEngineSandbox/Source/Network/Server/`.

1. Repeated member lookup. `ServerFleetManager::FindFleetMember`
   (`ServerFleetManager.cpp:25-41`) finds an owner's member by global ID, and
   the destroy and squadron-orders requests use it (`:137`, `:163`).
   `OnOwnedEntityTransferred` (`:285-301`) and `RebuildFleetMembersForLoad`
   (`:375-390`) each repeat the same search over the same `mFleets`, taking the
   same first match and doing nothing on a miss.
2. Redundant navigation class. `FleetNavigationController`
   (`FleetNavigationController.h:10-15`) has no state and one method. Its only
   instance is `ServerFleetManager::mNavigation` (`ServerFleetManager.h:92`),
   and its only caller is `ServerFleetManager::TickFleetTimers`
   (`ServerFleetManager.cpp:187-193`), which opens the allocation-tracking
   suppression the navigation code needs and passes the manager's own `mFleets`
   and `mRandomEngine`. `ServerSession::TickGameTimers`
   (`ServerSession.cpp:189`) is the only caller of that method.
3. Fleet spawning in the client manager. `ServerClientManager` calls the fleet
   manager when a client connects or disconnects (`ServerClientManager.cpp:135`,
   `:236`), and `ServerFleetManager::TickRespawnTimers` calls back through
   `gpServerSession->mpClientManager->SpawnFleetMember`
   (`ServerFleetManager.cpp:233`) for every member due to spawn, offline owners
   included. `SpawnFleetMember` (`ServerClientManager.cpp:145-229`) reads no
   client state; it uses only `mFleetSpawnCandidates` and `mbFleetSpawnBlocked`,
   which nothing else uses. The two managers therefore depend on each other for
   no reason.

## Design

These are the author's recommendations. All three move or reuse code without
changing what it computes.

1. Call `FindFleetMember` in both repeated searches and act only when `pMember`
   is not null. Keep the transfer's coordinate write, and the load rebuild's
   reset pass, liveness write and coordinate write, as they are.
2. Replace the class with a free function
   `void TickFleetTimers(ServerFleetManager& rFleetManager)` in the navigation
   files, with the `ScopedSuppressAllocationTracking` and its `Heap:` comment
   moved to its start. Remove `ServerFleetManager::TickFleetTimers` and
   `mNavigation`, and call the free function from
   `ServerSession::TickGameTimers`. Do not define a `ServerFleetManager` member
   in the navigation file instead: `Documents/C++StyleGuide.txt` rule 67 keeps
   one class's member definitions in one `.cpp`.
   Rename the files to `FleetNavigation.h` and `FleetNavigation.cpp`, because no
   type of the old name remains, and correct the two log texts and the
   `ServerFleetSerialization.cpp:153` comment that name the class.
3. Move `SpawnFleetMember` into `ServerFleetManager` as a private member, with
   `mFleetSpawnCandidates`, `mbFleetSpawnBlocked`, their comments, and the
   file-local `kfFleetSpawnSearchStepMeters`, `ComputeFleetSpawnCandidates` and
   `FindFleetSpawnPoint`. Build the candidate list, its `ASSERT` and its startup
   log in the `ServerFleetManager` constructor; `ServerSession`'s constructor
   creates both managers back to back, so the list is still built once at
   startup. Remove the then-empty `ServerClientManager` constructor, and the
   includes each file no longer needs. Log texts name the new owner.

Invariants to keep:

- Fleet timers run before respawn timers, once per tick, from
  `ServerSession::TickGameTimers`, in playback too.
- Both passes walk owners in GUID order (`SortedGuidKeys`), and fleets and
  members in list order. That order fixes both the draws from the one fleet RNG
  and the order spawns join the post-tick batch, which the CRC depends on.
- The candidate order, the per-pass taken points, the per-fleet Fighter bay
  cursor, and the two `BuildNavigationDataIfUnbuilt` calls stay as they are.
- `takenSpawnPoints` stays the top workbuffer frame while spawns append to it.
- No reset or load path clears `mbFleetSpawnBlocked` or rebuilds
  `mFleetSpawnCandidates` today; `ServerFleetManager::ResetState` must not start
  to.
- `QueueFleetSpawn` stays the only place that skips queuing during playback.

Tier 2 trigger: public signatures and the owner of the fleet spawn code change
inside one server subsystem, which Tier 1 excludes. The code runs in the
deterministic fleet step, but nothing it computes, serializes or draws changes,
so no Tier 3 trigger applies. An implementation that changes any of those is
outside this Plan.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Network/Server/ServerFleetManager.h`
- `Projects/BrokenEngineSandbox/Source/Network/Server/ServerFleetManager.cpp`
- `Projects/BrokenEngineSandbox/Source/Network/Server/FleetNavigationController.h`
- `Projects/BrokenEngineSandbox/Source/Network/Server/FleetNavigationController.cpp`
- `Projects/BrokenEngineSandbox/Source/Network/Server/ServerClientManager.h`
- `Projects/BrokenEngineSandbox/Source/Network/Server/ServerClientManager.cpp`
- `Projects/BrokenEngineSandbox/Source/Network/Server/ServerSession.cpp`
- `Projects/BrokenEngineSandbox/Source/Network/Server/ServerFleetSerialization.cpp`
- `Projects/BrokenEngineSandbox/Source/Network/Server/AGENTS.md`
- `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/BrokenEngineSandboxServer.vcxproj`
- `Projects/BrokenEngineSandbox/Platforms/VisualStudio2026/BrokenEngineSandboxServer.vcxproj.filters`
- `Documents/Investigations/Engine/FlagshipPinnedAgainstTerrainBlocksFighterLaunch.md`

## In scope

- `ServerFleetManager`: the lookups in `OnOwnedEntityTransferred` and
  `RebuildFleetMembersForLoad`; removal of `TickFleetTimers` and `mNavigation`;
  the constructor; the `SpawnFleetMember` call in `TickRespawnTimers`; the moved
  spawn code and its two data members; includes.
- `FleetNavigationController.{h,cpp}`: the file rename, the class replaced by
  the free function, the moved suppression, and the two log texts.
- `ServerClientManager`: removal of the moved spawn code, its data members, the
  constructor, and unneeded includes.
- `ServerSession.cpp`: the fleet timer call in `TickGameTimers` and its include.
- `ServerFleetSerialization.cpp`: the class name in the cell change timer
  comment.
- `AGENTS.md` `## Deterministic Tick Contracts`: the sentence naming
  `ServerClientManager.cpp` as owner of the candidate set, the clearance, and
  the blocked-episode logging.
- The two project files: the navigation file entries (`/update-vcxproj`).
- The Investigation: only the file cited for `SpawnFleetMember`.

## Out of scope

- Any change to navigation, spawn search, respawn timing, Fighter launch, or
  member death behavior, including skipping repeated Fighter launch attempts and
  the double cell lookup in `DetectFleetMemberDeaths`.
- `NewClients`, `OnClientDisconnected`, `ResetState` and `mProcessedClientIds`
  in `ServerClientManager`, and its calls to the fleet manager.
- `FleetRows.{h,cpp}`, fleet serialization and replay formats, and their
  versions.

## Acceptance criteria

1. `FindFleetMember` is the only search for a member by owner GUID and global
   ID in `ServerFleetManager.cpp`.
2. No `FleetNavigationController` name remains in `Projects/` or `Engine/`, and
   `ServerFleetManager` neither includes `ServerClientManager.h` nor uses
   `mpClientManager`.
3. The diff shows the bodies of the navigation pass, `TickRespawnTimers`,
   `SpawnFleetMember`, `ComputeFleetSpawnCandidates` and `FindFleetSpawnPoint`
   unchanged except for state access, names and log texts, and
   `TickGameTimers` still runs fleet timers before respawn timers.
4. The server builds with no new warning, and project membership validates.
5. Replay across the change, through `/agent-harness`. Before editing, build the
   server and add two Fighters and two Omnis to the client's fleet. Once every
   member is alive, start recording. While recording, send one `inject_payload`
   batch with a `DestroyShip` entry for each of the four, let all four respawn,
   and let the flagship make at least one navigation pick; send no fleet
   request. Play that same recording in the changed build for one full loop, in
   the same configuration. Both runs log `Replay` and `Network` at `Verbose`.
   Require:
   - no `Replay fleet checksum mismatch` line, and each tick's
     `Fleet checksum replayed` value equal to its `Fleet checksum recorded`
     value. The checksum covers the fleet RNG state, wanted cells, member
     liveness and coordinates, so this proves the RNG draw order;
   - the same sequence of `QueueFleetSpawn` lines (type, GlobalId, cell) in both
     runs over the recorded ticks. Playback logs these lines without queuing,
     so this proves the spawn order;
   - the same candidate count and first point in both startup logs.
6. A fresh recording made and played in the changed build completes one loop
   with no fleet checksum mismatch, frame CRC difference or desync, which covers
   spawns actually queued by the changed code.

## Notes

- The evidence is source reading; it records no harness run to repeat. For
  criteria 5 and 6 use the replay determinism recipe in
  `.agents/skills/agent-harness/references/replay.md`. Add members with the
  client clicks `[+F]##Fighter` and `[+O]##Omni` in `FleetPanel`
  (`Projects/BrokenEngineSandbox/Documents/AgentHarness/verification.md`).
- Criterion 5 uses respawns because playback does not repeat a requested
  member's first spawn: `PrepareReplayPlaybackTick` (`GameSaveLoad.cpp`) runs
  the fleet step first and only then adopts the record that adds the member,
  already spawned.
- The old recording stays playable because no replay or save format changes. A
  version refusal means the change left its scope.
