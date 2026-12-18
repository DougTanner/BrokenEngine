# BrokenEngineSandbox Harness Verification

[Back to AgentHarness hub](../AgentHarness.md)

## Authoritative verification

Set up server and client state with the recipe below, then verify and release
per the skill's Authoritative verification evidence principles and lifecycle
checklist.

1. Set up server state with `reset`, then `inject_payload` entries at a coord
   from `status.activeCoords`; confirm through `query_collection`/`query_frame`.
2. Launch/connect the client and require `status.clientCount` to increase.
3. Use `describe_ui` before label-addressed `click` or `set_slider`, which
   activate the item even offscreen unless it is disabled; use `key` for key
   bindings and `wheel` for camera zoom.
4. A client's first fleet (`ServerFleetManager::CreateFleet`) holds only its
   Battleship. For another member, send the client
   `click {"label":"[+F]##Fighter","window":"FleetPanel"}`, or `[+O]##Omni`
   for an Omni (`kpSpawnButtons` in `HudScreen::RenderFleetPanel`).

### Chosen omni placement

To place omnis at exact positions instead of the point the fleet spawn search
picks, send one `inject_payload` batch holding two `SpawnOmni` entries on the
same active coord whose `vecPosition` values lie about 600 m apart, for example
`"vecPosition":[-300,0]` and `"vecPosition":[300,0]` (a cell is a flat-top
hexagon whose edges lie 450 m from its center, so any position less than 450 m
from the center is inside; a position outside the hexagon fails the batch). No
response reports the tick that applied the batch, so poll
`query_collection {"coord":[q,r],"collection":"omnis"}` on that coord until both
minted `globalIds` from the injection response appear in `items` (`total` rises
by two), then send `pause {"paused":true}` and read the exact positions with a
final `query_collection`.

### Forced reconciliation re-simulation

At 1/1 timescale the client runs `targetBehindTicks` behind the latest server
tick, so a server injection reaches the client before the client simulates that
tick and nothing is re-simulated. To force a rollback and re-simulation, the
injection must apply on a tick the client has already simulated: slowing the
timescale shrinks the lag, and the client's `tailTick` must already be above the
server `status.tick` (waiting in pause cannot force `tailTick > status.tick`
because `Client::ServerRunningNow()` freezes while paused).

Command contracts: the engine
[server](../../../../.agents/skills/agent-harness/references/command-reference.md#server-commands),
[client](../../../../.agents/skills/agent-harness/references/command-reference.md#client-commands),
and shared
[`flush_logs`/`set_log_level`](../../../../.agents/skills/agent-harness/references/command-reference.md#shared-commands)
commands, and this project's [server](commands-server.md#server-commands) and
[client](commands-client.md#client-commands) additions.

1. Client `set_log_level {"category":"Network","level":"Debug"}`.
2. Server `timescale {"faster":false}` once, then poll client `query_profile`
   until `clock.targetBehindTicks` is at most 2 (about 11 s at 1/2).
3. Server `pause {"paused":true}`; verify the precondition that the client
   `describe_scene {"includeUnits":false}` `cellStates` row whose `coord` is
   `[0,0]`, the cell step 4 injects into, reports `tailTick` above the server
   `status.tick` (waiting in pause will not advance `tailTick` past
   `status.tick`) and that `[0,0]` is in the server's `status.activeCoords`. If
   the precondition is not met, unpause with `pause {"paused":false}`, restore
   1/1 with `timescale {"faster":true}`, record that the check was not
   exercised, and stop (do not continue to step 4). Otherwise send client
   `flush_logs` and record the client `--log-file` baseline line count.
4. Server `inject_payload {"entries":[{"coord":[0,0],"type":"SpawnOmni"}]}`;
   require `deferred:true`.
5. Server `pause {"paused":false}`.
6. Poll client `flush_logs` and newly appended lines in the client's
   `--log-file` past the step 3 baseline with a bounded timeout until a
   `resimulation completed` line matches `Coord: (0,0)`, `Replayed: true`,
   and `DesyncTick: -1`.
7. Restore 1/1 with server `timescale {"faster":true}` before release.

The client suppresses that line when a CRC mismatch on the same coord falls
within 32 ticks of the last logged one, so space repeated injections on one
coord more than 32 ticks apart.

## Durable caveats

The durable caveats are kept with the focused material that exercises them:
[launch](launch.md#durable-caveats), [replay](replay.md#durable-caveats), and
the engine
[command reference](../../../../.agents/skills/agent-harness/references/command-reference.md#durable-caveats).
