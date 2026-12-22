<!-- broken-engine-plan/v3 {"createdUtc":"2026-12-22T01:13:04.386Z","dependsOn":[],"tier":2} -->
# Clear the map's fleet markers on server load

## Context

A server load must clear the client's fleet state
(`Projects/BrokenEngineSandbox/Source/Network/Client/AGENTS.md`
`## Reconciliation Invariants`). `ClientSession::OnServerLoad`
(`ClientSession.cpp:190-203`) clears the owned entities and the fleet selection
but leaves `Game::mMapFleetMarkers`. Only `Game::ResetGameState` clears that
list, and a server load does not call it.

Result: when another client quickloads while this client has the map open, the
map keeps drawing the previous world's fleet dots
(`Ui/Screens/MapScreen.cpp:213`) until the next marker reply replaces the list.
That takes up to about one poll interval (`kMapFleetMarkersRequestInterval`)
plus delivery, longer if a reply is lost. This was found by source tracing; no
live reproduction is recorded. The effect is visual only.

## Design

Recommended: clear `mMapFleetMarkers` beside the fleet selection in
`OnServerLoad`. `ClientSessionRuntime` runs the load reset before it processes
game packets, so a reply processed afterwards still fills the list. Leave the
map open and its polling unchanged.

A marker reply sent before the load but arriving after it can still show old
dots until the next reply, because the message carries no load generation.
Accept that rather than change the message.

Tier 2 trigger: client visual behavior in one subsystem, with no wire change.

## Critical files

- `Projects/BrokenEngineSandbox/Source/Network/Client/ClientSession.cpp`

## In scope

- The fleet-state clearing in `ClientSession::OnServerLoad`.

## Out of scope

- The marker message format, the poll timer, and the map's open state.
- Telling a late reply from before the load apart from a current one.

## Acceptance criteria

1. `OnServerLoad` empties `mMapFleetMarkers`, and the map stays open.
2. The client builds.

## Notes

- The diff and the build settle the change; no `/agent-harness` run is needed.
