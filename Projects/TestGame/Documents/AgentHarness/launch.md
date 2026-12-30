# TestGame Harness Launch

[Back to AgentHarness hub](../AgentHarness.md)

Launch through the shared
[launch recipe](../../../../.agents/skills/agent-harness/references/launch.md),
with the values in the hub's `## Launch values` table and machine-readable
launch configuration. This file holds only the TestGame launch notes.

## Client persisted state

The client's own persisted state, which a server `reset` never clears, lives
under `<absolute app-data root>\Broken Engine Test Game`; a save reproduction
needs two of its files. The client writes `ClientState.bin` once during normal
orderly shutdown; focus/zoom changes made during play remain in memory and may
be lost on exception, crash, or hard kill. `PlayerKey.bin` holds the secret key
that proves the client's identity; the client makes it at startup when it is
absent and never overwrites it. A run reproducing a baseline save's view in a
fresh app-data root copies both files into that root's client app-data child and
the save into its server app-data child (the hub's `## Launch values`): the save
keys every fleet and owner record on the player ID computed from that key, so a
client without it connects as a new client that owns none of them.

## Durable caveats

- Client `kClientFleetNavigation` requests apply immediately; the effect of a
  behaviour or hold change is in
  `Projects/TestGame/Source/Network/Server/AGENTS.md`
  `## Deterministic Tick Contracts`.
