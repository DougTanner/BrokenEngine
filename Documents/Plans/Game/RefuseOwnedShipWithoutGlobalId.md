<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-24T01:59:27.384Z","dependsOn":[],"tier":2} -->
# Refuse a player's ship row that has no global ID

## Context

Every ship a player owns gets a global ID above 0 when its fleet member is made
(`Network/Server/ServerFleetManager.cpp:146`), and its spawn carries that ID
and the owner's client GUID together (`Network/Server/FleetRows.cpp:57-58`). The
server does not check this when it reads a ship row, so a damaged or hand-edited
save can load a ship that has an owner but global ID 0.

**Root cause.** `ValidateShipPostRenderPostRead`
(`Frame/Collections/Ships/ShipBehaviours.h:195-202`) rejects a client GUID or a
global ID on a row that is not `ShipController::kFleet`, but never checks a
fleet row that has a client GUID and ID 0. `ValidateSaveState`
(`Network/Server/ServerFleetSerialization.cpp:365-369`) skips every row with ID
0, because ships of the random waves carry it.

**What happens.** This was traced by reading and not run.

- `ServerSessionBase::RebuildOwnedEntities`
  (`Engine/Source/Network/Server/ServerSessionBase.cpp:198-234`) matches rows by
  client GUID alone, so it sends the client a `kSpawned` event with ID 0, first
  in the sorted order.
- On the client, 0 also means "no pending member", so the event matches in
  `ClientSession::ApplyOwnedEntityEvent`
  (`Network/Client/ClientSession.cpp:173`) and calls
  `FleetSelection::SelectOwnedEntityInFleet`.
- After a load no fleet has focus yet, and only that function's null return
  hides the bad ID. With a fleet in focus and no pending member, the
  `ASSERT(memberGlobalId.iValue != 0)` after it fails.
  `ClientSessionBase::ApplyOwnedEntityEvents`
  (`Engine/Source/Network/Client/ClientSessionBase.cpp:102-115`) catches that
  outside its loop, so the rest of that poll's owned-entity events are lost.

Two routes write such a row: a save file, and the developer command
`edit_frame`, for a Fighter or Omni row. Both pass through the function above.
Normal play cannot reach it, and `inject_payload` always mints an ID for a fleet
ship (`Agent/Commands/ServerSimulationHarnessRigs.cpp:506-510`).

## Design

Recommended: refuse the bad row where the server reads it, then remove the
client check that only hid it.

1. In `ValidateShipPostRenderPostRead`, throw
   `std::ios_base::failure("ShipPostRender pGlobalIds")` for a row with a
   nonzero client GUID and global ID 0. Test the GUID, not the controller:
   `inject_payload` makes fleet ships with an ID and no owner, which stay valid.
   Update the comment above the function to name the new case.
2. In `FleetSelection::SelectOwnedEntityInFleet`, delete the return for no
   focused fleet. Its other callers, a HUD row and `AutoSelectFirstAliveMember`,
   run only with a focused fleet, and a pending member is set only while one has
   focus. If the function no longer looks the member up in the fleet, delete the
   fleet pointer with the return.
3. In `Frame/Collections/Ships/AGENTS.md`, add the case to the list of rows
   PostRender rejects.

A refused save takes the existing failed-load path: the load returns false and
the running game does not change.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/ShipBehaviours.h`
- `Projects/BrokenEngineSandbox/Source/FleetSelection.cpp`
- `Projects/BrokenEngineSandbox/Source/Frame/Collections/Ships/AGENTS.md`

## In scope

- `ValidateShipPostRenderPostRead`: the one new check and its comment.
- `FleetSelection::SelectOwnedEntityInFleet`: the return for no focused fleet.
- `Frame/Collections/Ships/AGENTS.md`: the PostRender rejection list.

## Out of scope

- `ValidateSaveState`, the fleet records, `RebuildOwnedEntities` and the
  owned-entity message.
- Any repair of a bad row, and any save version change.
- The return in `SelectOwnedEntityInFleet` for a member not in the focused
  fleet, and the ASSERT.
- Tests.

## Acceptance criteria

- `edit_frame` that sets `pGlobalIds` to 0 on a live Fighter or Omni row owned
  by a connected client returns `ok:false`, and `query_collection` still shows
  the row's old ID. The evidence behind this Plan records no harness setup;
  one that should work is to connect a client, add a Fighter or Omni to its
  fleet, wait for its row, pause, and send the edit.
- A save made in a normal game with a live fleet still loads.
- `SelectOwnedEntityInFleet` has no return for a missing focused fleet.
- The BrokenEngineSandbox client and server build.

## Notes

- Tier 2: it tightens a check inside one unit at an existing trust boundary,
  with the save format and what is trusted unchanged. The client edit changes no
  behavior once the server refuses the row.
- Determinism, wire and replay: no stored value, layout or CRC input changes.
  Frame reads on the client and from replays run the same function, and every
  row a real game writes passes it.
- Land both code edits together. Without the first, the second lets the bad ID
  reach the ASSERT on the first poll after a load.
- Paths without a leading `Engine/` or `Projects/` are relative to
  `Projects/BrokenEngineSandbox/Source/`. Line numbers are from commit
  80a761dcb.
